/* SPDX-License-Identifier: GPL-2.0-or-later */
/* YP3 MP3 player: start-up and the main loop.
 *
 * Browser: Up/Down move, Centre or Right open a folder or play a file,
 *          Left goes up a folder.
 * Playing: Centre pauses/resumes, hold Centre stops (back to the list),
 *          Right next track, Left previous (or restart after 3 s),
 *          Up/Down volume. Tracks continue through the folder.
 *
 * Everything is polled from one loop: decode a few frames while the audio
 * ring has room, read the keys (5.5 ms), act on them, repeat. Only the audio
 * DMA uses an interrupt.
 *
 * Modules: browser (the list), nowplaying (the playing screen), playback
 * (file -> decoder -> ring), usbscreen (USB drive), ui (shared drawing),
 * testops (host test entry), fault (crash screen).
 */
#include <stdint.h>
#include <string.h>
#include "app.h"
#include "audio.h"
#include "browser.h"
#include "config.h"
#include "hw.h"
#include "keys.h"
#include "nowplaying.h"
#include "playback.h"
#include "power.h"
#include "ui.h"
#include "usbscreen.h"

#define HOLD_STOP_US     700000u    /* hold Centre this long to stop */
#define REPEAT_DELAY_US  400000u    /* Up/Down auto-repeat */
#define REPEAT_EVERY_US  120000u
#define RESTART_AFTER_S  3u         /* Left restarts the track after this */
#define AUDIO_IRQ        62
#define NVIC_ICER(i)     (0xe000e180u + 4u * (i))
#define NVIC_ICPR(i)     (0xe000e280u + 4u * (i))
#define SYST_CSR         0xe000e010u
#define SCB_SHCSR        0xe000ed24u
#define SCB_VTOR         0xe000ed08u

struct sd_card sd_card;

enum { VIEW_LIST, VIEW_PLAY };
static int view = VIEW_LIST;
static int cur = -1;                /* entry playing */
static int paused;
static int audio_ok;

static void halt(const char *title, const char *detail, int rc)
{
    message(title, detail, (uint32_t)rc);
    for (;;)
        ;
}

/* yp3.py leaves the PC's local time in the mailbox. */
static void clock_from_host(void)
{
    volatile uint32_t *mb = (volatile uint32_t *)(uintptr_t)MAILBOX;
    if (mb[0] != MAILBOX_TIME)
        return;
    struct clock_time ct = {.year = (uint16_t)mb[1], .month = (uint8_t)mb[2],
                            .day = (uint8_t)mb[3], .hour = (uint8_t)mb[4],
                            .min = (uint8_t)mb[5], .sec = (uint8_t)mb[6],
                            .wday = (uint8_t)mb[7]};
    clock_write(&ct);
    mb[0] = 0;
}

static void start_track(int i)
{
    int position, total = browser_file_count(i, &position);
    audio_flush();
    cur = i;
    paused = 0;
    audio_pause(0);
    playback_open(&entries[i]);
    view = VIEW_PLAY;
    np_draw(position, total, entries[i].name);
    audio_reset_played();           /* elapsed time restarts per track */
    audio_amp(1);
}

static void stop_playback(void)
{
    audio_flush();
    audio_amp(0);
    view = VIEW_LIST;
    if (cur >= 0)
        browser_show(cur);
    cur = -1;
    browser_draw();
}

static void open_selected(void)
{
    if (!n_entries)
        return;
    if (entries[sel].is_dir == ENTRY_USB)
        usb_screen();
    else if (entries[sel].is_dir)
        browser_enter();
    else if (audio_ok)
        start_track(sel);
}

/* Backlight after a while without a key: dim to a quarter, then off. */
enum { SCREEN_ON, SCREEN_DIM, SCREEN_OFF };

static int idle_screen(int screen, uint32_t idle_us)
{
    uint32_t idle_s = idle_us / 1000000u;
    if (screen != SCREEN_OFF && cfg.off_after_s && idle_s >= cfg.off_after_s) {
        backlight(0);
        return SCREEN_OFF;
    }
    if (screen == SCREEN_ON && cfg.dim_after_s && idle_s >= cfg.dim_after_s) {
        unsigned d = cfg.backlight / 4u;
        backlight(d < 3u ? 3u : d);
        return SCREEN_DIM;
    }
    return screen;
}

