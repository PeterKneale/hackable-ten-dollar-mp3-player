# YP3

Bare-metal firmware, MP3 player and flasher for the SL6801 "YP3" MP3 player, over its boot ROM's USB recovery
mode. README.md has the load path, commands and setup; `tools/fetch-refs.sh` gets the upstream sources.

## Status (2026-12-08)

All three bring-up steps pass on hardware (one unit, Ubuntu host with the udev rule). The player now
boots hello world from flash. Results come from that one unit: check them again on another.

## Bring-up steps (all done)

Before each hardware step, say what it tests. Each step is done only when its check passes.

1. `./yp3 info`: done when it prints `SL6801 in ROM USB mode` and `cpuid 0x410fc241`.
   **Passed:** cpuid 0x410fc241, desc 0x800de8, vtor 0x800000.
2. `./yp3 run build/hello.bin`: done when the reply text is `Hello, world!`, the word at offset 0x20
   is 0, and the user confirms the panel shows "Hello, world!". Reply words: 0x20 first failing step,
   0x24 `CLK_ROOT` before init, 0x28 milliseconds taken. Step codes: 1 LCD busy at start, 2 LCD clock
   gate never acked, 10-13 LCD command/data poll timeout, 20-22 backlight PWM.
   **Passed:** step code 0, `CLK_ROOT` 0x70, 236 ms. Panel shows "Hello," / "world!" / "from the
   YP3", upright, backlight on.
3. Flash boot, only with the user's go-ahead: `./yp3 backup build/backup-stock.bin` first (it
   CRC-checks itself), then `./yp3 patch build/hello-flash.bin 0xE430` and `./yp3 boot`. Done when the
   player shows the text after RESET. Restore: Down+RESET, `./yp3 flash build/backup-stock.bin`.
   **Passed:** backup 2 MiB CRC-checked in 30 s, patch wrote only sector 0xE000 (read back and
   matched). `./yp3 boot` refused (see Gotchas). A physical RESET without Down booted the flash image:
   the ROM device left USB, nothing re-enumerated, and the panel redrew the text.

## Buttons (`./yp3 keys`, passed 2026-12-08)

`examples/keys/keys.c` (with `lib/keys.c`) samples all five keys per call from SRAM; `./yp3 keys` polls it and prints changes. All
five read correctly on the first unit, using the Rockbox YP3 mapping:

| Key | Source | Reading |
|---|---|---|
| Up | ADC ch1 ladder, pad 3.0 | 0x7BA (Up below 0xC90) |
| Down | same | 0x01E-0x040 (Down below 0x5C0) |
| Left | pad 3.12 | high with pull-down |
| Right | pad 3.12 | low with pull-up |
| Centre | PMU reg 0x2A bit 1 | 0x4C idle, 0x4E pressed |

Idle ladder reads 0xE92-0xE95, inside the band Rockbox labels "SD-detect (unverified)"; treat it as no
key. Centre needs no interrupt: polling PMU 0x2A (read only) works in ROM USB mode. One call takes
5.5 ms (two 1 ms pad settles plus the PMU read).

## MP3 player (`./yp3 player`, working 2026-12-09)

Loads `build/player.bin` to SRAM 0x840000 and runs it in thread mode, so the ROM USB device goes away
until Down+RESET. It lists folders and MP3s from the SD card (FAT32) and plays them with minimp3
(`third_party/`, CC0). Decoding runs at about 29% of real time.

| Screen  | Key           | Action                                   |
|---------|---------------|------------------------------------------|
| Browser | Up/Down       | Move (hold to repeat)                    |
| Browser | Centre, Right | Open the folder or play the file         |
| Browser | Left          | Up a folder                              |
| Playing | Centre        | Tap to pause, hold 0.7 s to stop          |
| Playing | Right / Left  | Next / previous (restart after 3 s)      |
| Playing | Up/Down       | Volume, 2 dB a step                      |

- Branding: `player.cfg` in the SD card root (sample in `card/player.cfg`, parser in
  `player/config.c`) sets the owner's name, the splash title, greeting and colours, the UI colours,
  start volume and backlight. No rebuild needed. Unknown keys are ignored; a bad line shows its
  number in red on the splash. The name also heads the browser's root folder.
- Status bar (both screens): clock set from the PC's local time by `./yp3 player` (mailbox "TIME"
  at 0x83C000) and kept by the 1 MHz counter, and a battery icon from PMU 0x2E after a conversion
  request (PMU 0x47 bit 4, 20 ms), mapped with Rockbox's measured curves; "+" = external power.
  The PMU calendar RTC (0x40085004/08) is not used: in ROM USB mode it ran 32 s in 23.4 s (~1.37x
  fast, slow-clock word P+0x84 = 0x8000); Rockbox fixes it with a board set-up we do not run.
- USB drive: at the top level, with a cable in, the first entry is "Connect to PC" (`player/usb.c`,
  polled PIO MUSB, bulk-only SCSI, 1209:0001). Eject on the PC (START STOP UNIT) or Left returns to
  the list and remounts the card. Verified 2026-12-09: 256 KB written read back identical after
  reconnect. EP1 bulk packets are 32 bytes: after the ROM, EP1 IN holds only 32 (a 36-byte INQUIRY
  wrapped) and MUSB FIFO sizing (0x62-0x67) changed nothing. Reads ~0.85 MB/s, writes ~200 KB/s
  (single-block CMD24). Linux counts free space by reading the whole FAT on the first statfs: 37 s
  on a 256 GB card, so file managers hang that long after connecting.
