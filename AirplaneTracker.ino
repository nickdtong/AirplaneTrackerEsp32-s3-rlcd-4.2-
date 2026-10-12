// ============================================================
// AIRPLANE TRACKER for ESP32-S3-RLCD-4.2
// ============================================================
// v2.0 - OpenSky auth, configurable poll, landing alerts
//
// Features:
//  1. Sets up WiFi via captive portal
//  2. Auto-detects location from IP or user-provided address
//  3. Polls OpenSky Network API for nearby aircraft
//  4. Displays aircraft on a 400x300 B&W RLCD
//  5. Web dashboard at http://airplanetracker.local
//  6. KEY button toggles Nearby/Tracked mode
//  7. BOOT button triggers immediate refresh
//  8. Speaker beep when tracked flight lands
//  9. OpenSky credentials for higher rate limits
//
// Hardware: ESP32-S3-RLCD-4.2 (400x300 reflective LCD)
// ============================================================

#include "display_bsp.h"
#include "lvgl_bsp.h"
#include "config_store.h"
#include "battery_monitor.h"
#include "wifi_portal.h"
#include "airplane_api.h"
#include "web_dashboard.h"
#include "ui_manager.h"
#include "speaker_beep.h"

// ============================================================
// Hardware Configuration
// ============================================================
DisplayPort RlcdPort(12, 11, 5, 40, 41, 400, 300);

// Buttons (per Waveshare schematic)
#define KEY_BUTTON_PIN   18  // KEY button = mode toggle
#define BOOT_BUTTON_PIN  0   // BOOT button = manual refresh

// ============================================================
// Application State
// ============================================================
enum AppState {
  STATE_INIT,
  STATE_WIFI_SETUP,
  STATE_WIFI_CONNECTING,
  STATE_WIFI_CONNECTED,
  STATE_LOCATING,
  STATE_RUNNING,
};

enum DisplayMode {
  MODE_NEARBY,
  MODE_TRACKED,
};

static AppState appState = STATE_INIT;
static DisplayMode displayMode = MODE_NEARBY;
static unsigned long stateTimer  = 0;
static unsigned long pollTimer   = 0;
static bool pollNow = true;  // Poll on the next loop instead of waiting for the interval
static String locationName = "Unknown";

// Button debounce
static unsigned long lastKeyPress  = 0;
static unsigned long lastBootPress = 0;
static bool keyWasDown  = false;
static bool bootWasDown = false;
static const unsigned long BUTTON_DEBOUNCE_MS = 300;

// WiFi recovery
static bool wifiLost = false;
static unsigned long wifiLostAt = 0;
static unsigned long lastWiFiRetry = 0;
static const unsigned long WIFI_RETRY_MS       = 30UL * 1000;       // Reconnect attempt interval
static const unsigned long WIFI_GIVE_UP_MS     = 10UL * 60 * 1000;  // Then fall back to setup portal
static const unsigned long SETUP_WIFI_RETRY_MS = 60UL * 1000;       // Saved-network retry while in setup

// ============================================================
// Landing Detection
// ============================================================
// Tracks on_ground state of tracked flights between polls.
// When a flight transitions airborne -> on_ground, trigger alert.
// Keyed by ICAO24: the callsign can change or disappear after landing.
struct FlightState {
  String icao24;
  bool   wasOnGround;
};
static FlightState prevFlightStates[20];
static int prevFlightCount = 0;

static void checkForLandings(const std::vector<AircraftInfo>& current) {
  for (const auto& plane : current) {
    if (!plane.on_ground) continue;  // Still airborne, skip

    // Check if this flight was previously airborne
    for (int j = 0; j < prevFlightCount; j++) {
      if (prevFlightStates[j].icao24 == plane.icao24) {
        if (!prevFlightStates[j].wasOnGround) {
          // Transition: airborne -> on ground = LANDED!
          Serial.printf("[LANDING] %s has landed!\n", plane.callsign.c_str());
          speakerLandingAlert();
        }
        break;
      }
    }
  }

  // Update previous states for next poll
  prevFlightCount = min((int)current.size(), 20);
  for (int i = 0; i < prevFlightCount; i++) {
    prevFlightStates[i].icao24 = current[i].icao24;
    prevFlightStates[i].wasOnGround = current[i].on_ground;
  }
}

