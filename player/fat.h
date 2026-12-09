/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Read-only FAT32 on the SD card: mount, list a folder, read a file in order. */
#ifndef YP3_FAT_H
#define YP3_FAT_H
#include <stdint.h>

#define FAT_NAME_MAX 64

struct fat_entry {
    char name[FAT_NAME_MAX];    /* long name, non-ASCII shown as '?' */
    uint32_t cluster, size;
    uint8_t is_dir;
};

struct fat_file {
    uint32_t first, cluster, size, pos;
};

int fat_mount(void);                /* 0 = ok, else a negative SD code or -20.. */
uint32_t fat_root(void);            /* root folder's first cluster */
/* List folder `cluster`: sub-folders, and files whose name ends in `ext`
 * (case-insensitive, e.g. ".mp3"); ext NULL lists all. Sorted, folders first.
 * Returns the count (at most max) or a negative error. */
int fat_list(uint32_t cluster, struct fat_entry *out, int max, const char *ext);
void fat_open(struct fat_file *f, uint32_t cluster, uint32_t size);
/* Read up to n bytes at the file position; returns bytes read, 0 at the end,
 * negative on error. */
int fat_read(struct fat_file *f, void *buf, uint32_t n);
/* Byte offset: forward seeks only walk the chain */
int fat_seek(struct fat_file *f, uint32_t pos);
#endif
