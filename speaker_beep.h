#pragma once

#include <Arduino.h>

// ============================================================
// SPEAKER BEEP for ESP32-S3-RLCD-4.2
// ============================================================
// Uses ES8311 codec via I2S + PA amplifier on GPIO46.
// Produces a short audible beep through the onboard speaker.
//
// Schematic pins:
//   I2S SCLK  = GPIO9
//   I2S LRCK  = GPIO45
//   I2S DOUT  = GPIO8  (data to ES8311 DAC input)
//   I2S MCLK  = GPIO16
//   PA_CTRL   = GPIO46 (enable amplifier)
//   I2C SDA   = GPIO13 (shared with RTC/sensors)
//   I2C SCL   = GPIO14 (shared with RTC/sensors)
// ============================================================

#define SPEAKER_PA_PIN    46
#define SPEAKER_I2S_SCLK  9
#define SPEAKER_I2S_LRCK  45
#define SPEAKER_I2S_DOUT  8
#define SPEAKER_I2S_MCLK  16
#define SPEAKER_I2C_SDA   13
#define SPEAKER_I2C_SCL   14

// Initialize speaker hardware (call once in setup)
void speakerInit();

// Play a beep tone. freqHz=tone frequency, durationMs=length, count=repeat
void speakerBeep(int freqHz = 1000, int durationMs = 300, int count = 2);

// Play a landing alert (distinctive descending tone pattern)
void speakerLandingAlert();
