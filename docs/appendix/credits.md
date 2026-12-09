---
title: Credits and licences
parent: Appendices
nav_order: 5
---

# Credits and licences

This project builds on other people's reverse engineering and libraries.

| What | From | Licence | How it is used |
|---|---|---|---|
| Flash and PMU service (`svc/`) | [auto-rockbox](https://github.com/jaydens-tasty-slop/auto-rockbox) | GPL-2.0 | Copied unchanged |
| Pads, clocks, LCD, keys, SD, audio and battery facts | [Rockbox YP3 port](https://github.com/jaydens-tasty-slop/rockbox) | GPL-2.0-or-later | Values and sequences; drivers rewritten here and say which file they follow |
| Boot ROM USB protocol | [smartlink_flash](https://github.com/ilyakurdyukov/smartlink_flash) | No licence grant | Facts only; no code copied |
| Hardware notes | [jayd.ml write-up](https://jayd.ml/2026/11/14/rockbox-on-yp3.html), [dbrant/SL6801_player](https://github.com/dbrant/SL6801_player) | | Cited in [chapter 2](../platform/capabilities.html) |
| MP3 decoder | [minimp3](https://github.com/lieff/minimp3) | CC0 1.0 | Unmodified |
| JPEG decoder | [TJpgDec](http://elm-chan.org/fsw/tjpgd/) by ChaN | Permissive, notice kept | Unmodified apart from its config header |
| 5x7 font | X11 misc-fixed | Public domain | Converted by `tools/bdf2c.py` |
| USB ID `1209:0001` | [pid.codes](https://pid.codes/1209/0001/) | Test ID | Private testing only |
| Theme | [Just the Docs](https://just-the-docs.com/) | MIT | This site |
| Diagrams | [Manim Community](https://www.manim.community/) | MIT | Rendered from `docs/diagrams/` |

## This project

- **Code:** GPL-2.0-or-later (`svc/` is GPL-2.0).
- **Tutorial text and diagrams:** [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
  Code excerpts in the text stay under the code's licence.
- Screen images are rendered from this project's own code with generated test data.

The repository never contains the vendor's firmware, flash backups, music or cover art.

This project is not affiliated with the player's maker, the chip's vendor or any of the projects
above.
