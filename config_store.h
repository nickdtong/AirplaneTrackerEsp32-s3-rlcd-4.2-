#pragma once

#include <Arduino.h>
#include <Preferences.h>

struct TrackerConfig {
  String wifi_ssid;
  String wifi_pass;
  String address;       // User-provided address (optional)
  float  latitude;      // Decimal degrees
  float  longitude;     // Decimal degrees
  bool   location_set;  // True if we have valid coordinates
  float  radius_miles;  // Detection radius (default 15)
  String hostname;      // mDNS hostname

  // Tracked flights: callsign + cached ICAO24 hex code
  String tracked_flights[10]; // Up to 10 tracked callsigns/registrations
  String tracked_icao24[10];  // Cached ICAO24 hex (e.g. "a5e1b3"), empty if unresolved
  int    tracked_count;

  // OpenSky Network API client (OAuth2 client credentials)
  String opensky_client_id;
  String opensky_client_secret;

  // Poll interval in seconds (default 300 = 5 minutes)
  int    poll_interval_sec;

  // Dashboard password (empty = no auth required)
  String dashboard_pass;
};

class ConfigStore {
public:
  void begin();
  void save();
  void load();
  void clear();

  TrackerConfig config;

private:
  Preferences prefs;
};

extern ConfigStore gConfig;
