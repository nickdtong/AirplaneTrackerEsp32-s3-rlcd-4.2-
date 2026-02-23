#pragma once

#include <Arduino.h>

// ============================================================
// BATTERY MONITORING
// ============================================================
// Adjust BATTERY_ADC_PIN for your board's battery voltage pin.
// The ESP32-S3-RLCD-4.2 may use a voltage divider to bring
// the battery voltage into ADC range (0-3.3V).
//
// Common configurations:
//   - Direct: VBAT through 100k/100k divider -> ADC pin
//     Factor = 2.0 (divides by 2)
//   - Or no divider if VBAT < 3.3V (unlikely with LiPo)
//
// Set BATTERY_ADC_PIN to -1 to disable battery monitoring
// and show a placeholder icon instead.
// ============================================================

#define BATTERY_ADC_PIN       4    // GPIO4 = BAT ADC (per Waveshare schematic)
#define BATTERY_DIVIDER       2.0f // Voltage divider ratio
#define BATTERY_FULL_MV       4200 // 4.2V fully charged LiPo
#define BATTERY_EMPTY_MV      3000 // 3.0V cutoff

class BatteryMonitor {
public:
  void begin();
  void update();       // Read ADC and update percentage

  int   getPercent();  // 0-100
  float getVoltage();  // Volts
  bool  isCharging();  // Placeholder - needs charge detection pin

private:
  int   percent  = -1; // -1 = not yet read
  float voltage  = 0;
  unsigned long lastRead = 0;
};

extern BatteryMonitor gBattery;
