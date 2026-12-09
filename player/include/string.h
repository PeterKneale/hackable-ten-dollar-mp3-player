/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Freestanding subset for minimp3 and the player (player/libc.c). */
#ifndef YP3_STRING_H
#define YP3_STRING_H
#include <stddef.h>
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
char *strcpy(char *d, const char *s);
#endif
