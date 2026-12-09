---
title: "18. Method"
parent: "Part 5: Teaching with it"
nav_order: 1
---

# 18. Working on undocumented hardware

{: .summary }
> How this project found out what the hardware does, and the habits that kept it from fooling
> itself. Key fact: every hardware claim needs either a measurement on your own unit or a source
> you can point to, and the text should say which.

## Start from other people's work, and credit it

Nobody here disassembled the chip from scratch. Three open projects had done the hard part:

- **Rockbox's YP3 port**: pads, clocks, the LCD start-up bytes, key thresholds, SD command words,
  the audio codec sequence, battery curves. GPL-2.0-or-later.
- **smartlink_flash**: the boot ROM's USB protocol.
- **auto-rockbox**: a flash writer tested on real hardware, copied unchanged.

Reading a working driver is the fastest way to learn undocumented hardware. Copying it blindly is
the slowest way to understand it. Our approach: read the driver, write down the facts it relies
on (addresses, values, order, delays), write our own code from those facts, and test each fact.

Licences matter even for a hobby project. Code derived from GPL code is GPL; code from a project
with no licence cannot be copied at all, only its facts used. [Credits](../appendix/credits.html)
lists what came from where. When in doubt, write it yourself and cite the fact.

## One step, one check

Every bring-up step had a check decided **before** running it:

| Step | Done when |
|---|---|
| Talk to the ROM | `info` prints the Cortex-M4 CPUID |
| Hello world | The reply says step 0 **and** the panel shows the text |
| Flash boot | The ROM's USB device leaves the bus **and** the panel shows the text |
| Keys | Each key, pressed alone, shows only itself in `./yp3 keys` |

Deciding the check first stops "it seems to work" from counting as done. The flash-boot check
needed both parts because hello world from RAM leaves the same text on screen.

## Make the device report on itself

With no debugger, every program reports what it did: a step code for the first failure, key
register values and a time. When the LCD stayed dark, the reply said which wait timed out. When
`./yp3 boot` refused, the reply said which power-chip register disagreed. Design for this from
the first line, not after the first mystery.

## Measure, do not assume

Two of the most useful findings were measurements that contradicted an assumption:

- The calendar clock ran 1.37 times fast ([chapter 9](../devices/time.html)).
- The USB endpoint FIFO held 32 bytes, not 64 ([chapter 14](../devices/usb.html)).

Both would have been invisible bugs if the assumption had been coded without a test.

## Keep a lab notebook

Write down what you ran, what you expected and what happened, with the date and which unit. This
project keeps it in the repository, in `CLAUDE.md`. It is how you avoid repeating an
experiment, and how a reader can tell "measured on one unit" from "true of every unit".

## Be careful with irreversible actions

Most of the hardware is safe to experiment with: RAM is wiped by RESET. Two things are not:

- **Flash.** Back it up first, keep the bootloader region write-protected in your tools, and
  read back after writing.
- **The power chip.** Its registers control charging and power. Read freely; write only what a
  working driver writes, and restore it.

## Publish responsibly

Do not publish the vendor's firmware or your flash backup. Do not use the maker's branding as if
it were yours. Photos and screenshots of your own work are fine; product photos from shop
listings are not yours to reuse. This tutorial's screen images are rendered from our own code.

{: .exercise }
> 1. Pick one register value in [`lib/lcd.c`]({{ site.repo }}/lib/lcd.c) and change it. Predict
>    the effect first and write the prediction down. Were you right?
> 2. Write a one-page notebook entry for a measurement of your own: the backlight current at 10%
>    and 100%, or the battery voltage while playing versus paused.
