/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Things the player's modules share that have no better home. */
#ifndef YP3_APP_H
#define YP3_APP_H
#include "sd.h"

/* Mailbox the host (yp3.py) fills before starting us: the time ("TIME"),
 * or a test op's arguments. Test results go to TEST_OUT. */
#define MAILBOX       0x83c000u
#define MAILBOX_TIME  0x454d4954u   /* "TIME" */
#define TEST_OUT      0x83c100u
#define TEST_OUT_END  0x840000u

extern struct sd_card sd_card;      /* the one card: fat.c and usb.c use it */

void zero_bss(void);
void fault_install(void (**vectors)(void));
#endif
