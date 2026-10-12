#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <vector>

// ============================================================
// Aircraft data from OpenSky Network API
// ============================================================

struct AircraftInfo {
  String   icao24;         // ICAO 24-bit address (hex)
  String   callsign;       // Flight callsign (e.g., "UAL1234")
  String   origin_country; // Country of registration
  float    latitude;
  float    longitude;
  float    altitude_m;     // Barometric altitude in meters
  float    velocity_ms;    // Ground speed in m/s
  float    heading;        // True track (0=N, 90=E, etc.)
  float    vertical_rate;  // m/s, positive = climbing
  bool     on_ground;
  float    distance_miles; // Calculated distance from user
  String   direction;      // Compass direction from user (N, NE, etc.)
};

class AirplaneAPI {
public:
  // Set OpenSky API client credentials (OAuth2 client credentials flow).
  // Create an API client on your OpenSky account page to get these.
  void setAuth(const String& clientId, const String& clientSecret);

  // Fetch aircraft within radius of given coordinates
  bool fetchNearby(float lat, float lon, float radiusMiles);

  // Fetch specific aircraft by ICAO24 hex codes (worldwide, tiny response)
  // icao24s[] = array of hex strings like "a5e1b3"
  // labels[]  = display callsigns (parallel array, for display only)
  bool fetchTrackedByICAO(const String icao24s[], const String labels[],
                          int count, float userLat, float userLon);

  // Look up ICAO24 hex code for a registration (tail number) via hexdb.io
  // Returns lowercase hex string, or empty string on failure
  String lookupICAO24(const String& registration);

  // Geolocate device by IP address (uses ip-api.com)
  bool geolocateByIP(float &outLat, float &outLon, String &outCity);

  // Geocode an address to coordinates (uses nominatim)
  bool geocodeAddress(const String &address, float &outLat, float &outLon);

  // Results from last fetch
  std::vector<AircraftInfo> aircraft;        // Nearby mode results
  std::vector<AircraftInfo> trackedAircraft; // Tracked mode results

  // Status
  String lastError;
  unsigned long lastFetchTime = 0;

private:
  String clientId;
  String clientSecret;

  // OAuth2 access token cache
  String        accessToken;
  unsigned long tokenFetchedAt = 0;
  unsigned long tokenTtlMs     = 0;
  bool          tokenFailed    = false;
  unsigned long tokenFailedAt  = 0;

  // Set when OpenSky answers 429 (out of API credits)
  bool          rateLimited      = false;
  unsigned long rateLimitedAt    = 0;
  unsigned long rateLimitWaitMs  = 0;

  String getAccessToken();
  bool fetchStates(const String& url, uint32_t timeoutMs, JsonDocument& doc);
  bool parseState(JsonArray state, float userLat, float userLon, AircraftInfo& info);

  float haversineDistance(float lat1, float lon1, float lat2, float lon2);
  String compassDirection(float lat1, float lon1, float lat2, float lon2);
};

extern AirplaneAPI gAirplanes;
