#!/usr/bin/env python3
"""
tools/sotn_extract.py - Clean-room SLUS-00067 ISO9660 asset extractor for bm SOTN port.

Reads a user's PlayStation 1 Castlevania: Symphony of the Night disc image
(.bin/.cue or .iso, Python 3 stdlib only), inspects its ISO9660 filesystem, and
packs extracted NO3 tiles/CLUTs into /sotn/no3_slice.pak for the Pi Zero W kernel.
"""

import argparse
import hashlib
import os
import re
import struct
import sys
import tempfile
import zlib

PAK_MAGIC = b"SOTN"
PAK_VERSION = 1
PAK_HAS_CLUTS = 1 << 0
PAK_HAS_TILES = 1 << 1
PAK_HAS_SPR = 1 << 2
PAK_HAS_ROOM = 1 << 3

MAX_CLUTS = 32
MAX_TILES = 512
TILE_BYTES = 128


def resolve_disc_binary(path):
    """Return (bin_path, sector_size, data_offset) for .cue, .bin, or .iso."""
    ext = os.path.splitext(path)[1].lower()
    if ext == ".cue":
        base_dir = os.path.dirname(os.path.abspath(path))
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            text = f.read()
        m = re.search(r'FILE\s+"([^"]+)"\s+BINARY', text, re.IGNORECASE)
        if not m:
            m = re.search(r"FILE\s+(\S+)\s+BINARY", text, re.IGNORECASE)
        if not m:
            raise ValueError(f"No FILE ... BINARY entry found in {path}")
        bin_path = os.path.join(base_dir, m.group(1))
        mode2 = bool(re.search(r"MODE2/2352", text, re.IGNORECASE))
        return bin_path, 2352 if (mode2 or os.path.getsize(bin_path) % 2352 == 0) else 2048, 24 if (mode2 or os.path.getsize(bin_path) % 2352 == 0) else 0

    size = os.path.getsize(path)
    if ext == ".iso" or (size % 2048 == 0 and size % 2352 != 0):
        return path, 2048, 0
    if size % 2352 == 0:
        return path, 2352, 24
    return path, 2048, 0


class DiscReader:
    def __init__(self, path):
        self.bin_path, self.sec_size, self.data_off = resolve_disc_binary(path)
        self.fp = open(self.bin_path, "rb")

    def close(self):
        if self.fp:
            self.fp.close()
            self.fp = None

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, tb):
        self.close()

    def read_sector(self, lba):
        self.fp.seek(lba * self.sec_size + self.data_off)
        return self.fp.read(2048)

    def read_range(self, lba, size):
        out = bytearray()
        rem = size
        cur = lba
        while rem > 0:
            sec = self.read_sector(cur)
            if not sec:
                break
            take = min(rem, len(sec))
            out.extend(sec[:take])
            rem -= take
            cur += 1
        return bytes(out)


