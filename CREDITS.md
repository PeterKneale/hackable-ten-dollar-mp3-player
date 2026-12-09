# Credits

This project stands on other people's reverse engineering. What came from where:

| What | From | Licence | How it is used |
|---|---|---|---|
| `svc/` flash and PMU service | [auto-rockbox](https://github.com/jaydens-tasty-slop/auto-rockbox) | GPL-2.0 | Copied unchanged (see `svc/README.md`) |
| Pads, clocks, LCD init, keys, SD, audio, battery facts | [Rockbox YP3 port](https://github.com/jaydens-tasty-slop/rockbox) (`firmware/target/arm/sl6801/yp3/`) | GPL-2.0-or-later | Register values and sequences, rewritten; files say which driver they follow |
| ROM USB protocol (CDB `0xC0`, commands 9 and 10) | [smartlink_flash](https://github.com/ilyakurdyukov/smartlink_flash) | No licence grant | Facts only. No code copied: `tools/romread.S` is our own |
| MP3 decoder `third_party/minimp3/` | [minimp3](https://github.com/lieff/minimp3) | CC0 1.0 | Unmodified |
| JPEG decoder `third_party/tjpgd/` | [TJpgDec R0.03](http://elm-chan.org/fsw/tjpgd/) by ChaN | Permissive, notice kept | Unmodified apart from the config header |
| 5x7 font `third_party/misc-fixed/` | X11 misc-fixed 5x7 | Public domain | Converted to `lib/font5x7.h` by `tools/bdf2c.py` |
| USB IDs `1209:0001` | [pid.codes](https://pid.codes/1209/0001/) | Test ID | For private testing only; a shipped product needs its own PID |

Everything else is written for this project and is GPL-2.0-or-later. The tutorial text
in `docs/` is CC BY-SA 4.0.

Not in the repository, ever: the vendor's flash image (back it up locally), music and
cover art. The tests make their own data.
