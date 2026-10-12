#include "airplane_api.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <math.h>

AirplaneAPI gAirplanes;

// ============================================================
// Helpers
// ============================================================
static String urlEncode(const String& s) {
  static const char hex[] = "0123456789ABCDEF";
  String out;
  out.reserve(s.length() * 3);
  for (size_t i = 0; i < s.length(); i++) {
    uint8_t c = (uint8_t)s[i];
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
        c == '-' || c == '_' || c == '.' || c == '~') {
      out += (char)c;
    } else {
      out += '%';
      out += hex[c >> 4];
      out += hex[c & 0x0F];
    }
  }
  return out;
}

static bool isIcao24Hex(const String& s) {
  if (s.length() != 6) return false;
  for (size_t i = 0; i < s.length(); i++) {
    if (!isxdigit((unsigned char)s[i])) return false;
  }
  return true;
}

static String httpErrorString(int code) {
  return code < 0 ? HTTPClient::errorToString(code) : "HTTP " + String(code);
}

// ============================================================
// OpenSky OAuth2 (client credentials flow)
// ============================================================
// OpenSky no longer accepts username/password (Basic auth); requests
// with it are silently treated as anonymous. Authenticated clients
// exchange a client_id/client_secret for a Bearer token valid ~30 min.

static const char* OPENSKY_TOKEN_URL =
  "https://auth.opensky-network.org/auth/realms/opensky-network/protocol/openid-connect/token";

void AirplaneAPI::setAuth(const String& id, const String& secret) {
  if (id != clientId || secret != clientSecret) {
    accessToken = "";
    tokenFailed = false;
  }
  clientId = id;
  clientSecret = secret;
  if (!id.isEmpty()) {
    Serial.printf("[API] OpenSky API client set: %s\n", id.c_str());
  }
}

// Returns a valid access token, or "" to make an anonymous request.
String AirplaneAPI::getAccessToken() {
  if (clientId.isEmpty() || clientSecret.isEmpty()) return "";
  if (!accessToken.isEmpty() && millis() - tokenFetchedAt < tokenTtlMs) return accessToken;
  // Don't add a failing token request to every poll if the credentials are wrong
  if (tokenFailed && millis() - tokenFailedAt < 10UL * 60 * 1000) return "";

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setTimeout(10000);
  http.begin(client, OPENSKY_TOKEN_URL);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");

  String body = "grant_type=client_credentials&client_id=" + urlEncode(clientId) +
                "&client_secret=" + urlEncode(clientSecret);
  int code = http.POST(body);
  String payload = (code == 200) ? http.getString() : "";
  http.end();

  JsonDocument doc;
  if (code != 200 || deserializeJson(doc, payload) || !doc["access_token"].is<const char*>()) {
    Serial.printf("[API] OpenSky token request failed (%s), using anonymous access\n",
      httpErrorString(code).c_str());
    accessToken = "";
    tokenFailed = true;
    tokenFailedAt = millis();
    return "";
  }

  accessToken = doc["access_token"].as<const char*>();
  int expiresIn = doc["expires_in"] | 1800;
  // Refresh a minute early so a token never expires mid-request
  tokenTtlMs = (unsigned long)max(expiresIn - 60, 60) * 1000UL;
  tokenFetchedAt = millis();
  tokenFailed = false;
  Serial.printf("[API] OpenSky token acquired (valid %ds)\n", expiresIn);
  return accessToken;
}

