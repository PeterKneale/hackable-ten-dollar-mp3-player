/* SD read test, run from SRAM by the boot ROM (./yp3 sd).
 * The host writes {op, lba} to ARGS, then calls this:
 *   op 1: discover the card (state kept at CARD between calls)
 *   op 2: read sector lba into BUF (the host reads it back with read_ram)
 * Reply words: magic, rc, step, sectors, ocr, rca, csd[4], us, sector_addressed. */
#include <stdint.h>
#include "sd.h"

#define REG(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define COUNTER_LO 0x40082104u

#define BUF   0x807800u     /* 512 bytes, below the 1 KiB stack */
#define ARGS  0x807a00u
#define CARD  0x807a40u
#define CARD_MAGIC 0x53444341u  /* "SDCA" */

struct state { uint32_t magic; struct sd_card card; };

void sd_main(uint32_t desc)
{
    uint32_t t0 = REG(COUNTER_LO);
    volatile uint32_t *args = (volatile uint32_t *)(uintptr_t)ARGS;
    struct state *st = (struct state *)(uintptr_t)CARD;
    int rc;

    if (args[0] == 1u) {
        st->magic = 0;
        for (unsigned i = 0; i < sizeof st->card / 4u; ++i)
            ((uint32_t *)&st->card)[i] = 0;
        rc = sd_init(&st->card);
        if (!rc)
            st->magic = CARD_MAGIC;
    } else if (args[0] == 2u) {
        rc = st->magic == CARD_MAGIC ? sd_read(&st->card, args[1], (void *)(uintptr_t)BUF)
                                     : SD_E_STATE;
    } else {
        rc = SD_E_ARG;
    }

    volatile uint32_t *w = (volatile uint32_t *)(uintptr_t)(desc + 8u);
    w[0] = 0x00004453u;     /* "SD" */
    w[1] = (uint32_t)rc;
    w[2] = st->card.step;
    w[3] = st->card.sectors;
    w[4] = st->card.ocr;
    w[5] = st->card.rca;
    for (unsigned i = 0; i < 4u; ++i)
        w[6 + i] = st->card.csd[i];
    w[10] = REG(COUNTER_LO) - t0;
    w[11] = st->card.sector_addressed;
    for (unsigned i = 12; i < 16u; ++i)
        w[i] = 0;
}
