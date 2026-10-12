#pragma once

#include "lvgl.h"
#include "airplane_api.h"
#include <vector>

// ============================================================
// UI Screen IDs
// ============================================================
enum ScreenID {
  SCREEN_SETUP,       // WiFi AP setup instructions
  SCREEN_CONNECTING,  // "Connecting to WiFi..."
  SCREEN_CONNECTED,   // "Connected!" (shown 5 seconds)
  SCREEN_LOCATING,    // "Detecting location..."
  SCREEN_MAIN,        // Main airplane tracking view
};

class UIManager {
public:
  void init();

  // Screen transitions
  void showSetupScreen(const String& apName);
  void showConnectingScreen(const String& ssid);
  void showConnectedScreen(const String& ip);
  void showLocatingScreen();
  void showMainScreen();

  // Main screen updates (call with LVGL mutex held)
  void updateAircraft(const std::vector<AircraftInfo>& planes);
  void updateBattery(int percent);
  void updateLocation(const String& locationName);
  void updateStatus(const String& status);
  void setMode(bool tracked);     // Switch header between "Nearby" and "Tracked"
  void setPollInterval(int seconds); // Update "scanning every Xs" text

private:
  // Screen objects
  lv_obj_t* scrSetup     = nullptr;
  lv_obj_t* scrConnecting = nullptr;
  lv_obj_t* scrConnected  = nullptr;
  lv_obj_t* scrLocating   = nullptr;
  lv_obj_t* scrMain       = nullptr;

  // Main screen widgets
  lv_obj_t* mainBattLabel  = nullptr;
  lv_obj_t* mainBattIcon   = nullptr;
  lv_obj_t* mainLocLabel   = nullptr;
  lv_obj_t* mainStatusLabel = nullptr;
  lv_obj_t* mainListContainer = nullptr;
  lv_obj_t* mainCountLabel = nullptr;
  lv_obj_t* mainNoPlanes   = nullptr;
  lv_obj_t* mainModeLabel  = nullptr;
  int       pollIntervalSec = 300;
  bool      trackedMode     = false;

  // Helper methods
  lv_obj_t* createScreen();
  void loadScreen(lv_obj_t* scr);
  void createEmptyPlaceholder();
  void addTitle(lv_obj_t* parent, const char* text, int y);
  void addCenteredLabel(lv_obj_t* parent, const char* text, int y, const lv_font_t* font = nullptr);
  lv_obj_t* addLabel(lv_obj_t* parent, const char* text, int x, int y, const lv_font_t* font = nullptr);

  // Aircraft list entry
  void createAircraftEntry(lv_obj_t* parent, const AircraftInfo& info, int index);

  String headingToArrow(float heading);
  String altitudeStr(float alt_m);
  String speedStr(float vel_ms);
};

extern UIManager gUI;
