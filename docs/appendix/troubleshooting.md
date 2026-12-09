---
title: Troubleshooting
parent: Appendices
nav_order: 4
---

# Troubleshooting

| Symptom | Likely cause | What to do |
|---|---|---|
| `no device 301a:2800` | Not in recovery mode | Hold Down, press RESET, keep holding Down for 2 to 3 seconds. Replugging USB alone does not work. |
| `Access denied` or permission errors | No udev rule (Linux) or not root (macOS) | Install `tools/80-yp3.rules`; on macOS run with `sudo`. |
| Device appears, then commands time out | A charge-only cable or a flaky hub | Try another cable, plugged straight into the computer. |
| Hello world returns but the screen stays dark | LCD start-up failed | Look at the reply's step code: 1 busy, 2 clock gate, 10-13 bus timeout, 20-22 backlight. |
| Screen works but colours are inverted | Panel inversion setting | Your panel may need `0x20` instead of `0x21` in `lcd_init()`. |
| Player shows "No SD card" | Card not inserted, or a v1 (pre-SDHC) card | Use an SDHC or SDXC card. The code after the message is the failing step. |
| Player shows "Card not FAT32" | Card is exFAT (most cards over 32 GB) | Reformat as FAT32 (`mkfs.fat -F 32` on Linux). |
| Folder shows "No MP3s here" | No files end in `.mp3` | Rename them. (A folder lists at most 256 entries; split bigger ones.) |
| "No cover" with a cover in the tag | Progressive JPEG or ID3v2.2 tag | Re-save the cover as baseline JPEG, ideally 80x80. |
| Red "FAULT" screen | A crash | Look up the PC value: `llvm-addr2line -e build/player.elf 0x...`. |
| File manager hangs after "Connect to PC" | Linux scanning the whole FAT for free space | Wait; it takes about 37 s on a 256 GB card ([chapter 11](../devices/fat32.html)). |
| `./yp3 boot` refuses | The flash service's power-chip check | Press RESET without Down instead. |
| `make` fails linking: "overlap the stack" | The player grew into its stack | Make a buffer smaller or reuse one. |
