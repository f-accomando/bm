#!/usr/bin/env python3
"""
tools/sotn_extract.py - Clean-room SLES-00524 / SLUS-00067 ISO9660 asset extractor for bm SOTN port.

Reads a user's PlayStation 1 Castlevania: Symphony of the Night disc image
(.bin/.cue or .iso, Python 3 stdlib only), parses NO3.BIN overlay tables dynamically,
and packs real NO3 rooms, F_NO3.BIN 4bpp sub-pages, CLUTs, TileDefs, ARC_F.BIN
Alucard sprites, and F_GAME.BIN HUD/FX into a SOTN v2 .bmz/.pak file.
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
PAK_VERSION_V1 = 1
PAK_VERSION_V2 = 2

PAK2_HAS_FNO3    = 1 << 0
PAK2_HAS_CLUTS   = 1 << 1
PAK2_HAS_TILEDEF = 1 << 2
PAK2_HAS_ROOMS   = 1 << 3
PAK2_HAS_ARCF    = 1 << 4
PAK2_HAS_HUD     = 1 << 5

NO3_BASE = 0x80180000
ARCF_BASE = 0x8013C000

FNO3_MAX_BYTES = 262144
NUM_CLUTS_V2 = 256
NUM_TILEDEFS_V2 = 2048

# Canonical engine slot -> ARC_F.BIN bank-0 frame index (verified on SLES-00524)
# Order (32 frames):
#   0..1:   IDLE (0, 18)
#   2..11:  RUN cycle (38, 40, 42, 44, 46, 48, 50, 52, 54, 55)
#   12..15: JUMP (100, 102, 105, 106)
#   16..19: FALL (110, 112, 115, 117)
#   20..21: LAND (67, 70)
#   22..23: CROUCH (4, 128)
#   24..26: SLASH (123, 125, 126)
#   27..28: CROUCH_SLASH (129, 131)
#   29..31: BACKDASH (180, 181, 183)
CANONICAL_ARC_INDICES = [
    0, 18,
    38, 40, 42, 44, 46, 48, 50, 52, 54, 55,
    100, 102, 105, 106,
    110, 112, 115, 117,
    67, 70,
    4, 128,
    123, 125, 126,
    129, 131,
    180, 181, 183,
]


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
        raw_sz = os.path.getsize(bin_path)
        is_2352 = mode2 or (raw_sz % 2352 == 0 and raw_sz % 2048 != 0)
        return bin_path, (2352 if is_2352 else 2048), (24 if is_2352 else 0)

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


def _u32(buf, off):
    return struct.unpack_from("<I", buf, off)[0]


def parse_no3_overlay(no3_bytes):
    """Parse NO3.BIN overlay header dynamically (works for SLES-00524 and SLUS-00067)."""
    rooms_ptr = _u32(no3_bytes, 0x10)
    cluts_ptr = _u32(no3_bytes, 0x18)
    tl_ptr    = _u32(no3_bytes, 0x20)

    rooms_off = rooms_ptr - NO3_BASE
    rooms = []
    idx = 0
    while rooms_off + idx * 8 + 8 <= len(no3_bytes) and idx < 64:
        b = no3_bytes[rooms_off + idx * 8 : rooms_off + idx * 8 + 8]
        if b[0] == 0x40 or b[0] == 0xFF:
            break
        rooms.append({
            "id": idx,
            "w_screens": b[2] - b[0] + 1,
            "h_screens": b[3] - b[1] + 1,
            "tile_layer": b[4],
        })
        idx += 1

    tl_off = tl_ptr - NO3_BASE
    room_layers = {}
    tdef_ptr = None
    for rm in rooms:
        tl = rm["tile_layer"]
        fg_p = _u32(no3_bytes, tl_off + tl * 8)
        bg_p = _u32(no3_bytes, tl_off + tl * 8 + 4)

        def read_layer_cells(lp, default_w, default_h):
            if lp < NO3_BASE or lp - NO3_BASE + 16 > len(no3_bytes):
                return default_w, default_h, b""
            lo = lp - NO3_BASE
            dp = _u32(no3_bytes, lo)
            df = _u32(no3_bytes, lo + 4)
            if dp < NO3_BASE or df < NO3_BASE:
                return default_w, default_h, b""
            doff = dp - NO3_BASE
            cnt = default_w * default_h
            if doff + cnt * 2 > len(no3_bytes):
                return default_w, default_h, b""
            return default_w, default_h, (df, no3_bytes[doff : doff + cnt * 2])

        fw = rm["w_screens"] * 16
        fh = rm["h_screens"] * 16
        fg_info = read_layer_cells(fg_p, fw, fh)
        bg_info = read_layer_cells(bg_p, 16, 16)
        fg_cells = fg_info[2][1] if isinstance(fg_info[2], tuple) else b""
        bg_cells = bg_info[2][1] if isinstance(bg_info[2], tuple) else b""
        if isinstance(fg_info[2], tuple) and tdef_ptr is None:
            tdef_ptr = fg_info[2][0]
        room_layers[rm["id"]] = (fw, fh, fg_cells, 16, 16, bg_cells)

    if tdef_ptr is None:
        raise ValueError("Could not locate TileDef in NO3.BIN")
    tdoff = tdef_ptr - NO3_BASE
    gp_off = _u32(no3_bytes, tdoff + 0) - NO3_BASE
    gi_off = _u32(no3_bytes, tdoff + 4) - NO3_BASE
    cl_off = _u32(no3_bytes, tdoff + 8) - NO3_BASE
    co_off = _u32(no3_bytes, tdoff + 12) - NO3_BASE

    tiledef = (
        no3_bytes[gp_off : gp_off + NUM_TILEDEFS_V2].ljust(NUM_TILEDEFS_V2, b"\x00"),
        no3_bytes[gi_off : gi_off + NUM_TILEDEFS_V2].ljust(NUM_TILEDEFS_V2, b"\x00"),
        no3_bytes[cl_off : cl_off + NUM_TILEDEFS_V2].ljust(NUM_TILEDEFS_V2, b"\x00"),
        no3_bytes[co_off : co_off + NUM_TILEDEFS_V2].ljust(NUM_TILEDEFS_V2, b"\x00"),
    )

    # Parse cluts[0] ClutLayout -> populate slots 0..239 (mapped from PS1 clutIdx 512..751)
    clut_table = [list([0] * 16) for _ in range(NUM_CLUTS_V2)]
    c0_ptr = _u32(no3_bytes, cluts_ptr - NO3_BASE)
    co = c0_ptr - NO3_BASE
    k = 0
    while co + 4 + k * 12 + 12 <= len(no3_bytes) and k < 64:
        off, cnt, ptr = struct.unpack_from("<III", no3_bytes, co + 4 + k * 12)
        if off == 0xFFFFFFFF:
            break
        poff = ptr - NO3_BASE
        if 0 <= poff and poff + cnt * 2 <= len(no3_bytes):
            base_cid = off // 16
            for ci in range(cnt // 16):
                slot = base_cid + ci - 0x200
                if 0 <= slot < 240:
                    vals = list(struct.unpack_from("<16H", no3_bytes, poff + (ci * 16) * 2))
                    if slot == 0x5C:
                        vals = [0 if (v & 0x7FFF) == 0x03E0 else v for v in vals]
                    clut_table[slot] = vals
        k += 1

    return rooms, room_layers, tiledef, clut_table


def extract_fgame_cluts_and_hud(fgame_bytes, clut_table):
    """Populate slots 240..255 from F_GAME.BIN page 32 (0x40000..0x42000) and pack HUD/FX pages."""
    if len(fgame_bytes) >= 0x42000:
        clut_table[240] = list(struct.unpack_from("<16H", fgame_bytes, 0x41000)) # Alucard default
        clut_table[241] = list(struct.unpack_from("<16H", fgame_bytes, 0x40FC0)) # Alucard blue afterimage
        clut_table[242] = list(struct.unpack_from("<16H", fgame_bytes, 0x41240)) # Slash cyan/white
        clut_table[243] = list(struct.unpack_from("<16H", fgame_bytes, 0x41280)) # Fire / Torch
        clut_table[244] = list(struct.unpack_from("<16H", fgame_bytes, 0x41200)) # HUD gold/silver
        clut_table[245] = list(struct.unpack_from("<16H", fgame_bytes, 0x41340)) # Crimson heart
        clut_table[246] = list(struct.unpack_from("<16H", fgame_bytes, 0x40000)) # UI frame

    hud_pages = []
    for pg in (27, 26, 29, 18):
        off = pg * 0x2000
        if off + 0x2000 <= len(fgame_bytes):
            hud_pages.append(fgame_bytes[off : off + 0x2000])
        else:
            hud_pages.append(b"\x00" * 0x2000)
    return b"".join(hud_pages)


def extract_arcf_frames(arc_bytes, indices=CANONICAL_ARC_INDICES):
    """Extract canonical Alucard frames from BIN/ARC_F.BIN."""
    frames_meta = []
    pix_blob = bytearray()
    for fi in indices:
        ptr = _u32(arc_bytes, 0x20 + fi * 4)
        poff = ptr - ARCF_BASE
        w = arc_bytes[poff]
        h = arc_bytes[poff + 1]
        ox = struct.unpack_from("<b", arc_bytes, poff + 2)[0]
        oy = struct.unpack_from("<b", arc_bytes, poff + 3)[0]
        nbytes = (w * h) // 2
        frames_meta.append((len(pix_blob), w, h, ox, oy))
        pix_blob.extend(arc_bytes[poff + 4 : poff + 4 + nbytes])
    return frames_meta, bytes(pix_blob)


def build_pak2(fno3_bytes, clut_table, tiledef, selected_rooms, arc_frames, arc_pix, hud_bytes):
    """Pack SOTN v2 binary container with IEEE CRC32."""
    flags = PAK2_HAS_FNO3 | PAK2_HAS_CLUTS | PAK2_HAS_TILEDEF | PAK2_HAS_ROOMS | PAK2_HAS_ARCF
    if hud_bytes:
        flags |= PAK2_HAS_HUD

    payload = bytearray()
    fno3_padded = fno3_bytes[:FNO3_MAX_BYTES].ljust(FNO3_MAX_BYTES, b"\x00")
    payload.extend(fno3_padded)

    for c in clut_table[:NUM_CLUTS_V2]:
        payload.extend(struct.pack("<16H", *[x & 0xFFFF for x in c]))

    for arr in tiledef:
        payload.extend(arr[:NUM_TILEDEFS_V2].ljust(NUM_TILEDEFS_V2, b"\x00"))

    for rid, fw, fh, fg_cells, bw, bh, bg_cells in selected_rooms:
        payload.extend(struct.pack("<HHHHHH", rid, fw, fh, bw, bh, 0))
        payload.extend(fg_cells[: fw * fh * 2].ljust(fw * fh * 2, b"\x00"))
        payload.extend(bg_cells[: bw * bh * 2].ljust(bw * bh * 2, b"\x00"))

    for data_off, w, h, ox, oy in arc_frames:
        payload.extend(struct.pack("<IBBbb", data_off, w, h, ox, oy))
    payload.extend(arc_pix)
    payload.extend(hud_bytes)

    crc = zlib.crc32(payload) & 0xFFFFFFFF
    hdr = struct.pack(
        "<4sHHIHHHHIII",
        PAK_MAGIC,
        PAK_VERSION_V2,
        flags,
        len(fno3_padded),
        NUM_CLUTS_V2,
        NUM_TILEDEFS_V2,
        len(selected_rooms),
        len(arc_frames),
        len(arc_pix),
        len(hud_bytes),
        crc,
    )
    return hdr + bytes(payload)


def inspect_disc(disc_path):
    with DiscReader(disc_path) as disc:
        files = parse_iso9660_tree(disc)
        serial = "SLES-00524" if "SLES_005.24" in files else ("SLUS-00067" if "SLUS_000.67" in files else "UNKNOWN")
        print(f"Disc: {disc_path} (sector={disc.sec_size}, offset={disc.data_off})")
        print(f"Detected SOTN release: {serial} | total files: {len(files)}")
        for name in sorted(files):
            lba, size = files[name]
            head = disc.read_range(lba, min(size, 4096))
            sha = hashlib.sha256(head).hexdigest()[:12]
            print(f"  {name:24s} LBA={lba:6d} size={size:8d} sha256_head={sha}")


def extract_disc(disc_path, out_pak):
    with DiscReader(disc_path) as disc:
        files = parse_iso9660_tree(disc)
        req = ("ST/NO3/NO3.BIN", "ST/NO3/F_NO3.BIN", "BIN/ARC_F.BIN", "BIN/F_GAME.BIN")
        for k in req:
            if k not in files:
                raise KeyError(f"Missing {k} in disc ISO9660 tree")
        no3_bytes = disc.read_range(*files["ST/NO3/NO3.BIN"])
        fno3_bytes = disc.read_range(*files["ST/NO3/F_NO3.BIN"])
        arc_bytes = disc.read_range(*files["BIN/ARC_F.BIN"])
        fgame_bytes = disc.read_range(*files["BIN/F_GAME.BIN"])

    rooms, room_layers, tiledef, clut_table = parse_no3_overlay(no3_bytes)
    hud_bytes = extract_fgame_cluts_and_hud(fgame_bytes, clut_table)
    arc_frames, arc_pix = extract_arcf_frames(arc_bytes)

    selected_rooms = []
    for rid in (18, 20, 0, 2):
        if rid not in room_layers:
            raise KeyError(f"Missing Room {rid} in NO3.BIN")
        fw, fh, fg_cells, bw, bh, bg_cells = room_layers[rid]
        selected_rooms.append((rid, fw, fh, fg_cells, bw, bh, bg_cells))

    pak = build_pak2(fno3_bytes, clut_table, tiledef, selected_rooms, arc_frames, arc_pix, hud_bytes)
    out_dir = os.path.dirname(os.path.abspath(out_pak))
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)
    with open(out_pak, "wb") as f:
        f.write(pak)
    print(f"Wrote {out_pak}: {len(pak)} bytes (v2, {len(selected_rooms)} rooms, "
          f"{len(arc_frames)} ARC_F frames / {len(arc_pix)} px bytes, hud={len(hud_bytes)} B)")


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
    """Verify ISO9660 parsing + SOTN v2 pak generation + CRC32 integrity on synthetic Mode2 image."""
    with tempfile.TemporaryDirectory() as tmp:
        fno3_data = bytes(((i * 13 + 5) & 0xFF) for i in range(0x2000))
        fgame_data = bytearray(0x42000)
        struct.pack_into("<16H", fgame_data, 0x41000, *[i * 0x421 for i in range(16)])
        struct.pack_into("<16H", fgame_data, 0x40FC0, *[i * 0x400 for i in range(16)])

        arc_data = bytearray(0x4000)
        struct.pack_into("<I", arc_data, 0, ARCF_BASE + 0x20)
        spr_off = 0x500
        for i in range(256):
            struct.pack_into("<I", arc_data, 0x20 + i * 4, ARCF_BASE + spr_off)
        arc_data[spr_off : spr_off + 4] = bytes([16, 16, 0, 0])

        no3_data = bytearray(0x30000)
        rooms_off = 0x1000
        tl_off = 0x1400
        cluts_off = 0x0200
        c0_off = 0x0240
        tdef_off = 0x2000
        struct.pack_into("<I", no3_data, 0x10, NO3_BASE + rooms_off)
        struct.pack_into("<I", no3_data, 0x18, NO3_BASE + cluts_off)
        struct.pack_into("<I", no3_data, 0x20, NO3_BASE + tl_off)
        struct.pack_into("<I", no3_data, cluts_off, NO3_BASE + c0_off)
        struct.pack_into("<HHIII", no3_data, c0_off, 5, 0, 0x2000, 32, NO3_BASE + 0x2800)
        struct.pack_into("<I", no3_data, c0_off + 16, 0xFFFFFFFF)

        struct.pack_into("<IIII", no3_data, tdef_off, NO3_BASE + 0x3000, NO3_BASE + 0x3800,
                         NO3_BASE + 0x4000, NO3_BASE + 0x4800)
        for idx, (w_s, h_s) in enumerate([(2, 3), (1, 1), (7, 1)] + [(1, 1)] * 15 + [(18, 1), (1, 1), (1, 1)]):
            no3_data[rooms_off + idx * 8 : rooms_off + idx * 8 + 8] = bytes([0, 0, w_s - 1, h_s - 1, idx, 0, 0, 0])
            ldef_off = 0x5000 + idx * 32
            struct.pack_into("<II", no3_data, tl_off + idx * 8, NO3_BASE + ldef_off, NO3_BASE + ldef_off + 16)
            struct.pack_into("<II", no3_data, ldef_off, NO3_BASE + 0x8000, NO3_BASE + tdef_off)
            struct.pack_into("<II", no3_data, ldef_off + 16, NO3_BASE + 0x8000, NO3_BASE + tdef_off)
        no3_data[rooms_off + 21 * 8] = 0x40

        def pad_secs(b):
            n = (len(b) + 2047) // 2048
            return [b[i * 2048 : (i + 1) * 2048].ljust(2048, b"\x00") for i in range(n)]

        lba = 22
        lba_no3 = lba; secs_no3 = pad_secs(bytes(no3_data)); lba += len(secs_no3)
        lba_fno3 = lba; secs_fno3 = pad_secs(fno3_data); lba += len(secs_fno3)
        lba_arc = lba; secs_arc = pad_secs(bytes(arc_data)); lba += len(secs_arc)
        lba_fgm = lba; secs_fgm = pad_secs(bytes(fgame_data)); lba += len(secs_fgm)

        root_dir = (
            _make_dir_record(b"\x00", 17, 2048, True)
            + _make_dir_record(b"\x01", 17, 2048, True)
            + _make_dir_record(b"SLES_005.24;1", 21, 64, False)
            + _make_dir_record(b"BIN", 18, 2048, True)
            + _make_dir_record(b"ST", 19, 2048, True)
        )
        bin_dir = (
            _make_dir_record(b"\x00", 18, 2048, True)
            + _make_dir_record(b"\x01", 17, 2048, True)
            + _make_dir_record(b"ARC_F.BIN;1", lba_arc, len(arc_data), False)
            + _make_dir_record(b"F_GAME.BIN;1", lba_fgm, len(fgame_data), False)
        )
        st_dir = (
            _make_dir_record(b"\x00", 19, 2048, True)
            + _make_dir_record(b"\x01", 17, 2048, True)
            + _make_dir_record(b"NO3", 20, 2048, True)
        )
        no3_dir = (
            _make_dir_record(b"\x00", 20, 2048, True)
            + _make_dir_record(b"\x01", 19, 2048, True)
            + _make_dir_record(b"F_NO3.BIN;1", lba_fno3, len(fno3_data), False)
            + _make_dir_record(b"NO3.BIN;1", lba_no3, len(no3_data), False)
        )
        pvd = bytearray(2048)
        pvd[0] = 1; pvd[1:6] = b"CD001"; pvd[6] = 1
        pvd[156 : 156 + 34] = _make_dir_record(b"\x00", 17, 2048, True)[:34]

        sectors = [b""] * 22
        sectors[16] = bytes(pvd)
        sectors[17] = root_dir.ljust(2048, b"\x00")
        sectors[18] = bin_dir.ljust(2048, b"\x00")
        sectors[19] = st_dir.ljust(2048, b"\x00")
        sectors[20] = no3_dir.ljust(2048, b"\x00")
        sectors[21] = b"PS-X EXE".ljust(64, b"\x00")
        sectors.extend(secs_no3 + secs_fno3 + secs_arc + secs_fgm)

        bin_path = os.path.join(tmp, "sotn_v2_test.bin")
        pak_path = os.path.join(tmp, "sotn_sles.bmz")
        with open(bin_path, "wb") as f:
            f.write(_wrap_mode2_2352(sectors))

        inspect_disc(bin_path)
        extract_disc(bin_path, pak_path)

        pak = open(pak_path, "rb").read()
        hdr = struct.unpack_from("<4sHHIHHHHIII", pak, 0)
        magic, ver, flags, fno3_b, ncluts, ntdefs, nrooms, narc, apix_b, hud_b, crc = hdr
        assert magic == PAK_MAGIC and ver == PAK_VERSION_V2
        assert ncluts == 256 and ntdefs == 2048 and nrooms == 4 and narc == len(CANONICAL_ARC_INDICES)
        assert (zlib.crc32(pak[32:]) & 0xFFFFFFFF) == crc
    print("sotn_extract v2 self-test: PASS")


def main():
    ap = argparse.ArgumentParser(description="Clean-room SLES-00524 / SLUS-00067 SOTN v2 extractor")
    ap.add_argument("disc", nargs="?", help="Path to .cue, .bin, or .iso")
    ap.add_argument("-o", "--output", default="build/sotn_sles.bmz", help="Output .bmz/.pak path")
    ap.add_argument("--inspect", action="store_true", help="Inspect ISO9660 filesystem")
    ap.add_argument("--self-test", action="store_true", help="Run synthetic ISO9660 v2 self-test")
    args = ap.parse_args()

    if args.self_test:
        run_self_test()
        return 0
    if not args.disc:
        ap.error("disc path is required unless --self-test is given")
    if args.inspect:
        inspect_disc(args.disc)
        return 0
    extract_disc(args.disc, args.output)
    return 0


if __name__ == "__main__":
    sys.exit(main())
