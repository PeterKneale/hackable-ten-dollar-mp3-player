/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Test ops for the host (./yp3 player-test list|tone|decode). The host puts
 * {op, a0, a1} in the mailbox and calls test_main inside the ROM's USB
 * handler, so: no interrupts, and the reply must fit 64 bytes. Larger
 * output goes to TEST_OUT for the host to read back.
 *
 * Reply words: "PLAY", op, rc, microseconds, then 12 op-specific words. */
#include <string.h>
#include "app.h"
#include "audio.h"
#include "browser.h"
#include "hw.h"
#include "playback.h"

enum { OP_LIST = 1, OP_TONE = 2, OP_DECODE = 3 };
#define REPLY_MAGIC 0x59414c50u     /* "PLAY" */
#define CPACR 0xe000ed88u

/* r: n, root cluster, entry size. Entries are copied to TEST_OUT. */
static int op_list(uint32_t cluster, int mp3_only, uint32_t *r)
{
    int n = fat_list(cluster ? cluster : fat_root(), entries, MAX_ENTRIES, mp3_only ? ".mp3" : 0);
    if (n < 0)
        return n;
    uint8_t *o = (uint8_t *)(uintptr_t)TEST_OUT;
    int fit = (int)((TEST_OUT_END - TEST_OUT) / sizeof entries[0]);
    r[0] = (uint32_t)n;
    r[1] = fat_root();
    r[2] = sizeof entries[0];
    for (int i = 0; i < n && i < fit; ++i)
        memcpy(o + i * sizeof entries[0], &entries[i], sizeof entries[0]);
    return 0;
}

/* 1 s of 440 Hz at -30 dBFS, polled. r: last audio_play_blocking result. */
static int op_tone(uint32_t *r)
{
    enum { FRAMES = 2205 };         /* 50 ms = 22 whole cycles, played 20 times */
    int rc = audio_init();
    if (rc)
        return rc;
    uint32_t bytes;
    int16_t *tone = playback_scratch(&bytes);
    if (bytes < FRAMES * 4u)
        return -1;
    /* A rotating unit vector: one multiply-add per sample, no sinf(). */
    float c = 1.0f, s = 0.0f, dc = 0.99950146f, ds = 0.03134493f;     /* 2*pi*440/44100 */
    for (int i = 0; i < FRAMES; ++i) {
        int16_t v = (int16_t)(s * 1036.0f);                          /* -30 dBFS */
        tone[2 * i] = tone[2 * i + 1] = v;
        float nc = c * dc - s * ds;
        s = s * dc + c * ds;
        c = nc;
    }
    audio_amp(1);
    for (int k = 0; k < 20 && rc >= 0; ++k)
        rc = audio_play_blocking(tone, FRAMES);
    audio_amp(0);
    r[0] = (uint32_t)rc;
    return rc < 0 ? rc : 0;
}

/* Decode up to 200 frames of the file at cluster/size, timing each.
 * r: frames, hz, channels, kbps, total us, worst us, samples. */
static int op_decode(uint32_t cluster, uint32_t size, uint32_t *r)
{
    struct fat_entry e;
    int rc = 0;
    memset(&e, 0, sizeof e);
    e.cluster = cluster;
    e.size = size;
    playback_open(&e);
    uint32_t frames = 0, worst = 0, sum = 0;
    for (; frames < 200; ++frames) {
        uint32_t f0 = now_us();
        int d = playback_decode();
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
    r[1] = track.hz;
    r[2] = track.channels;
    r[3] = track.kbps;
    r[4] = sum;
    r[5] = worst;
    r[6] = track.samples;
    return rc;
}

void test_main(uint32_t desc)
{
    volatile uint32_t *a = (volatile uint32_t *)(uintptr_t)MAILBOX;
    volatile uint32_t *w = (volatile uint32_t *)(uintptr_t)(desc + 8u);
    uint32_t op = a[0], a0 = a[1], a1 = a[2], t0 = now_us();
    int32_t rc = 0;
    uint32_t r[12];
    memset(r, 0, sizeof r);
    zero_bss();
    REG(CPACR) |= 0xfu << 20;       /* FPU on: the decoder uses it */
    if (op == OP_LIST || op == OP_DECODE) {
        rc = sd_init(&sd_card);
        if (!rc)
            rc = fat_mount();
    }
    if (rc)
        ;
    else if (op == OP_LIST)
        rc = op_list(a0, (int)a1, r);
    else if (op == OP_TONE)
        rc = op_tone(r);
    else if (op == OP_DECODE)
        rc = op_decode(a0, a1, r);
    w[0] = REPLY_MAGIC;
    w[1] = op;
    w[2] = (uint32_t)rc;
    w[3] = now_us() - t0;
    for (int i = 0; i < 12; ++i)
        w[4 + i] = r[i];
}