static void player(void)
{
    lcd_init();
    fill(0, 0, W, H, BG);
    backlight(60);
    text(4, 60, "Starting...", 1, FG, BG);
    keys_init();
    int rc = sd_init(&sd_card);
    if (rc)
        halt("No SD card", "insert card, RESET", rc);
    rc = fat_mount();
    if (rc)
        halt("Card not FAT32", "", rc);
    clock_from_host();
    int cfg_rc = config_load(entries, MAX_ENTRIES);     /* the list is free yet */
    volume = cfg.volume;
    backlight(cfg.backlight);
    splash_draw(cfg_rc);
    delay_ms(cfg_rc < 0 && cfg.splash_ms < 3000 ? 3000u : cfg.splash_ms);
    rc = audio_init();
    audio_ok = !rc;
    if (rc) {
        message("Audio init failed", "browsing only", (uint32_t)rc);
        delay_ms(2000);
    }
    status_poll(1);                 /* first battery reading before the list */
    browser_root();

    uint32_t prev = 0, held_since = 0, repeat_at = 0, last_key = now_us();
    int centre_long = 0;            /* this Centre press is used up */
    int screen = SCREEN_ON;
    for (;;) {
        if (view == VIEW_PLAY && !paused && playback_pump()) {
            int nx = browser_next_file(cur, 1);
            if (nx < 0)
                stop_playback();
            else
                start_track(nx);
        }
        if (view == VIEW_PLAY)
            np_poll();
        status_poll(0);

        uint32_t k = keys_read(), t = now_us();
        if (k != prev || (view == VIEW_PLAY && !paused))
            last_key = t;               /* playing counts as activity */
        if (cfg.power_off_min && t - last_key >= cfg.power_off_min * 60000000u) {
            if (external_power())       /* on USB the PMU would restart it */
                last_key = t;           /* check again in power_off minutes */
            else
                power_off();
        }
        if (screen != SCREEN_ON && (k & ~prev)) {
            /* A key wakes the screen and does nothing else: it counts as
             * held from here, so its release and repeats are ignored too. */
            screen = SCREEN_ON;
            backlight(cfg.backlight);
            prev = k;
            held_since = t;
            repeat_at = ~0u;
            centre_long = 1;
            continue;
        }
        screen = idle_screen(screen, t - last_key);
        uint32_t down = k & ~prev, up = prev & ~k;
        if (repeat_at == ~0u && !(k & (K_UP | K_DOWN)))
            repeat_at = 0;
        if (k != prev)
            held_since = t, repeat_at = t + REPEAT_DELAY_US;
        int rep = 0;
        if ((k & (K_UP | K_DOWN)) && k == prev && repeat_at != ~0u && (int32_t)(t - repeat_at) >= 0) {
            rep = 1;
            repeat_at = t + REPEAT_EVERY_US;
        }
        uint32_t step = down | (rep ? k : 0);       /* Up/Down: press or repeat */
        if (view == VIEW_LIST) {
            if (step & K_UP)
                browser_move(-1);
            if (step & K_DOWN)
                browser_move(1);
            if (down & (K_RIGHT | K_CENTRE)) {
                open_selected();
                /* The press that opened the track is still held: ignore
                 * Centre until it is released, so its release (or a long
                 * hold) is not taken as pause or stop. */
                if (k & K_CENTRE)
                    centre_long = 1;
            }
            if (down & K_LEFT)
                browser_up();
        } else {
            if ((k & K_CENTRE) && !centre_long && t - held_since > HOLD_STOP_US) {
                centre_long = 1;
                stop_playback();
            } else if ((up & K_CENTRE) && !centre_long) {
                paused = !paused;
                audio_pause(paused);
                audio_amp(!paused);
                np_draw_status(paused);
            }
            if ((step & K_UP) && volume < VOLUME_MAX) {
                ++volume;
                np_show_volume();
            }
            if ((step & K_DOWN) && volume > 0) {
                --volume;
                np_show_volume();
            }
            if (down & K_RIGHT) {
                int nx = browser_next_file(cur, 1);
                if (nx >= 0)
                    start_track(nx);
            }
            if (down & K_LEFT) {
                int pv = browser_next_file(cur, -1);
                if (audio_played() > RESTART_AFTER_S * AUDIO_RATE || pv < 0)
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

/* ---- entry from start.S ------------------------------------------------- */
extern uint32_t __bss_start[], __bss_end[];

void zero_bss(void)
{
    for (uint32_t *p = __bss_start; p < __bss_end; ++p)
        *p = 0;
}

static void ignore_irq(void) { }
static void (*vectors[128])(void) __attribute__((aligned(512)));

/* Our own vector table (the ROM's points into the ROM), all interrupts off
 * but the audio DMA, faults reported on screen. */
void run_main(void)
{
    zero_bss();
    for (int i = 0; i < 128; ++i)
        vectors[i] = ignore_irq;
    fault_install(vectors);
    vectors[16 + AUDIO_IRQ] = audio_dma_irq;
    for (int i = 0; i < 8; ++i) {
        REG(NVIC_ICER(i)) = 0xffffffffu;            /* disable */
        REG(NVIC_ICPR(i)) = 0xffffffffu;            /* and clear pending */
    }
    REG(SYST_CSR) = 0;                              /* SysTick off */
    REG(SCB_SHCSR) |= 7u << 16;                     /* usage, bus, mem faults on */
    REG(SCB_VTOR) = (uint32_t)(uintptr_t)vectors;
    __asm volatile("dsb\n isb\n cpsie i" ::: "memory");
    player();
}
