#include "airplane_api.h"
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <math.h>

AirplaneAPI gAirplanes;

// ============================================================
// Set OpenSky credentials for Basic Auth
// ============================================================
void AirplaneAPI::setAuth(const String& user, const String& pass) {
  authUser = user;
  authPass = pass;
  if (!user.isEmpty()) {
    Serial.printf("[API] OpenSky auth set for user: %s\n", user.c_str());
  }
}

static void addAuth(HTTPClient& http, const String& user, const String& pass) {
  if (!user.isEmpty() && !pass.isEmpty()) {
    http.setAuthorization(user.c_str(), pass.c_str());
  }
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

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setTimeout(10000);
  http.begin(client, url);
  http.addHeader("Accept", "application/json");
  addAuth(http, authUser, authPass);

  int code = http.GET();
  if (code != 200) {
    lastError = "HTTP " + String(code);
    Serial.printf("[API] Error: HTTP %d\n", code);
    http.end();
    return false;
  }

  String payload = http.getString();
  http.end();

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    lastError = "JSON: " + String(err.c_str());
    return false;
  }

  aircraft.clear();

  JsonArray states = doc["states"];
  if (states.isNull()) {
    lastError = "";
    lastFetchTime = millis();
    return true;
  }

  for (JsonArray state : states) {
    AircraftInfo info;
    info.icao24 = state[0].as<String>();

    String cs = state[1].as<String>();
    cs.trim();
    info.callsign = cs.isEmpty() ? info.icao24 : cs;
    info.origin_country = state[2].as<String>();

    if (state[5].isNull() || state[6].isNull()) continue;

    info.longitude    = state[5].as<float>();
    info.latitude     = state[6].as<float>();
    info.altitude_m   = state[7].isNull() ? 0 : state[7].as<float>();
    info.on_ground    = state[8].as<bool>();
    info.velocity_ms  = state[9].isNull() ? 0 : state[9].as<float>();
    info.heading      = state[10].isNull() ? 0 : state[10].as<float>();
    info.vertical_rate = state[11].isNull() ? 0 : state[11].as<float>();

    info.distance_miles = haversineDistance(lat, lon, info.latitude, info.longitude);
    info.direction = compassDirection(lat, lon, info.latitude, info.longitude);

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

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setTimeout(15000);
  http.begin(client, url);
  http.addHeader("Accept", "application/json");
  addAuth(http, authUser, authPass);

  int code = http.GET();
  if (code != 200) {
    lastError = "HTTP " + String(code);
    Serial.printf("[API] Tracked fetch error: HTTP %d\n", code);
    http.end();
    return false;
  }

  String payload = http.getString();
  http.end();

  Serial.printf("[API] Response size: %d bytes (heap: %d)\n",
    payload.length(), ESP.getFreeHeap());

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    lastError = "JSON: " + String(err.c_str());
    return false;
  }

  trackedAircraft.clear();

  JsonArray states = doc["states"];
  if (states.isNull()) {
    // No aircraft found — they may be on the ground with transponder off
    lastError = "";
    lastFetchTime = millis();
    Serial.println("[API] No states returned (aircraft may be offline)");
    return true;
  }

  for (JsonArray state : states) {
    if (state[5].isNull() || state[6].isNull()) continue;

    AircraftInfo info;
    info.icao24 = state[0].as<String>();

    String cs = state[1].as<String>();
    cs.trim();

    // Use the user's label if callsign is empty
    if (cs.isEmpty()) {
      // Find matching label by ICAO24
      for (int i = 0; i < count; i++) {
        if (icao24s[i].equalsIgnoreCase(info.icao24)) {
          cs = labels[i];
          break;
        }
      }
    }
    info.callsign = cs.isEmpty() ? info.icao24 : cs;

    info.origin_country = state[2].as<String>();
    info.longitude    = state[5].as<float>();
    info.latitude     = state[6].as<float>();
    info.altitude_m   = state[7].isNull() ? 0 : state[7].as<float>();
    info.on_ground    = state[8].as<bool>();
    info.velocity_ms  = state[9].isNull() ? 0 : state[9].as<float>();
    info.heading      = state[10].isNull() ? 0 : state[10].as<float>();
    info.vertical_rate = state[11].isNull() ? 0 : state[11].as<float>();
    info.distance_miles = haversineDistance(userLat, userLon, info.latitude, info.longitude);
    info.direction = compassDirection(userLat, userLon, info.latitude, info.longitude);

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
// GET https://hexdb.io/api/v1/aircraft/reg/N489AM
// Returns: {"ModeS":"A5E1B3","Registration":"N489AM","Type":"..."}
//
// Also works as a fallback:
// GET https://hexdb.io/api/v1/aircraft/callsign/UAL1234
// but registration is more reliable.

String AirplaneAPI::lookupICAO24(const String& registration) {
  if (WiFi.status() != WL_CONNECTED || registration.isEmpty()) return "";

  // First try by registration (tail number like N489AM)
  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setTimeout(8000);

  String regClean = registration;
  regClean.trim();
  regClean.toUpperCase();

  // Try registration lookup first
  String url = "https://hexdb.io/api/v1/aircraft/reg/" + regClean;
  Serial.printf("[ICAO] Looking up: %s\n", url.c_str());

  http.begin(client, url);
  http.addHeader("Accept", "application/json");

  int code = http.GET();

  if (code == 200) {
    String payload = http.getString();
    http.end();

    JsonDocument doc;
    if (!deserializeJson(doc, payload)) {
      String hex = doc["ModeS"].as<String>();
      hex.toLowerCase();
      hex.trim();
      if (!hex.isEmpty() && hex != "null") {
        Serial.printf("[ICAO] Resolved %s -> %s\n", regClean.c_str(), hex.c_str());
        return hex;
      }
    }
  } else {
    http.end();
    Serial.printf("[ICAO] Reg lookup HTTP %d, trying callsign...\n", code);
  }

  // Fallback: try callsign lookup (works for airline callsigns like SWA1234)
  url = "https://hexdb.io/api/v1/aircraft/callsign/" + regClean;
  http.begin(client, url);
  http.addHeader("Accept", "application/json");

  code = http.GET();

  if (code == 200) {
    String payload = http.getString();
    http.end();

    JsonDocument doc;
    if (!deserializeJson(doc, payload)) {
      String hex = doc["ModeS"].as<String>();
      hex.toLowerCase();
      hex.trim();
      if (!hex.isEmpty() && hex != "null") {
        Serial.printf("[ICAO] Resolved %s -> %s (via callsign)\n", regClean.c_str(), hex.c_str());
        return hex;
      }
    }
  } else {
    http.end();
  }

  Serial.printf("[ICAO] Could not resolve %s\n", regClean.c_str());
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
  outCity = doc["city"].as<String>() + ", " + doc["regionName"].as<String>();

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

  String encoded = address;
  encoded.replace(" ", "+");

  String url = "https://nominatim.openstreetmap.org/search?q=" + encoded + "&format=json&limit=1";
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
