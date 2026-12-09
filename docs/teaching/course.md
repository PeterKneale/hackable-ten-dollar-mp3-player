---
title: "19. A course outline"
parent: "Part 5: Teaching with it"
nav_order: 2
---

# 19. A course outline

{: .summary }
> A 10-week course built on the player, with labs, assessment ideas, extension projects and the
> cost per student. Key fact: every lab runs from RAM, so a student's mistake costs a press of
> RESET, never a dead device.

Aimed at second-year students who know C. One 2-hour lab a week plus reading. Each lab starts
from a working program and asks for a change that needs understanding, not copying.

| Week | Topic | Reading | Lab |
|---|---|---|---|
| 1 | The platform, the boot ROM | Chapters 1 to 4 | Set up, back up, run hello world. Change the text and colours. |
| 2 | Start-up code, linker scripts | 5 | Put a variable in `.data` and one in `.bss`; explain the difference on the device. |
| 3 | The LCD | 7 | Draw a bar chart of 10 numbers. Speed up `text()`. |
| 4 | Inputs and time | 8, 9 | A reaction-time game: random delay, measure the key press in microseconds. |
| 5 | Exceptions | 6 | Cause three different faults on purpose and decode each from the fault screen. |
| 6 | SD card | 10 | Read the MBR and print the partition table on screen. |
| 7 | FAT32 | 11 | List a folder; then add natural sort with a host test. |
| 8 | Audio | 12 | Play a tone at each volume step; shrink the ring until it drops out; explain why. |
| 9 | USB | 14 | Watch enumeration in `dmesg`; add a read-only RAM disk as a second LUN. |
| 10 | Project | 15 to 17 | One extension project (below), demonstrated on the device. |

## Assessment ideas

- **Lab notebooks** (chapter 18): prediction, result and explanation for each lab.
- **A bug report**: give students a version with one of the real bugs from this tutorial (the
  ring alignment, the early SET_ADDRESS, the held Centre key, the stale FAT cache) and ask for
  the cause and fix.
- **A host test** for any module they changed, run by `make test`.

## Extension projects

| Project | What it exercises |
|---|---|
| A game (snake, Tetris-like, a maze) | Drawing, timing, input, game loop |
| Data logger: battery voltage to a CSV file on the card | FAT writes, the PMU |
| FM radio using the RDA5807M | I<sup>2</sup>C (the Rockbox port has a driver to read) |
| Boot loader that runs `player.bin` from the card | Chapter 17, clocks, flash or SD |
| Faster USB writes with multi-block SD transfers | SD protocol, USB throughput |
| Second core: decode on one, UI on the other | Multicore start-up, shared memory, barriers |
| Bluetooth | Hard: undocumented radio. Rockbox has a working stack to study. |

## Cost per student

About US$20 to 35: the player (about $10, [chapter 2](../platform/capabilities.html)), a microSD
card and a USB-C data cable. Students use their own laptops or lab PCs running Linux or macOS;
the toolchain is free. Buy a few spare players: cheap devices vary between batches, and you want
to find that out before the first lab.

{: .warning }
> Check a sample of the batch you buy before the course starts: run `./yp3 info`, hello world and
> the key test on each. The LCD controller in particular differs between some batches.
