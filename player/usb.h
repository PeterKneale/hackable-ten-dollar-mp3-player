/* SPDX-License-Identifier: GPL-2.0-or-later */
/* USB mass storage for the SD card (usb.c). */
#ifndef YP3_USB_H
#define YP3_USB_H
#include <stdint.h>

struct usb_stats {
    uint32_t read, written;     /* sectors */
    uint32_t resets, configured;
};
extern struct usb_stats usb_stats;

/* Connects as a USB drive and serves the host until the host ejects it
 * (returns 1) or keep_going(), called ~10 times a second, returns 0
 * (returns 0). Disconnects before returning. */
int usb_msc_run(int (*keep_going)(void));
void usb_disconnect(void);
#endif