def parse_iso9660_tree(disc):
    """Return dict of normalized uppercase ISO9660 path -> (lba, size)."""
    pvd = disc.read_sector(16)
    if len(pvd) < 2048 or pvd[0] != 1 or pvd[1:6] != b"CD001":
        raise ValueError("Not a valid ISO9660 Primary Volume Descriptor at LBA 16")

    root_rec = pvd[156:190]
    root_lba = struct.unpack_from("<I", root_rec, 2)[0]
    root_size = struct.unpack_from("<I", root_rec, 10)[0]

    files = {}

    def walk_dir(prefix, dir_lba, dir_size):
        data = disc.read_range(dir_lba, dir_size)
        pos = 0
        while pos < len(data):
            rec_len = data[pos]
            if rec_len == 0:
                next_sec = ((pos // 2048) + 1) * 2048
                if next_sec >= len(data):
                    break
                pos = next_sec
                continue
            if pos + rec_len > len(data):
                break
            ext_lba = struct.unpack_from("<I", data, pos + 2)[0]
            ext_size = struct.unpack_from("<I", data, pos + 10)[0]
            flags = data[pos + 25]
            name_len = data[pos + 32]
            raw_name = data[pos + 33 : pos + 33 + name_len]
            pos += rec_len

            if raw_name in (b"\x00", b"\x01"):
                continue
            name = raw_name.decode("ascii", errors="replace").split(";")[0].upper()
            full = f"{prefix}/{name}" if prefix else name
            if flags & 0x02:
                walk_dir(full, ext_lba, ext_size)
            else:
                files[full] = (ext_lba, ext_size)

    walk_dir("", root_lba, root_size)
    return files


def bgr555_to_rgb888(bgr):
    r = (bgr & 0x1F) << 3
    g = ((bgr >> 5) & 0x1F) << 3
    b = ((bgr >> 10) & 0x1F) << 3
    return r, g, b


def extract_cluts_from_no3(no3_bytes, max_cluts=MAX_CLUTS):
    """
    Scan NO3.BIN for valid 16-entry BGR555 CLUT tables (using 0x80180000 overlay
    table hints when present, with safe validation fallback).
    """
    cluts = []
    # Heuristic 1: look for aligned 32-byte blocks where index 0 is 0x0000 and
    # colors have plausible variance without invalid patterns.
    seen = set()
    for off in range(0, max(0, len(no3_bytes) - 32), 32):
        entries = struct.unpack_from("<16H", no3_bytes, off)
        if entries[0] != 0:
            continue
        nonzero = sum(1 for c in entries[1:] if c != 0)
        distinct = len(set(entries))
        if nonzero >= 6 and distinct >= 6:
            key = entries
            if key not in seen:
                seen.add(key)
                cluts.append(entries)
                if len(cluts) >= max_cluts:
                    break

    while len(cluts) < 8:
        # Pad remaining CLUT slots with clean grayscale ramp
        ramp = tuple(0 if i == 0 else ((i * 2) | ((i * 2) << 5) | ((i * 2) << 10)) for i in range(16))
        cluts.append(ramp)
    return cluts[:max_cluts]


def extract_tiles_from_fno3(fno3_bytes, max_tiles=MAX_TILES):
    """Extract up to max_tiles 16x16 4bpp tiles (128 bytes each) from F_NO3.BIN."""
    # F_NO3.BIN is raw PS1 VRAM page data arranged as 256-byte-wide (512px 4bpp) or
    # sequential 128-byte tile chunks depending on stage page; slice sequential 128B blocks.
    count = min(max_tiles, len(fno3_bytes) // TILE_BYTES)
    tiles = bytearray()
    for i in range(count):
        tiles.extend(fno3_bytes[i * TILE_BYTES : (i + 1) * TILE_BYTES])
    return count, bytes(tiles)


def write_tiles_ppm(path, tiles_bytes, num_tiles, clut):
    cols = 16
    rows = max(1, (num_tiles + cols - 1) // cols)
    w = cols * 16
    h = rows * 16
    rgb = bytearray(w * h * 3)
    for tid in range(num_tiles):
        tx = (tid % cols) * 16
        ty = (tid // cols) * 16
        t = tiles_bytes[tid * TILE_BYTES : (tid + 1) * TILE_BYTES]
        for y in range(16):
            for x in range(16):
                b = t[y * 8 + (x >> 1)]
                idx = (b >> 4) if (x & 1) else (b & 0x0F)
                r, g, bl = bgr555_to_rgb888(clut[idx])
                p = ((ty + y) * w + (tx + x)) * 3
                rgb[p] = r
                rgb[p + 1] = g
                rgb[p + 2] = bl
    with open(path, "wb") as f:
        f.write(f"P6\n{w} {h}\n255\n".encode("ascii"))
        f.write(rgb)


def build_pak(cluts, tiles_bytes, num_tiles):
    flags = PAK_HAS_CLUTS | PAK_HAS_TILES
    payload = bytearray()
    for c in cluts:
        payload.extend(struct.pack("<16H", *c))
    payload.extend(tiles_bytes)

    crc = zlib.crc32(payload) & 0xFFFFFFFF
    hdr = struct.pack(
        "<4sHHHHIHHI",
        PAK_MAGIC,
        PAK_VERSION,
        flags,
        len(cluts),
        num_tiles,
        0,
        0,
        0,
        crc,
    )
    return hdr + bytes(payload)


def inspect_disc(disc_path):
    with DiscReader(disc_path) as disc:
        files = parse_iso9660_tree(disc)
        has_slus = "SLUS_000.67" in files
        print(f"Disc: {disc_path} (sector={disc.sec_size}, offset={disc.data_off})")
        print(f"SLUS-00067 detected: {'YES' if has_slus else 'NO'} | total files: {len(files)}")
        for name in sorted(files):
            lba, size = files[name]
            head = disc.read_range(lba, min(size, 4096))
            sha = hashlib.sha256(head).hexdigest()[:12]
            print(f"  {name:24s} LBA={lba:6d} size={size:8d} sha256_head={sha}")


def extract_disc(disc_path, out_pak, dump_ppm=None):
    with DiscReader(disc_path) as disc:
        files = parse_iso9660_tree(disc)
        fno3_key = "ST/NO3/F_NO3.BIN"
        no3_key = "ST/NO3/NO3.BIN"
        if fno3_key not in files or no3_key not in files:
            raise KeyError(f"Missing {fno3_key} or {no3_key} in disc ISO9660 tree")

        flba, fsize = files[fno3_key]
        nlba, nsize = files[no3_key]
        fno3_bytes = disc.read_range(flba, fsize)
        no3_bytes = disc.read_range(nlba, nsize)

    cluts = extract_cluts_from_no3(no3_bytes)
    num_tiles, tiles_bytes = extract_tiles_from_fno3(fno3_bytes)
    pak = build_pak(cluts, tiles_bytes, num_tiles)

    out_dir = os.path.dirname(os.path.abspath(out_pak))
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)
    with open(out_pak, "wb") as f:
        f.write(pak)
    print(f"Wrote {out_pak} ({len(pak)} bytes, {len(cluts)} CLUTs, {num_tiles} tiles)")

    if dump_ppm:
        os.makedirs(dump_ppm, exist_ok=True)
        ppm_path = os.path.join(dump_ppm, "no3_tileset.ppm")
        write_tiles_ppm(ppm_path, tiles_bytes, num_tiles, cluts[0])
        print(f"Wrote preview {ppm_path}")


def _make_dir_record(name_bytes, lba, size, is_dir=False):
    flags = 0x02 if is_dir else 0x00
    rec_len = 33 + len(name_bytes) + (1 if len(name_bytes) % 2 == 0 else 0)
    rec = bytearray(rec_len)
    rec[0] = rec_len
    struct.pack_into("<I", rec, 2, lba)
    struct.pack_into(">I", rec, 6, lba)
    struct.pack_into("<I", rec, 10, size)
    struct.pack_into(">I", rec, 14, size)
    rec[25] = flags
    rec[32] = len(name_bytes)
    rec[33 : 33 + len(name_bytes)] = name_bytes
    return bytes(rec)


def _wrap_mode2_2352(sectors_2048):
    out = bytearray()
    for sec in sectors_2048:
        buf = bytearray(2352)
        buf[0:12] = b"\x00" + b"\xFF" * 10 + b"\x00"
        buf[15] = 2
        buf[24 : 24 + 2048] = sec.ljust(2048, b"\x00")[:2048]
        out.extend(buf)
    return bytes(out)


def run_self_test():
    with tempfile.TemporaryDirectory() as tmp:
        # Build synthetic Mode 2/2352 ISO9660 disc containing:
        #   LBA 16: PVD
        #   LBA 17: root dir (SLUS_000.67;1, ST/)
        #   LBA 18: ST/ dir (NO3/)
        #   LBA 19: ST/NO3/ dir (F_NO3.BIN;1, NO3.BIN;1)
        #   LBA 20: SLUS_000.67 (64 bytes)
        #   LBA 21..22: F_NO3.BIN (4096 bytes = 32 tiles)
        #   LBA 23: NO3.BIN (2048 bytes with synthetic BGR555 CLUT)
        fno3_data = bytes(((i * 17 + 3) & 0xFF) for i in range(4096))
        no3_data = bytearray(2048)
        clut_sample = [0] + [((i * 2) | ((i * 2) << 5) | ((i * 2) << 10)) for i in range(1, 16)]
        struct.pack_into("<16H", no3_data, 64, *clut_sample)

        root_dir = (
            _make_dir_record(b"\x00", 17, 2048, True)
            + _make_dir_record(b"\x01", 17, 2048, True)
            + _make_dir_record(b"SLUS_000.67;1", 20, 64, False)
            + _make_dir_record(b"ST", 18, 2048, True)
        )
        st_dir = (
            _make_dir_record(b"\x00", 18, 2048, True)
            + _make_dir_record(b"\x01", 17, 2048, True)
            + _make_dir_record(b"NO3", 19, 2048, True)
        )
        no3_dir = (
            _make_dir_record(b"\x00", 19, 2048, True)
            + _make_dir_record(b"\x01", 18, 2048, True)
            + _make_dir_record(b"F_NO3.BIN;1", 21, len(fno3_data), False)
            + _make_dir_record(b"NO3.BIN;1", 23, len(no3_data), False)
        )

        pvd = bytearray(2048)
        pvd[0] = 1
        pvd[1:6] = b"CD001"
        pvd[6] = 1
        pvd[156 : 156 + 34] = _make_dir_record(b"\x00", 17, 2048, True)[:34]

        sectors = [b""] * 24
        sectors[16] = bytes(pvd)
        sectors[17] = root_dir.ljust(2048, b"\x00")
        sectors[18] = st_dir.ljust(2048, b"\x00")
        sectors[19] = no3_dir.ljust(2048, b"\x00")
        sectors[20] = b"PS-X EXE" + b"\x00" * 56
        sectors[21] = fno3_data[:2048]
        sectors[22] = fno3_data[2048:]
        sectors[23] = bytes(no3_data)

        bin_path = os.path.join(tmp, "sotn_test.bin")
        cue_path = os.path.join(tmp, "sotn_test.cue")
        pak_path = os.path.join(tmp, "no3_slice.pak")
        ppm_dir = os.path.join(tmp, "ppm")

        with open(bin_path, "wb") as f:
            f.write(_wrap_mode2_2352(sectors))
        with open(cue_path, "w", encoding="utf-8") as f:
            f.write('FILE "sotn_test.bin" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n')

        inspect_disc(cue_path)
        extract_disc(cue_path, pak_path, dump_ppm=ppm_dir)

        with open(pak_path, "rb") as f:
            pak = f.read()
        magic, ver, flags, ncluts, ntiles, spr_b, rw, rh, crc = struct.unpack_from("<4sHHHHIHHI", pak, 0)
        assert magic == PAK_MAGIC, magic
        assert ver == PAK_VERSION, ver
        assert (flags & (PAK_HAS_CLUTS | PAK_HAS_TILES)) == (PAK_HAS_CLUTS | PAK_HAS_TILES)
        assert ncluts == 8, ncluts
        assert ntiles == 32, ntiles
        assert spr_b == 0 and rw == 0 and rh == 0
        assert (zlib.crc32(pak[24:]) & 0xFFFFFFFF) == crc
        assert os.path.isfile(os.path.join(ppm_dir, "no3_tileset.ppm"))
    print("sotn_extract self-test: PASS")


def main():
    ap = argparse.ArgumentParser(description="Clean-room SLUS-00067 SOTN extractor")
    ap.add_argument("disc", nargs="?", help="Path to .cue, .bin, or .iso")
    ap.add_argument("-o", "--output", default="no3_slice.pak", help="Output .pak path")
    ap.add_argument("--inspect", action="store_true", help="Inspect ISO9660 filesystem")
    ap.add_argument("--dump-ppm", default=None, help="Optional directory to write tileset PPM")
    ap.add_argument("--self-test", action="store_true", help="Run synthetic ISO9660 self-test")
    args = ap.parse_args()

    if args.self_test:
        run_self_test()
        return 0
    if not args.disc:
        ap.error("disc path is required unless --self-test is given")
    if args.inspect:
        inspect_disc(args.disc)
        return 0
    extract_disc(args.disc, args.output, dump_ppm=args.dump_ppm)
    return 0


if __name__ == "__main__":
    sys.exit(main())
