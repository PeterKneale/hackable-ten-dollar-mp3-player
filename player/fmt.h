/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Number formatting without printf (fmt.c). Pure functions: the host tests
 * build this file as it is. */
#ifndef YP3_FMT_H
#define YP3_FMT_H
#include <stdint.h>

/* Eight lower-case hex digits and a NUL: s needs 9 bytes. */
void put_hex(char *s, uint32_t v);

/* Decimal, NUL-terminated. Returns the end (the NUL). s needs 11 bytes. */
char *put_uint(char *s, uint32_t v);

/* 512-byte sectors as "512 KB", "1.5 MB" or "2.0 GB": 1024-based, one
 * decimal place from MB up. Returns the end. s needs 12 bytes. */
char *put_size(char *s, uint32_t sectors);

/* Seconds as "m:ss" (minutes not capped). Returns the end. */
char *put_mmss(char *s, uint32_t secs);
#endif
