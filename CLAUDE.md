# YP3 hello world

Bare-metal hello world and flasher for the SL6801 "YP3" MP3 player, over its boot ROM's USB recovery
mode. README.md has the load path, commands and setup; `tools/fetch-refs.sh` gets the upstream sources.

## Status (2026-12-08)

Everything builds. Nothing has run on hardware yet: the first machine (macOS) had no admin rights, and
macOS needs root to take the player from its storage driver. Treat every hardware result as the first.

## Next steps

Before each hardware step, say what it tests. Each step is done only when its check passes.

1. `./yp3 info`: done when it prints `SL6801 in ROM USB mode` and `cpuid 0x410fc241`.
2. `./yp3 run build/hello.bin`: done when the reply text is `Hello, world!`, the word at offset 0x20
   is 0, and the user confirms the panel shows "Hello, world!". Reply words: 0x20 first failing step,
   0x24 `CLK_ROOT` before init, 0x28 milliseconds taken. Step codes: 1 LCD busy at start, 2 LCD clock
   gate never acked, 10-13 LCD command/data poll timeout, 20-22 backlight PWM.
3. Flash boot, only with the user's go-ahead: `./yp3 backup build/backup-stock.bin` first (it
   CRC-checks itself), then `./yp3 patch build/hello-flash.bin 0xE430` and `./yp3 boot`. Done when the
   player shows the text after RESET. Restore: Down+RESET, `./yp3 flash build/backup-stock.bin`.

## Gotchas

- `CLK_ROOT` in ROM USB mode is unknown. Rockbox inits the LCD only from the cold value 0x51, and
  hello.c inits from any value. If the panel stays dark with step code 0, start from word 0x24.
- hello.c sends the byte stream that Rockbox `lcd-yp3.c` produces after `lcd_command()` reorders the
  35/44/ff/11 tail. Compare against that stream, not against its `init_data` table.
- `payload/svc.c` is auto-rockbox's hardware-validated flash writer, kept byte-identical to upstream.
  It fits its 0xA00-byte window only with the Makefile's current flags (`-Os`, no
  `-ffunction-sections`).
- All flash access goes through svc ops. The ROM's own flash commands (2-8, 0x82) hang because the
  SPI controller is unclocked in ROM USB mode.
- A ROM USB reply is 64 bytes at most. Code run by the ROM gets `r4` = 0x800DE8 and must return.
- `tools/elf2bin.py` copies sections, not segments, because lld puts the ELF headers in the first
  segment.
- The YP3 drivers to crib from are in `ref/rockbox/firmware/target/arm/sl6801/yp3/`, with SoC
  registers in `ref/rockbox/firmware/export/sl6801.h`. The ROM protocol is in
  `ref/smartlink_flash/smtlink_dump.c`.
