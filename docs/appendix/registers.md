---
title: Register reference
parent: Appendices
nav_order: 2
---

# Register reference

The registers this project uses, with names from the Rockbox port where it has them. The full
lists are in [`lib/sl6801.h`]({{ site.repo }}/lib/sl6801.h) and at the top of each driver. Nothing
here comes from a vendor datasheet; treat unnamed bits as "known to work", not "understood".

## System

| Register | Address | Use |
|---|---|---|
| `COUNTER_LO` | `0x40082104` | Microseconds since power on, 32 bits, wraps every 71.6 minutes |
| `CLK_ROOT` | `0x40080030` | Root clock sources. Read `0x70` in recovery mode on our unit. |
| `CLK_GATE_REQ(id)` | `0x40080070 + 4 * (id / 32)` | Request a block's clock: bit `id % 32` |
| `CLK_GATE_ACK(id)` | `0x40080060 + 4 * (id / 32)` | Acknowledge: wait for the same bit |

Gate IDs: USB `0x23`, SD `0x24`, PWM `0x44`, ADC `0x54`, LCD `0x5C`, codec `0x25`, DMA `0x21`.

## GPIO and pads

Bank `b` starts at `0x40081000 + 0x40 * b`. Each pad has a 4-bit function (mux) field, a direction
field and two 2-bit pull fields. Pull codes (A, B): none (0, 0), up (2, 2), down (1, 3).

| Offset | Use |
|---|---|
| `+0x00`-`+0x0C` | Mux, 4 bits per pin |
| `+0x10` | Input levels |
| `+0x14`-`+0x18` | Direction, 2 bits per pin |
| `+0x24`-`+0x28`, `+0x2C`-`+0x30` | Pull fields A and B, 2 bits per pin |
| `+0x34` | Write 1s: set output latch high |
| `+0x38` | Write 1s: set output latch low |

Mux codes used: GPIO `0`, `1`, PWM `5`, SD `0xB`, LCD `0xC`, analogue `0xF`.

## Pins

| Pad | Use |
|---|---|
| 1.0-1.5, 1.18, 3.1-3.3, 3.10 | LCD bus |
| 1.10 | LCD reset (active low) |
| 1.17 | Backlight PWM |
| 1.30 | Speaker amplifier enable |
| 3.0 | Key ladder (ADC channel 1) |
| 3.4-3.9 | SD card |
| 3.12 | Left/Right keys |

## PMU (through the bridge)

| Register | Bits | Use |
|---|---|---|
| `0x2A` | 1 | Centre (power) key pressed |
| `0x2A` | 2 | External power present |
| `0x2E` | 0-6 | Battery conversion result: mV = 2800 + raw x 14.173 |
| `0x47` | 4 | Start a battery conversion (clear afterwards) |

## Arm core (standard Cortex-M4)

| Register | Address | Use |
|---|---|---|
| `VTOR` | `0xE000ED08` | Vector table address |
| `SHCSR` | `0xE000ED24` | Enable separate memory, bus and usage faults |
| `CFSR`, `HFSR`, `BFAR` | `0xE000ED28`, `ED2C`, `ED38` | Fault status and address |
| `CCR` | `0xE000ED14` | Bit 0 `NONBASETHRDENA` |
| `CPACR` | `0xE000ED88` | FPU access (bits 20-23) |
| `NVIC_ICER`, `NVIC_ICPR` | `0xE000E180`, `0xE000E280` | Disable and un-pend interrupts |
