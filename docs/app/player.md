---
title: "15. The MP3 player"
parent: "Part 4: The application"
nav_order: 1
---

# 15. The MP3 player

{: .summary }
> How the drivers become an application: one loop that keeps the audio fed, reads the keys and
> redraws only what changed. Key fact: with no operating system and no threads, the main loop
> is the scheduler, so every step in it must be short.

![The player's screens, rendered from the real UI code]({{ '/assets/screens/screens.png' | relative_url }})

## Starting it

```sh
./yp3 player
```

The host loads `build/player.bin` (about 100 KB) at `0x840000`, writes the PC's time into the
mailbox and starts it. The player takes the machine over ([chapter 6](../running/exceptions.html)),
so the USB connection to the ROM ends. Down+RESET gets back to recovery mode.

## Controls

| Screen | Key | Action |
|---|---|---|
| Browser | Up, Down | Move (hold to repeat) |
| Browser | Centre, Right | Open the folder or play the file |
| Browser | Left | Up a folder |
| Playing | Centre | Tap to pause, hold 0.7 s to stop |
| Playing | Right, Left | Next, previous (Left restarts the track after 3 s) |
| Playing | Up, Down | Volume, 2 dB a step |

## The modules

| File | Job |
|---|---|
| [`main.c`]({{ site.repo }}/player/main.c) | Start-up, the main loop, key handling |
| [`browser.c`]({{ site.repo }}/player/browser.c) | Folder list, scrolling, the path back up |
| [`nowplaying.c`]({{ site.repo }}/player/nowplaying.c) | Cover, title, artist, time, volume bar |
| [`playback.c`]({{ site.repo }}/player/playback.c) | File to decoder to ring; no screen code |
| [`usbscreen.c`]({{ site.repo }}/player/usbscreen.c) | The USB drive screen |
| [`ui.c`]({{ site.repo }}/player/ui.c) | Colours, text helpers, the header with clock and battery |
| [`audio.c`]({{ site.repo }}/player/audio.c), [`fat.c`]({{ site.repo }}/player/fat.c), [`usb.c`]({{ site.repo }}/player/usb.c), [`power.c`]({{ site.repo }}/player/power.c) | Drivers from Part 3 |
| [`config.c`]({{ site.repo }}/player/config.c), [`meta.c`]({{ site.repo }}/player/meta.c) | `player.cfg`, song tags and covers ([chapter 16](personalise.html)) |
| [`fault.c`]({{ site.repo }}/player/fault.c), [`testops.c`]({{ site.repo }}/player/testops.c) | Crash screen; test entry for the host |

The rule that keeps this manageable: drivers know nothing about screens, and `playback.c` knows
nothing about keys. That is also what lets `make test` run the playback engine on a PC.

## The main loop

```c
for (;;) {
    if (view == VIEW_PLAY && !paused && playback_pump()) {
        int nx = browser_next_file(cur, 1);       /* track over: next or stop */
        if (nx < 0)
            stop_playback();
        else
            start_track(nx);
    }
    if (view == VIEW_PLAY)
        np_poll();                                /* time, volume bar timeout */
    status_poll(0);                               /* clock, battery */

    uint32_t k = keys_read(), t = now_us();       /* 5.5 ms */
    uint32_t down = k & ~prev, up = prev & ~k;
    ... act on keys for the current view ...
    prev = k;
}
```

`playback_pump()` decodes up to three MP3 frames if the ring has room, then makes sure the DMA is
running. At 29% of real time per frame, three frames (78 ms of audio) take about 23 ms. The rest
of the pass is the key read and any redrawing. The ring holds 278 ms, so a pass can take ten
times its usual length without a dropout.

The one thing that would break this is a long blocking operation. Loading a folder with hundreds
of entries or drawing a cover takes long enough to matter, so both happen when playback is
stopped or before a track starts.

## Redraw only what changed

Writing to the LCD costs time per pixel ([chapter 7](../devices/lcd.html)), so nothing redraws the
whole screen while music plays:

- The elapsed time is redrawn only when the second changes.
- The browser moves the highlight by redrawing two rows, and the whole list only when it scrolls.
- The status bar redraws only when the minute, the battery percentage or the power state changes.
- The volume bar appears on a volume change and is cleared 1.5 s later.

## Errors on screen

There is nowhere to print errors, so the screen shows them: "No SD card" with the step code
from `sd_init()`, "Card not FAT32" with the mount error, "Audio init failed" (the player keeps
going, browse-only). A crash gives the red fault screen.

## Testing on the PC

The pieces with no hardware in them run on the PC: `make test` builds `fat.c`, `config.c`,
`meta.c`, `fmt.c` and `playback.c` with stubbed SD, LCD and audio, and runs 54 checks against a
generated card. Playback is checked by counting the frames that reach the stubbed ring: 40
frames at 44.1 kHz must give 46,080 frames out, and 30 frames at 32 kHz must give about 47,628
after conversion.

{: .exercise }
> 1. Add a "shuffle" mode. Where does the state live, and which module changes?
> 2. Measure the longest main-loop pass while playing (keep a maximum of `now_us()` differences
>    and show it on screen). What is it doing then?
> 3. Show the track's bit rate and sample rate on the playing screen. `track.kbps` and
>    `track.hz` have them.
