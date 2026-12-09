/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Track title, artist and cover art from the ID3v2 tag (meta.c). */
#ifndef YP3_META_H
#define YP3_META_H
#include <stdint.h>
#include "fat.h"

#define META_TEXT_MAX 64

struct track_meta {
    char title[META_TEXT_MAX];      /* "" if absent; ASCII (accents folded) */
    char artist[META_TEXT_MAX];
    uint32_t art_off, art_len;      /* JPEG in the file; art_len 0 = none */
    uint32_t audio_off;             /* first byte after the tag */
};

/* Reads the tag at the start of f (from offset 0). Returns 0, also when
 * there is no tag; negative on a read error. */
int meta_read(struct fat_file *f, struct track_meta *m);

/* Decodes the cover (baseline JPEG) into the w x h box at x, y: centred,
 * cropped if larger, background-filled if smaller. work: >= 3100 bytes,
 * word-aligned. Returns 0 if drawn. */
int meta_draw_art(struct fat_file *f, const struct track_meta *m, uint32_t x, uint32_t y,
                  uint32_t w, uint32_t h, uint16_t bg, void *work, uint32_t work_len);
#endif
