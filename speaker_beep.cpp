#include "speaker_beep.h"
#include <Wire.h>
#include <math.h>
#include <driver/i2s.h>

// ============================================================
// ES8311 Codec I2C Configuration (minimal for playback)
// ============================================================
#define ES8311_ADDR  0x18

static bool speakerReady = false;

static void es_write(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(ES8311_ADDR);
  Wire.write(reg);
  Wire.write(val);
  Wire.endTransmission();
}

static void es8311_setup() {
  // Soft reset
  es_write(0x00, 0x1F);
  delay(20);
  es_write(0x00, 0x80);  // Power up, normal mode

  // Clock configuration for 16kHz sample rate
  // Assumes MCLK = 256 * Fs from I2S master
  es_write(0x01, 0x3F);  // CLK mgr: enable all clocks
  es_write(0x02, 0x00);  // CLK mgr 2: MCLK from pin
  es_write(0x03, 0x10);  // CLK mgr 3: MCLK divider
  es_write(0x04, 0x10);  // CLK mgr 4: ADC/DAC div
  es_write(0x05, 0x00);  // CLK mgr 5
  es_write(0x06, 0x03);  // CLK mgr 6: BCLK div = /4
  es_write(0x07, 0x00);  // CLK mgr 7
  es_write(0x08, 0xFF);  // CLK mgr 8

  // Serial Data Port (I2S format)
  es_write(0x09, 0x0C);  // SDP IN: I2S, 16-bit
  es_write(0x0A, 0x0C);  // SDP OUT: I2S, 16-bit

  // System / ADC / DAC
  es_write(0x0B, 0x00);  // System
  es_write(0x0C, 0x00);  // System
  es_write(0x10, 0x1A);  // System: power up analog
  es_write(0x11, 0x00);  // System

  // DAC configuration
  es_write(0x12, 0x00);  // System: enable DAC
  es_write(0x13, 0x10);  // System

  es_write(0x14, 0x0A);  // ADC config
  es_write(0x15, 0x00);  // ADC config
  es_write(0x1B, 0x0A);  // ADC volume

  // Output / DAC
  es_write(0x17, 0xBF);  // DAC enable
  es_write(0x18, 0x00);  // GPIO
  es_write(0x19, 0x00);  // GP test
  es_write(0x1A, 0x00);  // GP test 2

  // DAC volume (0 = loudest, 0xFF = mute)
  es_write(0x32, 0x00);  // DAC volume = max

  delay(50);
}

// ============================================================
// I2S Configuration
// ============================================================
#define I2S_PORT  I2S_NUM_0
#define SAMPLE_RATE 16000

static bool i2s_running = false;

static void i2s_setup() {
  if (i2s_running) return;

  i2s_config_t i2s_config = {};
  i2s_config.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
  i2s_config.sample_rate = SAMPLE_RATE;
  i2s_config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  i2s_config.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  i2s_config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
  i2s_config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
  i2s_config.dma_buf_count = 4;
  i2s_config.dma_buf_len = 256;
  i2s_config.use_apll = false;
  i2s_config.tx_desc_auto_clear = true;

  i2s_pin_config_t pin_config = {};
  pin_config.bck_io_num   = SPEAKER_I2S_SCLK;
  pin_config.ws_io_num    = SPEAKER_I2S_LRCK;
  pin_config.data_out_num = SPEAKER_I2S_DOUT;
  pin_config.data_in_num  = I2S_PIN_NO_CHANGE;
  pin_config.mck_io_num   = SPEAKER_I2S_MCLK;

  i2s_driver_install(I2S_PORT, &i2s_config, 0, NULL);
  i2s_set_pin(I2S_PORT, &pin_config);
  i2s_running = true;
}

static void i2s_stop() {
  if (!i2s_running) return;
  i2s_driver_uninstall(I2S_PORT);
  i2s_running = false;
}

// ============================================================
// Generate and play a tone
// ============================================================
static void playTone(int freqHz, int durationMs) {
  const int totalSamples = (SAMPLE_RATE * durationMs) / 1000;
  const int bufSize = 512;  // stereo samples per chunk (256 L + 256 R)
  int16_t buf[bufSize];

  float phase = 0.0f;
  float phaseInc = 2.0f * M_PI * freqHz / SAMPLE_RATE;
  int samplesWritten = 0;

  while (samplesWritten < totalSamples) {
    int chunkSamples = min(bufSize / 2, totalSamples - samplesWritten);

    for (int i = 0; i < chunkSamples; i++) {
      int16_t sample = (int16_t)(sinf(phase) * 16000.0f);  // ~50% volume
      buf[i * 2]     = sample;  // Left channel
      buf[i * 2 + 1] = sample;  // Right channel
      phase += phaseInc;
      if (phase >= 2.0f * M_PI) phase -= 2.0f * M_PI;
    }

    size_t bytesWritten = 0;
    i2s_write(I2S_PORT, buf, chunkSamples * 4, &bytesWritten, portMAX_DELAY);
    samplesWritten += chunkSamples;
  }
}

static void playSilence(int durationMs) {
  const int totalSamples = (SAMPLE_RATE * durationMs) / 1000;
  const int bufSize = 512;
  int16_t buf[bufSize];
  memset(buf, 0, sizeof(buf));

  int samplesWritten = 0;
  while (samplesWritten < totalSamples) {
    int chunkSamples = min(bufSize / 2, totalSamples - samplesWritten);
    size_t bytesWritten = 0;
    i2s_write(I2S_PORT, buf, chunkSamples * 4, &bytesWritten, portMAX_DELAY);
    samplesWritten += chunkSamples;
  }
}

// ============================================================
// Public API
// ============================================================

void speakerInit() {
  pinMode(SPEAKER_PA_PIN, OUTPUT);
  digitalWrite(SPEAKER_PA_PIN, LOW);
  speakerReady = true;
  Serial.println("[Speaker] Initialized PA on GPIO46");
}

void speakerBeep(int freqHz, int durationMs, int count) {
  if (!speakerReady) return;

  Serial.printf("[Speaker] Beep %dHz x%d for %dms\n", freqHz, count, durationMs);

  // Init I2C for codec (Wire may already be running for sensors)
  Wire.begin(SPEAKER_I2C_SDA, SPEAKER_I2C_SCL);
  es8311_setup();
  i2s_setup();

  // Enable amplifier
  digitalWrite(SPEAKER_PA_PIN, HIGH);
  delay(50);  // Let PA stabilize

  for (int i = 0; i < count; i++) {
    playTone(freqHz, durationMs);
    if (i < count - 1) {
      playSilence(150);  // Gap between beeps
    }
  }

  // Short silence to flush DMA
  playSilence(50);

  // Disable amplifier
  digitalWrite(SPEAKER_PA_PIN, LOW);

  // Teardown I2S to free resources
  i2s_stop();
}

void speakerLandingAlert() {
  // Distinctive descending three-tone pattern: high-mid-low
  if (!speakerReady) return;

  Serial.println("[Speaker] Landing alert!");

  Wire.begin(SPEAKER_I2C_SDA, SPEAKER_I2C_SCL);
  es8311_setup();
  i2s_setup();

  digitalWrite(SPEAKER_PA_PIN, HIGH);
  delay(50);

  playTone(1200, 200);   // High
  playSilence(80);
  playTone(900, 200);    // Mid
  playSilence(80);
  playTone(600, 400);    // Low (longer)

  playSilence(50);
  digitalWrite(SPEAKER_PA_PIN, LOW);
  i2s_stop();
}
