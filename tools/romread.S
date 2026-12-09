/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Memory reader run by the boot ROM (yp3.py read_ram). Called with
 * r4 = the ROM's USB descriptor (0x800DE8). Copies cbw.data_len bytes (at
 * most 64) to the reply buffer at desc+8 and sets the reply length at
 * desc+6. The source address travels in the CDB's length field (the address
 * field holds this code's own address, for the ROM to call). Offsets:
 * cbw.data_len at desc+0x210, CDB length field at desc+0x219 (unaligned:
 * the M4 allows it).
 * Assembled into yp3.py's ROM_READ_STUB: see tools/romread.sh. */
.syntax unified
.cpu cortex-m4
.thumb
.global romread
.thumb_func
romread:
    ldr.w   r2, [r4, #0x210]        /* length */
    ldr.w   r1, [r4, #0x219]        /* source */
    strh    r2, [r4, #6]            /* reply length */
    add.w   r0, r4, #8              /* reply buffer */
1:  cbz     r2, 2f
    ldrb    r3, [r1], #1
    strb    r3, [r0], #1
    subs    r2, #1
    b       1b
2:  bx      lr
