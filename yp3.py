# SPDX-License-Identifier: GPL-2.0-or-later
"""YP3 (SL6801) host tool: talks to the boot ROM's USB recovery mode (301a:2800).

The vendor SCSI commands (CDB 0xC0: write RAM, run RAM) were documented by
smartlink_flash (smtlink_dump.c); the flash/PMU service is auto-rockbox's
(svc/svc.c, targets/yp3/rom.py). No code is copied from smartlink_flash.
Enter ROM USB: power off, hold Down, press RESET.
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
ROM_READ_CODE = USB_DESC + 8 + 64    # the reader: 20 bytes, see tools/romread.S
# Copies cbw.data_len bytes from the address in the CDB's length field to the reply buffer:
# tools/romread.S, assembled (llvm-objdump -d to check)
ROM_READ_STUB = bytes.fromhex("d4f81022d4f81912e28004f1080040f62b331847")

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


# Player in flash (./yp3 install): boot/loader.c sits where the stock
# bootloader looks (it copies 4 KiB from LOADER_FLASH to SRAM 0x804C00 and
# calls it), and copies the player image from PLAYER_FLASH, a region that is
# erased in the stock firmware, to SRAM 0x840000.
LOADER_FLASH = 0xE430
LOADER_MAX = 0x1000
PLAYER_FLASH = 0x1A4000
PLAYER_LOAD = 0x840000


def player_flash_image(player: bytes) -> bytes:
    """64-byte header {"YP3P", length, crc32, load address} + the player."""
    hdr = struct.pack("<4sIII", b"YP3P", len(player), binascii.crc32(player), PLAYER_LOAD)
    return hdr.ljust(64, b"\0") + player


def check_writable(offset: int, blob: bytes) -> None:
    lo = offset - offset % SECTOR
    hi = -(-(offset + len(blob)) // SECTOR) * SECTOR
    if lo < WRITABLE[0] or hi > WRITABLE[1]:
        raise DeviceError(f"[{offset:#x}, {offset + len(blob):#x}) is outside "
                          f"the writable flash [{WRITABLE[0]:#x}, {WRITABLE[1]:#x})")


def write_at(rom: "Rom", offset: int, blob: bytes) -> None:
    """Write blob at offset, keeping the rest of each sector; changed sectors only."""
    lo = offset - offset % SECTOR
    hi = -(-(offset + len(blob)) // SECTOR) * SECTOR
    merged = bytearray(rom.read_flash(lo, hi - lo))
    merged[offset - lo:offset - lo + len(blob)] = blob
    for a in range(lo, hi, SECTOR):
        data = bytes(merged[a - lo:a - lo + SECTOR])
        st, _ = rom.svc(OP_FLASH_SECTOR, a, crc(data), stage=data)
        if st not in (0, 11):
            raise DeviceError(f"sector {a:#x}: {STATUS[st] if st < len(STATUS) else st}")
        print(f"sector {a:#x}: {'written' if st == 0 else 'unchanged'}")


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
    rom.write_ram(0x807B00, bytes(8))    # clear the payload's state: set up the LCD on the first call
    print(f"polling keys for {seconds:g} s: press each key in turn (Ctrl-C stops)")
    last, n, t0 = None, 0, time.monotonic()
    try:
        while time.monotonic() - t0 < seconds:
            raw = rom.exec_ret(0x806000 | 1, 64)
            if raw[:4] != b"keys":
                raise DeviceError(f"unexpected reply {raw[:16].hex(' ')}")
            keys, adc, lr, pmu2a, pmu_err, adc_state, us, lcd_err = struct.unpack("<8I", raw[32:64])
            n += 1
            if adc_state == 0xFFFFFFFF:
                raise DeviceError("ADC clock gate never acked")
            if lcd_err:
                raise DeviceError(f"LCD step {lcd_err} failed (codes as for ./yp3 run)")
            state = (keys, lr, pmu_err)
            # the ADC sample jitters: report it only when the decoded keys change
            if state != last:
                names = "+".join(k for i, k in enumerate(KEY_NAMES) if keys >> i & 1) or "none"
                pmu = f"{pmu2a:#04x}" if not pmu_err else f"read failed (step {pmu_err})"
                print(f"{time.monotonic() - t0:6.2f} s  {names:16} adc {adc:#05x}  "
                      f"lr pull-up {lr & 1} pull-down {lr >> 1 & 1}  pmu2a {pmu}  ({us} us)"
                      + ("  [ADC started]" if adc_state == 1 else ""))
                last = state
            time.sleep(0.03)
    except KeyboardInterrupt:
        pass
    print(f"{n} samples")


SD_ERRORS = {-1: "bad argument", -2: "timeout", -3: "controller error", -4: "bad response",
             -5: "card status error", -7: "controller state", -8: "unsupported card"}
SD_BUF, SD_ARGS = 0x807800, 0x807A00


def sd_call(rom: Rom, op: int, lba: int = 0) -> tuple[int, ...]:
    rom.write_ram(SD_ARGS, struct.pack("<2I", op, lba))
    w = struct.unpack("<16I", rom.exec_ret(0x806000 | 1, 64, timeout=10000))
    if w[0] != 0x4453:
        raise DeviceError(f"unexpected reply {w[:4]}")
    rc = w[1] - (1 << 32) if w[1] >> 31 else w[1]
    if rc:
        raise DeviceError(f"SD op {op}: {SD_ERRORS.get(rc, rc)} (rc {rc}, step {w[2]}, {w[10]} us)")
    return w


def sd_sector(rom: Rom, lba: int) -> bytes:
    sd_call(rom, 2, lba)
    return rom.read_ram(SD_BUF, 512)


def sd_test(rom: Rom, dumps: list[int]) -> None:
    """Load build/sd.bin, discover the card, decode its partition table and boot sector."""
    rom.write_ram(0x806000, (BUILD / "sd.bin").read_bytes())
    w = sd_call(rom, 1)
    sectors, ocr, rca, us, ccs = w[3], w[4], w[5], w[10], w[11]
    kind = "SDHC/SDXC" if ccs else "SDSC"
    print(f"card: {kind}, {sectors} sectors = {sectors * 512 / 1e9:.2f} GB, "
          f"OCR {ocr:#010x}, RCA {rca:#06x}, CSD {' '.join(f'{c:08x}' for c in w[6:10])} ({us / 1000:.0f} ms)")
    mbr = sd_sector(rom, 0)
    print(f"sector 0: signature {mbr[510:512].hex()} ({'ok' if mbr[510:512] == b'\x55\xaa' else 'MISSING'})")
    boot_lba = 0
    if mbr[0x52:0x5A] == b"FAT32   " or mbr[0x36:0x3B] == b"FAT16":
        print("sector 0 is itself a FAT boot sector (no partition table)")
    else:
        for i in range(4):
            e = mbr[0x1BE + 16 * i:0x1CE + 16 * i]
            ptype, start, size = e[4], *struct.unpack("<II", e[8:16])
            if ptype:
                print(f"  partition {i + 1}: type {ptype:#04x}, start {start}, "
                      f"{size} sectors ({size * 512 / 1e9:.2f} GB)")
                if not boot_lba:
                    boot_lba = start
    bs = mbr if not boot_lba else sd_sector(rom, boot_lba)
    bps, spc, reserved, nfats = struct.unpack("<HBHB", bs[11:17])
    fat32 = bs[0x52:0x5A] == b"FAT32   "
    label = (bs[0x47:0x52] if fat32 else bs[0x2B:0x36]).decode("ascii", "replace").strip()
    fstype = (bs[0x52:0x5A] if fat32 else bs[0x36:0x3E]).decode("ascii", "replace").strip()
    print(f"boot sector at {boot_lba}: OEM {bs[3:11].decode('ascii', 'replace')!r}, "
          f"{fstype or '?'}, label {label!r}, {bps} B/sector, {spc} sectors/cluster, "
          f"{reserved} reserved, {nfats} FATs, signature {bs[510:512].hex()}")
    for lba in dumps:
        data = sd_sector(rom, lba)
        print(f"sector {lba}:")
        for i in range(0, 512, 16):
            row = data[i:i + 16]
            print(f"  {i:03x}: {row.hex(' ')}  {''.join(chr(c) if 32 <= c < 127 else '.' for c in row)}")


PLAYER_BASE, PLAYER_ARGS, PLAYER_OUT = 0x840000, 0x83C000, 0x83C100


def load_player(rom: Rom) -> None:
    image = (BUILD / "player.bin").read_bytes()
    if PLAYER_BASE + len(image) > 0x878000:
        raise DeviceError("player image too large")
    rom.write_ram(PLAYER_BASE, image)


def player_call(rom: Rom, op: int, a0: int = 0, a1: int = 0) -> tuple[int, list[int]]:
    rom.write_ram(PLAYER_ARGS, struct.pack("<3I", op, a0, a1))
    w = struct.unpack("<16I", rom.exec_ret(PLAYER_BASE | 1, 64, timeout=20000))
    if w[0] != 0x59414C50:
        raise DeviceError(f"unexpected reply {w[:4]}")
    rc = w[2] - (1 << 32) if w[2] >> 31 else w[2]
    print(f"op {op}: rc {rc} ({w[3] / 1000:.0f} ms)")
    return rc, list(w[4:])


def player_test(rom: Rom, test: str, folder: int, mp3_only: bool) -> None:
    load_player(rom)
    if test == "list":
        rc, r = player_call(rom, 1, folder, int(mp3_only))
        if rc:
            raise DeviceError(f"list failed: {rc}")
        n, root, size = r[0], r[1], r[2]
        shown = min(n, (0x840000 - PLAYER_OUT) // size)
        raw = rom.read_ram(PLAYER_OUT, shown * size)
        print(f"{n} entries (root cluster {root}):")
        for i in range(shown):
            e = raw[i * size:(i + 1) * size]
            name = e[:64].split(b"\0", 1)[0].decode("ascii", "replace")
            cluster, length, is_dir = struct.unpack("<IIB", e[64:73])
            print(f"  {'DIR ' if is_dir else '    '}{name:40} cluster {cluster:<8} {'' if is_dir else length}")
    elif test == "tone":
        print("playing 1 s of 440 Hz at -30 dBFS")
        rc, r = player_call(rom, 2)
        if rc:
            raise DeviceError(f"tone failed: {rc:#x}")
        print(f"last 50 ms buffer took {r[0]} us (expect ~50000)")
    elif test == "decode":
        rc, r = player_call(rom, 1, folder, 1)
        if rc or not r[0]:
            raise DeviceError("no MP3 to decode in that folder")
        raw = rom.read_ram(PLAYER_OUT, r[2] * r[0])
        for i in range(r[0]):
            e = raw[i * r[2]:(i + 1) * r[2]]
            cluster, length, is_dir = struct.unpack("<IIB", e[64:73])
            if not is_dir:
                break
        else:
            raise DeviceError("only folders there: pass --dir CLUSTER")
        name = e[:64].split(b"\0", 1)[0].decode("ascii", "replace")
        rc, r = player_call(rom, 3, cluster, length)
        frames, hz, ch, kbps, total, worst, samples = r[:7]
        print(f"{name}: {frames} frames, {hz} Hz, {ch} ch, {kbps} kbps")
        if frames:
            audio_ms = samples / max(hz, 1) * 1000
            print(f"decode {total / 1000:.0f} ms for {audio_ms:.0f} ms of audio "
                  f"({total / 1000 / audio_ms * 100:.1f}% of real time), worst frame {worst} us")
        if rc:
            raise DeviceError(f"decode error {rc}")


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
    p = sub.add_parser("sd", help="SD card test: discover the card, read sectors (read only)")
    p.add_argument("--dump", type=num, action="append", default=[], metavar="LBA",
                   help="also hex-dump this sector (repeatable)")
    p = sub.add_parser("player-test", help="player self-tests over USB: list, tone, decode")
    p.add_argument("test", choices=["list", "tone", "decode"])
    p.add_argument("--dir", type=num, default=0, help="folder cluster for list (0 = root)")
    p.add_argument("--all", action="store_true", help="list all files, not only .mp3")
    sub.add_parser("player", help="load the MP3 player into SRAM and run it (takes over the device)")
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
    p = sub.add_parser("install", help="put the player in flash so it starts at power on")
    p.add_argument("--player", type=Path, default=ROOT / "build/player.bin")
    p.add_argument("--loader", type=Path, default=ROOT / "build/loader.bin")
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
        elif args.cmd == "sd":
            sd_test(rom, args.dump)
        elif args.cmd == "player-test":
            player_test(rom, args.test, args.dir, not args.all)
        elif args.cmd == "player":
            load_player(rom)
            # Set the player's clock from this PC's local time (mailbox "TIME").
            t = time.localtime()
            rom.write_ram(PLAYER_ARGS, struct.pack("<8I", 0x454D4954, t.tm_year, t.tm_mon, t.tm_mday,
                                                   t.tm_hour, t.tm_min, t.tm_sec, (t.tm_wday + 1) % 7))
            rom.exec_noreturn(PLAYER_BASE + 4 | 1)
            print("player started: the device has left ROM USB mode (Down+RESET to return)")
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
            check_writable(args.offset, blob)
            confirm(args.yes)
            write_at(rom, args.offset, blob)
        elif args.cmd == "install":
            image = player_flash_image(args.player.read_bytes())
            loader = args.loader.read_bytes()
            if len(loader) > LOADER_MAX:
                raise DeviceError(f"{args.loader} is {len(loader)} bytes; the bootloader copies {LOADER_MAX}")
            check_writable(PLAYER_FLASH, image)
            check_writable(LOADER_FLASH, loader)
            print(f"player {len(image)} bytes at {PLAYER_FLASH:#x}, loader {len(loader)} bytes at {LOADER_FLASH:#x}")
            confirm(args.yes)
            write_at(rom, PLAYER_FLASH, image)     # image first: the loader checks its CRC
            write_at(rom, LOADER_FLASH, loader)
            for at, blob in ((PLAYER_FLASH, image), (LOADER_FLASH, loader)):
                start = at - at % SECTOR
                back = rom.read_flash(start, -(-(at + len(blob) - start) // SECTOR) * SECTOR)
                if back[at - start:at - start + len(blob)] != blob:
                    raise DeviceError(f"read-back of {at:#x} does not match")
            print("read back: both match. Press RESET (without Down) to start the player from flash.")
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
