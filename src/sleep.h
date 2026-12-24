// Light sleep while nothing is happening and the screen is off, to save battery. The radio stays in continuous receive; its DIO1 line, the BOOT
// button or a computer on the USB port wakes the processor. There is no timer: nothing else has to happen with the screen off.
//
// USB: sleeping does not take the unit off the bus (its pull-up on D+ stays), so a computer that starts to connect to a sleeping unit gets no
// answer, tries four times and gives up. It starts by driving D+ hard low, and that wakes us in time.
#pragma once
#include <Arduino.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include <hal/usb_serial_jtag_ll.h>
#include "pins.h"

static const int USB_DP = 20;
static const uint32_t AWAKE_MS = 30, AWAKE_AFTER_RADIO_MS = 5000;      // awake between naps; and after a packet, for the rest of the transmission
static const uint32_t AWAKE_AFTER_USB_MS = 3000, UNPLUGGED_MS = 2000;  // for a computer to finish connecting; no computer seen for this long before a nap
static uint32_t wokeAt = 0, radioWokeAt = 0, usbWokeAt = 0, pluggedAt = 0, naps = 0, sleptMs = 0, radioWakes = 0, buttonWakes = 0, usbWakes = 0;
static bool radioWoke = false, usbWoke = false, usbNew = false;

// Off the bus for a moment and back, so that a computer which has given up tries again.
static void usbReconnect() {
  const usb_serial_jtag_pull_override_vals_t off = {false, false, true, true}, on = {true, false, false, false};
  usb_serial_jtag_ll_phy_enable_pull_override(&off); delay(100);
  usb_serial_jtag_ll_phy_enable_pull_override(&on); usb_serial_jtag_ll_phy_disable_pull_override();      // the pull-up has to be set again first: leaving the override does not
}
// The pins that must hold their level through the sleep (the radio's reset and chip select above all).
static void sleepPins() {
  for (int pin : {LORA_CS, LORA_RST, LORA_SCK, LORA_MOSI, SPK_SD, MIC_EN, PIN_VIBRATE, OLED_SDA, OLED_SCL}) gpio_sleep_sel_dis((gpio_num_t)pin);
}
static bool mayNap() {
  if (HWCDC::isPlugged()) { pluggedAt = millis(); return false; }
  if (millis() - pluggedAt < UNPLUGGED_MS || millis() - wokeAt < AWAKE_MS) return false;
  if (usbWoke && millis() - usbWokeAt < AWAKE_AFTER_USB_MS) return false;
  return !radioWoke || millis() - radioWokeAt >= AWAKE_AFTER_RADIO_MS;
}
// One sleep. True when the radio has something: the caller sets the flag its interrupt would have set.
static bool nap() {
  const gpio_num_t dio = (gpio_num_t)LORA_DIO1, key = (gpio_num_t)PIN_BUTTON, dp = (gpio_num_t)USB_DP;
  if (digitalRead(LORA_DIO1)) return true;
  // gpio_wakeup_enable() makes a pin a LEVEL interrupt, which would fire without end on waking: the processor's interrupt is off meanwhile.
  gpio_intr_disable(dio); gpio_intr_disable(key); gpio_intr_disable(dp);
  gpio_sleep_sel_dis(dp); gpio_input_enable(dp);                       // only read: changing D+'s pulls would upset USB
  gpio_wakeup_enable(dio, GPIO_INTR_HIGH_LEVEL); gpio_wakeup_enable(key, GPIO_INTR_LOW_LEVEL); gpio_wakeup_enable(dp, GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  const uint32_t t0 = millis();
  esp_light_sleep_start();
  wokeAt = millis(); naps++; sleptMs += wokeAt - t0;
  const bool pin = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO, radio = digitalRead(LORA_DIO1), pressed = digitalRead(PIN_BUTTON) == LOW;
  gpio_wakeup_disable(dio); gpio_wakeup_disable(key); gpio_wakeup_disable(dp);
  gpio_set_intr_type(dio, GPIO_INTR_POSEDGE); gpio_intr_enable(dio);      // RadioLib uses a rising edge; the button is polled
  gpio_set_intr_type(key, GPIO_INTR_DISABLE); gpio_set_intr_type(dp, GPIO_INTR_DISABLE);
  if (pressed) { buttonWakes++; usbReconnect(); }                         // BOOT also brings back a computer that gave up
  else if (pin && !radio) { usbWoke = usbNew = true; usbWokeAt = wokeAt; usbWakes++; }      // D+ may be high again by now: it is what is left
  if (!radio) return false;
  radioWoke = true; radioWokeAt = wokeAt; radioWakes++;
  return true;
}