// ============================================================
// LVGL Flush Callback
// ============================================================
static void lvgl_flush_cb(lv_display_t *drv, const lv_area_t *area, uint8_t *color_map) {
  uint16_t *buffer = (uint16_t *)color_map;
  for (int y = area->y1; y <= area->y2; y++) {
    for (int x = area->x1; x <= area->x2; x++) {
      uint8_t color = (*buffer < 0x7fff) ? ColorBlack : ColorWhite;
      RlcdPort.RLCD_SetPixel(x, y, color);
      buffer++;
    }
  }
  RlcdPort.RLCD_Display();
  lv_disp_flush_ready(drv);
}

// ============================================================
// WiFi Credentials Callback
// ============================================================
static void onWiFiCredentials(const String& ssid, const String& pass, const String& address) {
  Serial.printf("[App] Credentials received: SSID='%s', Addr='%s'\n",
    ssid.c_str(), address.c_str());

  gConfig.config.wifi_ssid = ssid;
  gConfig.config.wifi_pass = pass;
  if (!address.isEmpty()) {
    gConfig.config.address = address;
  }
  gConfig.save();
}

// ============================================================
// Enter WiFi Setup Mode
// ============================================================
static void startWiFiSetup() {
  appState = STATE_WIFI_SETUP;
  lastWiFiRetry = millis();

  gPortal.onCredentials(onWiFiCredentials);
  gPortal.startAP();

  if (Lvgl_lock(-1)) {
    gUI.showSetupScreen(gPortal.getAPName());
    Lvgl_unlock();
  }

  Serial.printf("[App] WiFi setup mode. AP: %s\n", gPortal.getAPName().c_str());
}

// ============================================================
// Attempt WiFi Connection
// ============================================================
static void attemptWiFiConnect() {
  appState = STATE_WIFI_CONNECTING;

  if (Lvgl_lock(-1)) {
    gUI.showConnectingScreen(gConfig.config.wifi_ssid);
    Lvgl_unlock();
  }

  vTaskDelay(pdMS_TO_TICKS(500));

  bool ok = gPortal.connectToWiFi(gConfig.config.wifi_ssid, gConfig.config.wifi_pass, 15);

  if (ok) {
    appState = STATE_WIFI_CONNECTED;
    stateTimer = millis();

    if (Lvgl_lock(-1)) {
      gUI.showConnectedScreen(gPortal.getLocalIP());
      Lvgl_unlock();
    }
  } else {
    Serial.println("[App] WiFi connection failed, entering setup mode");
    startWiFiSetup();
  }
}

// ============================================================
// Determine Location
// ============================================================
static void determineLocation() {
  appState = STATE_LOCATING;

  if (Lvgl_lock(-1)) {
    gUI.showLocatingScreen();
    Lvgl_unlock();
  }

  vTaskDelay(pdMS_TO_TICKS(300));

  if (!gConfig.config.address.isEmpty()) {
    float lat, lon;
    if (gAirplanes.geocodeAddress(gConfig.config.address, lat, lon)) {
      gConfig.config.latitude = lat;
      gConfig.config.longitude = lon;
      gConfig.config.location_set = true;
      locationName = gConfig.config.address;
      gConfig.save();
      Serial.printf("[App] Geocoded address: %.4f, %.4f\n", lat, lon);
      return;
    }
    if (gConfig.config.location_set) {
      // Keep the coordinates saved from an earlier geocode rather than
      // overwriting them with a much less precise IP-based location.
      Serial.println("[App] Geocoding failed, using saved coordinates");
      locationName = gConfig.config.address;
      return;
    }
    Serial.println("[App] Geocoding failed, falling back to IP geolocation");
  }

  float lat, lon;
  String city;
  if (gAirplanes.geolocateByIP(lat, lon, city)) {
    gConfig.config.latitude = lat;
    gConfig.config.longitude = lon;
    gConfig.config.location_set = true;
    locationName = city;
    gConfig.save();
  } else {
    Serial.println("[App] IP geolocation failed! Using default (0,0)");
    locationName = "Location unknown";
  }
}

