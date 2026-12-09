---
title: "1. Why a cheap gadget"
parent: "Part 1: The platform"
nav_order: 1
---

# 1. Why a cheap gadget makes a good teaching computer

{: .summary }
> Why a finished consumer device teaches embedded programming better than a bare board for
> some courses, and where it does not. Key fact: the boot ROM accepts code over USB and cannot
> be erased, so students cannot brick it.

## A teaching board is a kit; a gadget is a finished computer

The usual way to teach embedded programming is a development board: an Arduino, a Raspberry Pi
Pico or a BBC micro:bit. They are cheap, documented and well supported. They also leave a lot
out. A Pico has a CPU, flash and one LED. Add a screen, buttons, an SD socket, an amplifier and
a battery and the cost and the wiring grow, and the result sits on a breadboard.

A pocket MP3 player already has all of that, soldered down and in a case. Ours has a dual-core
Arm Cortex-M4F, 512 KiB of RAM, a 128x160 colour LCD, five keys, a microSD slot, a speaker and
headphone socket, an FM radio chip, a lithium battery with a charger and a USB port. It costs
roughly as much as a bare teaching board ([chapter 2](capabilities.html) has the numbers).

## Every device is real, so every lesson is real

On a dev board the peripherals are often idealised: a library sets up the screen and the
student calls `print`. On the player nothing is set up. To show a pixel, you configure eleven
pins, start a clock, reset the panel and send its controller about sixty bytes of set-up. To
read a key you start an ADC and compare a voltage against thresholds. That is how every
embedded product works underneath its SDK, and the player makes it visible.

The devices also cover most of the ground a course needs:

| Topic | Device on the player |
|---|---|
| Memory-mapped I/O, GPIO | Pads, pull-ups, the backlight |
| Analogue input | The key ladder on the ADC |
| Serial buses and protocols | The LCD controller, the SD card, the power chip |
| DMA and interrupts | SD transfers, the audio ring buffer |
| File systems | FAT32 on the card |
| Real-time constraints | Decoding MP3 fast enough to keep audio running |
| USB | Enumeration and mass storage |
| Power | Battery measurement and charging state |

## It cannot be bricked

The chip has a boot ROM. Hold the Down key while pressing RESET and the ROM starts a USB
recovery mode before it looks at flash. In that mode a PC can write code into RAM and run it.
The ROM is mask ROM, so nothing a student does can erase it. A crash costs one press of the
reset button.

Everything in this tutorial runs from RAM. Writing to flash is possible
([chapter 17](../app/permanent.html)) but optional, and a backup of the original firmware comes
first.

## The catch: no documentation

The chip vendor publishes no datasheet for the SL6801. What is known comes from people who
reverse-engineered it, mostly the Rockbox port for this player. For teaching, this is a cost
and a benefit. It costs time: some registers have no names, only addresses and values that are
known to work. It also teaches a skill that datasheet-driven courses skip: how to find out what
hardware does, check it and write it down. [Chapter 18](../teaching/method.html) covers how to do
that responsibly.

## When to pick a dev board instead

- You need a stable product to buy in quantity for years. Cheap gadgets change chips without
  notice, and a shop listing with the same photo may ship different hardware.
- You need external wiring: sensors, motors, breadboard work. The player has no exposed pins.
- You want students productive on day one with an IDE and libraries.

For a course about how computers work under the operating system, the gadget wins.

{: .exercise }
> 1. List the devices in something you own (a remote, a watch, a toy) and guess which bus each
>    one uses. Check one guess against a teardown online.
> 2. Find the price of a bare dev board plus a colour screen, five buttons, an SD socket, a
>    speaker amplifier and a battery charger. Compare it with [chapter 2](capabilities.html).
