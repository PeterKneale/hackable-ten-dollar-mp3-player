/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SL6801 SD host: card discovery, single-block reads and writes. */
#ifndef YP3_SD_H
#define YP3_SD_H
#include <stdint.h>

/* Return codes, as Rockbox sd-yp3.c */
enum {
    SD_OK = 0, SD_E_ARG = -1, SD_E_TIMEOUT = -2, SD_E_STATUS = -3, SD_E_RESPONSE = -4,
    SD_E_R1 = -5, SD_E_STATE = -7, SD_E_UNSUPPORTED = -8,
};

struct sd_card {
    uint32_t sectors;       /* capacity in 512-byte sectors */
    uint32_t ocr, rca;
    uint32_t csd[4];        /* csd[0] = bits 127:96 */
    uint32_t sector_addressed;  /* SDHC/SDXC: block addresses */
    uint32_t step;          /* last cold-path step reached, for diagnosis */
};

/* Cold discovery of the card in the slot; fills *card. */
int sd_init(struct sd_card *card);
/* Read one 512-byte sector into buf, which must be word-aligned. */
int sd_read(const struct sd_card *card, uint32_t lba, void *buf);
/* Write one sector from buf (word-aligned); waits until the card is done. */
int sd_write(const struct sd_card *card, uint32_t lba, const void *buf);

#endif
