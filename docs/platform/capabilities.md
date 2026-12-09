---
title: "2. Capabilities and price"
parent: "Part 1: The platform"
nav_order: 2
---

# 2. Capabilities and approximate pricing

{: .summary }
> What is inside the player, what this tutorial uses and what it costs next to the usual
> teaching boards. Key fact: about US$10 shipped buys two Cortex-M4F cores, 512 KiB of RAM, a
> colour LCD, keys, microSD, audio, USB and a battery. Prices checked 2026-12-09.

## What is inside

No datasheet for the SL6801 is published. The table combines three community sources with what
we measured on our own unit. Where they disagree, the table says so.

| Part | What it is | Source | Used here |
|---|---|---|---|
| CPU | 2x Arm Cortex-M4F (with FPU), r0p1 | CPUID read on our unit; [jayd.ml][jayd] | One core |
| Clock | "64 MHz normal / 192 MHz max" | [Rockbox YP3 page][rockslop] | As the ROM leaves it (not measured) |
| RAM | 512 KiB SRAM at `0x800000` | [rockslop][rockslop]; our memory map | Yes |
| Flash | 2 MiB SPI NOR, in the chip package | [dbrant/SL6801_player][dbrant] | Backup only, optional boot |
| Screen | 128x160 colour LCD, RGB565 | All sources; ours is a GC9106, dbrant's unit an ST7789 | [Chapter 7](../devices/lcd.html) |
| Keys | 5: a D-pad with centre press; the centre is the power key | [jayd.ml][jayd]; our key test | [Chapter 8](../devices/inputs.html) |
| Storage | microSD slot (SD bus) | All sources | [Chapters 10 and 11](../devices/sd.html) |
| Audio | On-chip codec, 8002D class AB amplifier, speaker, 3.5 mm jack | [dbrant][dbrant]; our audio driver | [Chapter 12](../devices/audio.html) |
| Radio | RDA5807M FM tuner | [dbrant][dbrant] | No |
| Bluetooth | On-chip, version unknown; stock firmware does A2DP and AVRCP | [rockslop][rockslop], [dbrant][dbrant] | No |
| Microphone | Listed as MIC1 on one board | [dbrant][dbrant] only | No |
| Power | PMU with charger, 150 mAh LiPo | [dbrant][dbrant]; our battery readings | [Chapter 13](../devices/power.html) |
| USB | Full speed (12 Mbit/s) device, USB-C | Our USB driver | [Chapter 14](../devices/usb.html) |

Two cautions. First, cheap players change parts between batches. The jayd.ml author reports
"3 different YP3s with three slightly different builds", and the LCD controller is one of the
differences. Second, the clock speed is a community figure: we never set the clock and did not
measure it.

## What we measured

{: .measured }
> - MP3 decoding at 44.1 kHz stereo takes 29% of real time on one core, at the ROM's clock.
> - USB drive: reads about 0.85 MB/s, writes about 200 KB/s (full-speed USB, single-block SD
>   writes). A 55 MB copy took 3 minutes 43 seconds.
> - Reading the whole 2 MiB flash: 30 seconds.
> - Hello world, from USB command to finished screen: 236 ms.

## Price

The player is sold under several names on marketplace sites. Prices are what people paid or
what listings showed; they move, and some regions cannot buy it at all.

| Device | Price (US$) | Display | Audio out | Storage slot | Battery | Source, checked 2026-12-09 |
|---|---|---|---|---|---|---|
| **YP3 player** | **about 9.70 to 9.80 shipped** (Nov 2026) | 128x160 colour | Speaker, jack | microSD | 150 mAh | [jayd.ml][jayd] ("I paid $9.71 for mine, shipped"), [rockslop][rockslop] listing at $9.79 |
| Raspberry Pi Pico 2 | 5.00 list (5.75 SparkFun) | No | No | No | No | [raspberrypi.com][pico2], [SparkFun][pico2sf] |
| Raspberry Pi Pico 2 W | 7.00 list | No | No | No | No | [raspberrypi.com][pico2] |
| BBC micro:bit V2 | 16.50 | 5x5 LEDs | Speaker | No | Connector only | [SparkFun][microbit] |
| Arduino Uno R4 Minima | 20.00 | No | No | No | No | [SparkFun][r4min] |
| Arduino Uno R4 WiFi | 29.95 | 12x8 LEDs | No | No | No | [SparkFun][r4wifi] |
| ESP32-2432S028R ("Cheap Yellow Display") | about 8 to 15 | 240x320 colour, touch | Speaker header | microSD | No | [atomic14][cyd] |

The comparison is not like for like. The Pico 2 is faster (150 MHz Cortex-M33) and has
documentation, an SDK and a debug port. The player has no exposed pins and no documentation. What
the player offers is a complete device: everything in its column is already there, in a case,
with a battery.

### Cost per student

| Item | US$ |
|---|---|
| Player | about 10 |
| microSD card, 8 to 32 GB | about 5 to 20 (prices vary a lot; any size works) |
| USB-C data cable | about 5 (often already owned) |
| **Total** | **about 20 to 35** |

A computer to program it is assumed. Any Linux or macOS machine works; the toolchain is free.

## What we did not use

The FM radio, Bluetooth, microphone and second CPU core are untouched here. Rockbox drives the
FM tuner and Bluetooth audio, so they are good extension projects
([chapter 19](../teaching/course.html)).

{: .exercise }
> 1. Re-check the prices above today. How much has each moved?
> 2. The table gives two different LCD controllers. How would your code find out which one a
>    unit has? (Many controllers answer a "read ID" command.)

[jayd]: https://jayd.ml/2026/11/14/rockbox-on-yp3.html
[rockslop]: https://rockslop.jayd.ml/players/yp3/
[dbrant]: https://github.com/dbrant/SL6801_player
[pico2]: https://www.raspberrypi.com/products/raspberry-pi-pico-2/
[pico2sf]: https://www.sparkfun.com/raspberry-pi-pico-2.html
[microbit]: https://www.sparkfun.com/micro-bit-v2-board.html
[r4min]: https://www.sparkfun.com/arduino-uno-r4-minima.html
[r4wifi]: https://www.sparkfun.com/arduino-uno-r4-wifi.html
[cyd]: https://www.atomic14.com/esp32/boards/esp32-2432s028r/
