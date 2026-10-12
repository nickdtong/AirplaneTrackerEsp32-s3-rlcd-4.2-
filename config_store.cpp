#include "config_store.h"

ConfigStore gConfig;

void ConfigStore::begin() {
  prefs.begin("airtracker", false);
  load();
}

void ConfigStore::load() {
  config.wifi_ssid   = prefs.getString("ssid", "");
  config.wifi_pass   = prefs.getString("pass", "");
  config.address     = prefs.getString("address", "");
  config.latitude    = prefs.getFloat("lat", 0.0f);
  config.longitude   = prefs.getFloat("lon", 0.0f);
  config.location_set = prefs.getBool("loc_set", false);
  config.radius_miles = prefs.getFloat("radius", 15.0f);
  config.hostname    = prefs.getString("hostname", "airplanetracker");
  config.tracked_count = prefs.getInt("trk_count", 0);
  if (config.tracked_count > 10) config.tracked_count = 10;
  for (int i = 0; i < config.tracked_count; i++) {
    config.tracked_flights[i] = prefs.getString(("trk" + String(i)).c_str(), "");
    config.tracked_icao24[i]  = prefs.getString(("hex" + String(i)).c_str(), "");
  }

  // New keys: the old "osky_user"/"osky_pass" held a username/password,
  // which OpenSky no longer accepts.
  config.opensky_client_id     = prefs.getString("osky_id", "");
  config.opensky_client_secret = prefs.getString("osky_secret", "");

  config.poll_interval_sec = prefs.getInt("poll_sec", 300);
  if (config.poll_interval_sec < 10) config.poll_interval_sec = 10;
  if (config.poll_interval_sec > 3600) config.poll_interval_sec = 3600;

  config.dashboard_pass = prefs.getString("dash_pass", "");
}

void ConfigStore::save() {
  prefs.putString("ssid", config.wifi_ssid);
  prefs.putString("pass", config.wifi_pass);
  prefs.putString("address", config.address);
  prefs.putFloat("lat", config.latitude);
  prefs.putFloat("lon", config.longitude);
  prefs.putBool("loc_set", config.location_set);
  prefs.putFloat("radius", config.radius_miles);
  prefs.putString("hostname", config.hostname);
  prefs.putInt("trk_count", config.tracked_count);
  for (int i = 0; i < config.tracked_count; i++) {
    prefs.putString(("trk" + String(i)).c_str(), config.tracked_flights[i]);
    prefs.putString(("hex" + String(i)).c_str(), config.tracked_icao24[i]);
  }

  prefs.putString("osky_id", config.opensky_client_id);
  prefs.putString("osky_secret", config.opensky_client_secret);
  prefs.putInt("poll_sec", config.poll_interval_sec);
  prefs.putString("dash_pass", config.dashboard_pass);
}

void ConfigStore::clear() {
  prefs.clear();
  config = TrackerConfig();
  config.radius_miles = 15.0f;
  config.hostname = "airplanetracker";
  config.tracked_count = 0;
  config.poll_interval_sec = 300;
}
