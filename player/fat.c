/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Read-only FAT32: MBR or bare boot sector, long file names, sorted
 * listings, sequential reads with forward seeks. One sector cache for data
 * and one for the FAT. Written from the Microsoft FAT32 specification. */
#include <string.h>
#include "fat.h"
#include "sd.h"

#include "app.h"

static uint32_t part_lba, fat_lba, data_lba, root_clus, spc, clus_bytes;
static uint32_t sec_buf[128];               /* data sector cache */
static uint32_t sec_buf_lba = 0xffffffffu;
static uint32_t fat_buf[128];               /* FAT sector cache */
static uint32_t fat_buf_lba = 0xffffffffu;

static int read_sector(uint32_t lba)
{
    if (lba == sec_buf_lba)
        return 0;
    int rc = sd_read(&sd_card, lba, sec_buf);
    sec_buf_lba = rc ? 0xffffffffu : lba;
    return rc;
}

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

int fat_mount(void)
{
    sec_buf_lba = fat_buf_lba = 0xffffffffu;    /* the card may have changed (USB) */
    int rc = read_sector(0);
    if (rc)
        return rc;
    const uint8_t *b = (const uint8_t *)sec_buf;
    if (le16(b + 510) != 0xaa55u)
        return -20;
    part_lba = 0;
    if (memcmp(b + 0x52, "FAT32", 5)) {
        for (int i = 0; i < 4; ++i) {
            const uint8_t *e = b + 0x1be + 16 * i;
            if (e[4] == 0x0b || e[4] == 0x0c) {
                part_lba = le32(e + 8);
                break;
            }
        }
        if (!part_lba)
            return -21;             /* no FAT32 partition */
        if ((rc = read_sector(part_lba)))
            return rc;
    }
    if (le16(b + 11) != 512 || memcmp(b + 0x52, "FAT32", 5))
        return -22;
    spc = b[13];
    clus_bytes = spc * 512u;
    fat_lba = part_lba + le16(b + 14);
    data_lba = fat_lba + b[16] * le32(b + 36);
    root_clus = le32(b + 44);
    return 0;
}

uint32_t fat_root(void) { return root_clus; }

static uint32_t clus_lba(uint32_t c) { return data_lba + (c - 2u) * spc; }

static uint32_t next_cluster(uint32_t c)
{
    uint32_t lba = fat_lba + c / 128u;
    if (lba != fat_buf_lba) {
        if (sd_read(&sd_card, lba, fat_buf))
            return 0x0fffffffu;
        fat_buf_lba = lba;
    }
    return fat_buf[c % 128u] & 0x0fffffffu;
}

static int end_of_chain(uint32_t c) { return c < 2u || c >= 0x0ffffff8u; }

