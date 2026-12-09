/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "fmt.h"

void put_hex(char *s, uint32_t v)
{
    for (int i = 7; i >= 0; --i, v >>= 4)
        s[i] = "0123456789abcdef"[v & 15u];
    s[8] = 0;
}

char *put_uint(char *s, uint32_t v)
{
    char tmp[10];
    int n = 0;
    do { tmp[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n)
        *s++ = tmp[--n];
    *s = 0;
    return s;
}

char *put_size(char *s, uint32_t sectors)
{
    static const char *const unit[] = {" KB", " MB", " GB"};
    uint32_t v = sectors / 2u, frac = 0;        /* KB */
    int u = 0;
    while (v >= 1024u && u < 2) {
        frac = (v % 1024u) * 10u / 1024u;
        v /= 1024u;
        ++u;
    }
    s = put_uint(s, v);
    if (u) {
        *s++ = '.';
        *s++ = (char)('0' + frac);
    }
    strcpy(s, unit[u]);
    return s + 3;
}

char *put_mmss(char *s, uint32_t secs)
{
    s = put_uint(s, secs / 60u);
    *s++ = ':';
    *s++ = (char)('0' + secs % 60u / 10u);
    *s++ = (char)('0' + secs % 10u);
    *s = 0;
    return s;
}
