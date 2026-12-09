# SPDX-License-Identifier: GPL-2.0-or-later
"""Runs yp3.py's ROM_READ_STUB in an emulated Cortex-M4 (Unicorn) the way the
boot ROM calls it, and checks the copy and the reply length. The stub
tail-calls the ROM's memcpy at 0xB2A; a stand-in copy loop sits there.

    uv run --with unicorn --with pyusb python3 -I tests/test_romread.py
"""
import sys
from pathlib import Path

from unicorn import UC_ARCH_ARM, UC_MODE_MCLASS, UC_MODE_THUMB, Uc
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_R4, UC_ARM_REG_SP

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import yp3  # noqa: E402

DESC, CODE, SRC, RET = yp3.USB_DESC, yp3.ROM_READ_CODE, 0x900123, 0x880000


def run(n: int) -> None:
    uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
    uc.mem_map(0x0, 0x10000)
    uc.mem_map(0x800000, 0x200000)
    # memcpy(r0, r1, r2) stand-in: cbz r2,end; ldrb r3,[r1],#1; strb r3,[r0],#1; subs r2,#1; b loop; bx lr
    uc.mem_write(0xB2A, bytes.fromhex("2ab111f8013b00f8013b013af8e77047"))
    data = bytes((i * 37 + 11) & 0xFF for i in range(n))
    uc.mem_write(SRC, data + b"\xEE" * 8)
    uc.mem_write(DESC + 8, b"\x55" * 64)
    uc.mem_write(DESC + 0x210, n.to_bytes(4, "little"))
    uc.mem_write(DESC + 0x219, SRC.to_bytes(4, "little"))
    uc.mem_write(CODE, yp3.ROM_READ_STUB)
    uc.mem_write(RET, b"\x00\xbf")                      # nop: the "ROM" we return to
    uc.reg_write(UC_ARM_REG_R4, DESC)
    uc.reg_write(UC_ARM_REG_SP, 0x87F000)
    uc.reg_write(UC_ARM_REG_LR, RET | 1)
    uc.emu_start(CODE | 1, RET, count=10000)
    out = bytes(uc.mem_read(DESC + 8, 64))
    assert out[:n] == data, f"n={n}: copy differs"
    assert out[n:] == b"\x55" * (64 - n), f"n={n}: wrote past the end"
    assert int.from_bytes(uc.mem_read(DESC + 6, 2), "little") == n, f"n={n}: reply length"


assert len(yp3.ROM_READ_STUB) == 20, "the ROM keeps live state past desc+0x5C"
for n in (0, 1, 3, 4, 63, 64):
    run(n)
print("romread: ok (0, 1, 3, 4, 63, 64 bytes)")
