/* YP3 MP3 player: SD card file browser and playback.
 *
 * Browser: Up/Down move, Centre or Right open a folder or play a file,
 *          Left goes up a folder.
 * Playing: Centre pauses/resumes, hold Centre stops (back to the list),
 *          Right next track, Left previous (or restart after 3 s),
 *          Up/Down volume. Tracks continue through the folder.
 */
#include <stdint.h>
#include <string.h>
#include "hw.h"
#include "keys.h"
#include "audio.h"
#include "fat.h"
#include "config.h"
#include "power.h"
#include "usb.h"
#include "../sd/sd.h"
#include "../hello/lcd.h"
#include "../third_party/minimp3/minimp3.h"

struct sd_card sd_card;

/* ---- colours and text helpers ---------------------------------------- */
/* All but ERR come from player.cfg (config.c holds the defaults). */
#define BG     cfg.background
#define FG     cfg.text
#define DIM    cfg.dim
#define HI     cfg.accent
#define SEL_BG cfg.highlight
#define BAR    cfg.bar
#define HEAD   cfg.header
static const uint16_t ERR = 0xf800;

static void put_hex(char *s, uint32_t v)
{
    for (int i = 7; i >= 0; --i, v >>= 4)
        s[i] = "0123456789abcdef"[v & 15u];
    s[8] = 0;
}

