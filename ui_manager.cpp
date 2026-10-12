#include "ui_manager.h"
#include <stdio.h>

UIManager gUI;

// ============================================================
// Styles for 400x300 B&W RLCD (4.2" screen)
// Minimum font: montserrat_14 — anything smaller is unreadable
// ============================================================

static lv_style_t style_screen;
static lv_style_t style_header;
static lv_style_t style_header_text;
static lv_style_t style_divider;

static bool styles_initialized = false;

static void init_styles() {
  if (styles_initialized) return;
  styles_initialized = true;

  lv_style_init(&style_screen);
  lv_style_set_bg_color(&style_screen, lv_color_white());
  lv_style_set_bg_opa(&style_screen, LV_OPA_COVER);

  lv_style_init(&style_header);
  lv_style_set_bg_color(&style_header, lv_color_black());
  lv_style_set_bg_opa(&style_header, LV_OPA_COVER);
  lv_style_set_radius(&style_header, 0);
  lv_style_set_border_width(&style_header, 0);
  lv_style_set_pad_all(&style_header, 4);

  lv_style_init(&style_header_text);
  lv_style_set_text_color(&style_header_text, lv_color_white());
  lv_style_set_text_font(&style_header_text, &lv_font_montserrat_14);

  lv_style_init(&style_divider);
  lv_style_set_bg_color(&style_divider, lv_color_black());
  lv_style_set_bg_opa(&style_divider, LV_OPA_COVER);
}

// ============================================================
// Helper: create a black-on-white label
// ============================================================
static lv_obj_t* make_label(lv_obj_t* parent, const char* text,
                             int x, int y,
                             const lv_font_t* font = &lv_font_montserrat_14) {
  lv_obj_t* lbl = lv_label_create(parent);
  lv_label_set_text(lbl, text);
  lv_obj_set_style_text_color(lbl, lv_color_black(), 0);
  lv_obj_set_style_text_font(lbl, font, 0);
  lv_obj_set_pos(lbl, x, y);
  return lbl;
}

static lv_obj_t* make_label_centered(lv_obj_t* parent, const char* text,
                                      int y,
                                      const lv_font_t* font = &lv_font_montserrat_14) {
  lv_obj_t* lbl = lv_label_create(parent);
  lv_label_set_text(lbl, text);
  lv_obj_set_style_text_color(lbl, lv_color_black(), 0);
  lv_obj_set_style_text_font(lbl, font, 0);
  lv_obj_set_width(lbl, 380);
  lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(lbl, LV_ALIGN_TOP_MID, 0, y);
  return lbl;
}

// ============================================================
// Init
// ============================================================
void UIManager::init() {
  init_styles();
}

// ============================================================
// Helper: basic screen
// ============================================================
lv_obj_t* UIManager::createScreen() {
  lv_obj_t* scr = lv_obj_create(NULL);
  lv_obj_add_style(scr, &style_screen, 0);
  return scr;
}

// Load a screen and delete the previous one. Screens are rebuilt every
// time they're shown, so keeping old ones would leak LVGL memory each
// time the device goes through setup/reconnect.
void UIManager::loadScreen(lv_obj_t* scr) {
  if (scrMain && scr != scrMain && lv_screen_active() == scrMain) {
    // Main screen is about to be deleted; drop pointers to its widgets
    scrMain = nullptr;
    mainBattLabel = mainBattIcon = mainLocLabel = mainStatusLabel = nullptr;
    mainListContainer = mainCountLabel = mainNoPlanes = mainModeLabel = nullptr;
  }
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_NONE, 0, 0, true);
}

// Legacy helpers kept for interface compatibility
void UIManager::addTitle(lv_obj_t* parent, const char* text, int y) {
  make_label_centered(parent, text, y, &lv_font_montserrat_16);
}
void UIManager::addCenteredLabel(lv_obj_t* parent, const char* text, int y, const lv_font_t* font) {
  make_label_centered(parent, text, y, font ? font : &lv_font_montserrat_14);
}
lv_obj_t* UIManager::addLabel(lv_obj_t* parent, const char* text, int x, int y, const lv_font_t* font) {
  return make_label(parent, text, x, y, font ? font : &lv_font_montserrat_14);
}

