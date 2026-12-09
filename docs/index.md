---
title: Home
nav_order: 1
description: "A $10 pocket MP3 player as a bare-metal teaching computer."
permalink: /
---

# Bare metal on a $10 MP3 player
{: .fs-9 }

A cheap pocket MP3 player has a CPU, a colour screen, five keys, a microSD slot, audio, USB and a
battery, already in a case. Its boot ROM loads code over USB and cannot be overwritten. This
tutorial uses one as a teaching computer, from "plug it in" to a working MP3 player written from
scratch.
{: .fs-6 .fw-300 }

[Start with chapter 1](platform/why.html){: .btn .btn-primary .mr-2 }
[Source code](https://github.com/PeterKneale/hackable-ten-dollar-mp3-player){: .btn }

---

{: .summary }
> What you get: a walk through every piece of hardware in a real consumer device, with the
> driver code that runs it and the bugs we hit. No operating system and no vendor SDK. The
> player costs about the same as a lunch.

![Our firmware's screens: splash, file browser, now playing and USB drive, rendered from the real UI code]({{ '/assets/screens/screens.png' | relative_url }})

## What the player is

It is sold as the "YP3" and is built around the SL6801, a dual-core Arm Cortex-M4F chip with
512 KiB of RAM and 2 MiB of flash. It has a 128x160 colour LCD, a microSD slot, a speaker, a
headphone socket, an FM radio chip, a lithium battery and full-speed USB.
[Chapter 2](platform/capabilities.html) lists what is inside and compares the price with the usual
teaching boards.

People have already done the hard reverse engineering. A Rockbox port exists for it, and a small
tool shows how the boot ROM accepts code over USB. This tutorial builds on that work
([credits](appendix/credits.html)) and writes its own drivers from the facts, one device at a time.

## What you build

| Step | Program | What it teaches |
|---|---|---|
| 1 | `./yp3 info` | Talking to the boot ROM over USB |
| 2 | Hello world | Start-up code, linker scripts, the LCD |
| 3 | Key test | ADC, GPIO pulls, the power chip |
| 4 | SD test | Card commands and DMA |
| 5 | MP3 player | FAT32, audio, interrupts, a main loop |
| 6 | USB drive | USB enumeration, mass storage, SCSI |

Each program loads into RAM and runs. Nothing is written to flash unless you ask for it, and
recovery mode lives in ROM, so a mistake costs a press of the reset button.

## How to read it

Every chapter opens with a short box saying what it covers and the one fact to take away. Then
it explains the general idea, then this chip, then our code, with links to the exact source
files. Each chapter ends with exercises.

If you only want one chapter, the device chapters ([LCD](devices/lcd.html), [keys](devices/inputs.html),
[SD](devices/sd.html), [FAT32](devices/fat32.html), [audio](devices/audio.html),
[USB](devices/usb.html)) stand alone.

## What you need

- A YP3 player and a microSD card (any size; we used 256 GB).
- A Linux or macOS computer with `clang`, `lld`, `make` and [`uv`](https://docs.astral.sh/uv/).
- A USB cable that carries data.

## Honest limits

Everything here was measured on **one unit**. Where we rely on someone else's finding and have
not checked it ourselves, the text says so. The player's maker and the chip vendor publish no
documentation for it, and this project is not affiliated with either.
