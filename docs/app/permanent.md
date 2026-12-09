---
title: "17. Making it permanent"
parent: "Part 4: The application"
nav_order: 3
---

# 17. Making it permanent

{: .summary }
> How code gets into flash so it runs at power on, what we have done (hello world boots from
> flash) and what is still open (the player). Key fact: the stock bootloader copies 4 KiB from
> flash offset `0xE430` into RAM at `0x804C00` and runs it, so a 4 KiB program can replace the
> firmware without touching the bootloader.

{: .warning }
> This chapter writes to flash. Take the backup from [chapter 3](../platform/setup.html) first and
> keep it safe. Recovery mode is in ROM and still works afterwards, so the backup can always be
> written back.

## How the player boots

1. The boot ROM runs. If Down is held, it enters USB recovery mode ([chapter 4](../running/boot-rom.html)).
2. Otherwise it starts the **bootloader** in the first part of flash.
3. The bootloader copies flash `0xE430` to `0xF430` (4 KiB) to RAM at `0x804C00` and calls it.
   In stock firmware, that code is the next stage of start-up.

The flash below `0xE000` holds the bootloader and a partition table. The host tool refuses to
write there, and it refuses to touch the settings area from `0x1FC000` too. Everything we write
goes between.

## Hello world from flash

`build/hello-flash.bin` is hello world linked for the bootloader's slot
([`lib/flash.ld`]({{ site.repo }}/lib/flash.ld)): origin `0x804C00`, at most 4 KiB, stack at
`0x806C00`. Its start-up code ([`examples/hello/start-flash.S`]({{ site.repo }}/examples/hello/start-flash.S))
differs from the RAM version in three ways:

- It **never returns**: there is no ROM to return to.
- It passes `desc = 0`, so `hello_main()` skips the USB reply.
- It checks which core it is on. Both cores may arrive here; only core 0 draws, and the other
  parks.

```armasm
_start:
    cpsid i
    ldr r1, =0x4000000c         @ CPU select register: bit 0 set on the second core
    ldr r1, [r1]
    tst r1, #1
    bne park
    ...                         @ stack, .bss, hello_main(0)
park:
    ldr r0, =0x40082104         @ a plain `b .` is not a reliable park on this chip
2:  ldr r1, [r0]
    b 2b
```

The park loop reads a bus register on purpose: on this chip a tight `b .` loop did not behave
reliably as a park.

To install it:

```sh
./yp3 backup ~/yp3-backup.bin                  # if you have not already
./yp3 patch build/hello-flash.bin 0xE430       # writes one 4 KiB sector, reads it back
```

Then press RESET **without** Down.

{: .measured }
> `patch` wrote only the sector at `0xE000`, read it back and matched. After RESET, the ROM's USB
> device left the bus and the panel drew "Hello, world!" from flash.

Check both: hello world from RAM leaves the same text on the screen, so the screen alone does not
prove the flash boot worked. The USB device going away does.

`./yp3 boot` would reset into flash from recovery mode, but on our unit it refuses: the flash
service checks two power-chip registers before resetting, and our unit's values did not match
what that check expects. We left the check alone and used the RESET button.

## Restoring the stock firmware

```sh
# hold Down, press RESET
./yp3 flash ~/yp3-backup.bin
```

`flash` compares a CRC of every 4 KiB sector with the image and writes only the sectors that
differ, so a restore after `patch` writes one sector.

## The player is too big for the slot

The player is about 100 KB; the bootloader copies 4 KiB. Installing it needs a second stage:

1. A loader of under 4 KiB in the bootloader's slot.
2. The loader reads the player from a free area of flash (or from the SD card) into RAM at
   `0x840000` and jumps to it.

Reading flash needs the SPI flash controller, which the bootloader has just used to copy our
slot, so it should still be set up. Reading from the SD card needs only drivers we already have. The SD card
route also means updating the player is a file copy, with no flash write at all. This is the
next step for the project and a good term project for a student.

{: .exercise }
> 1. Write the loader that reads `player.bin` from the SD card root and runs it. What must it set
>    up that the ROM set up for us before (clocks, the USB block, the stack)?
> 2. How would the loader fall back to the stock firmware if the card has no `player.bin`?
> 3. Where in the 2 MiB could a 100 KB image go without overwriting stock firmware you might want
>    back? (Read your backup and look for long runs of `0xFF`.)
