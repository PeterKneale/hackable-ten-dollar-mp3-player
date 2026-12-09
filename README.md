# Hackable ten dollar MP3 player

Bare-metal firmware and a host tool for the SL6801 "YP3" MP3 player, loaded through the
boot ROM's USB recovery mode (`301a:2800`, serial `20201111000001`). It goes from a
hello world to a working MP3 player with a file browser, cover art and USB drive mode.

**The tutorial** walks through it one piece of hardware at a time:
<https://peterkneale.github.io/hackable-ten-dollar-mp3-player/>

## Layout

```
lib/        drivers shared by every program: hw (time, pads, clocks, PMU), lcd, keys, sd
examples/   hello (LCD), keys (buttons), sdcard (SD): one small program per step
player/     the MP3 player: browser, playback, FAT32, audio, USB drive, config, tags
svc/        flash and PMU service, copied unchanged from auto-rockbox
tools/      host-side helpers: ELF to binary, font converter, ROM reader
tests/      host tests (make test), with generated data
docs/       the tutorial (GitHub Pages, Markdown)
card/       a sample player.cfg for the SD card
yp3.py      the host tool (./yp3)
```

How code gets onto the device (from `ref/smartlink_flash` and `ref/auto-rockbox`):

- The mask ROM enumerates as USB mass storage. Vendor SCSI CDB `0xC0 <cmd> <len LE32> <addr LE32>`
  gives `9` write SRAM and `10` call SRAM (`addr|1`, Thumb). Called code gets `r4` = ROM USB descriptor
  `0x800DE8`; a reply goes in `desc+8` (64 bytes max) with its length at `desc+6`.
- `0x806000..0x808000` is SRAM the ROM leaves free: payloads live there.
- Flash (2 MiB SPI NOR) is reached only through `svc/svc.c` (auto-rockbox): the ROM's own flash
  commands hang. Writes are refused below `0xE000` (bootloader) and from `0x1FC000` (settings).
- At boot the stock bootloader copies flash `[0xE430, 0xF430)` to SRAM `0x804C00` and calls it.

## Use

Enter ROM USB: power off, hold **Down**, press **RESET**. `./yp3` builds first, then runs the tool.

```
./yp3 info                                  # identify, dump CPU state (read-only)
./yp3 run build/hello.bin                   # hello world from SRAM, flash untouched
./yp3 keys                                  # button test: prints each key press (SRAM only)
./yp3 sd                                    # SD card check: init, MBR, boot sector (SRAM only)
./yp3 player                                # MP3 browser and player from the SD card (SRAM only)
                                            #   personalise it with card/player.cfg on the card;
                                            #   "Connect to PC" makes the card a USB drive
./yp3 backup build/backup-stock.bin         # whole flash, CRC-checked: do this before any write
./yp3 patch build/hello-flash.bin 0xE430    # hello world as the boot firmware (replaces stock)
./yp3 boot                                  # reset into flash
./yp3 flash build/backup-stock.bin          # restore stock (Down+RESET first)
```

The stock flash image is not in git (it is the vendor's firmware, and `*.bin` is ignored). Keep
your backup outside `build/`, which `make clean` deletes. The first stock backup, taken 2026-12-08
from the unit this was developed on (2 MiB), has SHA-256
`94b5a16c358196aa618554957a48f3531e1d779dc99d6a97719aa11f765bd60a`. The settings sector
(`0x1FC000..`) varies between units and uses, so another player's backup will not match exactly.

## Setup

Needs `make`, `clang` (any build with the ARM target), `ld.lld`, [`uv`](https://docs.astral.sh/uv/) and
libusb. `./yp3` runs `uv sync` on first use.

- **Linux** (Debian/Ubuntu): `sudo apt install make clang lld libusb-1.0-0`, then once:
  `sudo cp tools/80-yp3.rules /etc/udev/rules.d/ && sudo udevadm control --reload`. No root after that.
- **macOS**: `brew install lld libusb`. Apple clang works. The tool needs admin rights (`sudo`), because
  only root can detach macOS's mass-storage driver from the player.

`tools/fetch-refs.sh` clones the upstream projects into `ref/` (gitignored) at the commits this was
written against.

## Credits and licence

Code: GPL-2.0-or-later (`svc/` is GPL-2.0, from auto-rockbox). Tutorial text: CC BY-SA 4.0.
`CREDITS.md` lists what came from where.