- `./yp3 player-test list|tone|decode` runs single ops inside the ROM handler for debugging.
- `./yp3 sd` checks the card (CMD init, MBR and boot sector).
- Memory: ROM uses 0x800000-0x806000 and 0x830000-0x83C000. Player 0x840000, stack top 0x880000,
  test mailbox 0x83C000, output 0x83C100.
- Audio: 44.1 kHz only (other rates are resampled), DMA channel 2 into the codec, IRQ 62. The ring
  is played in 1024-frame chunks that must start on a chunk boundary; resetting `rd`/`wr` on flush
  fixed bursts of distortion after track changes.
- Faults show a red screen with CFSR, HFSR, PC, LR and BFAR.

## Player in flash (`./yp3 install`, working 2026-12-09)

`boot/loader.c` (3.5 KB) replaces hello world at 0xE430: the stock bootloader runs it, it copies the
player image from flash 0x1A4000 (erased in stock; 64-byte header "YP3P", length, CRC32, load
address) to SRAM 0x840000, checks the CRC and jumps to the run entry (+4). Bad image: red
"Loader:" screen. `./yp3 install` writes image then loader and reads both back. Started from flash,
USB drive mode needs the ROM's USB board set-up (`board_prepare()` in usb.c, from Rockbox
usb-board-yp3.c); now verified. Backup before install: `~/yp3-backups/backup-pre-player-2026-12-09.bin`.

## Next steps

- USB: the ROM device stays attached but unanswered until "Connect to PC" (enumeration errors in the
  PC's log). Faster transfers: 64-byte EP1 FIFOs, USB DMA, multi-block SD writes (CMD25).
- Natural sort order in the browser.
- Decide whether `op_reset` should accept the PMU values seen here (below), or keep refusing.
- Confirm colours by eye (white text looked greenish to the webcam, likely white balance).

## Gotchas

- `CLK_ROOT` in ROM USB mode read 0x70 on the first unit, not Rockbox's cold value 0x51. lcd.c inits
  from any value and the LCD came up from 0x70. If the panel stays dark with step code 0, start from
  word 0x24.
- `./yp3 boot` (svc `op_reset`) refuses unless PMU00 is 0x08/0x09 (ignoring bit 7) and PMU20 is 0x2F.
  The first unit read PMU23 0x00, PMU00 0x48, PMU20 0x3C in ROM USB mode, so it refused. Our code does
  not touch the PMU. Do not bypass the check: press RESET (without Down) to boot flash instead.
- The flash image is the vendor's firmware: keep backups out of git (`*.bin` is ignored) and outside
  `build/`, which `make clean` deletes.
- To enter ROM USB, hold Down through RESET and for 2-3 s after. Replugging USB alone does nothing
  while the flash hello world runs: it never powers off, so the ROM never rechecks Down.
- `./yp3 run` leaves the hello text on the panel, so after a flash write the screen alone does not
  prove a flash boot. Check that the `301a:2800` device left USB after RESET too.
- lib/lcd.c sends the byte stream that Rockbox `lcd-yp3.c` produces after `lcd_command()` reorders the
  35/44/ff/11 tail. Compare against that stream, not against its `init_data` table.
- `svc/svc.c` is auto-rockbox's hardware-validated flash writer, kept byte-identical to upstream.
  It fits its 0xA00-byte window only with the Makefile's current flags (`-Os`, no
  `-ffunction-sections`).
- All flash access goes through svc ops. The ROM's own flash commands (2-8, 0x82) hang because the
  SPI controller is unclocked in ROM USB mode.
- The RAM read stub (`tools/romread.S`) sits at desc+0x48 and must stay 20 bytes, tail-calling the
  ROM memcpy at 0xB2A: a 30-byte stub corrupted reads and hung the ROM (here or at 0x806F00).
- A ROM USB reply is 64 bytes at most. Code run by the ROM gets `r4` = 0x800DE8 and must return.
- `tools/elf2bin.py` copies sections, not segments, because lld puts the ELF headers in the first
  segment.
- The YP3 drivers to crib from are in `ref/rockbox/firmware/target/arm/sl6801/yp3/`, with SoC
  registers in `ref/rockbox/firmware/export/sl6801.h`. The ROM protocol is in
  `ref/smartlink_flash/smtlink_dump.c`.

## Layout and conventions (2026-12-09)

- `lib/` is shared by every program and compiled per program (Makefile: `build/<program>/...`).
  Register addresses live in `lib/sl6801.h`; helpers (delay, pads, gates, PMU) in `lib/hw.c`.
- The player is split by job: `main.c` (start-up, loop), `browser`, `nowplaying`, `playback`,
  `usbscreen`, `ui`, `fmt`, `testops`, `fault`. Keep screen code out of `playback.c`.
- Never commit music, cover art, vendor firmware or backups. Tests generate their own data.
