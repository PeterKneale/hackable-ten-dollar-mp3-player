/* SPDX-License-Identifier: GPL-2.0-or-later */
/* File -> minimp3 -> volume and rate conversion -> audio ring.
 *
 * The codec runs at 44.1 kHz only, so tracks at other rates (32, 48 kHz,
 * the MPEG-2 rates) are resampled by linear interpolation: cheap and good
 * enough for a speaker this size. Mono is copied to both channels.
 */
#include <string.h>
#include "audio.h"
#include "minimp3.h"
#include "playback.h"

#define INBUF_BYTES     16384u      /* file data waiting for the decoder */
#define REFILL_BELOW    2048u       /* > the largest MP3 frame (1441 bytes) */
#define OUT_FRAMES      4096u       /* >= 1152 samples at 32 kHz -> 44.1 kHz */
#define PUMP_FRAMES     3           /* frames decoded per main-loop pass */
#define CHUNK_FRAMES    1024u       /* the ring plays in chunks of this */

struct track_info track;
struct fat_file track_file;
struct track_meta track_meta;
int volume = 5;

static mp3dec_t dec;
static uint8_t inbuf[INBUF_BYTES] __attribute__((aligned(4)));
static uint32_t in_len, in_pos;
static int file_eof, track_done;
static int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
static int16_t out[OUT_FRAMES * 2];
static uint32_t rs_phase, rs_step;  /* source position per output frame, 16.16 */
static int16_t rs_last[2];          /* last source frame of the previous call */

/* Q15 gains for volume 16 down to 1: -8 dB (Rockbox's cap) in 2 dB steps. */
static const uint16_t gains[VOLUME_MAX] = {13045, 10362, 8231, 6538, 5193, 4125, 3277, 2603,
                                           2068, 1642, 1305, 1036, 823, 654, 519, 413};

static int16_t scale(int32_t s, int32_t g)
{
    return (int16_t)((s * g) >> 15);
}

void playback_open(const struct fat_entry *e)
{
    fat_open(&track_file, e->cluster, e->size);
    meta_read(&track_file, &track_meta);        /* also finds where the audio starts */
    fat_seek(&track_file, track_meta.audio_off);
    mp3dec_init(&dec);
    in_len = in_pos = 0;
    file_eof = track_done = 0;
    rs_phase = 0;
    rs_last[0] = rs_last[1] = 0;
    memset(&track, 0, sizeof track);
}

static int refill(void)
{
    if (in_pos) {
        memmove(inbuf, inbuf + in_pos, in_len - in_pos);
        in_len -= in_pos;
        in_pos = 0;
    }
    if (!file_eof && in_len < sizeof inbuf) {
        int n = fat_read(&track_file, inbuf + in_len, sizeof inbuf - in_len);
        if (n < 0)
            return n;
        if (n == 0)
            file_eof = 1;
        in_len += (uint32_t)n;
    }
    return 0;
}

/* pcm (samples frames at track.hz) -> out at AUDIO_RATE. Returns frames. */
static uint32_t convert(int samples, int ch)
{
    int32_t g = volume ? gains[VOLUME_MAX - volume] : 0;
    uint32_t n = 0;
    if (track.hz == AUDIO_RATE) {
        for (int i = 0; i < samples; ++i, ++n) {
            out[2 * n] = scale(pcm[i * ch], g);
            out[2 * n + 1] = scale(pcm[i * ch + ch - 1], g);
        }
        return n;
    }
    while ((rs_phase >> 16) < (uint32_t)samples && n < OUT_FRAMES) {
        uint32_t i = rs_phase >> 16, f = rs_phase & 0xffffu;
        for (int c = 0; c < 2; ++c) {
            int src = c < ch ? c : 0;
            int32_t a = i ? pcm[(i - 1) * ch + src] : rs_last[c];
            int32_t b = pcm[i * ch + src];
            out[2 * n + c] = scale(a + (int32_t)(((int64_t)(b - a) * f) >> 16), g);
        }
        ++n;
        rs_phase += rs_step;
    }
    rs_phase -= (uint32_t)samples << 16;
    for (int c = 0; c < 2; ++c)
        rs_last[c] = pcm[(samples - 1) * ch + (c < ch ? c : 0)];
    return n;
}

int playback_decode(void)
{
    mp3dec_frame_info_t info;
    for (int tries = 0; tries < 4; ++tries) {
        if (in_len - in_pos < REFILL_BELOW && !file_eof) {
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
        if ((uint32_t)info.hz != track.hz) {
            track.hz = (uint32_t)info.hz;
            rs_step = (track.hz << 16) / AUDIO_RATE;    /* hz <= 48000: fits 32 bits */
        }
        track.channels = (uint32_t)info.channels;
        track.kbps = (uint32_t)info.bitrate_kbps;
        track.samples += (uint32_t)samples;
        audio_write(out, convert(samples, info.channels));
        return 1;
    }
    return 1;
}

int playback_pump(void)
{
    for (int k = 0; k < PUMP_FRAMES && !track_done && audio_space() >= OUT_FRAMES; ++k) {
        if (playback_decode() <= 0) {
            /* End of file (or a read error): pad with silence so the last
             * partial chunk plays, then report the end once drained. */
            static const int16_t zeros[2 * CHUNK_FRAMES];
            audio_write(zeros, CHUNK_FRAMES);
            audio_write(zeros, CHUNK_FRAMES);
            track_done = 1;
        }
    }
    audio_kick();
    return track_done && audio_queued() < CHUNK_FRAMES;
}

int16_t *playback_scratch(uint32_t *bytes)
{
    *bytes = sizeof out;
    return out;
}
