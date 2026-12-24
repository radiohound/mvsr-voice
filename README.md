# mvsr-voice: push-to-talk voice over LoRa (900 MHz)

Walkie-talkie firmware for the **900 MHz (868/915 MHz) version of LilyGO's T3-S3 MVSR** voice kit: the T3-S3 with an SX1262 radio and the MVSR
board (microphone and speaker). Speech is coded with Codec2 and sent
as LoRa packets on one open channel: everyone on the same frequency and spreading factor hears everyone.

**[Install it from your browser](https://radiohound.github.io/mvsr-voice/)** (Chrome or Edge on a computer).

> **Experimental.** It works on two 915 MHz units indoors and around a neighbourhood. It has not had long use.

## This or LilyGO's firmware?

The kit's factory program ([Original_Test](https://github.com/Xinyuan-LilyGO/T3-S3-MVSRBoard/tree/main/examples/Original_Test)) is a hardware
test that steps through the board's parts, and it includes a simple walkie-talkie. This firmware is only a walkie-talkie. The comparison below is
for the SX1262 version, from LilyGO's source as of December 2026; the two were not compared side by side on the air.

| | LilyGO factory program | mvsr-voice |
|---|---|---|
| Purpose | check that the hardware works | talk |
| Also tests | screen, vibration motor, SD card, clock, microphone, Wi-Fi, music playback | microphone and speaker only |
| Talking | click to start transmitting, click again to listen | hold to talk |
| Identifies you by | the chip's hardware address | your call sign or name |
| Radio settings | fixed in the code: 500 kHz, SF9, 22 dBm, 868 or 915 MHz | set from your phone or USB |
| Speech | Codec2 3200 | Codec2 3200, 2400, 2400 with error correction, or 1600 |
| Range testing alone | no | parrot mode |
| Radio chips | SX1262, SX1276, SX1278, SX1280, LR1121 | SX1262 only |

**Stay with LilyGO's** to check a new board, to use the SD card or clock, if your radio is not an SX1262, or as a base for your own code.
**Install this one** to use the kit as a walkie-talkie. The two cannot hear each other. To go back, flash LilyGO's
[factory firmware](https://github.com/Xinyuan-LilyGO/T3-S3-MVSRBoard/tree/main/firmware).

## Before you transmit

There are two modes, chosen on the phone setup page. **Every unit you talk to must use the same one.**

| | Amateur (the default) | Unlicensed, US |
|---|---|---|
| Bandwidth, spreading factor | 125 kHz, SF7 (5 to 8) | 500 kHz, SF9 |
| Frequency | 902.1 to 927.9, or 420.1 to 449.9 MHz | 902.3 to 927.7 MHz |
| Who | a licence holder, with a call sign | any name |

* **Amateur mode needs an amateur radio licence** (in the United States, Technician or higher): a fixed 125 kHz signal at this power is not allowed
  unlicensed there.
* **Unlicensed mode** is wide enough (500 kHz) for the digital modulation rule, 47 CFR 15.247, at the board's power. **That alone does not make your
  unit approved**: Part 15 also has equipment authorisation rules. There is an exemption for up to five home-built units for personal use; selling or
  handing out units is another matter. It works between two units; by calculation its range is within about 1 dB of amateur mode, which has **not been measured**.
* Outside the United States the rules differ: check yours.
* **Your call sign or name goes out** at the start and end of every transmission. The firmware will not transmit until you have set one.
* **Nothing is encrypted.** Anyone with the same radio settings can listen.
* **A parrot left running transmits by itself.** You are its control operator: know the rules for that, and switch it off when you are done.
* **Fit the antenna** for your band first.

## Hardware

* LilyGO T3-S3 with the **SX1262** radio (the T3-S3 is also sold with other radios, which this firmware does not drive).
* LilyGO T3-S3 MVSRBoard on its back. **V1.1** (PDM microphone) is tested. V1.0 has a different microphone: there is a setting for it, **untested**.
* A 915 MHz unit is tested. **433 MHz has not been tried on hardware**; it is the same firmware with another frequency, on a 433 MHz radio and antenna.

## Install

Use the **[web installer](https://radiohound.github.io/mvsr-voice/)**; no programming tools needed.

1. Open it in **Chrome or Edge on a computer**.
2. Connect the board with a USB-C **data** cable.
3. Click **Install** and choose its port. When updating, leave **Erase device** unticked to keep your settings.
4. Tap **RESET**.

To build from source instead, with [PlatformIO](https://platformio.org/):

```
pio run -t upload
```

Flashing replaces LilyGO's own firmware. To keep a copy first: `esptool.py read_flash 0 0x400000 original.bin`.
If the board does not appear on USB, hold **BOOT**, press and release **RESET**, then let go of BOOT.

## Set up with a phone

With no call sign set, setup opens by itself. Later: double tap, **Phone setup**.

1. Scan the code on the screen (or join the Wi-Fi network shown, with the password shown). **Tap** BOOT to hear the password spelled out
   ("Kilo, Seven, Mike, ..."); it is all lower case.
2. If the page does not open, go to `http://192.168.4.1`.
3. Enter your call sign, **Save**, then hold BOOT to leave.

Nothing is transmitted while setup is open. It closes after 10 minutes.

| Setting | Default | |
|---|---|---|
| Mode | amateur | or unlicensed (above) |
| Call sign or name | none | required to transmit |
| Frequency | 915.000 MHz | 902.1 to 927.9, or 420.1 to 449.9 |
| Spreading factor | SF7 | amateur mode: 5 to 8, the same on every unit |
| Speech | 3200 bit/s | 3200, 2400, 2400 EC or 1600; a receiver follows the sender's |
| Transmit power | 22 dBm | 2 to 22 |
| Speaker volume, microphone gain | 7, 18 dB | |
| MVSR board version | V1.1 | |
| Parrot | off | |
| Tone when the other station finishes | on | phone page |
| Screen off after 20 seconds | on | phone page |

The same can be typed on the USB serial port (115200): `show`, `call N0CALL-1`, `freq 915.000`, `sf 7`, `rate 2400ec`, `power 10`, `parrot 1`, `unlicensed 1`, ...

## The one button

The unit buzzes once for a tap or a hold, twice for a double tap, and longer when a transmission starts arriving. Two rising notes mean the
other station has finished. The screen goes dark after 20 seconds; a press wakes it (that tap does nothing else; a hold talks straight away).
The tone and the screen timer can be switched off on the phone page.

With the screen off the processor sleeps between events, to save battery, and the radio listens in short bursts. Every transmission starts with an
announcement long enough to be caught that way, so **all units need the same firmware version**: one on an older version will not wake a sleeping one. It does not sleep with a computer on the USB
port, and plugging one in wakes it. A plain charger does not wake the screen. **If a computer does not find the unit, press BOOT** (that wakes
it and connects again). Turning the screen timer off also turns the sleep off.

| BOOT | |
|---|---|
| hold | talk (30 seconds at most); let go to listen |
| tap | who was last heard, signal and packets received |
| double tap | settings menu: tap moves, hold changes |

The menu has Volume, Speech, Power, **Mic test** (records 3 s, plays it back plain and then through Codec2; transmits nothing), Phone setup,
**Speaker test**, Parrot and Exit.

## Parrot: range testing alone

Turn **Parrot** on in one unit and leave it somewhere high. Talk into the other: about a second after you finish, the parrot sends your own audio data
back, in your speech mode, with lost packets still missing. Your screen shows how many packets came back and how strong the signal was each way (the
parrot's reading of you needs about 2 seconds of speech). The parrot only echoes **its own call sign** (any number after the dash), and it uses its
own transmit power.

## Screens

Drawn by `tools/preview.sh` with the firmware's own drawing code and sample values; not photographs. The code square in screen 8 is a stand-in.

![Screens](docs/screens.png)

## What has been tried

* Voice both ways between two units, with different speech settings on each. The parrot with 2400 EC, 3200 and 1600.
* Unlicensed mode (500 kHz, SF9) between two units.
* About 200 m on foot to a parrot with its antenna in a house window. Height matters a great deal.
* Not measured: battery life, and whether the charge indicator is accurate. Error correction has not been compared at the edge of range.

The voice packets are those of [lora-aprs-pager](https://github.com/radiohound/lora-aprs-pager), so its **Monitor voice channel** should hear this
on 433 MHz in amateur mode with matching settings. That has **not been tried**.

## Licence and credits

[MIT](LICENSE), except for the parts below. `src/pager/` comes from lora-aprs-pager (MIT), with the parrot and open-channel changes.

* **Codec2** by David Rowe and contributors, **LGPL 2.1**, through Phil Schatzmann's [arduino-codec2](https://github.com/pschatzmann/arduino-codec2),
  unchanged and pinned in `platformio.ini`, so you can rebuild with your own version.
* [RadioLib](https://github.com/jgromes/RadioLib) (MIT), [U8g2](https://github.com/olikraus/u8g2) (BSD 2-clause, with its fonts' own notices),
  Arduino-ESP32 (LGPL 2.1).
* `src/speech.pcm` (the speaker test) and `src/spelling.pcm` (the spelled password) are speech made with PicoTTS (Apache 2.0).
* Pin numbers from LilyGO's [T3-S3-MVSRBoard](https://github.com/Xinyuan-LilyGO/T3-S3-MVSRBoard) repository.