static char *put_uint(char *s, uint32_t v)
{
    char tmp[10];
    int n = 0;
    do { tmp[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n)
        *s++ = tmp[--n];
    *s = 0;
    return s;
}

/* Text clipped to max characters, padded with spaces to max */
static void text_fit(uint32_t x, uint32_t y, const char *s, unsigned max, uint16_t fg, uint16_t bg)
{
    char line[24];
    unsigned i = 0;
    if (max > 23)
        max = 23;
    for (; i < max && s[i]; ++i)
        line[i] = s[i];
    for (; i < max; ++i)
        line[i] = ' ';
    line[max] = 0;
    text(x, y, line, 1, fg, bg);
}

static void message(const char *title, const char *detail, uint32_t code)
{
    char hex[9];
    fill(0, 0, W, H, BG);
    text(4, 40, title, 1, ERR, BG);
    text_fit(4, 56, detail, 20, FG, BG);
    put_hex(hex, code);
    text(4, 72, hex, 1, FG, BG);
}

/* ---- faults: show where on the panel, since USB is gone ---------------- */
void fault_report(uint32_t *frame)
{
    char hex[9];
    static const char *const names[] = {"CFSR", "HFSR", "PC", "LR", "BFAR"};
    uint32_t vals[5] = {REG(0xE000ED28), REG(0xE000ED2C), frame[6], frame[5], REG(0xE000ED38)};
    lcd_err = 0;
    fill(0, 0, W, H, ERR);
    text(4, 4, "FAULT", 2, FG, ERR);
    for (int i = 0; i < 5; ++i) {
        put_hex(hex, vals[i]);
        text(4, 30 + 12 * (uint32_t)i, names[i], 1, FG, ERR);
        text(40, 30 + 12 * (uint32_t)i, hex, 1, FG, ERR);
    }
    for (;;)
        ;
}

__attribute__((naked)) void fault_entry(void)
{
    __asm volatile("tst lr, #4\n ite eq\n mrseq r0, msp\n mrsne r0, psp\n b fault_report");
}

static void default_handler(void) { }

static void (*vectors[128])(void) __attribute__((aligned(512)));

/* ---- player engine ----------------------------------------------------- */
#define MAX_ENTRIES 256
static struct fat_entry entries[MAX_ENTRIES];
static int n_entries;

static mp3dec_t dec;
static struct fat_file file;
static uint8_t inbuf[16384] __attribute__((aligned(4)));
static uint32_t in_len, in_pos;
static int file_eof, track_done;
static int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
static int16_t out[4096 * 2];       /* resampled frames */
static uint32_t rs_phase, rs_step;  /* 16.16 */
static int16_t rs_last[2];
static uint32_t track_hz, track_samples, track_kbps, track_ch;

/* Volume 0..16: 16 = -8 dB (Rockbox's cap), 2 dB a step, 0 = mute. Q15 gains. */
static const uint16_t gains[16] = {13045, 10362, 8231, 6538, 5193, 4125, 3277, 2603,
                                   2068, 1642, 1305, 1036, 823, 654, 519, 413};
static int volume = 5;              /* -30 dB: quiet first listen */

static int16_t scale(int32_t s, int32_t g)
{
    return (int16_t)((s * g) >> 15);
}

static int open_track(const struct fat_entry *e)
{
    uint8_t hdr[10];
    fat_open(&file, e->cluster, e->size);
    if (fat_read(&file, hdr, 10) == 10 && !memcmp(hdr, "ID3", 3)) {
        uint32_t sz = (uint32_t)(hdr[6] & 0x7f) << 21 | (hdr[7] & 0x7f) << 14 |
                      (hdr[8] & 0x7f) << 7 | (hdr[9] & 0x7f);
        fat_seek(&file, 10u + sz + ((hdr[5] & 0x10) ? 10u : 0u));
    } else {
        fat_seek(&file, 0);
    }
    mp3dec_init(&dec);
    in_len = in_pos = 0;
    file_eof = 0;
    track_done = 0;
    rs_phase = 0;
    rs_last[0] = rs_last[1] = 0;
    track_hz = track_samples = track_kbps = track_ch = 0;
    return 0;
}

static int refill(void)
{
    if (in_pos) {
        memmove(inbuf, inbuf + in_pos, in_len - in_pos);
        in_len -= in_pos;
        in_pos = 0;
    }
    if (!file_eof && in_len < sizeof inbuf) {
        int n = fat_read(&file, inbuf + in_len, sizeof inbuf - in_len);
        if (n < 0)
            return n;
        if (n == 0)
            file_eof = 1;
        in_len += (uint32_t)n;
    }
    return 0;
}

/* Decode one frame into the ring. 1 = ok, 0 = track ended, <0 error. */
static int decode_frame(void)
{
    mp3dec_frame_info_t info;
    for (int tries = 0; tries < 4; ++tries) {
        if (in_len - in_pos < 2048 && !file_eof) {
            int rc = refill();
            if (rc)
                return rc;
        }
        if (in_len == in_pos)
            return 0;
        int samples = mp3dec_decode_frame(&dec, inbuf + in_pos, (int)(in_len - in_pos), pcm, &info);
        if (!info.frame_bytes) {
            if (file_eof)
                return 0;
            in_pos = in_len;        /* nothing decodable in the buffer: drop it */
            continue;
        }
        in_pos += (uint32_t)info.frame_bytes;
        if (!samples)
            continue;               /* skipped data (tags, junk) */
        if ((uint32_t)info.hz != track_hz) {
            track_hz = (uint32_t)info.hz;
            rs_step = (track_hz << 16) / AUDIO_RATE;    /* hz <= 48000: fits 32 bits */
        }
        track_ch = (uint32_t)info.channels;
        track_kbps = (uint32_t)info.bitrate_kbps;
        track_samples += (uint32_t)samples;
        int32_t g = volume ? gains[16 - volume] : 0;
        uint32_t n = 0;
        if (track_hz == AUDIO_RATE) {
            for (int i = 0; i < samples; ++i, ++n) {
                int16_t l = pcm[i * info.channels], r = pcm[i * info.channels + info.channels - 1];
                out[2 * n] = scale(l, g);
                out[2 * n + 1] = scale(r, g);
            }
        } else {                    /* linear interpolation to 44.1 kHz */
            while ((rs_phase >> 16) < (uint32_t)samples && n < 4096u) {
                uint32_t i = rs_phase >> 16, f = rs_phase & 0xffffu;
                for (int c = 0; c < 2; ++c) {
                    int ch = c < info.channels ? c : 0;
                    int32_t a = i ? pcm[(i - 1) * info.channels + ch] : rs_last[c];
                    int32_t b = pcm[i * info.channels + ch];
                    out[2 * n + c] = scale(a + (((b - a) * (int32_t)f) >> 16), g);
                }
                ++n;
                rs_phase += rs_step;
            }
            rs_phase -= (uint32_t)samples << 16;
            for (int c = 0; c < 2; ++c)
                rs_last[c] = pcm[(samples - 1) * info.channels + (c < info.channels ? c : 0)];
        }
        audio_write(out, n);
        return 1;
    }
    return 1;
}

/* ---- UI ---------------------------------------------------------------- */
#define ROWS 14
#define ROW_H 10
#define LIST_Y 14
enum { VIEW_LIST, VIEW_PLAY };
static int view = VIEW_LIST;
static uint32_t dir_stack[8];
static int dir_depth;
static char dir_name[8][FAT_NAME_MAX];
static int sel, top;
static int cur = -1;                /* index into entries of the playing track */
static int paused;
static uint32_t shown_secs = 0xffffffffu;
static int audio_ok;

/* ---- status bar: clock and battery, right of the header ------------- */
#define STATUS_X 70                 /* header text stops before this */
static int batt_mv, batt_power = -1;
static uint32_t batt_next;
static int shown_min = -1, shown_pct = -1, shown_power = -1;

static void draw_statusbar(void)
{
    struct clock_time t;
    char c[8] = "--:--", *p = c;
    clock_read(&t);
    if (t.year >= 2025) {           /* never set reads 2000 */
        unsigned h = t.hour;
        if (!cfg.clock_24h)
            h = h % 12u ? h % 12u : 12u;
        if (h >= 10 || cfg.clock_24h)
            *p++ = (char)('0' + h / 10u);
        *p++ = (char)('0' + h % 10u);
        *p++ = ':';
        *p++ = (char)('0' + t.min / 10u);
        *p++ = (char)('0' + t.min % 10u);
        *p = 0;
    }
    shown_min = t.year >= 2025 ? t.hour * 60 + t.min : -2;
    int pct = batt_mv ? battery_percent(batt_mv, batt_power) : -1;
    shown_pct = pct;
    shown_power = batt_power;

    const uint32_t bx = W - 18, by = 2;     /* battery: 14x8 body, 2x4 nub */
    fill(STATUS_X, 0, W - STATUS_X, 12, HEAD);
    text(bx - 9 - text_width(c, 1), 2, c, 1, FG, HEAD);
    if (batt_power > 0)
        text(bx - 7, 2, "+", 1, BAR, HEAD);
    fill(bx, by, 14, 1, FG);
    fill(bx, by + 7, 14, 1, FG);
    fill(bx, by, 1, 8, FG);
    fill(bx + 13, by, 1, 8, FG);
    fill(bx + 14, by + 2, 2, 4, FG);
    if (pct >= 0) {
        uint32_t w = (uint32_t)(pct * 12 + 50) / 100;
        uint16_t col = pct > 30 ? BAR : pct > 10 ? HI : ERR;
        if (w)
            fill(bx + 1, by + 1, w, 6, col);
    }
}

/* Battery every 30 s (a reading takes ~22 ms), clock each minute. */
static void status_poll(int force)
{
    uint32_t t = now_us();
    if (force || (int32_t)(t - batt_next) >= 0) {
        batt_next = t + 30000000u;
        int mv = battery_mv();
        int pw = external_power();
        if (mv) /* smooth: playback load makes single readings jumpy */
            batt_mv = batt_mv && pw == batt_power ? (batt_mv * 3 + mv) / 4 : mv;
        batt_power = pw;
    }
    struct clock_time c;
    clock_read(&c);
    int m = c.year >= 2025 ? c.hour * 60 + c.min : -2;
    int pct = batt_mv ? battery_percent(batt_mv, batt_power) : -1;
    if (force || m != shown_min || pct != shown_pct || batt_power != shown_power)
        draw_statusbar();
}

static void draw_row(int i)
{
    int r = i - top;
    if (r < 0 || r >= ROWS)
        return;
    uint32_t y = LIST_Y + (uint32_t)r * ROW_H;
    uint16_t bg = i == sel ? SEL_BG : BG;
    fill(0, y, W, ROW_H, bg);
    if (i >= n_entries)
        return;
    char name[24];
    unsigned k = 0;
    if (entries[i].is_dir == 1)
        name[k++] = '>';
    for (unsigned j = 0; k < 21 && entries[i].name[j]; ++j)
        name[k++] = entries[i].name[j];
    name[k] = 0;
    text(2, y + 1, name, 1, entries[i].is_dir == 2 ? BAR : entries[i].is_dir ? HI : FG, bg);
}

static void draw_list(void)
{
    fill(0, 0, W, LIST_Y - 2, HEAD);
    text_fit(2, 2, dir_depth ? dir_name[dir_depth] : cfg.name[0] ? cfg.name : "SD card",
             (STATUS_X - 4) / 6, HI, HEAD);
    draw_statusbar();
    fill(0, LIST_Y - 2, W, 2, BG);
    if (!n_entries) {
        fill(0, LIST_Y, W, H - LIST_Y, BG);
        text(4, 60, "No MP3s here", 1, DIM, BG);
        return;
    }
    for (int i = top; i < top + ROWS; ++i)
        draw_row(i);
    fill(0, LIST_Y + ROWS * ROW_H, W, H - LIST_Y - ROWS * ROW_H, BG);
}

static void move_sel(int d)
{
    int old = sel;
    if (!n_entries)
        return;
    sel = (sel + d + n_entries) % n_entries;
    if (sel < top || sel >= top + ROWS) {
        top = sel < top ? sel : sel - ROWS + 1;
        if (old == 0 && sel == n_entries - 1)
            top = n_entries > ROWS ? n_entries - ROWS : 0;
        draw_list();
    } else {
        draw_row(old);
        draw_row(sel);
    }
}

static void load_dir(uint32_t cluster)
{
    fill(0, LIST_Y, W, H - LIST_Y, BG);
    text(4, 60, "Reading...", 1, DIM, BG);
    /* At the top level, with a USB cable in, the first entry is "Connect
     * to PC" (is_dir 2): the card as a USB drive. */
    int usb = !dir_depth && external_power();
    n_entries = fat_list(cluster, entries + usb, MAX_ENTRIES - usb, ".mp3");
    if (n_entries >= 0 && usb) {
        memset(&entries[0], 0, sizeof entries[0]);
        strcpy(entries[0].name, "Connect to PC");
        entries[0].is_dir = 2;
        ++n_entries;
    }
    if (n_entries < 0) {
        message("SD read failed", "", (uint32_t)n_entries);
        n_entries = 0;
        return;
    }
    sel = top = 0;
    draw_list();
}

static void draw_time(void)
{
    uint32_t secs = track_hz ? audio_played() / AUDIO_RATE : 0;
    if (secs == shown_secs)
        return;
    shown_secs = secs;
    char t[12], *p = put_uint(t, secs / 60u);
    *p++ = ':';
    *p++ = (char)('0' + secs % 60u / 10u);
    *p++ = (char)('0' + secs % 10u);
    *p = 0;
    fill(0, 84, W, 16, BG);
    text((W - text_width(t, 2)) / 2, 84, t, 2, FG, BG);
}

static void draw_volume(void)
{
    fill(0, 120, W, 10, BG);
    text(4, 121, "Vol", 1, DIM, BG);
    fill(26, 122, 96, 6, 0x2104);
    fill(26, 122, (uint32_t)volume * 6u, 6, BAR);
}

static void draw_status(void)
{
    fill(0, 104, W, 10, BG);
    const char *s = paused ? "Paused" : "Playing";
    text((W - text_width(s, 1)) / 2, 104, s, 1, paused ? HI : BAR, BG);
}

static void draw_player(void)
{
    char line[24], *p;
    fill(0, 0, W, H, BG);
    fill(0, 0, W, 12, HEAD);
    /* position in folder: count files only */
    int idx = 0, total = 0;
    for (int i = 0; i < n_entries; ++i)
        if (!entries[i].is_dir) {
            ++total;
            if (i <= cur)
                ++idx;
        }
    p = put_uint(line, (uint32_t)idx);
    *p++ = '/';
    put_uint(p, (uint32_t)total);
    text(2, 2, line, 1, HI, HEAD);
    draw_statusbar();
    const char *n = entries[cur].name;
    for (int l = 0; l < 5 && *n; ++l, n += strlen(n) > 21 ? 21 : strlen(n))
        text_fit(2, 18 + 10 * (uint32_t)l, n, 21, FG, BG);
    shown_secs = 0xffffffffu;
    draw_time();
    draw_status();
    draw_volume();
    text(2, 146, "OK pause  < > skip", 1, DIM, BG);
}

static void start_track(int i)
{
    audio_flush();
    cur = i;
    paused = 0;
    audio_pause(0);
    open_track(&entries[i]);
    view = VIEW_PLAY;
    draw_player();
    audio_reset_played();       /* elapsed time restarts per track */
    audio_amp(1);
}

static int next_file(int from, int dir)
{
    for (int i = from + dir; i >= 0 && i < n_entries; i += dir)
        if (!entries[i].is_dir)
            return i;
    return -1;
}

static void stop_playback(void)
{
    audio_flush();
    audio_amp(0);
    view = VIEW_LIST;
    if (cur >= 0) {
        sel = cur;
        if (sel < top || sel >= top + ROWS)
            top = sel > ROWS / 2 ? sel - ROWS / 2 : 0;
    }
    cur = -1;
    draw_list();
}

/* ---- USB drive -------------------------------------------------------- */
static uint32_t usb_prev_keys;
static uint32_t usb_shown_r = 0xffffffffu, usb_shown_w, usb_shown_conn;

/* Sectors as "512 KB", "1.5 MB" or "2.0 GB" (1024-based, one decimal). */
static char *put_size(char *p, uint32_t sectors)
{
    static const char *const unit[] = {" KB", " MB", " GB"};
    uint32_t v = sectors / 2u, frac = 0;        /* KB */
    int u = 0;
    while (v >= 1024u && u < 2) {
        frac = (v % 1024u) * 10u / 1024u;
        v /= 1024u;
        ++u;
    }
    p = put_uint(p, v);
    if (u) {
        *p++ = '.';
        *p++ = (char)('0' + frac);
    }
    strcpy(p, unit[u]);
    return p + 3;
}

static void usb_draw_counts(void)
{
    char line[24];
    if (usb_stats.read == usb_shown_r && usb_stats.written == usb_shown_w)
        return;
    usb_shown_r = usb_stats.read;
    usb_shown_w = usb_stats.written;
    fill(0, 96, W, 22, BG);
    strcpy(put_size(line, usb_stats.read), " read");
    text(4, 96, line, 1, DIM, BG);
    strcpy(put_size(line, usb_stats.written), " written");
    text(4, 108, line, 1, DIM, BG);
}

/* Polled ~10 times a second by usb_msc_run(): Left leaves, as does
 * pulling the cable. */
static int usb_keep_going(void)
{
    uint32_t k = keys_read();
    int left = (k & K_LEFT) && !(usb_prev_keys & K_LEFT);
    usb_prev_keys = k;
    usb_draw_counts();
    if (usb_stats.configured != usb_shown_conn) {
        usb_shown_conn = usb_stats.configured;
        fill(0, 60, W, 10, BG);
        text(4, 60, usb_shown_conn ? "Connected" : "Waiting for PC...", 1,
             usb_shown_conn ? BAR : DIM, BG);
    }
    return !left && external_power();
}

static void usb_mode(void)
{
    audio_flush();
    audio_amp(0);
    fill(0, 0, W, H, BG);
    fill(0, 0, W, 12, HEAD);
    text(2, 2, "USB drive", 1, HI, HEAD);
    draw_statusbar();
    text(4, 30, "The SD card is now", 1, FG, BG);
    text(4, 40, "a drive on the PC.", 1, FG, BG);
    text(4, 60, "Waiting for PC...", 1, DIM, BG);
    text(4, 130, "Eject it on the PC,", 1, DIM, BG);
    text(4, 140, "or press < to leave.", 1, DIM, BG);
    usb_prev_keys = keys_read();
    usb_shown_r = 0xffffffffu;
    usb_shown_conn = 0;
    usb_draw_counts();
    usb_msc_run(usb_keep_going);
    fill(0, 0, W, H, BG);
    text(4, 60, "Reading card...", 1, FG, BG);
    int rc = fat_mount();
    if (rc) {
        message("Card not FAT32", "", (uint32_t)rc);
        delay_us(3000000);
    }
    dir_depth = 0;
    load_dir(dir_stack[0] = fat_root());
}

static void open_selected(void)
{
    if (!n_entries)
        return;
    struct fat_entry *e = &entries[sel];
    if (e->is_dir == 2) {
        usb_mode();
    } else if (e->is_dir) {
        if (dir_depth + 1 >= 8)
            return;
        dir_stack[++dir_depth] = e->cluster ? e->cluster : fat_root();
        memcpy(dir_name[dir_depth], e->name, FAT_NAME_MAX);
        load_dir(dir_stack[dir_depth]);
    } else if (audio_ok) {
        start_track(sel);
    }
}

/* Centred line, at scale 2 when it fits, else scale 1 cut to the width. */
static uint32_t centred(uint32_t y, const char *s, int big, uint16_t fg, uint16_t bg)
{
    uint32_t sc = big && text_width(s, 2) <= W - 4 ? 2 : 1;
    if (sc == 1 && text_width(s, 1) > W - 4) {
        text_fit(2, y, s, 21, fg, bg);
        return y + 10;
    }
    text((W - text_width(s, sc)) / 2, y, s, sc, fg, bg);
    return y + 8 * sc + 4;
}

static void splash(int cfg_rc)
{
    fill(0, 0, W, H, cfg.splash_bg);
    uint32_t y = 56;
    if (cfg.title[0])
        y = centred(y, cfg.title, !cfg.name[0], cfg.splash_text, cfg.splash_bg) + 4;
    if (cfg.name[0])
        y = centred(y, cfg.name, 1, cfg.splash_name, cfg.splash_bg) + 4;
    if (cfg.greeting[0])
        centred(y, cfg.greeting, 0, cfg.splash_text, cfg.splash_bg);
    if (cfg_rc < 0) {
        char m[24] = "player.cfg line ";
        put_uint(m + strlen(m), (uint32_t)-cfg_rc);
        centred(H - 14, m, 0, ERR, cfg.splash_bg);
    }
    delay_us(cfg_rc < 0 && cfg.splash_ms < 3000 ? 3000000u : cfg.splash_ms * 1000u);
}

static void player(void)
{
    lcd_init();
    fill(0, 0, W, H, BG);
    backlight(60);
    text(4, 60, "Starting...", 1, FG, BG);
    keys_init();
    int rc = sd_init(&sd_card);
    if (rc) {
        message("No SD card", "insert card, RESET", (uint32_t)rc);
        for (;;)
            ;
    }
    rc = fat_mount();
    if (rc) {
        message("Card not FAT32", "", (uint32_t)rc);
        for (;;)
            ;
    }
    /* yp3.py leaves the PC's local time in the mailbox ("TIME"). */
    volatile uint32_t *mb = (volatile uint32_t *)0x83c000u;
    if (mb[0] == 0x454d4954u) {
        struct clock_time ct = {.year = (uint16_t)mb[1], .month = (uint8_t)mb[2],
                                .day = (uint8_t)mb[3], .hour = (uint8_t)mb[4],
                                .min = (uint8_t)mb[5], .sec = (uint8_t)mb[6],
                                .wday = (uint8_t)mb[7]};
        clock_write(&ct);
        mb[0] = 0;
    }
    int cfg_rc = config_load(entries, MAX_ENTRIES);
    volume = cfg.volume;
    backlight(cfg.backlight);
    splash(cfg_rc);
    rc = audio_init();
    audio_ok = !rc;
    if (rc) {
        message("Audio init failed", "browsing only", (uint32_t)rc);
        delay_us(2000000);
    }
    status_poll(1);                 /* first battery reading before the list */
    dir_stack[0] = fat_root();
    load_dir(dir_stack[0]);

    uint32_t prev = 0, held_since = 0, repeat_at = 0;
    int centre_long = 0;
    for (;;) {
        if (view == VIEW_PLAY && !paused) {
            for (int k = 0; k < 3 && !track_done && audio_space() >= 4096u; ++k) {
                if (decode_frame() <= 0) {
                    /* End of file (or a read error): pad with silence so the
                     * last partial chunk plays, then move on once drained. */
                    static const int16_t zeros[2 * 1024];
                    audio_write(zeros, 1024);
                    audio_write(zeros, 1024);
                    track_done = 1;
                }
            }
            audio_kick();
            if (track_done && audio_queued() < 1024u) {
                int nx = next_file(cur, 1);
                if (nx < 0)
                    stop_playback();
                else
                    start_track(nx);
            }
            if (view == VIEW_PLAY)
                draw_time();
        }

        status_poll(0);
        uint32_t k = keys_read(), t = now_us();
        uint32_t down = k & ~prev, up = prev & ~k;
        if (k != prev)
            held_since = t, repeat_at = t + 400000u;
        int rep = 0;
        if ((k & (K_UP | K_DOWN)) && k == prev && (int32_t)(t - repeat_at) >= 0) {
            rep = 1;
            repeat_at = t + 120000u;
        }
        if (view == VIEW_LIST) {
            if ((down | (rep ? k : 0)) & K_UP)
                move_sel(-1);
            if ((down | (rep ? k : 0)) & K_DOWN)
                move_sel(1);
            if (down & (K_RIGHT | K_CENTRE)) {
                open_selected();
                /* The press that opened the track is still held: ignore
                 * Centre until it is released, so its release (or a long
                 * hold) is not taken as pause or stop. */
                if (k & K_CENTRE)
                    centre_long = 1;
            }
            if ((down & K_LEFT) && dir_depth) {
                --dir_depth;
                load_dir(dir_stack[dir_depth]);
            }
        } else {
            if ((k & K_CENTRE) && !centre_long && t - held_since > 700000u) {
                centre_long = 1;
                stop_playback();
            } else if ((up & K_CENTRE) && !centre_long) {
                paused = !paused;
                audio_pause(paused);
                audio_amp(!paused);
                draw_status();
            }
            if ((down | (rep ? k : 0)) & K_UP && volume < 16) {
                ++volume;
                draw_volume();
            }
            if ((down | (rep ? k : 0)) & K_DOWN && volume > 0) {
                --volume;
                draw_volume();
            }
            if (down & K_RIGHT) {
                int nx = next_file(cur, 1);
                if (nx >= 0)
                    start_track(nx);
            }
            if (down & K_LEFT) {
                int pv = next_file(cur, -1);
                if (audio_played() > 3u * AUDIO_RATE || pv < 0)
                    start_track(cur);
                else
                    start_track(pv);
            }
        }
        if (!(k & K_CENTRE))
            centre_long = 0;
        prev = k;
    }
}

/* ---- entries ------------------------------------------------------------ */
extern uint32_t __bss_start[], __bss_end[];

static void zero_bss(void)
{
    for (uint32_t *p = __bss_start; p < __bss_end; ++p)
        *p = 0;
}

void run_main(void)
{
    zero_bss();
    for (int i = 0; i < 128; ++i)
        vectors[i] = default_handler;
    for (int i = 3; i <= 6; ++i)
        vectors[i] = fault_entry;
    vectors[16 + 62] = audio_dma_irq;
    for (int i = 0; i < 8; ++i) {
        REG(0xE000E180u + 4u * i) = 0xffffffffu;    /* NVIC: all off */
        REG(0xE000E280u + 4u * i) = 0xffffffffu;    /* and not pending */
    }
    REG(0xE000E010u) = 0;                           /* SysTick off */
    REG(0xE000ED24u) |= 7u << 16;                   /* usage, bus, mem faults on */
    REG(0xE000ED08u) = (uint32_t)(uintptr_t)vectors; /* VTOR */
    __asm volatile("dsb\n isb\n cpsie i" ::: "memory");
    player();
}

/* Test ops for the host (./yp3 player-test): ARGS {op, a0, a1}, output
 * records at OUT. Runs inside the ROM's USB handler, so no interrupts. */
#define ARGS 0x83c000u
#define OUT  0x83c100u
#define OUT_END 0x840000u

void test_main(uint32_t desc)
{
    volatile uint32_t *a = (volatile uint32_t *)(uintptr_t)ARGS;
    volatile uint32_t *w = (volatile uint32_t *)(uintptr_t)(desc + 8u);
    uint32_t op = a[0], a0 = a[1], a1 = a[2], t0 = now_us();
    int32_t rc = 0;
    uint32_t r[12];
    memset(r, 0, sizeof r);
    zero_bss();
    REG(0xE000ED88u) |= 0xfu << 20;                 /* FPU on */
    if (op == 1u || op == 3u) {                     /* SD + FAT */
        rc = sd_init(&sd_card);
        if (!rc)
            rc = fat_mount();
    }
    if (!rc && op == 1u) {                          /* list a folder */
        int n = fat_list(a0 ? a0 : fat_root(), entries, MAX_ENTRIES, a1 ? ".mp3" : 0);
        if (n < 0) {
            rc = n;
        } else {
            uint8_t *o = (uint8_t *)(uintptr_t)OUT;
            int fit = (int)((OUT_END - OUT) / sizeof entries[0]);
            r[0] = (uint32_t)n;
            r[1] = fat_root();
            r[2] = sizeof entries[0];
            for (int i = 0; i < n && i < fit; ++i)
                memcpy(o + i * sizeof entries[0], &entries[i], sizeof entries[0]);
        }
    } else if (op == 2u) {                          /* 1 s, 440 Hz, -30 dB, blocking */
        rc = audio_init();
        if (!rc) {
            int16_t *tone = out;    /* 2205 frames (fits out[]), 50 ms = 22 whole cycles */
            _Static_assert(sizeof out >= 2205 * 4, "tone fits out[]");
            float c = 1.0f, s = 0.0f, dc = 0.99950146f, ds = 0.03134493f; /* 2*pi*440/44100 */
            for (int i = 0; i < 2205; ++i) {
                int16_t v = (int16_t)(s * 1036.0f);  /* -30 dBFS */
                tone[2 * i] = tone[2 * i + 1] = v;
                float nc = c * dc - s * ds;
                s = s * dc + c * ds;
                c = nc;
            }
            audio_amp(1);
            for (int k = 0; k < 20 && rc >= 0; ++k)
                rc = audio_play_blocking(tone, 2205);
            audio_amp(0);
            r[0] = (uint32_t)rc;
            rc = rc < 0 ? rc : 0;
        }
    } else if (op == 3u && !rc) {                   /* decode a0 = cluster, a1 = size: 200 frames */
        struct fat_entry e;
        memset(&e, 0, sizeof e);
        e.cluster = a0;
        e.size = a1;
        open_track(&e);
        uint32_t frames = 0, worst = 0, sum = 0;
        for (; frames < 200; ++frames) {
            uint32_t f0 = now_us();
            int d = decode_frame();
            uint32_t dt = now_us() - f0;
            if (d <= 0) {
                if (d < 0)
                    rc = d;
                break;
            }
            sum += dt;
            if (dt > worst)
                worst = dt;
            audio_drop_all();
        }
        r[0] = frames;
        r[1] = track_hz;
        r[2] = track_ch;
        r[3] = track_kbps;
        r[4] = sum;
        r[5] = worst;
        r[6] = track_samples;
    }
    w[0] = 0x59414c50u;     /* "PLAY" */
    w[1] = op;
    w[2] = (uint32_t)rc;
    w[3] = now_us() - t0;
    for (int i = 0; i < 12; ++i)
        w[4 + i] = r[i];
}
