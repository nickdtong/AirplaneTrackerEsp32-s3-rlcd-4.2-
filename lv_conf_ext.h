/*
 * lv_conf_ext.h - Extended LVGL Configuration for Airplane Tracker
 *
 * This file enables additional LVGL fonts and features needed by the
 * Airplane Tracker project. Place this in your project alongside the
 * other source files.
 *
 * IMPORTANT: You also need to enable these fonts in your main lv_conf.h.
 * Find the font section and set these to 1:
 *
 *   #define LV_FONT_MONTSERRAT_10  1
 *   #define LV_FONT_MONTSERRAT_12  1
 *   #define LV_FONT_MONTSERRAT_14  1   (usually already enabled by default)
 *   #define LV_FONT_MONTSERRAT_16  1
 *   #define LV_FONT_MONTSERRAT_28  1
 *
 * If you cannot modify lv_conf.h directly (e.g., library-managed),
 * you may need to use this ext file or a build flag.
 */

#ifndef LV_CONF_EXT_H
#define LV_CONF_EXT_H

/* Enable required Montserrat font sizes */
#undef LV_FONT_MONTSERRAT_10
#define LV_FONT_MONTSERRAT_10  1

#undef LV_FONT_MONTSERRAT_12
#define LV_FONT_MONTSERRAT_12  1

#undef LV_FONT_MONTSERRAT_14
#define LV_FONT_MONTSERRAT_14  1

#undef LV_FONT_MONTSERRAT_16
#define LV_FONT_MONTSERRAT_16  1

#undef LV_FONT_MONTSERRAT_28
#define LV_FONT_MONTSERRAT_28  1

/* Default font for widgets */
#undef LV_FONT_DEFAULT
#define LV_FONT_DEFAULT &lv_font_montserrat_14

/* Enable flex layout (used for aircraft list) */
#undef LV_USE_FLEX
#define LV_USE_FLEX 1

/* Enable symbols (battery, WiFi icons) */
#undef LV_USE_FONT_PLACEHOLDER
#define LV_USE_FONT_PLACEHOLDER 1

#if LV_USE_GUIDER_SIMULATOR
/* code for simulator */
#else
/* code for board */
#endif

#endif  /* LV_CONF_EXT_H */
