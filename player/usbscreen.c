/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "audio.h"
#include "browser.h"
#include "fmt.h"
#include "hw.h"
#include "keys.h"
#include "power.h"
#include "ui.h"
#include "usb.h"
#include "usbscreen.h"

#define STATE_Y  60u                /* "Waiting for PC..." / "Connected" */
#define COUNTS_Y 96u                /* read and written totals */

static uint32_t prev_keys;
static uint32_t shown_read, shown_written, shown_conn;

static void draw_counts(void)
{
    char line[24];
    if (usb_stats.read == shown_read && usb_stats.written == shown_written)
        return;
    shown_read = usb_stats.read;
    shown_written = usb_stats.written;
    fill(0, COUNTS_Y, W, 2 * LINE_H + 2, BG);
    strcpy(put_size(line, usb_stats.read), " read");
    text(4, COUNTS_Y, line, 1, DIM, BG);
    strcpy(put_size(line, usb_stats.written), " written");
    text(4, COUNTS_Y + 12, line, 1, DIM, BG);
}

/* Polled ~10 times a second by usb_msc_run(): Left leaves, as does
 * pulling the cable. */
static int keep_going(void)
{
    uint32_t k = keys_read();
    int left = (k & K_LEFT) && !(prev_keys & K_LEFT);
    prev_keys = k;
    draw_counts();
    if (usb_stats.configured != shown_conn) {
        shown_conn = usb_stats.configured;
        fill(0, STATE_Y, W, LINE_H, BG);
        text(4, STATE_Y, shown_conn ? "Connected" : "Waiting for PC...", 1,
             shown_conn ? BAR : DIM, BG);
    }
    return !left && external_power();
}

void usb_screen(void)
{
    audio_flush();
    audio_amp(0);
    header("USB drive");
    text(4, 30, "The SD card is now", 1, FG, BG);
    text(4, 40, "a drive on the PC.", 1, FG, BG);
    text(4, STATE_Y, "Waiting for PC...", 1, DIM, BG);
    text(4, 130, "Eject it on the PC,", 1, DIM, BG);
    text(4, 140, "or press < to leave.", 1, DIM, BG);
    prev_keys = keys_read();
    shown_read = 0xffffffffu;
    shown_conn = 0;
    draw_counts();
    usb_msc_run(keep_going);

    /* The PC may have changed anything on the card: read it afresh. */
    fill(0, 0, W, H, BG);
    text(4, 60, "Reading card...", 1, FG, BG);
    int rc = fat_mount();
    if (rc) {
        message("Card not FAT32", "", (uint32_t)rc);
        delay_ms(3000);
    }
    browser_root();
}
