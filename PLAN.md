# Plan: code review and the teaching tutorial

Working checklist for the code clean-up and the GitHub Pages tutorial. Tick items as they are done
and keep notes short. Not part of the published site.

## Decisions so far

- Tutorial on GitHub Pages, source in `docs/` of this repo, written in Markdown (Jekyll renders it
  to HTML). Theme: Just the Docs (remote theme). Text licence: CC BY-SA 4.0 (code stays GPL-2.0).
- Diagrams and animations with Manim (Community), rendered in Docker
  (`manimcommunity/manim:stable`; the PyPI wheel needs system pango here). Scene sources live in
  `docs/diagrams/`, outputs in `docs/assets/`.
- Audience: people who know some C, new to bare metal. Teachers get exercises per chapter.
- Must be publishable: no vendor firmware or backups, no personal data, neutral wording about the
  product and maker, every hardware claim either measured here or cited.
- The tutorial covers the device and the code only. How music is obtained or managed is out
  of scope; the tutorial states the file and tag format the player reads.

## Writing style

Plain technical prose, like a good lab notebook or a kernel Documentation/ page.

- Lead with the fact or the number. Say what we did, what we measured and what we do not know.
- Short paragraphs of real sentences. Lists only for real lists (steps, register fields).
- Concrete over abstract: show the register write, the byte dump, the oscilloscope-free trick.
- No hype or filler: no "dive in", "delve", "journey", "unlock", "powerful", "seamless",
  "robust", "it's worth noting", "in this section we will", "let's", no rhetorical questions,
  no "not just X but Y", no triplets for rhythm, no summary that repeats the section, no emoji.