// ============================================================
// GET an OpenSky /states endpoint and parse the JSON response
// ============================================================
bool AirplaneAPI::fetchStates(const String& url, uint32_t timeoutMs, JsonDocument& doc) {
  if (rateLimited) {
    unsigned long elapsed = millis() - rateLimitedAt;
    if (elapsed < rateLimitWaitMs) {
      unsigned long mins = (rateLimitWaitMs - elapsed) / 60000 + 1;
      lastError = "Rate limited " + String(mins) + "m";
      return false;
    }
    rateLimited = false;
  }

  String token = getAccessToken();

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setTimeout(timeoutMs);
  http.begin(client, url);
  http.addHeader("Accept", "application/json");
  if (!token.isEmpty()) http.addHeader("Authorization", "Bearer " + token);
  const char* headerKeys[] = {"X-Rate-Limit-Retry-After-Seconds"};
  http.collectHeaders(headerKeys, 1);

  int code = http.GET();
  if (code != 200) {
    if (code == 401 && !token.isEmpty()) {
      accessToken = "";  // Expired or revoked; fetch a new one next poll
    }
    if (code == 429) {
      // Out of daily API credits. Stop polling until OpenSky says to retry.
      long waitSec = http.header("X-Rate-Limit-Retry-After-Seconds").toInt();
      if (waitSec <= 0) waitSec = 3600;
      rateLimited = true;
      rateLimitedAt = millis();
      rateLimitWaitMs = (unsigned long)waitSec * 1000UL;
      lastError = "Rate limited " + String(waitSec / 60 + 1) + "m";
    } else {
      lastError = httpErrorString(code);
    }
    Serial.printf("[API] Error: %s\n", lastError.c_str());
    http.end();
    return false;
  }

  String payload = http.getString();
  http.end();

  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    lastError = "JSON: " + String(err.c_str());
    return false;
  }
  return true;
}

// ============================================================
// Parse one OpenSky state vector. Returns false if it has no position.
// ============================================================
bool AirplaneAPI::parseState(JsonArray state, float userLat, float userLon, AircraftInfo& info) {
  if (state[5].isNull() || state[6].isNull()) return false;

  // Use `| ""` rather than as<String>(): a JSON null converts to "null"
  info.icao24 = state[0] | "";
  info.callsign = state[1] | "";
  info.callsign.trim();
  info.origin_country = state[2] | "";

  info.longitude     = state[5].as<float>();
  info.latitude      = state[6].as<float>();
  info.altitude_m    = state[7] | 0.0f;
  info.on_ground     = state[8] | false;
  info.velocity_ms   = state[9] | 0.0f;
  info.heading       = state[10] | 0.0f;
  info.vertical_rate = state[11] | 0.0f;

  info.distance_miles = haversineDistance(userLat, userLon, info.latitude, info.longitude);
  info.direction = compassDirection(userLat, userLon, info.latitude, info.longitude);
  return true;
}

// ============================================================
// Fetch nearby aircraft from OpenSky (bounded by radius)
// ============================================================
bool AirplaneAPI::fetchNearby(float lat, float lon, float radiusMiles) {
  if (WiFi.status() != WL_CONNECTED) {
    lastError = "No WiFi";
    return false;
  }

  float radiusKm = radiusMiles * 1.60934f;
  float dLat = radiusKm / 111.0f;
  float dLon = radiusKm / (111.0f * cos(lat * M_PI / 180.0f));

  char url[256];
  snprintf(url, sizeof(url),
    "https://opensky-network.org/api/states/all?lamin=%.4f&lomin=%.4f&lamax=%.4f&lomax=%.4f",
    lat - dLat, lon - dLon, lat + dLat, lon + dLon);

  Serial.printf("[API] Fetching nearby: %s\n", url);

  JsonDocument doc;
  if (!fetchStates(url, 10000, doc)) return false;

  aircraft.clear();

  for (JsonArray state : doc["states"].as<JsonArray>()) {
    AircraftInfo info;
    if (!parseState(state, lat, lon, info)) continue;
    if (info.callsign.isEmpty()) info.callsign = info.icao24;

    if (info.distance_miles <= radiusMiles) {
      aircraft.push_back(info);
    }
  }

  std::sort(aircraft.begin(), aircraft.end(),
    [](const AircraftInfo &a, const AircraftInfo &b) {
      return a.distance_miles < b.distance_miles;
    });

  lastError = "";
  lastFetchTime = millis();
  Serial.printf("[API] Found %d aircraft within %.0f miles\n",
    (int)aircraft.size(), radiusMiles);
  return true;
}