static char lower(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int ends_with(const char *s, const char *ext)
{
    size_t n = strlen(s), m = strlen(ext);
    if (n < m)
        return 0;
    for (size_t i = 0; i < m; ++i)
        if (lower(s[n - m + i]) != lower(ext[i]))
            return 0;
    return 1;
}

static int name_cmp(const struct fat_entry *a, const struct fat_entry *b)
{
    if (a->is_dir != b->is_dir)
        return b->is_dir - a->is_dir;
    for (int i = 0;; ++i) {
        char x = lower(a->name[i]), y = lower(b->name[i]);
        if (x != y || !x)
            return x - y;
    }
}

/* The 8.3 entry's extension, for long names cut short in ent.name: "MP3"
 * stays in the short name even when ".mp3" falls past FAT_NAME_MAX. */
static int short_ext_is(const uint8_t *e, const char *ext)
{
    if (*ext == '.')
        ++ext;
    for (int k = 0; k < 3; ++k) {
        char c = *ext ? *ext++ : ' ';
        if (lower((char)e[8 + k]) != lower(c))
            return 0;
    }
    return !*ext;
}

int fat_list(uint32_t cluster, struct fat_entry *out, int max, const char *ext)
{
    char lfn[FAT_NAME_MAX];
    int have_lfn = 0, count = 0;
    memset(lfn, 0, sizeof lfn);
    for (uint32_t c = cluster; !end_of_chain(c); c = next_cluster(c)) {
        for (uint32_t s = 0; s < spc; ++s) {
            int rc = read_sector(clus_lba(c) + s);
            if (rc)
                return rc;
            const uint8_t *e = (const uint8_t *)sec_buf;
            for (int i = 0; i < 16; ++i, e += 32) {
                if (e[0] == 0)
                    goto done;
                if (e[0] == 0xe5) {
                    have_lfn = 0;
                    continue;
                }
                if (e[11] == 0x0f) {            /* long-name piece: 13 UTF-16 chars */
                    static const uint8_t at[13] = {1,3,5,7,9,14,16,18,20,22,24,28,30};
                    int seq = (e[0] & 0x1f) - 1;
                    if (e[0] & 0x40) {
                        memset(lfn, 0, sizeof lfn);
                        have_lfn = 1;
                    }
                    for (int k = 0; k < 13; ++k) {
                        int pos = seq * 13 + k;
                        uint16_t ch = le16(e + at[k]);
                        if (pos >= FAT_NAME_MAX - 1 || ch == 0 || ch == 0xffff)
                            continue;
                        lfn[pos] = ch < 0x80 ? (char)ch : '?';
                    }
                    continue;
                }
                if (e[11] & 0x08 || e[0] == '.') {   /* volume label, . and .. */
                    have_lfn = 0;
                    continue;
                }
                struct fat_entry ent;
                memset(&ent, 0, sizeof ent);
                if (have_lfn) {
                    memcpy(ent.name, lfn, FAT_NAME_MAX - 1);
                } else {                        /* 8.3 */
                    int n = 0;
                    for (int k = 0; k < 8 && e[k] != ' '; ++k)
                        ent.name[n++] = (char)e[k];
                    if (e[8] != ' ') {
                        ent.name[n++] = '.';
                        for (int k = 8; k < 11 && e[k] != ' '; ++k)
                            ent.name[n++] = (char)e[k];
                    }
                }
                have_lfn = 0;
                ent.is_dir = (e[11] & 0x10) != 0;
                ent.cluster = (uint32_t)le16(e + 20) << 16 | le16(e + 26);
                ent.size = le32(e + 28);
                if (e[11] & 0x02 && ent.name[0] == '.')
                    continue;                   /* hidden dot-files (macOS ._ etc.) */
                if (ent.name[0] == '.' && ent.name[1] == '_')
                    continue;
                if (!ent.is_dir && ext && !ends_with(ent.name, ext) && !short_ext_is(e, ext))
                    continue;
                if (count < max) {
                    int j = count++;            /* insertion sort */
                    while (j > 0 && name_cmp(&out[j - 1], &ent) > 0) {
                        out[j] = out[j - 1];
                        --j;
                    }
                    out[j] = ent;
                }
            }
        }
    }
done:
    return count;
}

void fat_open(struct fat_file *f, uint32_t cluster, uint32_t size)
{
    f->first = f->cluster = cluster;
    f->size = size;
    f->pos = 0;
}

int fat_read(struct fat_file *f, void *buf, uint32_t n)
{
    uint8_t *out = buf;
    uint32_t done = 0;
    if (f->pos + n > f->size)
        n = f->size - f->pos;
    while (done < n) {
        if (end_of_chain(f->cluster))
            return -23;
        uint32_t in_clus = f->pos % clus_bytes;
        uint32_t lba = clus_lba(f->cluster) + in_clus / 512u, off = f->pos % 512u;
        uint32_t take = 512u - off;
        if (take > n - done)
            take = n - done;
        if (off == 0 && take == 512u && !((uintptr_t)(out + done) & 3u)) {
            int rc = sd_read(&sd_card, lba, out + done);   /* straight to the caller */
            if (rc)
                return rc;
        } else {
            int rc = read_sector(lba);
            if (rc)
                return rc;
            memcpy(out + done, (const uint8_t *)sec_buf + off, take);
        }
        done += take;
        f->pos += take;
        if (f->pos % clus_bytes == 0 && f->pos < f->size)
            f->cluster = next_cluster(f->cluster);
    }
    return (int)done;
}

int fat_seek(struct fat_file *f, uint32_t pos)
{
    if (pos > f->size)
        pos = f->size;
    if (pos < f->pos) {
        f->pos = 0;
        f->cluster = f->first;
    }
    while (f->pos / clus_bytes < pos / clus_bytes) {
        f->cluster = next_cluster(f->cluster);
        f->pos = (f->pos / clus_bytes + 1u) * clus_bytes;
        if (end_of_chain(f->cluster))
            return -23;
    }
    f->pos = pos;
    return 0;
}