- No em dashes, no Oxford commas (org rule). Australian/British spelling.
- Honest about limits: "measured on one unit", "Rockbox says, we have not checked".
- Code excerpts short and real (from the repo, with the file path).
- Each chapter ends with exercises, not a recap.
- Get to the point fast (reader may skim, ADHD-friendly): every page opens with a 2-4 line
  "On this page" box saying what you will be able to do and the key fact. Answer before
  explanation. Headings are statements a skimmer can read alone ("The ROM leaves EP1 with a
  32-byte FIFO", not "FIFO considerations"). One idea per paragraph. Bold sparingly.

## Phase 0: finish open work

- [ ] Confirm on hardware: cover/title/artist screen, small time,
      volume bar auto-hide, clock keeps time, battery icon, KB/MB counts
- [ ] Commit and push: meta.c, TJpgDec, layout changes, 278 ms ring

## Copyright audit (must pass before publishing)

- [x] yp3.py ROM_READ_STUB: 20 bytes of machine code from smartlink_flash, which has a warranty
      disclaimer but no licence grant. Replace with our own assembly (tools/romread.S, a byte
      loop, not a ROM memcpy call), tested in Unicorn. Protocol facts stay, credited.
- [x] hello/font5x7.h: "classic 5x7" table of unclear origin. Replace with X11 misc-fixed 5x7
      (public domain), converted by a script in the repo from the BDF.
- [x] payload/svc.c: from auto-rockbox (GPL-2.0), kept byte-identical: add provenance note.
- [x] SPDX headers on every file; CREDITS.md lists each upstream, licence and use
- [ ] "Based on Rockbox <file>" line in each Rockbox-derived driver header
- [x] Our other files: SPDX header.
- [ ] Docs: CC BY-SA 4.0 for text; code excerpts stay GPL (say so). Own diagrams only.
- [ ] No music, cover art, YouTube thumbnails, retailer photos or vendor firmware/ROM dumps in
      the repo or site. Device photos only with our own UI and generated test covers.
- [ ] Quotes from other write-ups: short and attributed, prefer paraphrase + link.

## Phase 1: code review and refactor

Done 2026-12-09 (builds clean, host tests pass). Needs the hardware regression run below:
the ROM reader stub and every program were rebuilt.

Each step: build, host tests, then the hardware regression list below, then commit.

- [x] Inventory every module: purpose, size, dependencies, duplicated code
- [x] One shared hardware layer (`common/` or similar): register addresses with Rockbox's names,
      `REG`, delay, clock gates, pads, PMU bridge. Remove the copies in sd/, keys/, hello/, player/
- [x] One keys driver (keys/keys.c and player/keys.c overlap)
- [x] Split player/main.c (~900 lines): app/main loop, browser UI, now-playing UI, playback
      engine (decode, resample, gain), USB screen, ROM test ops, fault screen
- [x] Name magic numbers (layout, timings, register bits); one error-code scheme
- [ ] File headers: purpose, what was verified on hardware, Rockbox file it follows
- [ ] Public functions documented in headers (inputs, outputs, errors, blocking)
- [x] Host unit tests + `make test`: generated FAT32 card image (tests/mkcard.py), fmt, FAT,
      config, ID3 + cover JPEG, playback/resampling, ROM reader in Unicorn (54 checks)
- [ ] SCSI command handling with a fake transport (later)
- [ ] yp3.py: split ROM protocol / commands if it reads better; docstrings
- [x] Makefile: clear targets (all, test, diagrams, docs-serve, clean), comments
- [x] README and CLAUDE.md updated to the new layout

Hardware regression list: hello (SRAM), keys, sd, player: splash/config, browse, play, pause,
long-press stop, skip, volume, artwork, USB drive (read + write + eject), battery, clock.

## Phase 2: site skeleton

Screen images: `make screens` renders the real UI code (tests/screens.c) from a made-up demo
card; no photos needed.

- [x] `docs/_config.yml` (just-the-docs, search, nav order), `docs/index.md`, licence page
- [x] Chapter stubs with front matter for every chapter below
- [x] Diagram pipeline: `make diagrams` (Docker Manim) -> PNG/GIF/MP4 in docs/assets
- [x] Local preview (Docker Jekyll) and link check
- [ ] Ask before enabling GitHub Pages and before pushing the site

## Phase 3: chapters (concept first, then this chip, then our code, then exercises)

Part 1, the platform
- [x] 1 Why a cheap gadget is a good teaching computer
- [x] 2 Capabilities and approximate pricing (cite sources, date the prices)
- [x] 3 Setting up safely: toolchain, udev, recovery mode, backup

Part 2, getting code running
- [x] 4 Talking to the boot ROM (USB recovery, vendor SCSI commands, run from RAM)
- [x] 5 Hello, bare metal (startup, linker scripts, memory map, ELF to bin)
- [x] 6 Exceptions and interrupts (vectors, VTOR, thread mode trick, fault screen)

Part 3, the devices
- [x] 7 LCD (GC9106, commands/data, windows, RGB565, fonts, blit)
- [x] 8 Inputs (ADC ladder, pads/pulls, PMU key, debounce, long press, the Centre bug)
- [x] 9 Time (1 MHz counter, RTC drift measured 1.37x)
- [x] 10 SD card (commands, init, DMA descriptors, writes, busy polling)
- [x] 11 FAT32 (MBR, BPB, clusters, directories, long names, caching)
- [x] 12 Audio (codec, PLL, DMA ring, IRQ, alignment bug, minimp3, resampling, gain)
- [x] 13 Power (PMU bridge, battery conversion, discharge curves)
- [x] 14 USB device (enumeration, descriptors, control transfers, BOT + SCSI, 32-byte FIFO,
      full-speed limits and the FAT free-space scan)

Part 4, the application
- [x] 15 The MP3 player (main loop, browser, controls, status bar)
- [x] 16 Personalisation and metadata (player.cfg, ID3, TJpgDec covers, the file spec)
- [x] 17 Making it permanent (flash boot, backup and restore)  [flash install not built yet]

Part 5, teaching with it
- [x] 18 Method: responsible reverse engineering, references, measuring, lab notebook
- [x] 19 Course outline, exercises, extension projects, cost per student

Appendices
- [x] Memory map, register reference, glossary, troubleshooting, licences and credits

Diagrams to make (Manim)
- [ ] Memory map (SRAM regions, flash, peripherals)
- [ ] Boot flow: ROM -> USB recovery -> our code; exception-return into thread mode
- [ ] LCD write sequence (window, then pixels)
- [ ] Button ladder (resistor divider -> ADC thresholds)
- [ ] SD command/response and DMA descriptor chain
- [ ] FAT32 layout and cluster chain walk
- [ ] Audio ring buffer and DMA chunks (animated; show the misalignment bug)
- [ ] USB enumeration sequence; bulk-only transport CBW/data/CSW
- [ ] MP3 frame -> PCM -> resample -> ring

## Phase 4: publication review

- [ ] Licences: GPL-2.0 code (Rockbox-derived files attributed), CC BY-SA text, third-party
      notices (minimp3 CC0, TJpgDec, Rockbox, smartlink_flash, auto-rockbox)
- [ ] No vendor firmware, backups, serials or personal data in repo or pages
- [ ] Neutral product wording; prices dated and cited
- [ ] Photos: only of the device, only with the user's OK
- [ ] Spelling, links, every command tested from a clean clone
- [ ] User sign-off, then enable Pages

## Sources found so far

- Rockbox YP3 port write-up, price paid $9.71 shipped (Nov 2026):
  https://jayd.ml/2026/11/14/rockbox-on-yp3.html
- SL6801 analysis and SDK (hardware table: RDA5807M FM, 8002D amp, 150 mAh LiPo):
  https://github.com/dbrant/SL6801_player
- Flash dumper used for the ROM protocol: https://github.com/ilyakurdyukov/smartlink_flash
- Teaching-board prices (need re-checking at write time): Pico 2 ~US$5 (SparkFun),
  micro:bit V2 ~US$16.50 (SparkFun), Arduino UNO R4 Minima ~CA$27.95 (pishop.ca)
