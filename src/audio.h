// The MVSR's speaker and microphone, on ESP-IDF 5's I2S driver. The microphone uses I2S port 0 (on the S3 only port 0 can read a PDM one), the
// speaker port 1, so that the self test can play and listen at once. (The older driver installed but never delivered data from the PDM microphone.)
#pragma once
#include <Arduino.h>
#include <driver/i2s_std.h>
#include <driver/i2s_pdm.h>
#include "pins.h"
#include "pager/tones.h"
#include "pager/spkgain.h"

static int32_t spkGain = 256;                    // 256 = unchanged
static const int16_t SPK_PEAK = 12000;
static uint32_t spkPlays = 0, spkFails = 0;
static i2s_chan_handle_t spkChan = nullptr, micChan = nullptr;

static bool spkWriteBytes(const void *d, size_t n) { size_t done = 0; return i2s_channel_write(spkChan, d, n, &done, 2000) == ESP_OK && done == n; }
static void chanClose(i2s_chan_handle_t &h) { if (h) { i2s_channel_disable(h); i2s_del_channel(h); h = nullptr; } }

template <class Expander> static bool spkEnd(Expander &, bool ok) {
  digitalWrite(SPK_SD, LOW);
  chanClose(spkChan);
  for (int pin : {SPK_BCLK, SPK_WS, SPK_DOUT}) { pinMode(pin, OUTPUT); digitalWrite(pin, LOW); }
  if (ok) spkPlays++; else spkFails++;
  return ok;
}
template <class Expander> static bool spkBegin(Expander &xp) {
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
  cc.dma_desc_num = 6; cc.dma_frame_num = 256; cc.auto_clear = true;
  if (i2s_new_channel(&cc, &spkChan, nullptr) != ESP_OK) { spkChan = nullptr; spkFails++; return false; }
  i2s_std_config_t c = {};
  c.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(TONE_RATE);
  c.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  c.gpio_cfg.mclk = I2S_GPIO_UNUSED; c.gpio_cfg.bclk = (gpio_num_t)SPK_BCLK; c.gpio_cfg.ws = (gpio_num_t)SPK_WS;
  c.gpio_cfg.dout = (gpio_num_t)SPK_DOUT; c.gpio_cfg.din = I2S_GPIO_UNUSED;
  if (i2s_channel_init_std_mode(spkChan, &c) != ESP_OK || i2s_channel_enable(spkChan) != ESP_OK) { spkEnd(xp, false); return false; }
  digitalWrite(SPK_SD, HIGH); delay(5);
  return true;
}
#define SPK_SAMPLE(v) spkScaled((v), spkGain)
#include "pager/spkplay.h"

// ---- microphone: 256 mono samples at 16 kHz a block
static int micType = 11;                         // 11 = MVSR V1.1 (PDM), 10 = MVSR V1.0 (I2S)
static float micGain = 8.0f;                     // applied to the samples
static float micDc = 0;                          // the running offset, taken out
static bool micRight = false;                    // self test: listen on the other PDM slot

static bool micRead(int16_t *m256) {
  size_t got = 0;
  if (micType == 11) {
    if (i2s_channel_read(micChan, m256, 512, &got, 500) != ESP_OK || got != 512) return false;
    for (int i = 0; i < 256; i++) { micDc += (m256[i] - micDc) * 0.002f; m256[i] = (int16_t)constrain((int)((m256[i] - micDc) * micGain), -32768, 32767); }
  } else {
    static int32_t w[256];
    if (i2s_channel_read(micChan, w, sizeof w, &got, 500) != ESP_OK || got != sizeof w) return false;
    for (int i = 0; i < 256; i++) { const float v = (float)(w[i] >> 16); micDc += (v - micDc) * 0.002f; m256[i] = (int16_t)constrain((int)((v - micDc) * micGain), -32768, 32767); }
  }
  return true;
}
static void micOff() {
  chanClose(micChan);
  digitalWrite(MIC_EN, micType == 11 ? HIGH : LOW);
}
static bool micOn() {
  const bool pdm = micType == 11;
  pinMode(MIC_EN, OUTPUT); digitalWrite(MIC_EN, pdm ? LOW : HIGH);
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  cc.dma_desc_num = 8; cc.dma_frame_num = 256;
  esp_err_t e = i2s_new_channel(&cc, nullptr, &micChan);
  if (e != ESP_OK) { micChan = nullptr; Serial.printf("mic: no channel: %s\n", esp_err_to_name(e)); return false; }
  if (pdm) {
    i2s_pdm_rx_config_t c = {};
    c.clk_cfg = I2S_PDM_RX_CLK_DEFAULT_CONFIG(16000);
    c.slot_cfg = I2S_PDM_RX_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
    if (micRight) c.slot_cfg.slot_mask = I2S_PDM_SLOT_RIGHT;
    c.gpio_cfg.clk = (gpio_num_t)MIC_CLK; c.gpio_cfg.din = (gpio_num_t)MIC_DATA;
    e = i2s_channel_init_pdm_rx_mode(micChan, &c);
  } else {
    i2s_std_config_t c = {};
    c.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000);
    c.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO);
    c.gpio_cfg.mclk = I2S_GPIO_UNUSED; c.gpio_cfg.bclk = (gpio_num_t)MIC_BCLK; c.gpio_cfg.ws = (gpio_num_t)MIC_CLK;
    c.gpio_cfg.dout = I2S_GPIO_UNUSED; c.gpio_cfg.din = (gpio_num_t)MIC_DATA;
    e = i2s_channel_init_std_mode(micChan, &c);
  }
  if (e == ESP_OK) e = i2s_channel_enable(micChan);
  if (e != ESP_OK) { Serial.printf("mic: start failed: %s\n", esp_err_to_name(e)); micOff(); return false; }
  delay(60);                                     // the microphone wakes up
  int16_t m[256]; for (int k = 0; k < 6; k++) if (!micRead(m)) { Serial.printf("mic: no data at block %d\n", k); micOff(); return false; }
  return true;
}