// ============================================================
// Fetch tracked aircraft by ICAO24 hex codes (WORLDWIDE)
// ============================================================
// Uses OpenSky's ?icao24= parameter which filters server-side.
// Returns only the requested aircraft — response is tiny even
// for worldwide search. No bounding box needed!
//
// API: GET /api/states/all?icao24=a5e1b3&icao24=b2f400

bool AirplaneAPI::fetchTrackedByICAO(const String icao24s[], const String labels[],
                                      int count, float userLat, float userLon) {
  if (WiFi.status() != WL_CONNECTED || count == 0) {
    lastError = count == 0 ? "No flights tracked" : "No WiFi";
    return false;
  }

  // Build URL with icao24 query params
  String url = "https://opensky-network.org/api/states/all?";
  int validCount = 0;
  for (int i = 0; i < count; i++) {
    if (icao24s[i].isEmpty()) continue;
    if (validCount > 0) url += "&";
    url += "icao24=" + icao24s[i];
    validCount++;
  }

  if (validCount == 0) {
    lastError = "No ICAO24 codes resolved";
    return false;
  }

  Serial.printf("[API] Tracking %d aircraft by ICAO24: %s\n", validCount, url.c_str());

  JsonDocument doc;
  if (!fetchStates(url, 15000, doc)) return false;

  trackedAircraft.clear();

  JsonArray states = doc["states"];
  if (states.isNull()) {
    // No aircraft found — they may be on the ground with transponder off
    Serial.println("[API] No states returned (aircraft may be offline)");
  }

  for (JsonArray state : states) {
    AircraftInfo info;
    if (!parseState(state, userLat, userLon, info)) continue;

    // Use the user's label if callsign is empty
    if (info.callsign.isEmpty()) {
      for (int i = 0; i < count; i++) {
        if (icao24s[i].equalsIgnoreCase(info.icao24)) {
          info.callsign = labels[i];
          break;
        }
      }
    }
    if (info.callsign.isEmpty()) info.callsign = info.icao24;

    trackedAircraft.push_back(info);

    Serial.printf("[API] TRACKED: %s (%s) at %.1f mi, %s, %s\n",
      info.callsign.c_str(), info.icao24.c_str(),
      info.distance_miles,
      info.on_ground ? "GROUND" : "AIR",
      info.direction.c_str());
  }

  std::sort(trackedAircraft.begin(), trackedAircraft.end(),
    [](const AircraftInfo &a, const AircraftInfo &b) {
      return a.distance_miles < b.distance_miles;
    });

  lastError = "";
  lastFetchTime = millis();
  Serial.printf("[API] Found %d/%d tracked aircraft\n",
    (int)trackedAircraft.size(), validCount);
  return true;
}

// ============================================================
// Look up ICAO24 hex from registration via hexdb.io
// ============================================================
// hexdb.io is a free, no-auth database of aircraft registrations.
// GET https://hexdb.io/reg-hex?reg=N489AM
// Returns the hex as plain text ("A60A14"), or 404 "n/a" if unknown.
//
// Only registrations (tail numbers) can be resolved: a flight
// callsign like UAL1234 is flown by a different airframe each day.

String AirplaneAPI::lookupICAO24(const String& registration) {
  String reg = registration;
  reg.trim();
  reg.toUpperCase();
  if (WiFi.status() != WL_CONNECTED || reg.isEmpty()) return "";

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setTimeout(8000);

  String url = "https://hexdb.io/reg-hex?reg=" + urlEncode(reg);
  Serial.printf("[ICAO] Looking up: %s\n", url.c_str());

  http.begin(client, url);
  int code = http.GET();
  String hex = (code == 200) ? http.getString() : "";
  http.end();

  hex.trim();
  hex.toLowerCase();
  if (isIcao24Hex(hex)) {
    Serial.printf("[ICAO] Resolved %s -> %s\n", reg.c_str(), hex.c_str());
    return hex;
  }

  Serial.printf("[ICAO] Could not resolve %s (%s)\n", reg.c_str(), httpErrorString(code).c_str());
  return "";
}