// ============================================================
// SCREEN: WiFi Setup
// ============================================================
void UIManager::showSetupScreen(const String& apName) {
  scrSetup = createScreen();

  make_label_centered(scrSetup, LV_SYMBOL_WIFI, 20, &lv_font_montserrat_16);
  make_label_centered(scrSetup, "Airplane Tracker", 50, &lv_font_montserrat_16);
  make_label_centered(scrSetup, "WiFi Setup", 75, &lv_font_montserrat_14);

  lv_obj_t* box = lv_obj_create(scrSetup);
  lv_obj_set_style_bg_color(box, lv_color_white(), 0);
  lv_obj_set_style_border_color(box, lv_color_black(), 0);
  lv_obj_set_style_border_width(box, 2, 0);
  lv_obj_set_style_radius(box, 6, 0);
  lv_obj_set_style_pad_all(box, 10, 0);
  lv_obj_set_size(box, 370, 130);
  lv_obj_align(box, LV_ALIGN_TOP_MID, 0, 100);
  lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);

  char buf[200];
  snprintf(buf, sizeof(buf),
    "1. Connect phone to WiFi:\n"
    "   \"%s\"\n\n"
    "2. Setup page opens\n"
    "   automatically\n\n"
    "3. Pick your WiFi network",
    apName.c_str());

  lv_obj_t* lbl = lv_label_create(box);
  lv_label_set_text(lbl, buf);
  lv_obj_set_style_text_color(lbl, lv_color_black(), 0);
  lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, 0);
  lv_obj_set_width(lbl, 340);
  lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, 0, 0);

  make_label_centered(scrSetup, "http://192.168.4.1", 245, &lv_font_montserrat_14);

  loadScreen(scrSetup);
}

// ============================================================
// SCREEN: Connecting
// ============================================================
void UIManager::showConnectingScreen(const String& ssid) {
  scrConnecting = createScreen();

  make_label_centered(scrConnecting, LV_SYMBOL_WIFI, 80, &lv_font_montserrat_16);

  char buf[100];
  snprintf(buf, sizeof(buf), "Connecting to\n%s...", ssid.c_str());
  make_label_centered(scrConnecting, buf, 120, &lv_font_montserrat_16);
  make_label_centered(scrConnecting, "Please wait", 180, &lv_font_montserrat_14);

  loadScreen(scrConnecting);
}

// ============================================================
// SCREEN: Connected
// ============================================================
void UIManager::showConnectedScreen(const String& ip) {
  scrConnected = createScreen();

  make_label_centered(scrConnected, LV_SYMBOL_OK, 70, &lv_font_montserrat_16);
  make_label_centered(scrConnected, "Connected!", 110, &lv_font_montserrat_16);

  char buf[80];
  snprintf(buf, sizeof(buf), "IP: %s", ip.c_str());
  make_label_centered(scrConnected, buf, 145, &lv_font_montserrat_14);
  make_label_centered(scrConnected, "Starting tracker...", 185, &lv_font_montserrat_14);

  loadScreen(scrConnected);
}

// ============================================================
// SCREEN: Locating
// ============================================================
void UIManager::showLocatingScreen() {
  scrLocating = createScreen();

  make_label_centered(scrLocating, LV_SYMBOL_GPS, 90, &lv_font_montserrat_16);
  make_label_centered(scrLocating, "Detecting Location...", 130, &lv_font_montserrat_16);
  make_label_centered(scrLocating, "Using IP geolocation", 165, &lv_font_montserrat_14);

  loadScreen(scrLocating);
}

// ============================================================
// SCREEN: Main Tracking
// ============================================================
// 5 columns (dropped HDG for readability on small screen):
//   FLIGHT   ALT     SPEED    DIST    DIR

static const int COL_X[] = {4, 110, 190, 275, 350};
static const int COL_COUNT = 5;

