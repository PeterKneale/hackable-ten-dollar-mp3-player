/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Renders the player's screens on the PC for the tutorial: the real UI code
 * (ui.c, browser.c, nowplaying.c, usbscreen.c) draws into a framebuffer
 * here instead of the LCD, from a generated demo card (mkcard.py demo).
 * Output: one PPM per screen, 128x160, in the folder given.
 *
 *   make -C tests screens
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "audio.h"
#include "browser.h"
#include "config.h"
#include "font5x7.h"
#include "keys.h"
#include "lcd.h"
#include "nowplaying.h"
#include "playback.h"
#include "power.h"
#include "ui.h"
#include "usb.h"
#include "usbscreen.h"

/* ---- the LCD, into memory -------------------------------------------------- */
static uint16_t fb[H][W];
int lcd_err;

void fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    for (uint32_t j = y; j < y + h && j < H; ++j)
        for (uint32_t i = x; i < x + w && i < W; ++i)
            fb[j][i] = c;
}

void blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    for (uint32_t j = 0; j < h; ++j)
        for (uint32_t i = 0; i < w; ++i)
            if (y + j < H && x + i < W)
                fb[y + j][x + i] = px[j * w + i];
}

/* Same glyph walk as lib/lcd.c's text() */
void text(uint32_t x, uint32_t y, const char *s, uint32_t scale, uint16_t fg, uint16_t bg)
{
    for (; *s; ++s, x += 6u * scale) {
        const uint8_t *g = font5x7[(*s < 0x20 || *s > 0x7e) ? 0 : *s - 0x20];
        for (uint32_t row = 0; row < 8u * scale; ++row)
            for (uint32_t col = 0; col < 6u * scale; ++col) {
                uint32_t cx = col / scale, cy = row / scale;
                int on = cx < 5u && (g[cx] >> cy) & 1u;
                if (y + row < H && x + col < W)
                    fb[y + row][x + col] = on ? fg : bg;
            }
    }
}

uint32_t text_width(const char *s, uint32_t scale) { return (uint32_t)strlen(s) * 6u * scale; }

static void save(const char *dir, const char *name)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) {
        perror(path);
        exit(2);
    }
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            uint16_t c = fb[y][x];
            uint8_t rgb[3] = {(uint8_t)((c >> 11) * 255 / 31), (uint8_t)(((c >> 5) & 63) * 255 / 63),
                              (uint8_t)((c & 31) * 255 / 31)};
            fwrite(rgb, 3, 1, f);
        }
    fclose(f);
}

/* ---- the rest of the hardware, faked ----------------------------------- */
struct sd_card sd_card;
static FILE *card;
int sd_read(const struct sd_card *c, uint32_t lba, void *buf)
{
    (void)c;
    return fseek(card, (long)lba * 512, SEEK_SET) || fread(buf, 512, 1, card) != 1 ? -1 : 0;
}

int battery_mv(void) { return 3950; }
int battery_percent(int mv, int on_power) { (void)mv; (void)on_power; return 80; }
int external_power(void) { return 1; }
void clock_read(struct clock_time *t)
{
    memset(t, 0, sizeof *t);
    t->year = 2026;
    t->hour = 10;
    t->min = 42;
}
uint32_t keys_read(void) { return 0; }
uint32_t now_us(void) { return 1000000u; }
void delay_ms(uint32_t ms) { (void)ms; }

uint32_t audio_played(void) { return 83u * AUDIO_RATE; }    /* "1:23" */
void audio_flush(void) { }
void audio_amp(int on) { (void)on; }
uint32_t audio_space(void) { return 0; }
uint32_t audio_queued(void) { return 0; }
void audio_write(const int16_t *f, uint32_t n) { (void)f; (void)n; }
void audio_kick(void) { }

struct usb_stats usb_stats;
static const char *outdir;
int usb_msc_run(int (*keep_going)(void))
{
    usb_stats.configured = 1;
    usb_stats.read = 2u * 1024 * 37;            /* 37 MB */
    usb_stats.written = 2u * 1024 * 12 + 1024;  /* 12.5 MB */
    keep_going();
    save(outdir, "usb");
    return 1;
}

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: %s demo.img outdir\n", argv[0]);
        return 2;
    }
    card = fopen(argv[1], "rb");
    outdir = argv[2];
    if (!card || fat_mount()) {
        fprintf(stderr, "cannot mount %s\n", argv[1]);
        return 2;
    }
    int rc = config_load(entries, MAX_ENTRIES);
    splash_draw(rc);
    save(outdir, "splash");

    status_poll(1);                 /* battery reading for the icon */
    track.hz = AUDIO_RATE;
    browser_root();                 /* "Connect to PC" first: external power is on */
    browser_move(1);
    save(outdir, "browser");

    browser_enter();                /* Field Recordings */
    browser_move(1);
    save(outdir, "folder");

    int position, total = browser_file_count(sel, &position);
    playback_open(&entries[sel]);
    track.hz = AUDIO_RATE;          /* as if decoding had started */
    np_draw(position, total, entries[sel].name);
    save(outdir, "playing");
    volume = 9;
    np_show_volume();
    save(outdir, "volume");

    usb_screen();                   /* saves from inside usb_msc_run() */
    return 0;
}
