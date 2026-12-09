/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The playback engine (playback.c): reads an MP3 file, decodes it with
 * minimp3, converts it to 44.1 kHz stereo at the current volume and keeps
 * the audio ring (audio.c) topped up. No screen code. */
#ifndef YP3_PLAYBACK_H
#define YP3_PLAYBACK_H
#include <stdint.h>
#include "fat.h"
#include "meta.h"

#define VOLUME_MAX 16               /* 2 dB a step: 16 = -8 dB, 0 = mute */

/* What the decoder found in the current track. */
struct track_info {
    uint32_t hz, channels, kbps;    /* of the last frame */
    uint32_t samples;               /* decoded so far, at hz */
};
extern struct track_info track;

/* The open file and its tag. */
extern struct fat_file track_file;
extern struct track_meta track_meta;

/* Volume, 0..VOLUME_MAX, applied to frames decoded from now on. */
extern int volume;

/* Open a track: read its tag, seek to the audio, reset the decoder. */
void playback_open(const struct fat_entry *e);

/* Decode one frame into the ring. 1 = ok, 0 = end of track, <0 read error. */
int playback_decode(void);

/* Call from the main loop while playing: decodes up to 3 frames while the
 * ring has room, then starts the DMA if it is idle. Returns 1 once the track
 * has ended and the ring has drained: time for the next one. */
int playback_pump(void);

/* The resampler's output buffer, free to borrow while nothing is decoding
 * (the cover art decoder and the test tone use it). */
int16_t *playback_scratch(uint32_t *bytes);
#endif
