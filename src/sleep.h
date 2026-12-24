// Light sleep while nothing is happening and the screen is off, to save battery. The radio stays in continuous receive; its DIO1 line or the BOOT
// button wakes the processor, and a timer does once a second. Never with a computer on the USB port: the port stops while asleep.
#pragma once
#include <Arduino.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include "pins.h"

static const uint64_t NAP_US = 1000000;
static const uint32_t AWAKE_MS = 30, AWAKE_AFTER_RADIO_MS = 5000;    // awake between naps (long enough to notice a computer); and after a packet, for the rest
static uint32_t wokeAt = 0, radioWokeAt = 0, naps = 0, sleptMs = 0, radioWakes = 0, buttonWakes = 0;
static bool radioWoke = false;

// The pins that must hold their level through the sleep (the radio's reset and chip select above all).
static void sleepPins() {
  for (int pin : {LORA_CS, LORA_RST, LORA_SCK, LORA_MOSI, SPK_SD, MIC_EN, PIN_VIBRATE, OLED_SDA, OLED_SCL}) gpio_sleep_sel_dis((gpio_num_t)pin);
}
static bool mayNap() {
  if (HWCDC::isPlugged()) return false;
  if (millis() - wokeAt < AWAKE_MS) return false;
  return !radioWoke || millis() - radioWokeAt >= AWAKE_AFTER_RADIO_MS;
}
// One sleep. True when the radio has something: the caller sets the flag its interrupt would have set.
static bool nap() {
  const gpio_num_t dio = (gpio_num_t)LORA_DIO1, key = (gpio_num_t)PIN_BUTTON;
  if (digitalRead(LORA_DIO1)) return true;
  // gpio_wakeup_enable() makes a pin a LEVEL interrupt, which would fire without end on waking: the processor's interrupt is off meanwhile.
  gpio_intr_disable(dio); gpio_intr_disable(key);
  gpio_wakeup_enable(dio, GPIO_INTR_HIGH_LEVEL); gpio_wakeup_enable(key, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup(); esp_sleep_enable_timer_wakeup(NAP_US);
  const uint32_t t0 = millis();
  esp_light_sleep_start();
  wokeAt = millis(); naps++; sleptMs += wokeAt - t0;
  gpio_wakeup_disable(dio); gpio_wakeup_disable(key);
  gpio_set_intr_type(dio, GPIO_INTR_POSEDGE); gpio_intr_enable(dio);      // RadioLib uses a rising edge; the button is polled
  gpio_set_intr_type(key, GPIO_INTR_DISABLE);
  if (digitalRead(PIN_BUTTON) == LOW) buttonWakes++;
  if (!digitalRead(LORA_DIO1)) return false;
  radioWoke = true; radioWokeAt = wokeAt; radioWakes++;
  return true;
}