// ============================================================
// Enter Main Tracking Mode
// ============================================================
static void enterMainMode() {
  appState = STATE_RUNNING;

  // Set API auth from saved config
  gAirplanes.setAuth(gConfig.config.opensky_client_id, gConfig.config.opensky_client_secret);

  // Start web dashboard
  gDashboard.begin();
  gDashboard.currentModeName = (displayMode == MODE_TRACKED) ? "Tracked" : "Nearby";

  if (Lvgl_lock(-1)) {
    gUI.setPollInterval(gConfig.config.poll_interval_sec);
    gUI.showMainScreen();
    gUI.updateLocation(locationName);
    gUI.updateBattery(gBattery.getPercent());
    gUI.updateStatus("Scanning...");
    gUI.setMode(displayMode == MODE_TRACKED);
    Lvgl_unlock();
  }

  // First poll immediately
  pollNow = true;

  Serial.printf("[App] Main mode. Poll every %ds. Dashboard: http://%s.local/\n",
    gConfig.config.poll_interval_sec, gDashboard.getHostname().c_str());
}

// ============================================================
// Toggle Display Mode (KEY button)
// ============================================================
static void toggleMode() {
  if (displayMode == MODE_NEARBY) {
    displayMode = MODE_TRACKED;
    gDashboard.currentModeName = "Tracked";
    Serial.println("[App] Switched to TRACKED mode");
  } else {
    displayMode = MODE_NEARBY;
    gDashboard.currentModeName = "Nearby";
    Serial.println("[App] Switched to NEARBY mode");
  }

  if (Lvgl_lock(100)) {
    gUI.setMode(displayMode == MODE_TRACKED);
    gUI.updateStatus("Switching...");
    Lvgl_unlock();
  }

  // Force immediate poll
  pollNow = true;
}

// ============================================================
// Check Buttons
// ============================================================
// True once per press (on the HIGH -> LOW edge), so holding a button
// down doesn't keep re-triggering it.
static bool buttonPressed(int pin, bool& wasDown, unsigned long& lastPress) {
  bool down = digitalRead(pin) == LOW;
  bool pressed = down && !wasDown && millis() - lastPress > BUTTON_DEBOUNCE_MS;
  if (pressed) lastPress = millis();
  wasDown = down;
  return pressed;
}

static void checkButtons() {
  // KEY button (GPIO18) = mode toggle
  if (buttonPressed(KEY_BUTTON_PIN, keyWasDown, lastKeyPress)) {
    toggleMode();
  }

  // BOOT button (GPIO0) = manual refresh
  if (buttonPressed(BOOT_BUTTON_PIN, bootWasDown, lastBootPress)) {
    Serial.println("[App] Manual refresh (BOOT button)");
    pollNow = true;

    if (Lvgl_lock(100)) {
      gUI.updateStatus("Refreshing...");
      Lvgl_unlock();
    }
  }
}

// ============================================================
// Poll for Aircraft
// ============================================================
// Push poll results to the display. planes == nullptr keeps the current list.
static void showPollResult(const std::vector<AircraftInfo>* planes, const String& status) {
  gBattery.update();
  if (Lvgl_lock(100)) {
    if (planes) gUI.updateAircraft(*planes);
    gUI.updateStatus(status);
    gUI.updateBattery(gBattery.getPercent());
    Lvgl_unlock();
  }
}

