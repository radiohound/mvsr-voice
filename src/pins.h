// LilyGO T3-S3 (SX1262 version) with the T3-S3 MVSRBoard on its back. From the two LilyGO repositories' pin lists.
#pragma once
static const int LORA_CS = 7, LORA_RST = 8, LORA_SCK = 5, LORA_MOSI = 6, LORA_MISO = 3, LORA_DIO1 = 33, LORA_BUSY = 34;
static const float LORA_TCXO_VOLTS = 1.8f;
static const int OLED_SDA = 18, OLED_SCL = 17;
static const int PIN_BUTTON = 0;                 // BOOT, low while pressed
static const int PIN_VIBRATE = 46;              // the MVSR's vibration motor, high = on
static const int PIN_BATTERY = 1;                // half the battery voltage
// MVSR: speaker amplifier (MAX98357A)
static const int SPK_BCLK = 40, SPK_WS = 41, SPK_DOUT = 39, SPK_SD = 38;     // SD high = amplifier on
// MVSR microphone. V1.1: MP34DT05 (PDM) clock and data. V1.0: MSM261 (I2S) bit clock, word select, data.
static const int MIC_EN = 35, MIC_CLK = 15, MIC_DATA = 48, MIC_BCLK = 47;    // MIC_EN: low for V1.1, high for V1.0
