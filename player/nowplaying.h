/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The playing screen (nowplaying.c): cover, title, artist, status, time
 * and a volume bar that shows only while the volume changes. */
#ifndef YP3_NOWPLAYING_H
#define YP3_NOWPLAYING_H

/* Whole screen for the open track: position "n/total" in the header, and
 * name for the title when the tag has none. Uses the playback scratch
 * buffer for the cover, so call it before decoding starts. */
void np_draw(int position, int total, const char *name);
void np_draw_status(int paused);
void np_show_volume(void);
/* Each main-loop pass: update the time, hide the volume bar when due. */
void np_poll(void);
#endif
