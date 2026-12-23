// The MVSR's speaker and microphone. Both use I2S port 0 (on the S3 only port 0 can read a PDM microphone); they are never on at the same
// time, because the radio is half duplex.
#pragma once
#include <Arduino.h>
#include <driver/i2s.h>
#include "pins.h"
#include "pager/tones.h"
#include "pager/spkgain.h"

static int32_t spkGain = 256;                    // 256 = unchanged
static const int16_t SPK_PEAK = 12000;
static uint32_t spkPlays = 0, spkFails = 0;

template <class Expander> static bool spkEnd(Expander &, bool ok) {
  digitalWrite(SPK_SD, LOW);
  i2s_driver_uninstall(I2S_NUM_0);
  for (int pin : {SPK_BCLK, SPK_WS, SPK_DOUT}) { pinMode(pin, OUTPUT); digitalWrite(pin, LOW); }
  if (ok) spkPlays++; else spkFails++;
  return ok;
}
template <class Expander> static bool spkBegin(Expander &xp) {
  i2s_config_t c = {};
  c.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX); c.sample_rate = TONE_RATE; c.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
  c.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT; c.communication_format = I2S_COMM_FORMAT_STAND_I2S; c.dma_buf_count = 6; c.dma_buf_len = 256;
  c.tx_desc_auto_clear = true;
  if (i2s_driver_install(I2S_NUM_0, &c, 0, nullptr) != ESP_OK) { spkFails++; return false; }
  i2s_pin_config_t p = {}; p.mck_io_num = I2S_PIN_NO_CHANGE; p.bck_io_num = SPK_BCLK; p.ws_io_num = SPK_WS; p.data_out_num = SPK_DOUT; p.data_in_num = I2S_PIN_NO_CHANGE;
  if (i2s_set_pin(I2S_NUM_0, &p) != ESP_OK) { spkEnd(xp, false); return false; }
  digitalWrite(SPK_SD, HIGH); delay(5);
  return true;
}
#define SPK_SAMPLE(v) spkScaled((v), spkGain)
#include "pager/spkplay.h"

// ---- microphone: 256 mono samples at 16 kHz a block
static int micType = 11;                         // 11 = MVSR V1.1 (PDM), 10 = MVSR V1.0 (I2S)
static float micGain = 8.0f;                     // applied to the samples
static float micDc = 0;                          // the running offset, taken out

static bool micRead(int16_t *m256) {
  size_t got = 0;
  if (micType == 11) {
    if (i2s_read(I2S_NUM_0, m256, 512, &got, pdMS_TO_TICKS(500)) != ESP_OK || got != 512) return false;
    for (int i = 0; i < 256; i++) { micDc += (m256[i] - micDc) * 0.002f; m256[i] = (int16_t)constrain((int)((m256[i] - micDc) * micGain), -32768, 32767); }
  } else {
    static int32_t w[256];
    if (i2s_read(I2S_NUM_0, w, sizeof w, &got, pdMS_TO_TICKS(500)) != ESP_OK || got != sizeof w) return false;
    for (int i = 0; i < 256; i++) { const float v = (float)(w[i] >> 16); micDc += (v - micDc) * 0.002f; m256[i] = (int16_t)constrain((int)((v - micDc) * micGain), -32768, 32767); }
  }
  return true;
}
static void micOff() {
  i2s_driver_uninstall(I2S_NUM_0);
  digitalWrite(MIC_EN, micType == 11 ? HIGH : LOW);
}
static bool micOn() {
  const bool pdm = micType == 11;
  pinMode(MIC_EN, OUTPUT); digitalWrite(MIC_EN, pdm ? LOW : HIGH);
  i2s_config_t c = {};
  c.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX | (pdm ? I2S_MODE_PDM : 0));
  c.sample_rate = 16000; c.bits_per_sample = pdm ? I2S_BITS_PER_SAMPLE_16BIT : I2S_BITS_PER_SAMPLE_32BIT;
  c.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT; c.communication_format = I2S_COMM_FORMAT_STAND_I2S; c.dma_buf_count = 8; c.dma_buf_len = 256;
  if (i2s_driver_install(I2S_NUM_0, &c, 0, nullptr) != ESP_OK) return false;
  i2s_pin_config_t p = {}; p.mck_io_num = I2S_PIN_NO_CHANGE; p.data_out_num = I2S_PIN_NO_CHANGE; p.data_in_num = MIC_DATA;
  p.bck_io_num = pdm ? I2S_PIN_NO_CHANGE : MIC_BCLK; p.ws_io_num = MIC_CLK;          // PDM: the word select pin carries the clock
  if (i2s_set_pin(I2S_NUM_0, &p) != ESP_OK) { micOff(); return false; }
  delay(60);                                     // the microphone wakes up
  int16_t m[256]; for (int i = 0; i < 6; i++) if (!micRead(m)) { micOff(); return false; }
  return true;
}