static void pollAircraft() {
  if (!gConfig.config.location_set) {
    showPollResult(nullptr, "No location: set address");
    return;
  }

  if (displayMode == MODE_TRACKED) {
    if (gConfig.config.tracked_count == 0) {
      gAirplanes.trackedAircraft.clear();
      showPollResult(&gAirplanes.trackedAircraft, "No flights tracked");
      return;
    }

    Serial.printf("[App] Polling tracked flights (%d)...\n", gConfig.config.tracked_count);

    // Count how many have resolved ICAO24 hex codes
    int resolved = 0;
    for (int i = 0; i < gConfig.config.tracked_count; i++) {
      if (!gConfig.config.tracked_icao24[i].isEmpty()) resolved++;
    }

    if (resolved == 0) {
      // No hex codes resolved yet — can't query OpenSky by ICAO24
      Serial.println("[App] No ICAO24 codes resolved, skipping poll");
      gAirplanes.trackedAircraft.clear();
      showPollResult(&gAirplanes.trackedAircraft, "No ICAO24 resolved");
      return;
    }

    bool ok = gAirplanes.fetchTrackedByICAO(
      gConfig.config.tracked_icao24,
      gConfig.config.tracked_flights,
      gConfig.config.tracked_count,
      gConfig.config.latitude,
      gConfig.config.longitude);

    if (ok) {
      char statusBuf[64];
      int found = (int)gAirplanes.trackedAircraft.size();
      int count = gConfig.config.tracked_count;
      if (resolved == count) {
        snprintf(statusBuf, sizeof(statusBuf), "%d/%d found", found, count);
      } else {
        snprintf(statusBuf, sizeof(statusBuf), "%d/%d found, %d unknown", found, count, count - resolved);
      }
      showPollResult(&gAirplanes.trackedAircraft, statusBuf);

      // Check for landings and beep if detected. Done after the display
      // update and outside the LVGL lock: the alert blocks for ~1s.
      checkForLandings(gAirplanes.trackedAircraft);
    } else {
      showPollResult(nullptr, "Err: " + gAirplanes.lastError);
    }

  } else {
    Serial.println("[App] Polling nearby aircraft...");
    bool ok = gAirplanes.fetchNearby(
      gConfig.config.latitude,
      gConfig.config.longitude,
      gConfig.config.radius_miles);

    if (ok) {
      char statusBuf[64];
      snprintf(statusBuf, sizeof(statusBuf), "%d planes", (int)gAirplanes.aircraft.size());
      showPollResult(&gAirplanes.aircraft, statusBuf);
    } else {
      showPollResult(nullptr, "Err: " + gAirplanes.lastError);
    }
  }
}

// ============================================================
// WiFi Recovery
// ============================================================
// Returns true while WiFi is down. Keeps retrying in the background and
// only falls back to the setup portal after a long outage, so a router
// reboot doesn't leave the device stuck in setup mode.
static bool handleWiFiLoss() {
  if (WiFi.status() == WL_CONNECTED) {
    if (wifiLost) {
      wifiLost = false;
      Serial.println("[App] WiFi reconnected");
      pollNow = true;
    }
    return false;
  }

  unsigned long now = millis();
  if (!wifiLost) {
    wifiLost = true;
    wifiLostAt = lastWiFiRetry = now;
    Serial.println("[App] WiFi disconnected! Reconnecting in background...");
    if (Lvgl_lock(100)) {
      gUI.updateStatus("WiFi lost, retrying");
      Lvgl_unlock();
    }
    WiFi.reconnect();
  } else if (now - wifiLostAt >= WIFI_GIVE_UP_MS) {
    Serial.println("[App] WiFi still down, entering setup");
    wifiLost = false;
    gDashboard.end();  // Frees port 80 for the setup portal
    startWiFiSetup();
  } else if (now - lastWiFiRetry >= WIFI_RETRY_MS) {
    lastWiFiRetry = now;
    WiFi.reconnect();
  }
  return true;
}

// While the setup portal is up, keep retrying the saved network so the
// device recovers on its own once the router is back. Only retry while
// no phone is connected to the portal: joining a network can switch the
// radio channel and drop the phone that's using the setup page.
static bool savedWiFiReconnected() {
  if (gConfig.config.wifi_ssid.isEmpty()) return false;
  if (WiFi.status() == WL_CONNECTED) return true;

  if (WiFi.softAPgetStationNum() == 0 && millis() - lastWiFiRetry >= SETUP_WIFI_RETRY_MS) {
    lastWiFiRetry = millis();
    Serial.println("[App] Retrying saved WiFi network...");
    WiFi.begin(gConfig.config.wifi_ssid.c_str(), gConfig.config.wifi_pass.c_str());
  }
  return false;
}

