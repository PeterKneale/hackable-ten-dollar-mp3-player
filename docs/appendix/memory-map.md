---
title: Memory map
parent: Appendices
nav_order: 1
---

# Memory map

All addresses as used in this project on one unit, in boot ROM recovery mode.

![Memory map]({{ '/assets/diagrams/memory-map.png' | relative_url }})

## SRAM (512 KiB at `0x800000`)

| Range | Size | Used by |
|---|---|---|
| `0x800000`-`0x806000` | 24 KiB | Boot ROM (its USB state is at `0x800DE8`) |
| `0x804C00`-`0x805C00` | 4 KiB | Where the stock bootloader copies flash `0xE430` (normal boot only, not recovery mode) |
| `0x806000`-`0x807C00` | 7 KiB | Small programs: `svc`, hello, keys, sd |
| `0x807C00`-`0x808000` | 1 KiB | Their stack (grows down from `0x808000`) |
| `0x808000`-`0x830000` | 160 KiB | Not used here |
| `0x830000`-`0x83C000` | 48 KiB | Boot ROM |
| `0x83C000`-`0x83C100` | 256 B | Mailbox: time for the player, test arguments |
| `0x83C100`-`0x840000` | about 16 KiB | Test output (`./yp3 player-test list`) |
| `0x840000`-`0x878000` | 224 KiB | Player code, data and buffers (about 100 KB code) |
| `0x878000`-`0x880000` | 32 KiB | Player stack |

## Flash (2 MiB, SPI NOR)

| Range | Contents |
|---|---|
| `0x000000`-`0x00E000` | Bootloader and partition table. The host tool refuses to write here. |
| `0x00E430`-`0x00F430` | The 4 KiB the bootloader copies to `0x804C00` and runs |
| `0x00E000`-`0x1FC000` | Firmware and data |
| `0x1FC000`-`0x200000` | Settings. The host tool refuses to write here. |

## Peripherals

| Address | Block | Chapter |
|---|---|---|
| `0x40003000` | SD host controller and its DMA | [10](../devices/sd.html) |
| `0x40040000` | USB controller (MUSB-like) | [14](../devices/usb.html) |
| `0x40080000` | Clocks and clock gates | [5](../running/hello.html) |
| `0x40081000` | GPIO and pad mux, `0x40` bytes per bank | [8](../devices/inputs.html) |
| `0x40082104` | 1 MHz free-running counter | [9](../devices/time.html) |
| `0x40084000` | PWM (backlight is channel 3) | [7](../devices/lcd.html) |
| `0x40085100` | PMU bridge | [13](../devices/power.html) |
| `0x40095000` | LCD interface | [7](../devices/lcd.html) |
| `0x40096000` | ADC | [8](../devices/inputs.html) |
| `0xE000E000` | Arm system control: NVIC, SysTick, SCB, FPU | [6](../running/exceptions.html) |