// ============================================================
// IP Geolocation using ip-api.com
// ============================================================
bool AirplaneAPI::geolocateByIP(float &outLat, float &outLon, String &outCity) {
  if (WiFi.status() != WL_CONNECTED) return false;

  HTTPClient http;
  http.setTimeout(8000);
  http.begin("http://ip-api.com/json/?fields=status,city,regionName,lat,lon");

  int code = http.GET();
  if (code != 200) {
    http.end();
    return false;
  }

  String payload = http.getString();
  http.end();

  JsonDocument doc;
  if (deserializeJson(doc, payload)) return false;
  if (doc["status"].as<String>() != "success") return false;

  outLat = doc["lat"].as<float>();
  outLon = doc["lon"].as<float>();
  outCity = String(doc["city"] | "") + ", " + String(doc["regionName"] | "");

  Serial.printf("[Geo] Location: %s (%.4f, %.4f)\n", outCity.c_str(), outLat, outLon);
  return true;
}

// ============================================================
// Geocode address using Nominatim
// ============================================================
bool AirplaneAPI::geocodeAddress(const String &address, float &outLat, float &outLon) {
  if (WiFi.status() != WL_CONNECTED || address.isEmpty()) return false;

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setTimeout(8000);

  String url = "https://nominatim.openstreetmap.org/search?q=" + urlEncode(address) + "&format=json&limit=1";
  http.begin(client, url);
  http.addHeader("User-Agent", "ESP32-AirplaneTracker/2.0");

  int code = http.GET();
  if (code != 200) {
    http.end();
    return false;
  }

  String payload = http.getString();
  http.end();

  JsonDocument doc;
  if (deserializeJson(doc, payload)) return false;

  JsonArray arr = doc.as<JsonArray>();
  if (arr.size() == 0) return false;

  outLat = arr[0]["lat"].as<float>();
  outLon = arr[0]["lon"].as<float>();

  Serial.printf("[Geo] Geocoded '%s' -> (%.4f, %.4f)\n", address.c_str(), outLat, outLon);
  return true;
}

// ============================================================
// Haversine distance (miles)
// ============================================================
float AirplaneAPI::haversineDistance(float lat1, float lon1, float lat2, float lon2) {
  const float R = 3958.8f;
  float dLat = (lat2 - lat1) * M_PI / 180.0f;
  float dLon = (lon2 - lon1) * M_PI / 180.0f;
  float a = sin(dLat / 2) * sin(dLat / 2) +
            cos(lat1 * M_PI / 180.0f) * cos(lat2 * M_PI / 180.0f) *
            sin(dLon / 2) * sin(dLon / 2);
  float c = 2 * atan2(sqrt(a), sqrt(1 - a));
  return R * c;
}

// ============================================================
// Compass direction from point 1 to point 2
// ============================================================
String AirplaneAPI::compassDirection(float lat1, float lon1, float lat2, float lon2) {
  float dLon = (lon2 - lon1) * M_PI / 180.0f;
  float y = sin(dLon) * cos(lat2 * M_PI / 180.0f);
  float x = cos(lat1 * M_PI / 180.0f) * sin(lat2 * M_PI / 180.0f) -
            sin(lat1 * M_PI / 180.0f) * cos(lat2 * M_PI / 180.0f) * cos(dLon);
  float bearing = atan2(y, x) * 180.0f / M_PI;
  bearing = fmod(bearing + 360.0f, 360.0f);

  const char* dirs[] = {"N","NNE","NE","ENE","E","ESE","SE","SSE",
                         "S","SSW","SW","WSW","W","WNW","NW","NNW"};
  int idx = (int)((bearing + 11.25f) / 22.5f) % 16;
  return String(dirs[idx]);
}
