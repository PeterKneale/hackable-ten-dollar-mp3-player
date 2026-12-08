"""YP3 (SL6801) host tool: talks to the boot ROM's USB recovery mode (301a:2800).

Protocol from smartlink_flash/smtlink_dump.c; flash/PMU service from auto-rockbox
(payload/svc.c and targets/yp3/rom.py). Enter ROM USB: power off, hold Down, press RESET.
"""

from __future__ import annotations

import argparse
import binascii
import struct
import sys
import time
from pathlib import Path

import usb.core
import usb.util

VID, PID = 0x301A, 0x2800
SERIAL_SL6801 = "20201111000001"
ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"

CBW_SIG, CSW_SIG = 0x43425355, 0x53425355
CMD_WRITERAM, CMD_RUNRAM = 9, 10
USB_DESC = 0x800DE8                  # ROM USB descriptor; reply buffer at +8, length at +6
ROM_READ_CODE = USB_DESC + 8 + 64    # where the tiny ROM-side memory reader goes
# memcpy(desc+8, cdb.len, cbw.data_len): smtlink_dump's dump_mem stub for the SL6801
ROM_READ_STUB = struct.pack("<9H", 0xF8D4, 0x2210, 0xF8D4, 0x1219, 0x80E2,
                            0xF640, 0x332B, 0xF104, 0x0008) + struct.pack("<H", 0x4718)

SVC_LOAD, ARGS, RESULT, STAGE = 0x806000, 0x806C00, 0x806C40, 0x807000
SVC_MAGIC, REPLY_MAGIC = 0x56533359, 0x50523359
OP_INFO, OP_READ32, OP_WRITE32, OP_BOOT, OP_TO_ROM = 0, 1, 2, 5, 6
OP_FLASH_CRC, OP_FLASH_SECTOR, OP_FLASH_READ = 7, 8, 9
STATUS = ["ok", "bad_args", "spi_busy", "spi_timeout", "flash_state", "wel", "wip_timeout",
          "verify", "stage_crc", "pmu", "pmu_flags", "unchanged"]
INFO_NAMES = ("msp", "ipsr", "primask", "control", "vtor", "cpuid", "desc", "timer",
              "timer_hi", "spi_c", "spi_10", "spi_20", "wdt_00")

SECTOR = 4096
FLASH_SIZE = 2 * 1024 * 1024
WRITABLE = (0xE000, 0x1FC000)        # below: bootloader + partition table; above: settings


class DeviceError(RuntimeError):
    pass


