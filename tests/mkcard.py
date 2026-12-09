# SPDX-License-Identifier: GPL-2.0-or-later
# /// script
# requires-python = ">=3.12"
# dependencies = ["pillow"]
# ///
"""Make a small FAT32 SD card image full of generated test data.

    uv run tests/mkcard.py OUT.img [bad]

Everything on it is made here: MP3s are silent frames (valid headers, empty
audio), the cover is a generated gradient, the tags are made up. So the tests
never need real music. The image has an MBR and one FAT32 partition, like a
real card, and Linux mounts it (sudo mount -o loop,offset=1048576,ro OUT.img).

With "bad", player.cfg has an error on line 3 (for the config test). With
"demo", it holds a made-up music library for the screen images.
"""
import io
import struct
import sys

from PIL import Image

SECTOR = 512
PART_LBA = 2048                     # 1 MiB in, as card formatters do
SECTORS = 70000 + PART_LBA          # just over FAT32's 65525-cluster minimum
RESERVED, NFATS = 32, 2
DIR_BYTES = 2 * SECTOR              # subfolders; the root is one cluster


# ---- test files -----------------------------------------------------------
def mp3_frames(n: int, hz: int, mono: bool) -> bytes:
    """n silent MPEG-1 Layer III frames at 128 kbit/s: side info all zero,
    so the decoder outputs silence."""
    rate_bits = {44100: 0, 48000: 1, 32000: 2}[hz]
    size = 144 * 128000 // hz
    hdr = bytes([0xFF, 0xFB, 0x90 | rate_bits << 2, 0xC0 if mono else 0x00])
    return (hdr + bytes(size - 4)) * n


