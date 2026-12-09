/* SPDX-License-Identifier: GPL-2.0-or-later */
/* ID3v2.3/2.4 reader: TIT2, TPE1 and the first JPEG APIC. ID3v2.2 tags
 * and tags with tag-level unsynchronisation are skipped (no metadata). */
#include <string.h>
#include "meta.h"
#include "lcd.h"
#include "tjpgd.h"

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t syncsafe(const uint8_t *p)
{
    return (uint32_t)(p[0] & 0x7f) << 21 | (p[1] & 0x7f) << 14 | (p[2] & 0x7f) << 7 | (p[3] & 0x7f);
}

/* Latin-1 U+00C0..U+00FF folded to ASCII for the 5x7 font. */
static const char fold[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTs"
                           "aaaaaaaceeeeiiiidnooooo/ouuuuyty";

static char ascii(uint32_t cp)
{
    if (cp >= 0x20 && cp < 0x7f)
        return (char)cp;
    if (cp >= 0xc0 && cp <= 0xff)
        return fold[cp - 0xc0];
    if (cp == 0x2018 || cp == 0x2019)
        return '\'';
    if (cp == 0x201c || cp == 0x201d || cp == 0xff02)
        return '"';
    if (cp == 0x2013 || cp == 0x2014)
        return '-';
    return '?';
}

/* ID3 text frame body (encoding byte first) -> out; first value only. */
static void decode_text(const uint8_t *b, uint32_t n, char *out)
{
    unsigned k = 0;
    if (!n) {
        out[0] = 0;
        return;
    }
    uint8_t enc = b[0];
    uint32_t i = 1;
    int be = enc == 2;
    if (enc == 1 && n >= 3) {           /* UTF-16 with BOM */
        be = b[1] == 0xfe;
        i = 3;
    }
    while (i < n && k < META_TEXT_MAX - 1) {
        uint32_t cp;
        if (enc == 1 || enc == 2) {
            if (i + 1 >= n)
                break;
            cp = be ? (uint32_t)b[i] << 8 | b[i + 1] : (uint32_t)b[i + 1] << 8 | b[i];
            i += 2;
            if (cp >= 0xd800 && cp < 0xdc00)    /* surrogate pair: outside our font */
                i += 2;
        } else if (enc == 3 && b[i] >= 0x80) {  /* UTF-8 */
            unsigned extra = b[i] >= 0xf0 ? 3 : b[i] >= 0xe0 ? 2 : 1;
            cp = b[i] & (0x3f >> extra);
            for (++i; extra-- && i < n; ++i)
                cp = cp << 6 | (b[i] & 0x3f);
        } else {
            cp = b[i++];                        /* Latin-1, or UTF-8 ASCII */
        }
        if (!cp)
            break;                              /* end of the first value */
        out[k++] = ascii(cp);
    }
    while (k && out[k - 1] == ' ')
        --k;
    out[k] = 0;
}

static uint8_t frame[256] __attribute__((aligned(4)));

int meta_read(struct fat_file *f, struct track_meta *m)
{
    uint8_t h[10];
    memset(m, 0, sizeof *m);
    fat_seek(f, 0);
    int n = fat_read(f, h, 10);
    if (n < 0)
        return n;
    if (n < 10 || memcmp(h, "ID3", 3))
        return 0;
    uint8_t ver = h[3], flags = h[5];
    uint32_t end = 10u + syncsafe(h + 6);
    m->audio_off = end + ((flags & 0x10) ? 10u : 0u);
    if ((ver != 3 && ver != 4) || (flags & 0x80))
        return 0;
    uint32_t pos = 10;
    if (flags & 0x40) {                         /* extended header */
        if (fat_read(f, h, 4) != 4)
            return 0;
        pos += ver == 4 ? syncsafe(h) : 4u + be32(h);
    }
    while (pos + 10 <= end) {
        if (fat_seek(f, pos) || fat_read(f, h, 10) != 10)
            return 0;
        if (!h[0])
            break;                              /* padding */
        uint32_t size = ver == 4 ? syncsafe(h + 4) : be32(h + 4);
        uint32_t body = pos + 10;
        if (size > end - body)
            break;
        /* Compressed, encrypted or (v2.4) unsynchronised frames: skip. */
        int odd = ver == 3 ? (h[9] & 0xc0) : (h[9] & 0x0e);
        if (!odd && (!memcmp(h, "TIT2", 4) || !memcmp(h, "TPE1", 4))) {
            uint32_t k = size < sizeof frame ? size : sizeof frame;
            if (fat_read(f, frame, k) != (int)k)
                return 0;
            decode_text(frame, k, h[1] == 'I' ? m->title : m->artist);
        } else if (!odd && !memcmp(h, "APIC", 4) && !m->art_len) {
            uint32_t k = size < 128 ? size : 128;
            if (fat_read(f, frame, k) != (int)k)
                return 0;
            /* encoding, MIME\0, picture type, description\0, data */
            uint32_t i = 1;
            while (i < k && frame[i])
                ++i;
            int jpeg = i - 1 >= 9 && !memcmp(frame + 1, "image/jp", 8);
            i += 2;                             /* MIME terminator, picture type */
            if (frame[0] == 1 || frame[0] == 2) {
                while (i + 1 < k && (frame[i] || frame[i + 1]))
                    i += 2;
                i += 2;
            } else {
                while (i < k && frame[i])
                    ++i;
                i += 1;
            }
            if (jpeg && i < k) {
                m->art_off = body + i;
                m->art_len = size - i;
            }
        }
        pos = body + size;
    }
    return 0;
}

/* ---- cover art --------------------------------------------------------- */
struct art_dev {
    struct fat_file *f;
    uint32_t left;                  /* JPEG bytes not yet read */
    int32_t ox, oy;                 /* screen position of the image's 0,0 */
    uint32_t bx, by, bw, bh;        /* the box: drawing is clipped to it */
};

static size_t art_in(JDEC *jd, uint8_t *buf, size_t n)
{
    struct art_dev *d = jd->device;
    if (n > d->left)
        n = d->left;
    if (buf) {
        int got = fat_read(d->f, buf, (uint32_t)n);
        if (got < 0)
            return 0;
        n = (size_t)got;
    } else if (fat_seek(d->f, d->f->pos + (uint32_t)n)) {
        return 0;
    }
    d->left -= (uint32_t)n;
    return n;
}

static int art_out(JDEC *jd, void *bitmap, JRECT *r)
{
    struct art_dev *d = jd->device;
    const uint16_t *px = bitmap;
    uint32_t rw = (uint32_t)(r->right - r->left + 1);
    for (int y = r->top; y <= r->bottom; ++y, px += rw) {
        int32_t sy = d->oy + y, sx0 = d->ox + r->left, sx1 = d->ox + r->right;
        if (sy < (int32_t)d->by || sy >= (int32_t)(d->by + d->bh))
            continue;
        int32_t a = sx0 < (int32_t)d->bx ? (int32_t)d->bx : sx0;
        int32_t b = sx1 >= (int32_t)(d->bx + d->bw) ? (int32_t)(d->bx + d->bw) - 1 : sx1;
        if (a <= b)
            blit((uint32_t)a, (uint32_t)sy, (uint32_t)(b - a + 1), 1, px + (a - sx0));
    }
    return 1;
}

int meta_draw_art(struct fat_file *f, const struct track_meta *m, uint32_t x, uint32_t y,
                  uint32_t w, uint32_t h, uint16_t bg, void *work, uint32_t work_len)
{
    JDEC jd;
    struct art_dev d = {f, m->art_len, 0, 0, x, y, w, h};
    if (!m->art_len || fat_seek(f, m->art_off))
        return -1;
    if (jd_prepare(&jd, art_in, work, work_len, &d) != JDR_OK)
        return -2;
    d.ox = (int32_t)x + ((int32_t)w - (int32_t)jd.width) / 2;
    d.oy = (int32_t)y + ((int32_t)h - (int32_t)jd.height) / 2;
    if (jd.width < w || jd.height < h)
        fill(x, y, w, h, bg);
    return jd_decomp(&jd, art_out, 0) == JDR_OK ? 0 : -3;
}
