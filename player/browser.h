/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The file browser (browser.c): one folder's folders and MP3s as a
 * scrolling list, and the path back up. */
#ifndef YP3_BROWSER_H
#define YP3_BROWSER_H
#include "fat.h"

#define MAX_ENTRIES 256             /* per folder; the rest are not listed */
#define MAX_DEPTH   8               /* folders deep, root included */

/* entry.is_dir values: 0 file, 1 folder, ENTRY_USB the "Connect to PC" row */
#define ENTRY_USB 2

extern struct fat_entry entries[MAX_ENTRIES];
extern int n_entries;
extern int sel;                     /* selected row */

void browser_draw(void);
void browser_move(int d);           /* +1 down, -1 up, wrapping */
/* Select row i, scrolled to the middle if it was off screen (no redraw). */
void browser_show(int i);
void browser_root(void);            /* list the root folder */
/* Into the selected folder / back up one. 0 = done, -1 = can't. */
int browser_enter(void);
int browser_up(void);
/* The next MP3 from row `from` in direction dir (+1/-1), or -1. */
int browser_next_file(int from, int dir);
/* Files in the folder, and the 1-based position of row i among them. */
int browser_file_count(int i, int *position);
#endif