def demo_cover(hue: int) -> bytes:
    """An abstract generated cover: rings on a colour wash."""
    from PIL import ImageDraw
    img = Image.new("HSV", (80, 80))
    img.putdata([((hue + x // 4) % 256, 160 + y // 2, 90 + x + y // 2) for y in range(80) for x in range(80)])
    img = img.convert("RGB")
    d = ImageDraw.Draw(img)
    for r in range(34, 4, -6):
        d.ellipse((40 - r, 40 - r, 40 + r, 40 + r), outline=(255, 255, 255) if r % 12 == 10 else (20, 20, 30), width=2)
    out = io.BytesIO()
    img.save(out, "JPEG", quality=92, progressive=False)
    return out.getvalue()


def jpeg_cover(w: int = 80, h: int = 80) -> bytes:
    img = Image.new("RGB", (w, h))
    img.putdata([(x * 255 // (w - 1), y * 255 // (h - 1), 128) for y in range(h) for x in range(w)])
    out = io.BytesIO()
    img.save(out, "JPEG", quality=90, progressive=False)
    return out.getvalue()


def id3_frame(fid: str, body: bytes) -> bytes:
    return fid.encode() + struct.pack(">I", len(body)) + b"\0\0" + body


def id3v23(title: str, artist: str, cover: bytes | None) -> bytes:
    frames = id3_frame("TIT2", b"\x01" + title.encode("utf-16"))      # UTF-16 with BOM
    frames += id3_frame("TPE1", b"\x00" + artist.encode("latin-1"))
    if cover:
        frames += id3_frame("APIC", b"\x00image/jpeg\x00\x03\x00" + cover)
    size = len(frames)
    syncsafe = bytes((size >> s) & 0x7F for s in (21, 14, 7, 0))
    return b"ID3\x03\x00\x00" + syncsafe + frames


CFG_GOOD = b"""# test config
name = Test Owner
title = Hello
greeting = Have fun
background = #102030
volume = 7
clock = 12
mystery_key = ignored
"""
CFG_BAD = b"name = Test Owner\nvolume = 7\nvolume = 99\nclock = 12\n"


# ---- FAT32 ------------------------------------------------------------------
class Fat32:
    def __init__(self, sectors: int) -> None:
        self.n = sectors
        self.fat_sectors = (sectors // 128) + 1     # generous: one entry per sector
        self.data = RESERVED + NFATS * self.fat_sectors
        self.clusters = sectors - self.data
        self.img = bytearray(sectors * SECTOR)
        self.fat = [0x0FFFFFF8, 0x0FFFFFFF]
        self.dirs: dict[int, list[bytes]] = {}

    def alloc(self, nbytes: int) -> int:
        count = max(1, -(-nbytes // SECTOR))
        first = len(self.fat)
        self.fat += list(range(first + 1, first + count)) + [0x0FFFFFFF]
        return first

    def write(self, cluster: int, data: bytes) -> None:
        off = (self.data + cluster - 2) * SECTOR
        self.img[off:off + len(data)] = data

    @staticmethod
    def short_name(i: int, name: str) -> bytes:
        base, _, ext = name.rpartition(".") if "." in name else (name, "", "")
        return (f"F{i:06d}"[:8].ljust(8) + ext.upper()[:3].ljust(3)).encode()

    def entries(self, name: str, short: bytes, attr: int, cluster: int, size: int) -> bytes:
        csum = 0
        for b in short:
            csum = (((csum & 1) << 7) + (csum >> 1) + b) & 0xFF
        units = list(name.encode("utf-16-le"))
        chars = [units[i] | units[i + 1] << 8 for i in range(0, len(units), 2)]
        if len(chars) % 13:
            chars.append(0)             # NUL only when the name does not fill the last piece
        chars += [0xFFFF] * (-len(chars) % 13)
        parts = [chars[i:i + 13] for i in range(0, len(chars), 13)]
        out = b""
        for seq in range(len(parts), 0, -1):
            c = parts[seq - 1]
            e = bytearray(32)
            e[0] = seq | (0x40 if seq == len(parts) else 0)
            e[11], e[13] = 0x0F, csum
            for k, pos in enumerate((1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30)):
                struct.pack_into("<H", e, pos, c[k])
            out += bytes(e)
        return out + short + struct.pack("<BBBHHHHHHHI", attr, 0, 0, 0, 0, 0, cluster >> 16,
                                         0, 0, cluster & 0xFFFF, size)

    def mkdir(self, parent: int, name: str) -> int:
        c = self.alloc(DIR_BYTES)       # two clusters: the reader must follow the chain
        self.dirs[c] = [self.short_entry(b".          ", 0x10, c),
                        self.short_entry(b"..         ", 0x10, 0 if parent == 2 else parent)]
        self.add(parent, name, 0x10, c, 0)
        return c

    @staticmethod
    def short_entry(short: bytes, attr: int, cluster: int) -> bytes:
        return short + struct.pack("<BBBHHHHHHHI", attr, 0, 0, 0, 0, 0, cluster >> 16,
                                   0, 0, cluster & 0xFFFF, 0)

    def add(self, parent: int, name: str, attr: int, cluster: int, size: int) -> None:
        i = sum(len(v) for v in self.dirs.values())
        self.dirs[parent].append(self.entries(name, self.short_name(i, name), attr, cluster, size))

    def file(self, parent: int, name: str, data: bytes) -> None:
        c = self.alloc(len(data))
        self.write(c, data)
        self.add(parent, name, 0x20, c, len(data))

    def finish(self) -> bytes:
        for c, ents in self.dirs.items():
            blob = b"".join(ents)
            assert len(blob) <= (SECTOR if c == 2 else DIR_BYTES), "test folder too big"
            self.write(c, blob)
        bs = bytearray(SECTOR)
        bs[0:3] = b"\xEB\x58\x90"
        bs[3:11] = b"YP3TEST "
        struct.pack_into("<HBHBHHBHHHII", bs, 11, SECTOR, 1, RESERVED, NFATS, 0, 0, 0xF8,
                         0, 63, 255, PART_LBA, self.n)
        struct.pack_into("<IHHIHH", bs, 36, self.fat_sectors, 0, 0, 2, 1, 6)
        bs[64], bs[66] = 0x80, 0x29
        bs[71:82] = b"YP3 TEST   "
        bs[82:90] = b"FAT32   "
        bs[510:512] = b"\x55\xAA"
        self.img[0:SECTOR] = bs
        self.img[6 * SECTOR:7 * SECTOR] = bs
        fsinfo = bytearray(SECTOR)
        struct.pack_into("<I", fsinfo, 0, 0x41615252)
        struct.pack_into("<III", fsinfo, 484, 0x61417272, 0xFFFFFFFF, 0xFFFFFFFF)
        fsinfo[510:512] = b"\x55\xAA"
        self.img[SECTOR:2 * SECTOR] = fsinfo
        fat = struct.pack(f"<{len(self.fat)}I", *self.fat)
        for k in range(NFATS):
            off = (RESERVED + k * self.fat_sectors) * SECTOR
            self.img[off:off + len(fat)] = fat
        return bytes(self.img)


CFG_DEMO = b"""title = This belongs to
name = Sam Student
greeting = Embedded Systems 101
"""

DEMO = {
    "Field Recordings": [("01 Rain on a Tin Roof.mp3", "Rain on a Tin Roof", "The Test Signals"),
                         ("02 Harbour at Dawn.mp3", "Harbour at Dawn", "The Test Signals"),
                         ("03 Night Train.mp3", "Night Train", "The Test Signals")],
    "Lab Sessions": [("01 Square Wave Waltz.mp3", "Square Wave Waltz", "Pull-Up Resistors"),
                     ("02 Interrupt Handler.mp3", "Interrupt Handler", "Pull-Up Resistors")],
    "Podcasts": [],
}


def demo_card() -> bytes:
    fs = Fat32(SECTORS - PART_LBA)
    fs.fat.append(0x0FFFFFFF)
    fs.dirs[2] = [fs.short_entry(b"YP3 DEMO   ", 0x08, 0)]
    fs.file(2, "player.cfg", CFG_DEMO)
    for i, (folder, tracks) in enumerate(DEMO.items()):
        c = fs.mkdir(2, folder)
        for j, (name, title, artist) in enumerate(tracks):
            fs.file(c, name, id3v23(title, artist, demo_cover(40 * i + 90 * j)) + mp3_frames(20, 44100, False))
    for name in ("Chiptune Demo.mp3", "Sine Sweep.mp3"):
        fs.file(2, name, mp3_frames(20, 44100, False))
    return with_mbr(fs.finish())


def with_mbr(part: bytes) -> bytes:
    mbr = bytearray(SECTOR)
    mbr[446:462] = struct.pack("<B3sB3sII", 0, b"\0\0\0", 0x0C, b"\0\0\0", PART_LBA, len(part) // SECTOR)
    mbr[510:512] = b"\x55\xAA"
    return bytes(mbr) + bytes((PART_LBA - 1) * SECTOR) + part


def card(bad: bool) -> bytes:
    fs = Fat32(SECTORS - PART_LBA)
    fs.fat.append(0x0FFFFFFF)       # cluster 2: the root folder
    fs.dirs[2] = [fs.short_entry(b"YP3 TEST   ", 0x08, 0)]
    fs.file(2, "player.cfg", CFG_BAD if bad else CFG_GOOD)
    fs.file(2, "notes.txt", b"not an mp3\n")
    music = fs.mkdir(2, "Music")
    cover = jpeg_cover()
    fs.file(music, "02 Second Track.mp3", id3v23("Café Song", "Test Artist", None)
            + mp3_frames(30, 32000, True))
    fs.file(music, "01 First Track With A Long Name.mp3",
            id3v23("First Track", "Test Artist", cover) + mp3_frames(40, 44100, False))
    fs.file(music, "no tag.MP3", mp3_frames(10, 48000, False))
    # Longer than FAT_NAME_MAX: the player cuts the name, so ".mp3" is lost
    fs.file(music, "Zz Long Name Past The Sixty Three Character Limit Of The Player.mp3",
            mp3_frames(10, 44100, False))
    fs.mkdir(music, "Empty Folder")
    return with_mbr(fs.finish())


if __name__ == "__main__":
    with open(sys.argv[1], "wb") as f:
        kind = sys.argv[2] if len(sys.argv) > 2 else ""
        f.write(demo_card() if kind == "demo" else card(kind == "bad"))
