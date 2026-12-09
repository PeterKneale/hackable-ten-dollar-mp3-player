/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "audio.h"
#include "fmt.h"
#include "hw.h"
#include "nowplaying.h"
#include "playback.h"
#include "ui.h"

/* Layout, top to bottom (the panel is 128x160) */
#define ART_X 24u                   /* 80x80 cover, centred */
#define ART_Y 15u
#define ART_W 80u
#define ART_H 80u
#define TITLE_Y  99u
#define ARTIST_Y 109u
#define STATUS_ROW_Y 121u           /* "Playing" left, elapsed time right */
#define STATUS_ROW_SPLIT 64u
#define VOLUME_Y 133u
#define HINT_Y   146u
#define VOLUME_BAR_X 26u
#define VOLUME_STEP_W 6u            /* 16 steps -> 96 pixels */
#define VOLUME_TROUGH RGB565(32, 32, 32)
#define VOLUME_SHOW_US 1500000u

static uint32_t shown_secs = 0xffffffffu;
static uint32_t volume_hide_at;
static int volume_shown;

static void draw_time(void)
{
    uint32_t secs = track.hz ? audio_played() / AUDIO_RATE : 0;
    if (secs == shown_secs)
        return;
    shown_secs = secs;
    char t[12];
    put_mmss(t, secs);
    fill(STATUS_ROW_SPLIT, STATUS_ROW_Y, W - STATUS_ROW_SPLIT, LINE_H, BG);
    text(W - 4 - text_width(t, 1), STATUS_ROW_Y, t, 1, FG, BG);
}

void np_draw_status(int paused)
{
    fill(0, STATUS_ROW_Y, STATUS_ROW_SPLIT, LINE_H, BG);
    text(4, STATUS_ROW_Y, paused ? "Paused" : "Playing", 1, paused ? HI : BAR, BG);
}

void np_show_volume(void)
{
    volume_hide_at = now_us() + VOLUME_SHOW_US;
    volume_shown = 1;
    fill(0, VOLUME_Y - 1, W, LINE_H, BG);
    text(4, VOLUME_Y, "Vol", 1, DIM, BG);
    fill(VOLUME_BAR_X, VOLUME_Y + 1, VOLUME_MAX * VOLUME_STEP_W, 6, VOLUME_TROUGH);
    fill(VOLUME_BAR_X, VOLUME_Y + 1, (uint32_t)volume * VOLUME_STEP_W, 6, BAR);
}

void np_poll(void)
{
    draw_time();
    if (volume_shown && (int32_t)(now_us() - volume_hide_at) >= 0) {
        fill(0, VOLUME_Y - 1, W, LINE_H, BG);
        volume_shown = 0;
    }
}

void np_draw(int position, int total, const char *name)
{
    char line[24], *p = put_uint(line, (uint32_t)position);
    *p++ = '/';
    put_uint(p, (uint32_t)total);
    header(line);
    /* The cover, else a plain box. TJpgDec works in the playback scratch
     * buffer: nothing is decoding yet. */
    uint32_t work_len;
    void *work = playback_scratch(&work_len);
    if (meta_draw_art(&track_file, &track_meta, ART_X, ART_Y, ART_W, ART_H, BG, work, work_len)) {
        fill(ART_X, ART_Y, ART_W, ART_H, HEAD);
        text(ART_X + (ART_W - text_width("No cover", 1)) / 2, ART_Y + ART_H / 2 - 4,
             "No cover", 1, DIM, HEAD);
    }
    fat_seek(&track_file, track_meta.audio_off);
    line_centred(TITLE_Y, track_meta.title[0] ? track_meta.title : name, FG);
    line_centred(ARTIST_Y, track_meta.artist, HI);
    shown_secs = 0xffffffffu;
    draw_time();
    np_draw_status(0);
    volume_shown = 0;
    text(2, HINT_Y, "OK pause  < > skip", 1, DIM, BG);
}
