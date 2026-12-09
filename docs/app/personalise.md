---
title: "16. Settings, tags and covers"
parent: "Part 4: The application"
nav_order: 2
---

# 16. Personalisation and metadata

{: .summary }
> A settings file read from the card, song titles from ID3 tags and album covers decoded from
> JPEG in about 3 KB of RAM. Key fact: the player reads standard formats but only a subset of
> each; this chapter gives the exact subset, so any tool that writes it works.

## player.cfg

A text file in the root of the card personalises the player with no rebuild: the owner's name on
the splash screen and the browser heading, colours, start volume and backlight. A sample is in
[`card/player.cfg`]({{ site.repo }}/card/player.cfg):

```ini
title          = This belongs to
name           = Your Name
greeting       = Enjoy the music
background     = #000080
accent         = #FFFF00
volume         = 5
clock          = 24
```

| Key | Value | Default |
|---|---|---|
| `name`, `title`, `greeting` | Text, up to 39 characters | none, "YP3 Player", none |
| `splash_seconds` | 0 to 10 | 2 |
| `splash_background`, `splash_name`, `splash_text` | `#RRGGBB` | black, yellow, white |
| `background`, `text`, `dim`, `accent`, `highlight`, `bar`, `header` | `#RRGGBB` | navy, white, grey, yellow, blue, green, black |
| `volume` | 0 to 16 | 5 |
| `backlight` | 10 to 100 (percent) | 60 |
| `clock` | 12 or 24 | 24 |

### Parsing it safely

The parser ([`player/config.c`]({{ site.repo }}/player/config.c)) reads the file into a 2 KiB
buffer and goes line by line: skip blanks and comments, split at `=`, trim spaces, look up the
key. Three design choices make it friendly to people editing it in Notepad:

- **Unknown keys are ignored**, so a file written for a newer player still loads on an older one.
- **A bad value is reported, not guessed.** The splash screen shows "player.cfg line 3" in red for
  three seconds and the bad line keeps its default.
- **`#` starts a comment only at the start of a line**, so `#FF8000` works as a value. Windows
  line endings (`\r\n`) are trimmed.

`config_load()` returns how many settings it applied, or minus the first bad line number, which
is what `make test` checks against a good and a deliberately broken file.

## The MP3 files the player reads

| Property | What the player handles |
|---|---|
| Card | FAT32, with or without a partition table. Not exFAT: cards over 32 GB usually come exFAT and need reformatting as FAT32. |
| Folders | Up to 256 entries each, 8 levels deep. Names up to 63 characters; non-ASCII characters show as `?`. |
| Files | Extension `.mp3` (any case). Others are hidden. |
| Audio | MPEG-1 or MPEG-2 Layer III, mono or stereo, any bit rate including VBR. Sample rates other than 44.1 kHz are converted. |
| Tags | ID3v2.3 or ID3v2.4 at the start of the file: `TIT2` (title), `TPE1` (artist), `APIC` (cover). ID3v2.2 and tags using whole-tag unsynchronisation are skipped, and the file plays without them. |
| Text | Latin-1, UTF-16 or UTF-8. Accented letters are shown without accents (`é` as `e`); other characters as `?`. The first 63 characters are kept. |
| Cover | The first JPEG in an `APIC` frame. **Baseline** JPEG (not progressive), ideally **80x80** pixels. |

Files without tags play with their file name as the title.

## Reading ID3 tags

An ID3v2 tag sits at the start of the file: a 10-byte header (`ID3`, version, flags and a size),
then frames, each with a 4-letter ID, a size and a body. The tag's size is "syncsafe": four bytes
of 7 bits each, so that no byte in it looks like the start of an MP3 frame (`0xFF`).

```c
static uint32_t syncsafe(const uint8_t *p)
{
    return (uint32_t)(p[0] & 0x7f) << 21 | (p[1] & 0x7f) << 14 | (p[2] & 0x7f) << 7 | (p[3] & 0x7f);
}
```

`meta_read()` ([`player/meta.c`]({{ site.repo }}/player/meta.c)) walks the frames, copies the
title and artist, and for the cover records only where the JPEG starts and how long it is. It
also returns where the audio starts, so the decoder can skip the tag in one seek instead of
scanning through a cover image byte by byte.

ID3v2.3 frame sizes are plain 32-bit numbers but v2.4's are syncsafe. Mixing them up works for
small frames and breaks for any frame over 127 bytes, which is exactly the cover. A good bug to
give students.

## Decoding a JPEG cover in 3 KB

A JPEG decoder usually wants the whole image in memory. An 80x80 cover is 12.5 KB as RGB565,
which we could afford, but larger covers would not fit. The player uses
[TJpgDec](http://elm-chan.org/fsw/tjpgd/) by ChaN, written for small microcontrollers. It works
in a **work area** of about 3 KB, reads input through a callback and hands out the image one
**MCU** (a block of 8x8 or 16x16 pixels) at a time through another callback:

```c
static size_t art_in(JDEC *jd, uint8_t *buf, size_t n)     /* "give me n bytes" */
{
    ...fat_read() from the cover's place in the file...
}

static int art_out(JDEC *jd, void *bitmap, JRECT *r)        /* "here is a block" */
{
    ...clip it to the 80x80 box and blit() it to the LCD...
}
```

Nothing is kept: each block goes straight to the screen. The work area is borrowed from the
playback engine's output buffer, which is free because covers are drawn before a track starts
decoding.

Covers larger than 80x80 are cropped around the centre, not scaled, and smaller ones are
centred on the background colour. TJpgDec can scale by 1/2, 1/4 and 1/8, but that is switched
off here to save code; resizing covers to 80x80 before copying them to the card gives the best
result. Progressive JPEGs (common from web image tools) are refused by TJpgDec, and the screen
shows "No cover".

{: .exercise }
> 1. Add a `font_scale` setting for the browser (1 or 2). What else has to change when rows are
>    twice as tall?
> 2. Turn on TJpgDec's scaling (`JD_USE_SCALE`) and pick the largest scale that fits the box.
>    How much bigger is the player?
> 3. Show the album name (`TALB`) under the artist.