void UIManager::showMainScreen() {
  scrMain = createScreen();

  // === Header bar (black, 30px) ===
  lv_obj_t* header = lv_obj_create(scrMain);
  lv_obj_add_style(header, &style_header, 0);
  lv_obj_set_size(header, 400, 30);
  lv_obj_set_pos(header, 0, 0);
  lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE);

  lv_obj_t* titleLbl = lv_label_create(header);
  lv_label_set_text(titleLbl, LV_SYMBOL_GPS " Airplane Tracker");
  lv_obj_add_style(titleLbl, &style_header_text, 0);
  lv_obj_set_style_text_font(titleLbl, &lv_font_montserrat_14, 0);
  lv_obj_align(titleLbl, LV_ALIGN_LEFT_MID, 2, 0);

  mainBattIcon = lv_label_create(header);
  lv_label_set_text(mainBattIcon, LV_SYMBOL_BATTERY_FULL);
  lv_obj_add_style(mainBattIcon, &style_header_text, 0);
  lv_obj_set_style_text_font(mainBattIcon, &lv_font_montserrat_16, 0);
  lv_obj_align(mainBattIcon, LV_ALIGN_RIGHT_MID, -48, 0);

  mainBattLabel = lv_label_create(header);
  lv_label_set_text(mainBattLabel, "-%");
  lv_obj_add_style(mainBattLabel, &style_header_text, 0);
  lv_obj_set_style_text_font(mainBattLabel, &lv_font_montserrat_14, 0);
  lv_obj_align(mainBattLabel, LV_ALIGN_RIGHT_MID, -2, 0);

  // === Mode indicator (y=34, left side) ===
  mainModeLabel = lv_label_create(scrMain);
  lv_label_set_text(mainModeLabel, "NEARBY");
  lv_obj_set_style_text_color(mainModeLabel, lv_color_white(), 0);
  lv_obj_set_style_text_font(mainModeLabel, &lv_font_montserrat_12, 0);
  lv_obj_set_style_bg_color(mainModeLabel, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(mainModeLabel, LV_OPA_COVER, 0);
  lv_obj_set_style_pad_left(mainModeLabel, 4, 0);
  lv_obj_set_style_pad_right(mainModeLabel, 4, 0);
  lv_obj_set_style_pad_top(mainModeLabel, 1, 0);
  lv_obj_set_style_pad_bottom(mainModeLabel, 1, 0);
  lv_obj_set_pos(mainModeLabel, 4, 34);

  // === Location + status (y=34) ===
  // Fixed widths with "..." truncation so a long address or error
  // message can't run into the other label.
  mainLocLabel = make_label(scrMain, "Detecting...", 80, 34, &lv_font_montserrat_14);
  lv_obj_set_width(mainLocLabel, 150);
  lv_label_set_long_mode(mainLocLabel, LV_LABEL_LONG_DOT);

  mainStatusLabel = lv_label_create(scrMain);
  lv_label_set_text(mainStatusLabel, "Scanning...");
  lv_obj_set_style_text_color(mainStatusLabel, lv_color_make(0x50, 0x50, 0x50), 0);
  lv_obj_set_style_text_font(mainStatusLabel, &lv_font_montserrat_14, 0);
  lv_obj_set_width(mainStatusLabel, 160);
  lv_obj_set_style_text_align(mainStatusLabel, LV_TEXT_ALIGN_RIGHT, 0);
  lv_label_set_long_mode(mainStatusLabel, LV_LABEL_LONG_DOT);
  lv_obj_align(mainStatusLabel, LV_ALIGN_TOP_RIGHT, -6, 34);

  // === Divider (y=54) ===
  lv_obj_t* div1 = lv_obj_create(scrMain);
  lv_obj_add_style(div1, &style_divider, 0);
  lv_obj_set_size(div1, 396, 2);
  lv_obj_set_pos(div1, 2, 54);
  lv_obj_clear_flag(div1, LV_OBJ_FLAG_SCROLLABLE);

  // === Column headers (y=58, 14pt) ===
  const char* hdrs[] = {"FLIGHT", "ALT", "SPEED", "DIST", "DIR"};
  for (int i = 0; i < COL_COUNT; i++) {
    lv_obj_t* h = lv_label_create(scrMain);
    lv_label_set_text(h, hdrs[i]);
    lv_obj_set_style_text_font(h, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(h, lv_color_make(0x40, 0x40, 0x40), 0);
    lv_obj_set_pos(h, COL_X[i], 58);
  }

  // === Divider (y=76) ===
  lv_obj_t* div2 = lv_obj_create(scrMain);
  lv_obj_add_style(div2, &style_divider, 0);
  lv_obj_set_size(div2, 396, 2);
  lv_obj_set_pos(div2, 2, 76);
  lv_obj_clear_flag(div2, LV_OBJ_FLAG_SCROLLABLE);

  // === Aircraft count at bottom ===
  mainCountLabel = make_label(scrMain, "0 aircraft nearby", 6, 282, &lv_font_montserrat_14);
  lv_obj_set_style_text_color(mainCountLabel, lv_color_make(0x60, 0x60, 0x60), 0);

  // === Scrollable aircraft list ===
  mainListContainer = lv_obj_create(scrMain);
  lv_obj_set_size(mainListContainer, 398, 198);
  lv_obj_set_pos(mainListContainer, 1, 80);
  lv_obj_set_style_bg_opa(mainListContainer, LV_OPA_TRANSP, 0);
  lv_obj_set_style_border_width(mainListContainer, 0, 0);
  lv_obj_set_style_pad_all(mainListContainer, 0, 0);
  lv_obj_set_flex_flow(mainListContainer, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(mainListContainer, 0, 0);
  lv_obj_add_flag(mainListContainer, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(mainListContainer, LV_DIR_VER);

  // Placeholder
  createEmptyPlaceholder();

  loadScreen(scrMain);
}

void UIManager::createEmptyPlaceholder() {
  mainNoPlanes = lv_label_create(mainListContainer);
  const char* what = trackedMode ? "No tracked aircraft airborne" : "No aircraft within range";
  char noBuf[80];
  if (pollIntervalSec >= 60) {
    snprintf(noBuf, sizeof(noBuf), "%s\n\nUpdating every %dm...", what, pollIntervalSec / 60);
  } else {
    snprintf(noBuf, sizeof(noBuf), "%s\n\nUpdating every %ds...", what, pollIntervalSec);
  }
  lv_label_set_text(mainNoPlanes, noBuf);
  lv_obj_set_style_text_color(mainNoPlanes, lv_color_black(), 0);
  lv_obj_set_style_text_font(mainNoPlanes, &lv_font_montserrat_14, 0);
  lv_obj_set_style_text_align(mainNoPlanes, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_width(mainNoPlanes, 380);
  lv_obj_set_style_pad_top(mainNoPlanes, 40, 0);
}

// ============================================================
// Update aircraft list
// ============================================================
void UIManager::updateAircraft(const std::vector<AircraftInfo>& planes) {
  if (!mainListContainer) return;

  lv_obj_clean(mainListContainer);

  if (planes.empty()) {
    createEmptyPlaceholder();
  } else {
    for (int i = 0; i < (int)planes.size() && i < 20; i++) {
      createAircraftEntry(mainListContainer, planes[i], i);
    }
  }

  if (mainCountLabel) {
    char buf[40];
    snprintf(buf, sizeof(buf), trackedMode ? "%d tracked aircraft" : "%d aircraft nearby",
      (int)planes.size());
    lv_label_set_text(mainCountLabel, buf);
  }
}

// ============================================================
// Single aircraft row — 36px tall, 14pt font, 5 columns
// ============================================================
void UIManager::createAircraftEntry(lv_obj_t* parent, const AircraftInfo& info, int index) {
  lv_obj_t* row = lv_obj_create(parent);
  lv_obj_set_size(row, 394, 36);
  lv_obj_set_style_pad_all(row, 0, 0);
  lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_border_width(row, 0, 0);
  lv_obj_set_style_radius(row, 0, 0);

  if (index % 2 == 0) {
    lv_obj_set_style_bg_color(row, lv_color_white(), 0);
  } else {
    lv_obj_set_style_bg_color(row, lv_color_make(0xD0, 0xD0, 0xD0), 0);
  }
  lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);

  const lv_font_t* font = &lv_font_montserrat_14;
  int textY = 8;

  // FLIGHT
  lv_obj_t* lbl = lv_label_create(row);
  lv_label_set_text(lbl, info.callsign.c_str());
  lv_obj_set_style_text_font(lbl, font, 0);
  lv_obj_set_style_text_color(lbl, lv_color_black(), 0);
  lv_obj_set_pos(lbl, COL_X[0], textY);
  lv_label_set_long_mode(lbl, LV_LABEL_LONG_CLIP);
  lv_obj_set_width(lbl, 100);

  // ALT
  lbl = lv_label_create(row);
  lv_label_set_text(lbl, altitudeStr(info.altitude_m).c_str());
  lv_obj_set_style_text_font(lbl, font, 0);
  lv_obj_set_style_text_color(lbl, lv_color_black(), 0);
  lv_obj_set_pos(lbl, COL_X[1], textY);

  // SPEED
  lbl = lv_label_create(row);
  lv_label_set_text(lbl, speedStr(info.velocity_ms).c_str());
  lv_obj_set_style_text_font(lbl, font, 0);
  lv_obj_set_style_text_color(lbl, lv_color_black(), 0);
  lv_obj_set_pos(lbl, COL_X[2], textY);

  // DIST
  lbl = lv_label_create(row);
  char distBuf[16];
  snprintf(distBuf, sizeof(distBuf), "%.1fmi", info.distance_miles);
  lv_label_set_text(lbl, distBuf);
  lv_obj_set_style_text_font(lbl, font, 0);
  lv_obj_set_style_text_color(lbl, lv_color_black(), 0);
  lv_obj_set_pos(lbl, COL_X[3], textY);

  // DIR
  lbl = lv_label_create(row);
  lv_label_set_text(lbl, info.direction.c_str());
  lv_obj_set_style_text_font(lbl, font, 0);
  lv_obj_set_style_text_color(lbl, lv_color_black(), 0);
  lv_obj_set_pos(lbl, COL_X[4], textY);
}

// ============================================================
// Update battery
// ============================================================
void UIManager::updateBattery(int percent) {
  if (!mainBattLabel || !mainBattIcon) return;

  if (percent < 0) {
    lv_label_set_text(mainBattLabel, "");
    lv_label_set_text(mainBattIcon, "");
    return;
  }

  char buf[8];
  snprintf(buf, sizeof(buf), "%d%%", percent);
  lv_label_set_text(mainBattLabel, buf);

  if (percent > 75)      lv_label_set_text(mainBattIcon, LV_SYMBOL_BATTERY_FULL);
  else if (percent > 50) lv_label_set_text(mainBattIcon, LV_SYMBOL_BATTERY_3);
  else if (percent > 25) lv_label_set_text(mainBattIcon, LV_SYMBOL_BATTERY_2);
  else if (percent > 5)  lv_label_set_text(mainBattIcon, LV_SYMBOL_BATTERY_1);
  else                   lv_label_set_text(mainBattIcon, LV_SYMBOL_BATTERY_EMPTY);
}

void UIManager::updateLocation(const String& locationName) {
  if (!mainLocLabel) return;
  String text = LV_SYMBOL_GPS " " + locationName;
  lv_label_set_text(mainLocLabel, text.c_str());
}

void UIManager::updateStatus(const String& status) {
  if (!mainStatusLabel) return;
  lv_label_set_text(mainStatusLabel, status.c_str());
}

void UIManager::setMode(bool tracked) {
  trackedMode = tracked;
  if (!mainModeLabel) return;
  if (tracked) {
    lv_label_set_text(mainModeLabel, "TRACKED");
  } else {
    lv_label_set_text(mainModeLabel, "NEARBY");
  }
}

void UIManager::setPollInterval(int seconds) {
  pollIntervalSec = seconds;
}

// ============================================================
// Helpers
// ============================================================
String UIManager::headingToArrow(float heading) {
  if (heading >= 337.5 || heading < 22.5)   return "^";
  if (heading >= 22.5  && heading < 67.5)   return "/";
  if (heading >= 67.5  && heading < 112.5)  return ">";
  if (heading >= 112.5 && heading < 157.5)  return "\\";
  if (heading >= 157.5 && heading < 202.5)  return "v";
  if (heading >= 202.5 && heading < 247.5)  return "/";
  if (heading >= 247.5 && heading < 292.5)  return "<";
  return "\\";
}

String UIManager::altitudeStr(float alt_m) {
  int feet = (int)(alt_m * 3.28084f);
  if (feet >= 10000) {
    char buf[12];
    snprintf(buf, sizeof(buf), "%dkft", feet / 1000);
    return String(buf);
  }
  char buf[12];
  snprintf(buf, sizeof(buf), "%dft", feet);
  return String(buf);
}

String UIManager::speedStr(float vel_ms) {
  int knots = (int)(vel_ms * 1.94384f);
  return String(knots) + "kt";
}
