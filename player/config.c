/* SPDX-License-Identifier: GPL-2.0-or-later */
/* player.cfg: "key = value" lines, '#' starts a comment, keys any case.
 *
 *   name       = text      splash_seconds = 0..10
 *   background = #RRGGBB   text      = #RRGGBB   dim       = #RRGGBB
 *   accent     = #RRGGBB   highlight = #RRGGBB   bar       = #RRGGBB
 *   header     = #RRGGBB   volume    = 0..16     backlight = 10..100
 *   clock      = 12 or 24
 *   dim_after  = 0..3600 seconds idle, then dim (0 = never)
 *   off_after  = 0..3600 seconds idle, then backlight off (0 = never)
 *   power_off  = 0..60 minutes stopped or paused, then power off (0 = never)
 *
 *   title = text above the name, greeting = text below it
 *   splash_background, splash_name, splash_text = #RRGGBB
 *
 * A '#' only starts a comment at the start of a line, so colours can use it.
 * Unknown keys are ignored so newer files still load on older players.
 */
#include <string.h>
#include "config.h"
#include "fat.h"

struct config cfg = {
    .name = "", .title = "YP3 Player", .greeting = "", .splash_ms = 2000,
    .splash_bg = 0x0000, .splash_name = 0xffe0, .splash_text = 0xffff,
    .background = 0x0010, .text = 0xffff, .dim = 0x8410, .accent = 0xffe0,
    .highlight = 0x041f, .bar = 0x07e0, .header = 0x0000,
    .volume = 5, .backlight = 60, .clock_24h = 1, .dim_after_s = 20, .off_after_s = 60,
    .power_off_min = 10,
};

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static int same(const char *a, const char *b)
{
    while (*a && lower(*a) == lower(*b))
        ++a, ++b;
    return !*a && !*b;
}

static int hexval(char c)
{
    c = lower(c);
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

static int colour(const char *v, uint16_t *out)
{
    if (*v == '#')
        ++v;
    uint32_t rgb = 0;
    for (int i = 0; i < 6; ++i) {
        int h = hexval(v[i]);
        if (h < 0)
            return -1;
        rgb = rgb << 4 | (uint32_t)h;
    }
    if (v[6])
        return -1;
    *out = (uint16_t)((rgb >> 8 & 0xf800) | (rgb >> 5 & 0x07e0) | (rgb >> 3 & 0x001f));
    return 0;
}

static int number(const char *v, int lo, int hi, int *out)
{
    int n = 0;
    if (!*v)
        return -1;
    for (; *v; ++v) {
        if (*v < '0' || *v > '9' || n > 1000)
            return -1;
        n = n * 10 + (*v - '0');
    }
    if (n < lo || n > hi)
        return -1;
    *out = n;
    return 0;
}

static void copy_text(char *dst, const char *v)
{
    unsigned i = 0;
    for (; v[i] && i < CFG_TEXT_MAX - 1; ++i)
        dst[i] = v[i] >= 32 && v[i] < 127 ? v[i] : '?';
    dst[i] = 0;
}

static int apply(const char *k, const char *v)
{
    static const struct { const char *key; uint16_t *c; } colours[] = {
        {"background", &cfg.background}, {"text", &cfg.text}, {"dim", &cfg.dim},
        {"accent", &cfg.accent}, {"highlight", &cfg.highlight}, {"bar", &cfg.bar},
        {"header", &cfg.header}, {"splash_background", &cfg.splash_bg},
        {"splash_name", &cfg.splash_name}, {"splash_text", &cfg.splash_text},
    };
    int n;
    for (unsigned i = 0; i < sizeof colours / sizeof colours[0]; ++i)
        if (same(k, colours[i].key))
            return colour(v, colours[i].c);
    if (same(k, "name"))
        return copy_text(cfg.name, v), 0;
    if (same(k, "title"))
        return copy_text(cfg.title, v), 0;
    if (same(k, "greeting"))
        return copy_text(cfg.greeting, v), 0;
    if (same(k, "splash_seconds"))
        return number(v, 0, 10, &n) ? -1 : (cfg.splash_ms = (uint32_t)n * 1000u, 0);
    if (same(k, "volume"))
        return number(v, 0, 16, &n) ? -1 : (cfg.volume = n, 0);
    if (same(k, "clock"))
        return number(v, 12, 24, &n) || (n != 12 && n != 24) ? -1 : (cfg.clock_24h = n == 24, 0);
    if (same(k, "dim_after"))
        return number(v, 0, 3600, &n) ? -1 : (cfg.dim_after_s = (uint32_t)n, 0);
    if (same(k, "off_after"))
        return number(v, 0, 3600, &n) ? -1 : (cfg.off_after_s = (uint32_t)n, 0);
    if (same(k, "power_off"))
        return number(v, 0, 60, &n) ? -1 : (cfg.power_off_min = (uint32_t)n, 0);
    if (same(k, "backlight"))
        return number(v, 10, 100, &n) ? -1 : (cfg.backlight = (unsigned)n, 0);
    return 1;   /* unknown: ignored */
}

static char buf[2048];

int config_load(struct fat_entry *list, int max)
{
    int n = fat_list(fat_root(), list, max, ".cfg");
    struct fat_file f;
    int i;
    for (i = 0; i < n; ++i)
        if (!list[i].is_dir && same(list[i].name, "player.cfg"))
            break;
    if (n <= 0 || i == n)
        return 0;
    fat_open(&f, list[i].cluster, list[i].size);
    int len = fat_read(&f, buf, sizeof buf - 1);
    if (len < 0)
        return len;
    buf[len] = 0;

    int applied = 0, line = 0, bad = 0;
    for (char *s = buf; *s;) {
        char *e = s;
        while (*e && *e != '\n')
            ++e;
        char *next = *e ? e + 1 : e;
        *e = 0;
        ++line;
        while (*s == ' ' || *s == '\t')
            ++s;
        char *eq = s;
        while (*eq && *eq != '=')
            ++eq;
        if (*s && *s != '#' && *s != '\r') {
            if (!*eq) {
                if (!bad) bad = line;
            } else {
                char *ke = eq, *v = eq + 1, *ve = e;
                while (ke > s && (ke[-1] == ' ' || ke[-1] == '\t'))
                    --ke;
                *ke = 0;
                while (*v == ' ' || *v == '\t')
                    ++v;
                while (ve > v && (ve[-1] == ' ' || ve[-1] == '\t' || ve[-1] == '\r'))
                    --ve;
                *ve = 0;
                int r = apply(s, v);
                if (r < 0 && !bad)
                    bad = line;
                else if (r == 0)
                    ++applied;
            }
        }
        s = next;
    }
    return bad ? -bad : applied;
}
