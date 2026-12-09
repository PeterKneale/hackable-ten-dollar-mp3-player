/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Branding read from player.cfg in the SD card's root folder. */
#ifndef YP3_CONFIG_H
#define YP3_CONFIG_H
#include <stdint.h>
#include "fat.h"

#define CFG_TEXT_MAX 40

struct config {
    char name[CFG_TEXT_MAX];        /* owner's name: splash and browser heading */
    char title[CFG_TEXT_MAX];       /* splash line above the name */
    char greeting[CFG_TEXT_MAX];    /* splash line below the name */
    uint32_t splash_ms;
    uint16_t splash_bg, splash_name, splash_text;                     /* RGB565 */
    uint16_t background, text, dim, accent, highlight, bar, header;   /* RGB565 */
    int volume;                     /* 0..16 at power on */
    unsigned backlight;             /* percent */
    int clock_24h;                  /* clock = 24 (default) or 12 */
    uint32_t dim_after_s, off_after_s;  /* idle seconds to dim / screen off, 0 = never */
    uint32_t power_off_min;         /* minutes stopped or paused to power off, 0 = never */
};

extern struct config cfg;

/* Defaults, then any keys in the file. Returns the number of settings
 * applied, 0 if the file is missing, or -line of the first bad line. */
int config_load(struct fat_entry *scratch, int max);    /* scratch: listing space */
#endif
