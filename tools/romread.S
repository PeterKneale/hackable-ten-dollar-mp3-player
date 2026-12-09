/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Memory reader run by the boot ROM (yp3.py read_ram). Called with
 * r4 = the ROM's USB descriptor (0x800DE8). Copies cbw.data_len bytes (at
 * most 64) to the reply buffer at desc+8 and sets the reply length at
 * desc+6. The source address travels in the CDB's length field (the address
 * field holds this code's own address, for the ROM to call). Offsets:
 * cbw.data_len at desc+0x210, CDB length field at desc+0x219 (unaligned:
 * the M4 allows it).
 *
 * It lives at desc+0x48 and must stay 20 bytes: the ROM keeps live state
 * just past that. The copy is the ROM's own memcpy(r0, r1, r2) at 0xB2A:
 * a 30-byte version with its own loop corrupted reads on hardware
 * (2026-12-09), whether placed here or at 0x806F00.
 * Assembled into yp3.py's ROM_READ_STUB (llvm-objdump -d to check). */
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
    movw    r3, #0xb2b              /* ROM memcpy, Thumb */
    bx      r3                      /* returns straight to the ROM */
