---
title: "7. The LCD"
parent: "Part 3: The devices"
nav_order: 1
---

# 7. The LCD

{: .summary }
> How a small colour LCD is driven: a controller chip with its own memory, a short command
> language and a stream of 16-bit pixels. Key fact: to draw anything you set a rectangle
> ("window") and then send exactly width x height pixels; the controller fills the rectangle
> in order.

![Writing to the LCD: window commands, then a stream of RGB565 pixels]({{ '/assets/diagrams/lcd-write.png' | relative_url }})

## The panel has its own memory

The CPU does not hold the picture. The panel has a controller chip, a GC9106 on our unit, with
128x160x16 bits of RAM of its own. It refreshes the glass from that RAM by itself. The CPU only
sends changes, and a pixel stays put until it is overwritten.

That suits a chip with 512 KiB of RAM: a full frame buffer would take 40 KiB, and we never
need one.

## Commands and data

The controller listens on a parallel bus with one extra line that says whether a byte is a
**command** or **data**. A command byte picks an operation; the data bytes after it are its
arguments. The controller family (GC9106, ST7735, ST7789 and others) shares most commands with
the MIPI DCS standard:

| Command | Name | Data |
|---|---|---|
| `0x11` | Sleep out | none; wait 120 ms after |
| `0x29` | Display on | none |
| `0x2A` | Column address set (CASET) | start and end column, 16 bits each |
| `0x2B` | Row address set (RASET) | start and end row, 16 bits each |
| `0x2C` | Memory write (RAMWR) | pixels until the next command |
| `0x36` | Memory access control (MADCTL) | rotation and mirroring bits |
| `0x3A` | Pixel format (COLMOD) | `0x05` = 16 bits a pixel |

Everything else in the start-up sequence (gamma tables, voltages, vendor registers behind
`0xFE`/`0xEF` unlock commands) is panel-specific. Ours is the byte stream the Rockbox port's
driver produces, which in turn came from the stock firmware.

## RGB565

16 bits a pixel: 5 bits red, 6 green, 5 blue. Green gets the extra bit because eyes are most
sensitive to it.

```c
#define RGB565(r, g, b) ((uint16_t)(((r) & 0xf8) << 8 | ((g) & 0xfc) << 3 | (b) >> 3))
```

So `0xF800` is red, `0x07E0` green, `0x001F` blue, `0xFFFF` white. The controller wants the high
byte first on the wire, so the driver swaps the bytes of each pixel before sending.

## The SL6801's LCD controller

The CPU does not wiggle the bus pins itself. The SoC has an LCD interface block at `0x40095000`
that sends one transfer at a time: either one command byte, or one to four data bytes. Sending a
command ([`lib/lcd.c`]({{ site.repo }}/lib/lcd.c)):

```c
static void cmd(uint8_t c)
{
    REG(LCD_COMMAND) = c;
    wait_status(ST_BUSY, 0, 10);                    /* interface idle? */
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) & ~CTRL_KIND_MASK) | CTRL_COMMAND;
    wait_status(ST_DONE, ST_DONE, 11);              /* sent */
    REG(LCD_STATUS) = ST_DONE;                      /* acknowledge */
}
```

Data is the same with `LCD_DATA`, a byte count and `CTRL_DATA`. Every wait has a limit, and a
timeout records a step number in `lcd_err` instead of hanging. That number is what the host
prints when the screen stays dark.

## Drawing a rectangle

```c
static void window(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    cmd(0x2a); data(0, 1); data(x + COL_OFFSET, 1); data(0, 1); data(x + w - 1 + COL_OFFSET, 1);
    cmd(0x2b); data(0, 1); data(y + ROW_OFFSET, 1); data(0, 1); data(y + h - 1 + ROW_OFFSET, 1);
    cmd(0x2c);
}

void fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    window(x, y, w, h);
    uint32_t two = wire(c) | wire(c) << 16;         /* two pixels per transfer */
    for (uint32_t n = w * h; n >= 2; n -= 2)
        data(two, 4);
    if ((w * h) & 1u)
        data(wire(c), 2);
}
```

`COL_OFFSET` (2) and `ROW_OFFSET` (1) exist because the controller's memory is a little bigger
than the glass: the visible area starts at column 2, row 1. Get them wrong and a thin line of
old pixels shows at one edge.

`blit()` is the same with a pixel array instead of one colour. The cover art decoder
([chapter 16](../app/personalise.html)) draws through it.

## Text

The font is the X11 "misc-fixed" 5x7 font, which is public domain. A script
([`tools/bdf2c.py`]({{ site.repo }}/tools/bdf2c.py)) converts its BDF file into a C table:
five bytes a character, one per column, bit 0 at the top. `text()` opens a 6x8 window per
character (a column and a row of spacing) and sends every pixel, foreground or background. A
`scale` argument draws each font pixel as a square, for big headings.

## Before the first command

`lcd_init()` does the parts a datasheet would leave out:

1. **Pins.** Eleven pads switch to their LCD function (mux code `0xC`). One more, GPIO 1.10, is a
   plain output for the panel's reset line.
2. **Clock.** The LCD block's clock gate is turned on and its clock set to 96 MHz / 6 = 16 MHz.
3. **Reset pulse.** Reset high, low for 10 ms, high, then wait 50 ms.
4. **Command stream.** Unlock, voltages, gamma, pixel format, sleep out (wait 120 ms), display on.

One surprise from bring-up: the panel shows the picture inverted unless the init sequence sends
`0x21` (display inversion **on**). The panel's polarity is the opposite of what its controller
assumes.

## Backlight

The LCD's backlight is an LED driven by a PWM output (pad 1.17, PWM channel 3). The PWM counts to
48,000 and the output is on for `percent * 480` counts of each period, so `backlight(60)` sets
60%. The LCD controller and the backlight are separate: a panel with the backlight off still
shows its picture, just too dark to see.

{: .measured }
> On our unit, `CLK_ROOT` read `0x70` in recovery mode, not the `0x51` the Rockbox port expects
> from a cold start. The driver only sets the bits it needs, so it works from either.

{: .exercise }
> 1. Draw a 128x160 colour gradient with `blit()`, one row at a time.
> 2. Change `MADCTL` (`0x36`) to rotate the screen 180 degrees. Which offsets change?
> 3. `text()` sends one pixel per transfer. Make it send two, like `fill()`. How much faster is
>    the browser screen? (Time it with `now_us()`.)
