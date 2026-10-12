#include "battery_monitor.h"

BatteryMonitor gBattery;

void BatteryMonitor::begin() {
  if (BATTERY_ADC_PIN >= 0) {
    analogReadResolution(12);
    analogSetAttenuation(ADC_11db); // Full range ~0-3.3V
    pinMode(BATTERY_ADC_PIN, INPUT);
  }
  update();
}

void BatteryMonitor::update() {
  // Only read every 5 seconds to avoid noise
  if (millis() - lastRead < 5000 && percent >= 0) return;
  lastRead = millis();

  if (BATTERY_ADC_PIN < 0) {
    // No battery pin configured - show placeholder
    percent = 75;
    voltage = 3.9;
    return;
  }

  // Average multiple readings to reduce noise. analogReadMilliVolts()
  // applies the chip's factory ADC calibration, which is much more
  // accurate than scaling the raw 0-4095 reading linearly.
  uint32_t sum = 0;
  for (int i = 0; i < 16; i++) {
    sum += analogReadMilliVolts(BATTERY_ADC_PIN);
  }
  float adc_mv = sum / 16.0f;
  float batt_mv = adc_mv * BATTERY_DIVIDER;
  voltage = batt_mv / 1000.0f;

  // Calculate percentage
  if (batt_mv >= BATTERY_FULL_MV) {
    percent = 100;
  } else if (batt_mv <= BATTERY_EMPTY_MV) {
    percent = 0;
  } else {
    percent = (int)((batt_mv - BATTERY_EMPTY_MV) * 100.0f / (BATTERY_FULL_MV - BATTERY_EMPTY_MV));
  }
}

int BatteryMonitor::getPercent() {
  return percent;
}

float BatteryMonitor::getVoltage() {
  return voltage;
}

bool BatteryMonitor::isCharging() {
  // Would need a charge-detection pin to implement
  return false;
}