// ============================================================
// SETUP
// ============================================================
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=============================");
  Serial.println("  AIRPLANE TRACKER v2.1");
  Serial.println("  ESP32-S3-RLCD-4.2");
  Serial.println("=============================\n");

  // Initialize display
  RlcdPort.RLCD_Init();
  Serial.println("[Init] Display initialized");

  // Initialize LVGL
  Lvgl_PortInit(400, 300, lvgl_flush_cb);
  Serial.println("[Init] LVGL initialized");

  // Initialize UI manager
  if (Lvgl_lock(-1)) {
    gUI.init();
    Lvgl_unlock();
  }

  // Load saved config
  gConfig.begin();
  Serial.printf("[Init] Config loaded. SSID='%s', Location=%s, Poll=%ds\n",
    gConfig.config.wifi_ssid.c_str(),
    gConfig.config.location_set ? "saved" : "not set",
    gConfig.config.poll_interval_sec);

  if (!gConfig.config.opensky_client_id.isEmpty()) {
    Serial.printf("[Init] OpenSky API client: %s\n", gConfig.config.opensky_client_id.c_str());
  }

  // Initialize battery monitor
  gBattery.begin();

  // Initialize speaker
  speakerInit();

  // Initialize buttons (active low with internal pullup)
  pinMode(KEY_BUTTON_PIN, INPUT_PULLUP);
  pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);

  // Decide initial state
  if (gConfig.config.wifi_ssid.isEmpty()) {
    startWiFiSetup();
  } else {
    attemptWiFiConnect();
  }
}

// ============================================================
// LOOP
// ============================================================
void loop() {
  switch (appState) {

    case STATE_WIFI_SETUP:
      gPortal.handleClient();

      if (gPortal.getState() == PORTAL_CONNECTED || savedWiFiReconnected()) {
        appState = STATE_WIFI_CONNECTED;
        stateTimer = millis();

        if (Lvgl_lock(-1)) {
          gUI.showConnectedScreen(gPortal.getLocalIP());
          Lvgl_unlock();
        }

        vTaskDelay(pdMS_TO_TICKS(3000));
        gPortal.stopAP();
      }
      break;

    case STATE_WIFI_CONNECTED:
      if (millis() - stateTimer >= 5000) {
        determineLocation();
        enterMainMode();
      }
      break;

    case STATE_LOCATING:
      break;

    case STATE_RUNNING: {
      // Wait out WiFi outages without polling
      if (handleWiFiLoss()) break;

      // Handle web dashboard
      gDashboard.handleClient();

      // Check buttons
      checkButtons();

      // Check if dashboard requested a refresh
      if (gDashboard.refreshRequested) {
        gDashboard.refreshRequested = false;
        pollNow = true;
        Serial.println("[App] Dashboard refresh requested");
      }

      // Apply settings changed from the dashboard
      if (gDashboard.settingsChanged) {
        gDashboard.settingsChanged = false;
        if (gDashboard.locationChanged) {
          gDashboard.locationChanged = false;
          locationName = gConfig.config.address;
        }
        if (Lvgl_lock(100)) {
          gUI.updateLocation(locationName);
          gUI.setPollInterval(gConfig.config.poll_interval_sec);
          Lvgl_unlock();
        }
        pollNow = true;
      }

      // Poll aircraft using configurable interval
      unsigned long pollIntervalMs = (unsigned long)gConfig.config.poll_interval_sec * 1000UL;
      if (pollNow || millis() - pollTimer >= pollIntervalMs) {
        pollNow = false;
        pollTimer = millis();
        pollAircraft();
      }
      break;
    }

    default:
      break;
  }

  vTaskDelay(pdMS_TO_TICKS(50));
}
