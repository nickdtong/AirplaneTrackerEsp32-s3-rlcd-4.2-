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
static String locationName = "Unknown";

// Button debounce
static unsigned long lastKeyPress  = 0;
static unsigned long lastBootPress = 0;
static const unsigned long BUTTON_DEBOUNCE_MS = 300;

// ============================================================
// Landing Detection
// ============================================================
// Tracks on_ground state of tracked flights between polls.
// When a flight transitions airborne -> on_ground, trigger alert.
struct FlightState {
  String callsign;
  bool   wasOnGround;
};
static FlightState prevFlightStates[20];
static int prevFlightCount = 0;

static void checkForLandings(const std::vector<AircraftInfo>& current) {
  for (const auto& plane : current) {
    if (!plane.on_ground) continue;  // Still airborne, skip

    // Check if this flight was previously airborne
    for (int j = 0; j < prevFlightCount; j++) {
      if (prevFlightStates[j].callsign == plane.callsign) {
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
    prevFlightStates[i].callsign = current[i].callsign;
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
  gAirplanes.setAuth(gConfig.config.opensky_user, gConfig.config.opensky_pass);

  // Start web dashboard
  gDashboard.begin();
  gDashboard.currentModeName = (displayMode == MODE_TRACKED) ? "Tracked" : "Nearby";

  if (Lvgl_lock(-1)) {
    gUI.showMainScreen();
    gUI.updateLocation(locationName);
    gUI.updateBattery(gBattery.getPercent());
    gUI.updateStatus("Scanning...");
    gUI.setMode(displayMode == MODE_TRACKED);
    gUI.setPollInterval(gConfig.config.poll_interval_sec);
    Lvgl_unlock();
  }

  // First poll immediately
  pollTimer = 0;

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
  pollTimer = 0;
}

// ============================================================
// Check Buttons
// ============================================================
static void checkButtons() {
  unsigned long now = millis();

  // KEY button (GPIO18) = mode toggle
  if (digitalRead(KEY_BUTTON_PIN) == LOW) {
    if (now - lastKeyPress > BUTTON_DEBOUNCE_MS) {
      lastKeyPress = now;
      toggleMode();
    }
  }

  // BOOT button (GPIO0) = manual refresh
  if (digitalRead(BOOT_BUTTON_PIN) == LOW) {
    if (now - lastBootPress > BUTTON_DEBOUNCE_MS) {
      lastBootPress = now;
      Serial.println("[App] Manual refresh (BOOT button)");
      pollTimer = 0;  // Force immediate poll

      if (Lvgl_lock(100)) {
        gUI.updateStatus("Refreshing...");
        Lvgl_unlock();
      }
    }
  }
}

// ============================================================
// Poll for Aircraft
// ============================================================
static void pollAircraft() {
  if (!gConfig.config.location_set) return;

  bool ok = false;

  if (displayMode == MODE_TRACKED) {
    if (gConfig.config.tracked_count == 0) {
      if (Lvgl_lock(100)) {
        gAirplanes.trackedAircraft.clear();
        gUI.updateAircraft(gAirplanes.trackedAircraft);
        gUI.updateStatus("No flights tracked");
        gBattery.update();
        gUI.updateBattery(gBattery.getPercent());
        Lvgl_unlock();
      }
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
      if (Lvgl_lock(100)) {
        gAirplanes.trackedAircraft.clear();
        gUI.updateAircraft(gAirplanes.trackedAircraft);
        gUI.updateStatus("Resolving ICAO24...");
        gBattery.update();
        gUI.updateBattery(gBattery.getPercent());
        Lvgl_unlock();
      }
      return;
    }

    ok = gAirplanes.fetchTrackedByICAO(
      gConfig.config.tracked_icao24,
      gConfig.config.tracked_flights,
      gConfig.config.tracked_count,
      gConfig.config.latitude,
      gConfig.config.longitude);

    if (Lvgl_lock(100)) {
      if (ok) {
        gUI.updateAircraft(gAirplanes.trackedAircraft);

        char statusBuf[64];
        snprintf(statusBuf, sizeof(statusBuf), "%d/%d found (%d resolved)",
          (int)gAirplanes.trackedAircraft.size(),
          gConfig.config.tracked_count, resolved);
        gUI.updateStatus(statusBuf);

        // Check for landings and beep if detected
        checkForLandings(gAirplanes.trackedAircraft);
      } else {
        gUI.updateStatus(("Err: " + gAirplanes.lastError).c_str());
      }

      gBattery.update();
      gUI.updateBattery(gBattery.getPercent());
      Lvgl_unlock();
    }

  } else {
    Serial.println("[App] Polling nearby aircraft...");
    ok = gAirplanes.fetchNearby(
      gConfig.config.latitude,
      gConfig.config.longitude,
      gConfig.config.radius_miles);

    if (Lvgl_lock(100)) {
      if (ok) {
        gUI.updateAircraft(gAirplanes.aircraft);

        char statusBuf[64];
        unsigned long ago = (millis() - gAirplanes.lastFetchTime) / 1000;
        snprintf(statusBuf, sizeof(statusBuf), "%d planes | %lus ago",
          (int)gAirplanes.aircraft.size(), ago);
        gUI.updateStatus(statusBuf);
      } else {
        gUI.updateStatus(("Err: " + gAirplanes.lastError).c_str());
      }

      gBattery.update();
      gUI.updateBattery(gBattery.getPercent());
      Lvgl_unlock();
    }
  }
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

  if (!gConfig.config.opensky_user.isEmpty()) {
    Serial.printf("[Init] OpenSky auth: user=%s\n", gConfig.config.opensky_user.c_str());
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

      if (gPortal.getState() == PORTAL_CONNECTED) {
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
      // Handle web dashboard
      gDashboard.handleClient();

      // Check buttons
      checkButtons();

      // Check if dashboard requested a refresh
      if (gDashboard.refreshRequested) {
        gDashboard.refreshRequested = false;
        pollTimer = 0;  // Force immediate poll
        Serial.println("[App] Dashboard refresh requested");
      }

      // Poll aircraft using configurable interval
      unsigned long pollIntervalMs = (unsigned long)gConfig.config.poll_interval_sec * 1000UL;
      if (millis() - pollTimer >= pollIntervalMs) {
        pollTimer = millis();
        pollAircraft();
      }

      // Check WiFi connectivity
      if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[App] WiFi disconnected! Attempting reconnect...");
        if (Lvgl_lock(100)) {
          gUI.updateStatus("WiFi lost! Reconnecting...");
          Lvgl_unlock();
        }
        WiFi.reconnect();
        int retries = 0;
        while (WiFi.status() != WL_CONNECTED && retries < 20) {
          delay(500);
          retries++;
        }
        if (WiFi.status() != WL_CONNECTED) {
          Serial.println("[App] Reconnect failed, entering setup");
          startWiFiSetup();
        } else {
          if (Lvgl_lock(100)) {
            gUI.updateStatus("Reconnected");
            Lvgl_unlock();
          }
        }
      }
      break;
    }

    default:
      break;
  }

  vTaskDelay(pdMS_TO_TICKS(50));
}