class Rom:
    """One open ROM USB device: bulk-only mass storage with vendor CDB 0xC0."""

    def __init__(self, wait: float = 0) -> None:
        deadline = time.monotonic() + wait
        dev = usb.core.find(idVendor=VID, idProduct=PID)
        while dev is None and time.monotonic() < deadline:
            time.sleep(0.2)
            dev = usb.core.find(idVendor=VID, idProduct=PID)
        if dev is None:
            raise DeviceError("no device 301a:2800: power off, hold Down and press RESET")
        self.dev = dev
        try:
            if dev.is_kernel_driver_active(0):
                dev.detach_kernel_driver(0)
        except usb.core.USBError as e:
            raise DeviceError(f"cannot detach the macOS mass-storage driver ({e}): "
                              "run with sudo") from e
        except NotImplementedError:
            pass
        usb.util.claim_interface(dev, 0)
        intf = dev.get_active_configuration()[(0, 0)]
        bulk = [e for e in intf if usb.util.endpoint_type(e.bmAttributes) == usb.util.ENDPOINT_TYPE_BULK]
        self.ep_in = next(e for e in bulk if usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_IN)
        self.ep_out = next(e for e in bulk if usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_OUT)
        self.tag = 1
        self._svc: bytes | None = None

    def close(self) -> None:
        usb.util.release_interface(self.dev, 0)
        try:
            self.dev.attach_kernel_driver(0)
        except (usb.core.USBError, NotImplementedError):
            pass
        usb.util.dispose_resources(self.dev)

    @property
    def serial(self) -> str:
        return usb.util.get_string(self.dev, self.dev.iSerialNumber) or ""

    # Bulk-only transport

    def _cmd(self, cmd: int, arg_len: int, arg_addr: int, data_len: int, recv: bool,
             out: bytes = b"", timeout: int = 2000) -> bytes:
        cdb = struct.pack("<BBII", 0xC0, cmd, arg_len, arg_addr).ljust(16, b"\0")
        cbw = struct.pack("<IIIBBB", CBW_SIG, self.tag, data_len, 0x80 if recv else 0, 0, 16) + cdb
        self.ep_out.write(cbw, timeout)
        if out:
            self.ep_out.write(out, timeout)
        want = (data_len if recv else 0) + 13
        buf = b""
        while len(buf) < want:
            chunk = bytes(self.ep_in.read(max(512, want - len(buf)), timeout))
            if not chunk:
                break
            buf += chunk
        if len(buf) != want:
            raise DeviceError(f"cmd {cmd}: got {len(buf)} bytes, wanted {want}")
        sig, tag = struct.unpack_from("<II", buf, want - 13)
        if sig != CSW_SIG or tag != self.tag:
            raise DeviceError(f"cmd {cmd}: bad status block")
        self.tag += 1
        return buf[:want - 13]

    def write_ram(self, addr: int, data: bytes, step: int = 1024) -> None:
        for i in range(0, len(data), step):
            n = data[i:i + step]
            self._cmd(CMD_WRITERAM, len(n), addr + i, len(n), False, n)

    def exec_ret(self, entry: int, reply: int = 64, timeout: int = 5000) -> bytes:
        return self._cmd(CMD_RUNRAM, 0, entry, reply, reply > 0, timeout=timeout)

    def exec_noreturn(self, entry: int) -> None:
        """Start code that never returns; the device stops answering"""
        cdb = struct.pack("<BBII", 0xC0, CMD_RUNRAM, 0, entry).ljust(16, b"\0")
        self.ep_out.write(struct.pack("<IIIBBB", CBW_SIG, self.tag, 0, 0, 0, 16) + cdb, 2000)

    def read_ram(self, addr: int, n: int) -> bytes:
        self.write_ram(ROM_READ_CODE, ROM_READ_STUB)
        out = b""
        for off in range(0, n, 64):
            k = min(64, n - off)
            out += self._cmd(CMD_RUNRAM, addr + off, ROM_READ_CODE | 1, k, True)
        return out

    # Service payload (flash, PMU, resets)

    def svc(self, op: int, a0: int = 0, a1: int = 0, stage: bytes | None = None,
            timeout: int = 5000) -> tuple[int, tuple[int, ...]]:
        if self._svc is None:
            self._svc = (BUILD / "svc.bin").read_bytes()
        self.write_ram(SVC_LOAD, self._svc)
        self.write_ram(ARGS, struct.pack("<5I", SVC_MAGIC, op, a0, a1, 0) + bytes(RESULT - ARGS - 20 + 64))
        if stage is not None:
            self.write_ram(STAGE, stage)
        w = struct.unpack("<16I", self.exec_ret(SVC_LOAD | 1, 64, timeout))
        if w[0] != REPLY_MAGIC or w[1] != op:
            raise DeviceError(f"svc op {op}: bad reply {w[:3]}")
        return w[2], w

    def svc_ok(self, op: int, a0: int = 0, a1: int = 0, **kw) -> tuple[int, ...]:
        st, w = self.svc(op, a0, a1, **kw)
        if st:
            raise DeviceError(f"svc op {op} {a0:#x} {a1:#x}: {STATUS[st] if st < len(STATUS) else st}")
        return w

    def read_flash(self, addr: int, n: int, progress: bool = False) -> bytes:
        data = b""
        for off in range(0, n, SECTOR):
            k = min(SECTOR, n - off)
            self.svc_ok(OP_FLASH_READ, addr + off, k)
            data += self.read_ram(STAGE, k)
            if progress and (off // SECTOR) % 32 == 31:
                print(f"  {off + k:#x}/{n:#x}", flush=True)
        return data

    def flash_crcs(self) -> list[int]:
        crcs: list[int] = []
        for s in range(0, FLASH_SIZE // SECTOR, 256):
            self.svc_ok(OP_FLASH_CRC, s * SECTOR, 256, timeout=10000)
            crcs += struct.unpack("<256I", self.read_ram(STAGE, 1024))
        return crcs

    def flash(self, image: bytes) -> None:
        """Write the sectors of IMAGE that differ, inside WRITABLE only, then verify"""
        assert len(image) == FLASH_SIZE
        t0 = time.monotonic()
        want = [crc(image[i:i + SECTOR]) for i in range(0, FLASH_SIZE, SECTOR)]
        have = self.flash_crcs()
        diff = [i for i in range(len(want)) if want[i] != have[i]]
        skipped = [hex(i * SECTOR) for i in diff if not writable(i)]
        if skipped:
            print(f"warning: protected sectors differ and are left alone: {skipped}")
        diff = [i for i in diff if writable(i)]
        print(f"{len(diff)} sectors to write")
        for n, i in enumerate(diff):
            data = image[i * SECTOR:(i + 1) * SECTOR]
            st, _ = self.svc(OP_FLASH_SECTOR, i * SECTOR, crc(data), stage=data)
            if st not in (0, 11):
                raise DeviceError(f"sector {i * SECTOR:#x}: {STATUS[st] if st < len(STATUS) else st}")
            if n % 16 == 15:
                print(f"  {n + 1}/{len(diff)}", flush=True)
        after = self.flash_crcs()
        bad = [hex(i * SECTOR) for i in range(len(want)) if writable(i) and want[i] != after[i]]
        if bad:
            raise DeviceError(f"verify failed: {bad}")
        print(f"flash verified ({time.monotonic() - t0:.1f} s)")

    def reset(self, op: int) -> None:
        """BOOT or TO_ROM: the device drops off USB, so no reply is success"""
        try:
            st, w = self.svc(op, timeout=3000)
        except (usb.core.USBError, DeviceError):
            return
        raise DeviceError(f"reset refused: {STATUS[st] if st < len(STATUS) else st} "
                          f"pmu23/00/20={[hex(x) for x in w[3:6]]}")


def crc(b: bytes) -> int:
    return binascii.crc32(b) & 0xFFFFFFFF


def writable(sector: int) -> bool:
    return WRITABLE[0] <= sector * SECTOR < WRITABLE[1]


def confirm(yes: bool) -> None:
    if not yes and input("This overwrites flash. Type 'yes' to go on: ") != "yes":
        sys.exit("aborted")


def show_reply(raw: bytes) -> None:
    text = raw.split(b"\0", 1)[0]
    if text and all(32 <= c < 127 for c in text):
        print(f"reply: {text.decode()}")
    for i in range(0, len(raw), 16):
        print(f"  {i:02x}: {raw[i:i + 16].hex(' ')}")


KEY_NAMES = ("Up", "Down", "Left", "Right", "Centre")


def poll_keys(rom: Rom, seconds: float) -> None:
    """Load build/keys.bin once, then call it repeatedly and print every change."""
    rom.write_ram(0x806000, (BUILD / "keys.bin").read_bytes())
    print(f"polling keys for {seconds:g} s: press each key in turn (Ctrl-C stops)")
    last, n, t0 = None, 0, time.monotonic()
    try:
        while time.monotonic() - t0 < seconds:
            raw = rom.exec_ret(0x806000 | 1, 64)
            if raw[:4] != b"keys":
                raise DeviceError(f"unexpected reply {raw[:16].hex(' ')}")
            keys, adc, lr, pmu2a, pmu_err, adc_state, us = struct.unpack("<7I", raw[32:60])
            n += 1
            if adc_state == 0xFFFFFFFF:
                raise DeviceError("ADC clock gate never acked")
            state = (keys, lr, pmu_err)
            # the ADC sample jitters: report it only when the decoded keys change
            if state != last:
                names = "+".join(k for i, k in enumerate(KEY_NAMES) if keys >> i & 1) or "none"
                pmu = f"{pmu2a:#04x}" if not pmu_err else f"read failed (step {pmu_err})"
                print(f"{time.monotonic() - t0:6.2f} s  {names:16} adc {adc:#05x}  "
                      f"lr pull-up {lr & 1} pull-down {lr >> 1 & 1}  pmu2a {pmu}  ({us} us)")
                last = state
            time.sleep(0.03)
    except KeyboardInterrupt:
        pass
    print(f"{n} samples")


def num(s: str) -> int:
    return int(s, 0)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--wait", type=float, default=0, help="seconds to wait for the device")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("info", help="identify the chip and dump CPU state")
    p = sub.add_parser("run", help="load a binary into SRAM and call it (returns to ROM)")
    p.add_argument("file", type=Path)
    p.add_argument("--addr", type=num, default=0x806000)
    p.add_argument("--reply", type=int, default=64)
    p = sub.add_parser("keys", help="button test: poll the keys from SRAM, print each change")
    p.add_argument("--seconds", type=float, default=30)
    p = sub.add_parser("read32", help="read 32-bit words")
    p.add_argument("addr", type=num, nargs="+")
    p = sub.add_parser("write32", help="write a 32-bit word")
    p.add_argument("addr", type=num)
    p.add_argument("value", type=num)
    p = sub.add_parser("backup", help="read the whole 2 MiB flash to a file")
    p.add_argument("out", type=Path)
    p = sub.add_parser("flash", help="write a whole 2 MiB image (changed sectors only)")
    p.add_argument("image", type=Path)
    p.add_argument("--yes", action="store_true", help="do not ask for confirmation")
    p = sub.add_parser("patch", help="write FILE at flash OFFSET, keeping the rest of the flash")
    p.add_argument("file", type=Path)
    p.add_argument("offset", type=num)
    p.add_argument("--yes", action="store_true")
    sub.add_parser("boot", help="reset into the firmware in flash")
    sub.add_parser("rom", help="reset back into ROM USB mode")
    args = ap.parse_args()

    rom = Rom(args.wait)
    try:
        if rom.serial != SERIAL_SL6801:
            raise DeviceError(f"serial {rom.serial!r}: not an SL6801 in ROM USB mode")
        if args.cmd == "info":
            print(f"SL6801 in ROM USB mode (serial {rom.serial})")
            for k, v in zip(INFO_NAMES, rom.svc_ok(OP_INFO)[3:]):
                print(f"  {k:8} {v:#010x}")
        elif args.cmd == "run":
            data = args.file.read_bytes()
            if not (0x806000 <= args.addr and args.addr + len(data) <= 0x808000):
                print("warning: outside the 0x806000..0x808000 window the ROM leaves free")
            rom.write_ram(args.addr, data)
            t0 = time.monotonic()
            raw = rom.exec_ret(args.addr | 1, args.reply, timeout=10000)
            print(f"returned after {time.monotonic() - t0:.2f} s")
            show_reply(raw)
        elif args.cmd == "keys":
            poll_keys(rom, args.seconds)
        elif args.cmd == "read32":
            for a in args.addr:
                print(f"{a:#010x}: {rom.svc_ok(OP_READ32, a)[3]:#010x}")
        elif args.cmd == "write32":
            print(f"{args.addr:#010x}: {rom.svc_ok(OP_WRITE32, args.addr, args.value)[3]:#010x}")
        elif args.cmd == "backup":
            t0 = time.monotonic()
            data = rom.read_flash(0, FLASH_SIZE, progress=True)
            args.out.write_bytes(data)
            crcs = rom.flash_crcs()
            bad = [hex(i * SECTOR) for i in range(len(crcs)) if crc(data[i * SECTOR:(i + 1) * SECTOR]) != crcs[i]]
            if bad:
                raise DeviceError(f"read-back does not match the flash CRCs at {bad}")
            print(f"{args.out}: {len(data)} bytes, CRC-checked ({time.monotonic() - t0:.0f} s)")
        elif args.cmd == "flash":
            image = args.image.read_bytes()
            if len(image) != FLASH_SIZE:
                raise DeviceError(f"{args.image}: {len(image)} bytes, an image is {FLASH_SIZE}")
            confirm(args.yes)
            rom.flash(image)
        elif args.cmd == "patch":
            blob = args.file.read_bytes()
            lo = args.offset - args.offset % SECTOR
            hi = -(-(args.offset + len(blob)) // SECTOR) * SECTOR
            if lo < WRITABLE[0] or hi > WRITABLE[1]:
                raise DeviceError(f"[{args.offset:#x}, {args.offset + len(blob):#x}) is outside "
                                  f"the writable flash [{WRITABLE[0]:#x}, {WRITABLE[1]:#x})")
            merged = bytearray(rom.read_flash(lo, hi - lo))
            merged[args.offset - lo:args.offset - lo + len(blob)] = blob
            confirm(args.yes)
            for a in range(lo, hi, SECTOR):
                data = bytes(merged[a - lo:a - lo + SECTOR])
                st, _ = rom.svc(OP_FLASH_SECTOR, a, crc(data), stage=data)
                if st not in (0, 11):
                    raise DeviceError(f"sector {a:#x}: {STATUS[st] if st < len(STATUS) else st}")
                print(f"sector {a:#x}: {'written' if st == 0 else 'unchanged'}")
        elif args.cmd == "boot":
            rom.reset(OP_BOOT)
            print("reset into flash firmware")
        elif args.cmd == "rom":
            rom.reset(OP_TO_ROM)
            print("reset into ROM USB mode")
    finally:
        try:
            rom.close()
        except usb.core.USBError:
            pass


if __name__ == "__main__":
    try:
        main()
    except DeviceError as e:
        sys.exit(f"error: {e}")
