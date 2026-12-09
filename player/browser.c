/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <string.h>
#include "browser.h"
#include "power.h"
#include "ui.h"

#define ROWS   14                   /* visible list rows */
#define LIST_Y 14u

struct fat_entry entries[MAX_ENTRIES];
int n_entries;
int sel;
static int top;                     /* first visible row */
static uint32_t dir_stack[MAX_DEPTH];
static char dir_name[MAX_DEPTH][FAT_NAME_MAX];
static int depth;

static void draw_row(int i)
{
    int r = i - top;
    if (r < 0 || r >= ROWS)
        return;
    uint32_t y = LIST_Y + (uint32_t)r * LINE_H;
    uint16_t bg = i == sel ? SEL_BG : BG;
    fill(0, y, W, LINE_H, bg);
    if (i >= n_entries)
        return;
    char name[24];
    unsigned k = 0;
    if (entries[i].is_dir == 1)
        name[k++] = '>';
    for (unsigned j = 0; k < LINE_CHARS && entries[i].name[j]; ++j)
        name[k++] = entries[i].name[j];
    name[k] = 0;
    uint16_t fg = entries[i].is_dir == ENTRY_USB ? BAR : entries[i].is_dir ? HI : FG;
    text(2, y + 1, name, 1, fg, bg);
}

void browser_draw(void)
{
    fill(0, 0, W, HEADER_H, HEAD);
    text_fit(2, 2, depth ? dir_name[depth] : cfg.name[0] ? cfg.name : "SD card",
             (STATUS_X - 4) / CHAR_W, HI, HEAD);
    status_draw();
    fill(0, HEADER_H, W, LIST_Y - HEADER_H, BG);
    if (!n_entries) {
        fill(0, LIST_Y, W, H - LIST_Y, BG);
        text(4, 60, "No MP3s here", 1, DIM, BG);
        return;
    }
    for (int i = top; i < top + ROWS; ++i)
        draw_row(i);
    fill(0, LIST_Y + ROWS * LINE_H, W, H - LIST_Y - ROWS * LINE_H, BG);
}

void browser_move(int d)
{
    int old = sel;
    if (!n_entries)
        return;
    sel = (sel + d + n_entries) % n_entries;
    if (sel < top || sel >= top + ROWS) {
        top = sel < top ? sel : sel - ROWS + 1;
        if (old == 0 && sel == n_entries - 1)
            top = n_entries > ROWS ? n_entries - ROWS : 0;
        browser_draw();
    } else {
        draw_row(old);
        draw_row(sel);
    }
}

void browser_show(int i)
{
    sel = i;
    if (sel < top || sel >= top + ROWS)
        top = sel > ROWS / 2 ? sel - ROWS / 2 : 0;
}

static void load(void)
{
    fill(0, LIST_Y, W, H - LIST_Y, BG);
    text(4, 60, "Reading...", 1, DIM, BG);
    /* At the top level, with a USB cable in, the first entry is "Connect
     * to PC": the card as a USB drive. */
    int usb = !depth && external_power();
    n_entries = fat_list(dir_stack[depth], entries + usb, MAX_ENTRIES - usb, ".mp3");
    if (n_entries < 0) {
        message("SD read failed", "", (uint32_t)n_entries);
        n_entries = 0;
        return;
    }
    if (usb) {
        memset(&entries[0], 0, sizeof entries[0]);
        strcpy(entries[0].name, "Connect to PC");
        entries[0].is_dir = ENTRY_USB;
        ++n_entries;
    }
    sel = top = 0;
    browser_draw();
}

void browser_root(void)
{
    depth = 0;
    dir_stack[0] = fat_root();
    load();
}

int browser_enter(void)
{
    const struct fat_entry *e = &entries[sel];
    if (e->is_dir != 1 || depth + 1 >= MAX_DEPTH)
        return -1;
    ++depth;
    dir_stack[depth] = e->cluster ? e->cluster : fat_root();    /* ".." to the root is 0 */
    memcpy(dir_name[depth], e->name, FAT_NAME_MAX);
    load();
    return 0;
}

int browser_up(void)
{
    if (!depth)
        return -1;
    --depth;
    load();
    return 0;
}

int browser_next_file(int from, int dir)
{
    for (int i = from + dir; i >= 0 && i < n_entries; i += dir)
        if (!entries[i].is_dir)
            return i;
    return -1;
}

int browser_file_count(int i, int *position)
{
    int total = 0;
    *position = 0;
    for (int k = 0; k < n_entries; ++k)
        if (!entries[k].is_dir) {
            ++total;
            if (k <= i)
                ++*position;
        }
    return total;
}
