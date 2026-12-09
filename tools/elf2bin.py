# SPDX-License-Identifier: GPL-2.0-or-later
"""Flatten an ELF32 LE file's allocated PROGBITS sections into a raw image from the lowest address."""

import struct
import sys

SHT_PROGBITS, SHF_ALLOC = 1, 2

src, dst = sys.argv[1], sys.argv[2]
raw = open(src, "rb").read()
if raw[:4] != b"\x7fELF" or raw[4] != 1 or raw[5] != 1:
    sys.exit(f"{src}: not a 32-bit little-endian ELF")
shoff, = struct.unpack_from("<I", raw, 32)
shentsize, shnum = struct.unpack_from("<HH", raw, 46)
secs = []
for i in range(shnum):
    _name, sh_type, flags, addr, off, size = struct.unpack_from("<6I", raw, shoff + i * shentsize)
    if sh_type == SHT_PROGBITS and flags & SHF_ALLOC and size:
        secs.append((addr, raw[off:off + size]))
if not secs:
    sys.exit(f"{src}: no loadable sections")
base = min(a for a, _ in secs)
out = bytearray(max(a + len(d) for a, d in secs) - base)
for a, d in secs:
    out[a - base:a - base + len(d)] = d
open(dst, "wb").write(out)
print(f"{dst}: {len(out)} bytes at {base:#x}")
