#!/usr/bin/env python3
"""
mk_nes_pdfs.py - Generator for Pure-ARM32 Bare-Metal NES/SMB1 PDF Documentation.

Usage:
    python -m uv run --with pypdf --with reportlab python core/scripts/mk_nes_pdfs.py --manual
    python -m uv run --with pypdf --with reportlab python core/scripts/mk_nes_pdfs.py --codex
"""

from __future__ import annotations

import argparse
import io
import os
import re
import struct
import subprocess
import sys
import zlib
from pathlib import Path
from typing import Iterable

from pypdf import PdfReader
from reportlab.graphics.shapes import Drawing, Line, Polygon, Rect, String
from reportlab.lib import colors
from reportlab.lib.pagesizes import landscape, letter
from reportlab.lib.styles import ParagraphStyle, getSampleStyleSheet
from reportlab.lib.utils import ImageReader
from reportlab.pdfgen import canvas
from reportlab.platypus import (
    Flowable,
    HRFlowable,
    Image,
    KeepTogether,
    PageBreak,
    Paragraph,
    Preformatted,
    SimpleDocTemplate,
    Spacer,
    Table,
    TableStyle,
)

REPO_ROOT = Path(__file__).resolve().parents[2]
KERNEL_DIR = REPO_ROOT / "core" / "src" / "kernel"
DOCS_DIR = REPO_ROOT / "docs"
MANUAL_OUT = DOCS_DIR / "nes-arm32-manual.pdf"
CODEX_OUT = DOCS_DIR / "smb1-6502-vs-arm32-codex.pdf"

# Color palette (clean technical manual theme)
C_PRIMARY = colors.HexColor("#142D4C")
C_SECONDARY = colors.HexColor("#1F5A9E")
C_ACCENT = colors.HexColor("#0F766E")
C_DARK = colors.HexColor("#1E293B")
C_MUTED = colors.HexColor("#475569")
C_BORDER = colors.HexColor("#CBD5E1")
C_ROW_ALT = colors.HexColor("#F8FAFC")
C_CODE_BG = colors.HexColor("#F1F5F9")
C_CALLOUT_BG = colors.HexColor("#EFF6FF")
C_WARN_BG = colors.HexColor("#FEF3C7")
C_WARN_BORDER = colors.HexColor("#D97706")


# ---------------------------------------------------------------------------
# Pure-Python PNG encoder & CHR-ROM / Cover parser from nes_data_chr.S
# ---------------------------------------------------------------------------

def _png_chunk(tag: bytes, data: bytes) -> bytes:
    crc = zlib.crc32(tag + data) & 0xFFFFFFFF
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)


def encode_rgb_png(width: int, height: int, rgb_bytes: bytes) -> bytes:
    """Encode raw RGB888 rows (width*height*3 bytes) as a valid PNG."""
    stride = width * 3
    raw = bytearray()
    for y in range(height):
        raw.append(0)  # filter type 0
        raw.extend(rgb_bytes[y * stride : (y + 1) * stride])
    compressed = zlib.compress(bytes(raw), level=6)
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + _png_chunk(b"IHDR", ihdr)
        + _png_chunk(b"IDAT", compressed)
        + _png_chunk(b"IEND", b"")
    )


def rgb565_to_rgb888(c: int) -> tuple[int, int, int]:
    r = ((c >> 11) & 0x1F) * 255 // 31
    g = ((c >> 5) & 0x3F) * 255 // 63
    b = (c & 0x1F) * 255 // 31
    return r, g, b


def _parse_symbol_numbers(text: str, sym: str, directive: str) -> list[int]:
    m = re.search(rf"^{re.escape(sym)}:\s*(.*?)^\s*\.size\s+{re.escape(sym)}\b", text, re.M | re.S)
    if not m:
        raise ValueError(f"Symbol {sym} not found in nes_data_chr.S")
    body = re.sub(r"/\*.*?\*/", "", m.group(1), flags=re.S)
    vals: list[int] = []
    for line in body.splitlines():
        line = line.strip()
        if line.startswith(directive):
            nums = line[len(directive) :].split(",")
            for n in nums:
                n = n.strip()
                if n:
                    vals.append(int(n, 0))
    return vals


def load_chr_and_cover() -> tuple[list[int], list[int], list[int]]:
    chr_path = KERNEL_DIR / "nes_data_chr.S"
    txt = chr_path.read_text(encoding="utf-8")
    pal = _parse_symbol_numbers(txt, "nes_master_pal", ".hword")
    tiles = _parse_symbol_numbers(txt, "nes_chr_tiles", ".byte")
    cover = _parse_symbol_numbers(txt, "nes_cover_44x44", ".hword")
    assert len(pal) == 64, f"Expected 64 palette entries, got {len(pal)}"
    assert len(tiles) == 512 * 64, f"Expected 32768 CHR bytes, got {len(tiles)}"
    assert len(cover) == 44 * 44, f"Expected 1936 cover pixels, got {len(cover)}"
    return pal, tiles, cover


def render_chr_table_png(
    pal: list[int],
    tiles: list[int],
    base_tile: int,
    pal_indices: tuple[int, int, int, int],
    scale: int = 2,
) -> bytes:
    """Render 256 8x8 tiles (16x16 grid, 1px gap) into a crisp RGB PNG."""
    cell = 8 * scale
    gap = 1
    w = 16 * cell + 15 * gap
    h = 16 * cell + 15 * gap
    buf = bytearray([241, 245, 249] * (w * h))  # slate-100 grid background
    pal_rgb = [rgb565_to_rgb888(pal[idx]) for idx in pal_indices]

    for t in range(256):
        gx, gy = t & 0xF, t >> 4
        ox = gx * (cell + gap)
        oy = gy * (cell + gap)
        t_off = (base_tile + t) * 64
        for py in range(8):
            for px in range(8):
                ci = tiles[t_off + py * 8 + px] & 3
                r, g, b = pal_rgb[ci]
                for sy in range(scale):
                    row_off = (oy + py * scale + sy) * w
                    for sx in range(scale):
                        idx = (row_off + ox + px * scale + sx) * 3
                        buf[idx] = r
                        buf[idx + 1] = g
                        buf[idx + 2] = b
    return encode_rgb_png(w, h, bytes(buf))


def render_cover_png(cover: list[int], scale: int = 3) -> bytes:
    w = 44 * scale
    h = 44 * scale
    buf = bytearray(w * h * 3)
    for y in range(44):
        for x in range(44):
            r, g, b = rgb565_to_rgb888(cover[y * 44 + x])
            for sy in range(scale):
                row_off = (y * scale + sy) * w
                for sx in range(scale):
                    idx = (row_off + x * scale + sx) * 3
                    buf[idx] = r
                    buf[idx + 1] = g
                    buf[idx + 2] = b
    return encode_rgb_png(w, h, bytes(buf))


# ---------------------------------------------------------------------------
# Live source metrics verification
# ---------------------------------------------------------------------------

def count_file_lines(name: str) -> int:
    return len((KERNEL_DIR / name).read_text(encoding="utf-8").splitlines())


def collect_source_inventory() -> list[tuple[str, int, str, str]]:
    """Return verified inventory of all pure-ARM32 .S/.inc/.h files in core/src/kernel/nes_*."""
    specs = [
        ("nes_game_asm.S", "Codice A32 + .rodata", "Main loop 50 Hz (nes_ppu_demo), HID polling, stati 0/2/3/4/5/6"),
        ("nes_player_asm.S", "Codice A32 + .rodata", "nes_stage_load, fisica 5-tier PAL, bump blocchi, loop castelli"),
        ("nes_level_asm.S", "Codice A32", "nes_level_decode_area ($92FA/$938A/$93B1/$93DC), streaming colonne"),
        ("nes_entities_spawn_asm.S", "Codice A32", "Spawn entita, power-up, vite, fireball, detriti, cannoni, combo"),
        ("nes_entities_update_asm.S", "Codice A32 + .rodata", "AI 31 archetipi, nes_s_sin16, Bowser 5 HP, collisioni Mario/entita"),
        ("nes_entities_render_asm.S", "Codice A32", "Renderer OAM entita, coin 8x16 FLIP_V, firebar /16 C-truncating"),
        ("nes_ppu_asm.S", "Codice A32 leaf", "Blit 8x8/span, gravita clamp 0x0500, move_x PAL, AABB, clear_oam, u/sdivmod, memset"),
        ("nes_ppu_core_asm.S", "Codice A32", "nes_ppu_init, nes_ppu_render_frame, nes_blit_scaled_to_fb, rgb565_to_fb32"),
        ("nes_ppu_ui_asm.S", "Codice A32 + .rodata", "Titolo $1EC0, schermate nere, HUD, palette area, sprite Mario ($EE1E)"),
        ("nes_audio_asm.S", "Codice A32 + VFP", "Coda SFX 3 ch, BGM 4 ch PAL 50 Hz, audio_note VFP s0 ABI, hurry-up"),
        ("nes_bss.S", "Sezione .bss", "10 buffer statici (221.172 B totali, zero heap / malloc)"),
        ("nes_data_chr.S", ".rodata (36.864 B)", "nes_master_pal, 512 tile CHR-ROM, nes_cover_44x44, LUT 5to8/6to8"),
        ("nes_data_levels.S", ".rodata (6.571 B)", "34 aree & buffer nemici, metatile gfx, scenery, $1EC0 title data"),
        ("nes_data_music.S", ".rodata (13.056 B)", "11 brani/fanfare PAL, 14 SFX, nes_sfx_table, float VFP per noise/SFX"),
        ("nes_smb.inc", "Include GAS (.equ)", "Costanti PAL, offset struct (CTX 488 B, LVL 14.044 B, PPU 2.340 B, EMGR 2.060 B)"),
        ("nes_ppu.h", "Header C (solo ABI)", "Struct ABI condivise C/ASM e prototipo nes_ppu_demo(framebuffer_t *fb)"),
        ("nes_cover.h", "Header C (solo ABI)", "Dichiarazione extern const uint16_t nes_cover_44x44[44 * 44]"),
    ]
    out: list[tuple[str, int, str, str]] = []
    for fname, kind, desc in specs:
        out.append((fname, count_file_lines(fname), kind, desc))
    return out


# ---------------------------------------------------------------------------
# Canvas with header/footer
# ---------------------------------------------------------------------------

class ManualCanvas(canvas.Canvas):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self._saved_page_states: list[dict] = []

    def showPage(self):
        self._saved_page_states.append(dict(self.__dict__))
        self._startPage()

    def save(self):
        total = len(self._saved_page_states)
        for state in self._saved_page_states:
            self.__dict__.update(state)
            self._draw_chrome(total)
            super().showPage()
        super().save()

    def _draw_chrome(self, total_pages: int):
        self.saveState()
        w, h = letter
        if self._pageNumber > 1:
            self.setFont("Helvetica", 7.5)
            self.setFillColor(C_MUTED)
            self.drawString(42, h - 30, "Super Mario Bros. (NES PAL Rev A) -> 100% Pure-ARM32 Bare-Metal (bm kernel / ARM1176JZF-S)")
            self.setStrokeColor(C_BORDER)
            self.setLineWidth(0.5)
            self.line(42, h - 35, w - 42, h - 35)

        self.setStrokeColor(C_BORDER)
        self.setLineWidth(0.5)
        self.line(42, 42, w - 42, 42)
        self.setFont("Helvetica", 7.5)
        self.setFillColor(C_MUTED)
        self.drawString(42, 30, "Manuale Tecnico Pure-ARM32 NES -> ARMv6 + VFP (Raspberry Pi Zero W 1.1)")
        self.drawRightString(w - 42, 30, f"Pagina {self._pageNumber} di {total_pages}")
        self.restoreState()


# ---------------------------------------------------------------------------
# Vector diagrams (ReportLab Graphics)
# ---------------------------------------------------------------------------

def make_arch_diagram() -> Drawing:
    d = Drawing(528, 108)
    # Left box: NES PAL
    d.add(Rect(4, 4, 232, 98, fillColor=colors.HexColor("#F8FAFC"), strokeColor=C_SECONDARY, strokeWidth=1))
    d.add(Rect(4, 82, 232, 20, fillColor=C_SECONDARY, strokeColor=C_SECONDARY))
    d.add(String(12, 89, "NES PAL (Ricoh 2A07 + PPU 2C07)", fontName="Helvetica-Bold", fontSize=8.3, fillColor=colors.white))
    nes_lines = [
        "CPU 6502 (8-bit, A/X/Y) @ 1.662607 MHz",
        "2 KB RAM ($0000-$07FF) + $0200 OAM Shadow",
        "PPU 2C07 ($2000-$2007, $4014 DMA) + 8 KB CHR",
        "APU 2A07 ($4000-$4013): P1, P2, Tri, Noise",
        "PRG-ROM: 32 KB NROM-256 ($8000-$FFFF) @ 50 Hz",
    ]
    for i, ln in enumerate(nes_lines):
        d.add(String(12, 68 - i * 14, ln, fontName="Helvetica", fontSize=7.1, fillColor=C_DARK))

    # Arrow
    d.add(Line(242, 54, 282, 54, strokeColor=C_ACCENT, strokeWidth=2))
    d.add(Polygon([282, 58, 290, 54, 282, 50], fillColor=C_ACCENT, strokeColor=C_ACCENT))
    d.add(String(247, 62, "1:1 ASM", fontName="Helvetica-Bold", fontSize=7.5, fillColor=C_ACCENT))

    # Right box: Pi Zero Pure-ARM32
    d.add(Rect(292, 4, 232, 98, fillColor=colors.HexColor("#F0FDFA"), strokeColor=C_ACCENT, strokeWidth=1))
    d.add(Rect(292, 82, 232, 20, fillColor=C_ACCENT, strokeColor=C_ACCENT))
    d.add(String(300, 89, "Pi Zero W Bare-Metal (100% Pure-ARM32 .S)", fontName="Helvetica-Bold", fontSize=8.3, fillColor=colors.white))
    arm_lines = [
        "ARM1176JZF-S (ARMv6 A32 + VFP, r0-r15) @ 1 GHz",
        ".bss statico 221.172 B (nes_ppu, nes_lvl, nes_ctx)",
        "Software PPU ASM (nes_ppu_core_asm.S) -> 640x360 FB",
        "nes_audio_asm.S -> audio_note() VFP s0 (ch 0..6)",
        ".rodata 56.491 B (nes_data_chr/levels/music.S)",
    ]
    for i, ln in enumerate(arm_lines):
        d.add(String(300, 68 - i * 14, ln, fontName="Helvetica", fontSize=7.1, fillColor=C_DARK))
    return d


def make_render_pipeline_diagram() -> Drawing:
    d = Drawing(528, 66)
    steps = [
        ("1. Nametable Ring", "NT0 + NT1 (512 px)\nsplit_y = 32 HUD", "#1E40AF"),
        ("2. nes_bg_opaque", "61.440 B (0/1 mask)\nPriorita' BEHIND_BG", "#0F766E"),
        ("3. OAM Sprites (64)", "Loop 63 -> 0 (H/V Flip)\nMario + Entita .S", "#7C2D12"),
        ("4. Aspect Blitter", "256x240 -> 640x360 FB\nPillarbox 4:3 / LUT 5/6", "#4338CA"),
    ]
    bx = 4
    bw = 118
    for idx, (title, body, col) in enumerate(steps):
        c = colors.HexColor(col)
        d.add(Rect(bx, 8, bw, 50, fillColor=colors.HexColor("#F8FAFC"), strokeColor=c, strokeWidth=1))
        d.add(Rect(bx, 42, bw, 16, fillColor=c, strokeColor=c))
        d.add(String(bx + 6, 47, title, fontName="Helvetica-Bold", fontSize=7.5, fillColor=colors.white))
        b1, b2 = body.split("\n")
        d.add(String(bx + 6, 28, b1, fontName="Helvetica", fontSize=7.0, fillColor=C_DARK))
        d.add(String(bx + 6, 16, b2, fontName="Helvetica", fontSize=7.0, fillColor=C_MUTED))
        if idx < 3:
            ax = bx + bw + 2
            d.add(Line(ax, 33, ax + 11, 33, strokeColor=C_MUTED, strokeWidth=1.5))
            d.add(Polygon([ax + 11, 36, ax + 16, 33, ax + 11, 30], fillColor=C_MUTED, strokeColor=C_MUTED))
        bx += bw + 17
    return d


def make_jump_curve_diagram() -> Drawing:
    d = Drawing(528, 76)
    d.add(Rect(4, 6, 520, 64, fillColor=colors.HexColor("#F8FAFC"), strokeColor=C_BORDER, strokeWidth=0.8))
    d.add(String(14, 56, "Salto PAL 5-Tier 24.8 (s_pal_vy / s_pal_ghold / s_pal_gfall) + Latch A + Clamp 0x0500", fontName="Helvetica-Bold", fontSize=8.0, fillColor=C_PRIMARY))
    # Parabola polyline
    pts = [(22, 16), (60, 32), (110, 44), (165, 50), (220, 46), (270, 34), (315, 16)]
    for i in range(len(pts) - 1):
        d.add(Line(pts[i][0], pts[i][1], pts[i + 1][0], pts[i + 1][1], strokeColor=C_SECONDARY, strokeWidth=2))
    d.add(String(16, 20, "Salto A: vy=-0x04CC / -0x0600", fontName="Helvetica", fontSize=7.0, fillColor=C_DARK))
    d.add(String(135, 34, "Rilascio A -> jump_latch=1", fontName="Helvetica-Bold", fontSize=7.0, fillColor=colors.HexColor("#B45309")))
    d.add(String(235, 22, "Clamp <= +0x0500 px/f", fontName="Helvetica-Bold", fontSize=7.0, fillColor=C_ACCENT))

    # Right summary box
    d.add(Rect(340, 12, 176, 40, fillColor=colors.white, strokeColor=C_BORDER, strokeWidth=0.6))
    d.add(String(348, 40, "Soglie |vel_x| PAL (nes_player_asm.S):", fontName="Helvetica-Bold", fontSize=7.0, fillColor=C_PRIMARY))
    d.add(String(348, 29, "<0x00A0 | <0x0120 | <0x01D0 | <0x0220 | >=0x0220", fontName="Courier", fontSize=6.2, fillColor=C_DARK))
    d.add(String(348, 18, "Clamp caduta PAL Rev A: 0x0500 (5.0 px/f)", fontName="Helvetica", fontSize=7.0, fillColor=C_ACCENT))
    return d


def make_b01_b12_diagram() -> Drawing:
    """Hierarchical block diagram B01..B12 -> pure-ARM32 .S modules."""
    d = Drawing(528, 300)
    # Header bar
    d.add(Rect(4, 276, 520, 20, fillColor=C_PRIMARY, strokeColor=C_PRIMARY))
    d.add(String(12, 282, "PRG-ROM PAL Rev A ($8000-$FFFF, 32.768 B) -> Call-Tree Pure-ARM32 (.S)", fontName="Helvetica-Bold", fontSize=8.5, fillColor=colors.white))

    def box(x: float, y: float, w: float, h: float, title: str, lines: list[str], border=C_SECONDARY, hdr=C_SECONDARY):
        d.add(Rect(x, y, w, h, fillColor=colors.white, strokeColor=border, strokeWidth=0.9))
        d.add(Rect(x, y + h - 13, w, 13, fillColor=hdr, strokeColor=hdr))
        d.add(String(x + 4, y + h - 10, title, fontName="Helvetica-Bold", fontSize=7.0, fillColor=colors.white))
        for i, ln in enumerate(lines):
            d.add(String(x + 4, y + h - 23 - i * 9.5, ln, fontName="Helvetica", fontSize=6.4, fillColor=C_DARK))

    # Row 1: B01 + B04 + B02
    box(4, 214, 166, 56, "B01 Boot, NMI & Timer ($8000-$8230)", [
        "6502: Start, NMI, Pause, Timers",
        "ASM: nes_ppu_init [nes_ppu_core_asm.S]",
        "Loop: nes_ppu_demo, nes_present_and_wait",
        "Clock: PAL 50 Hz (20.000 us)",
    ], C_PRIMARY, C_PRIMARY)

    box(181, 214, 166, 56, "B04 Dispatch & Input ($8DF1-$92F6)", [
        "6502: OperMode, JumpEngine, ReadJoypads",
        "ASM: nes_poll_inputs [nes_game_asm.S]",
        "Stati: 0=Title, 1=Play, 3=Flag, 4=Death",
        "5=Castle, 6=Interstitial, update_scroll_cam",
    ], C_SECONDARY, C_SECONDARY)

    box(358, 214, 166, 56, "B02 Titolo, Demo & Vittoria ($8231-$8750)", [
        "6502: InitializeGame, DemoEngine",
        "ASM: nes_mode_title, nes_mode_interstitial",
        "UI: nes_draw_title_screen [nes_ppu_ui_asm.S]",
        "Dati: smb_title_ppu_data [nes_data_levels.S]",
    ], C_ACCENT, C_ACCENT)

    # Row 2: B05+B06 + B07 + B08
    box(4, 148, 166, 58, "B05+B06 Livelli & Dati ($92F7-$AEDB)", [
        "B05: AreaParser, Back/ForeScenery, Terrain",
        "ASM: nes_level_decode_area, stream_col",
        "     [nes_level_asm.S] + nes_stage_load",
        "B06: 34 aree/nemici [nes_data_levels.S]",
    ], C_ACCENT, C_ACCENT)

    box(181, 148, 166, 58, "B07 Mario & Fisica PAL ($AEDC-$B9FF)", [
        "6502: PlayerCtrlRoutine, Jump/Swim",
        "ASM: nes_player_step [nes_player_asm.S]",
        "     nes_asm_player_apply_gravity (0x0500)",
        "     nes_asm_player_move_x (0x0300/0x01C0)",
    ], C_SECONDARY, C_SECONDARY)

    box(358, 148, 166, 58, "B08 Blocchi & Power-Up ($BA00-$C03F)", [
        "6502: BlockObjCore, HeadBump, BrickBreak",
        "ASM: nes_player_asm.S (bump, multi-coin)",
        "     nes_entities_spawn_powerup/vine/debris",
        "     nes_entities_on_block_bump [spawn_asm]",
    ], colors.HexColor("#9A3412"), colors.HexColor("#9A3412"))

    # Row 3: B09+B10 + B03 + B11
    box(4, 82, 166, 58, "B09+B10 Nemici & AABB ($C040-$E54F)", [
        "B09: nes_entities_update [update_asm.S]",
        "     nes_s_sin16, cannoni, castle loops",
        "B10: nes_asm_aabb_overlap [nes_ppu_asm.S]",
        "     s_combo_pts, nes_ent_award_combo",
    ], colors.HexColor("#9A3412"), colors.HexColor("#9A3412"))

    box(181, 82, 166, 58, "B03 VRAM, HUD & Palette ($8751-$8DF0)", [
        "ASM: nes_ppu_render_frame [ppu_core_asm.S]",
        "     nes_asm_draw_bg_tile_8x8 / bg_span",
        "     nes_hud_update, nes_ppu_set_area_palette",
        "     [nes_ppu_ui_asm.S] + q_shimmer",
    ], C_PRIMARY, C_PRIMARY)

    box(358, 82, 166, 58, "B11 Sprite & OAM ($E550-$F2D0)", [
        "ASM: nes_draw_mario_sprite [ppu_ui_asm.S]",
        "     nes_entities_render [ent_render_asm.S]",
        "     nes_asm_clear_oam [nes_ppu_asm.S]",
        "CHR: nes_chr_tiles (32 KB) [data_chr.S]",
    ], C_PRIMARY, C_PRIMARY)

    # Row 4: B12 + Hardware Output Pipeline
    box(4, 16, 254, 58, "B12 Audio PAL 2A07 & Vettori ($F2D1-$FFFF)", [
        "ASM: nes_audio_configure, nes_sfx_trigger, nes_sfx_tick,",
        "     nes_play_music_step, nes_bgm_tick [nes_audio_asm.S]",
        "ABI VFP: audio_note(r0=ch, s0=freq, r1=ms, r2=wave, r3=vol)",
        "Dati: 11 brani, 14 SFX, nes_noise_freq_f32 [nes_data_music.S]",
    ], colors.HexColor("#4338CA"), colors.HexColor("#4338CA"))

    box(270, 16, 254, 58, "Pipeline Output Hardware Pi Zero W (BCM2835 ARM1176)", [
        "1) nes_ppu_render_frame -> nes_fb (122.880 B) + nes_bg_opaque",
        "2) nes_blit_scaled_to_fb -> scaler intero/bilineare HDMI 16/32 bpp",
        "3) audio_note (s0 VFP) -> synth PWM/I2S 7 voci | wait 20.000 us",
        "4) .bss statico 221.172 B [nes_bss.S] | zero malloc, zero C",
    ], C_ACCENT, C_ACCENT)

    return d


# ---------------------------------------------------------------------------
# Style helpers
# ---------------------------------------------------------------------------

def build_styles():
    base = getSampleStyleSheet()
    return {
        "title": ParagraphStyle(
            "ManualTitle",
            parent=base["Normal"],
            fontName="Helvetica-Bold",
            fontSize=17.5,
            leading=21,
            textColor=C_PRIMARY,
            spaceAfter=4,
        ),
        "subtitle": ParagraphStyle(
            "ManualSubtitle",
            parent=base["Normal"],
            fontName="Helvetica",
            fontSize=9.2,
            leading=12.5,
            textColor=C_MUTED,
            spaceAfter=8,
        ),
        "h1": ParagraphStyle(
            "CapH1",
            parent=base["Normal"],
            fontName="Helvetica-Bold",
            fontSize=11.5,
            leading=14.5,
            textColor=C_PRIMARY,
            spaceBefore=6,
            spaceAfter=5,
            keepWithNext=True,
        ),
        "h2": ParagraphStyle(
            "CapH2",
            parent=base["Normal"],
            fontName="Helvetica-Bold",
            fontSize=9.2,
            leading=12,
            textColor=C_SECONDARY,
            spaceBefore=7,
            spaceAfter=3,
            keepWithNext=True,
        ),
        "body": ParagraphStyle(
            "Body",
            parent=base["Normal"],
            fontName="Helvetica",
            fontSize=8.3,
            leading=11.2,
            textColor=C_DARK,
            spaceAfter=4,
        ),
        "caption": ParagraphStyle(
            "Caption",
            parent=base["Normal"],
            fontName="Helvetica-Oblique",
            fontSize=7.4,
            leading=9.8,
            textColor=C_MUTED,
            spaceBefore=2,
            spaceAfter=5,
        ),
        "code": ParagraphStyle(
            "CodeBlock",
            parent=base["Normal"],
            fontName="Courier",
            fontSize=6.8,
            leading=8.6,
            textColor=colors.HexColor("#0F172A"),
        ),
        "th": ParagraphStyle(
            "TableHdr",
            parent=base["Normal"],
            fontName="Helvetica-Bold",
            fontSize=7.4,
            leading=9.4,
            textColor=colors.white,
        ),
        "td": ParagraphStyle(
            "TableCell",
            parent=base["Normal"],
            fontName="Helvetica",
            fontSize=7.2,
            leading=9.2,
            textColor=C_DARK,
        ),
        "td_mono": ParagraphStyle(
            "TableCellMono",
            parent=base["Normal"],
            fontName="Courier",
            fontSize=6.8,
            leading=8.8,
            textColor=C_DARK,
        ),
    }


def styled_table(
    rows: list[list],
    col_widths: list[float],
    st: dict,
    hdr_color=C_PRIMARY,
    mono_cols: set[int] | None = None,
) -> Table:
    mono_cols = mono_cols or set()
    formatted: list[list] = []
    for r_idx, row in enumerate(rows):
        frow = []
        for c_idx, cell in enumerate(row):
            if isinstance(cell, str):
                style = st["th"] if r_idx == 0 else (st["td_mono"] if c_idx in mono_cols else st["td"])
                frow.append(Paragraph(cell, style))
            else:
                frow.append(cell)
        formatted.append(frow)
    t = Table(formatted, colWidths=col_widths, repeatRows=1)
    t.setStyle(
        TableStyle(
            [
                ("BACKGROUND", (0, 0), (-1, 0), hdr_color),
                ("ROWBACKGROUNDS", (0, 1), (-1, -1), [colors.white, C_ROW_ALT]),
                ("GRID", (0, 0), (-1, -1), 0.4, C_BORDER),
                ("VALIGN", (0, 0), (-1, -1), "TOP"),
                ("LEFTPADDING", (0, 0), (-1, -1), 5),
                ("RIGHTPADDING", (0, 0), (-1, -1), 5),
                ("TOPPADDING", (0, 0), (-1, -1), 3.5),
                ("BOTTOMPADDING", (0, 0), (-1, -1), 3.5),
            ]
        )
    )
    return t


def code_box(text: str, st: dict, width: float = 528) -> Table:
    p = Preformatted(text.strip("\n"), st["code"])
    t = Table([[p]], colWidths=[width])
    t.setStyle(
        TableStyle(
            [
                ("BACKGROUND", (0, 0), (-1, -1), C_CODE_BG),
                ("BOX", (0, 0), (-1, -1), 0.5, C_BORDER),
                ("LEFTPADDING", (0, 0), (-1, -1), 6),
                ("RIGHTPADDING", (0, 0), (-1, -1), 6),
                ("TOPPADDING", (0, 0), (-1, -1), 4),
                ("BOTTOMPADDING", (0, 0), (-1, -1), 4),
            ]
        )
    )
    return t


def side_by_side_code(left_title: str, left_code: str, right_title: str, right_code: str, st: dict) -> Table:
    col_w = 262
    t = Table(
        [
            [Paragraph(left_title, st["th"]), Paragraph(right_title, st["th"])],
            [Preformatted(left_code.strip("\n"), st["code"]), Preformatted(right_code.strip("\n"), st["code"])],
        ],
        colWidths=[col_w, col_w],
    )
    t.setStyle(
        TableStyle(
            [
                ("BACKGROUND", (0, 0), (0, 0), colors.HexColor("#334155")),
                ("BACKGROUND", (1, 0), (1, 0), C_ACCENT),
                ("BACKGROUND", (0, 1), (-1, 1), C_CODE_BG),
                ("GRID", (0, 0), (-1, -1), 0.5, C_BORDER),
                ("VALIGN", (0, 0), (-1, -1), "TOP"),
                ("LEFTPADDING", (0, 0), (-1, -1), 5),
                ("RIGHTPADDING", (0, 0), (-1, -1), 5),
                ("TOPPADDING", (0, 0), (-1, -1), 3.5),
                ("BOTTOMPADDING", (0, 0), (-1, -1), 3.5),
            ]
        )
    )
    return t


def callout(title: str, body: str, st: dict, bg=C_CALLOUT_BG, border=C_SECONDARY) -> Table:
    p = Paragraph(f"<b>{title}</b><br/>{body}", st["td"])
    t = Table([[p]], colWidths=[528])
    t.setStyle(
        TableStyle(
            [
                ("BACKGROUND", (0, 0), (-1, -1), bg),
                ("LINEBEFORE", (0, 0), (0, -1), 3, border),
                ("BOX", (0, 0), (-1, -1), 0.4, C_BORDER),
                ("LEFTPADDING", (0, 0), (-1, -1), 8),
                ("RIGHTPADDING", (0, 0), (-1, -1), 8),
                ("TOPPADDING", (0, 0), (-1, -1), 5),
                ("BOTTOMPADDING", (0, 0), (-1, -1), 5),
            ]
        )
    )
    return t


# ---------------------------------------------------------------------------
# Manual builder (>= 14 pages, 100% Pure-ARM32)
# ---------------------------------------------------------------------------

def build_manual(output_path: Path) -> None:
    st = build_styles()
    pal, tiles, cover = load_chr_and_cover()
    inventory = collect_source_inventory()
    total_asm_lines = sum(r[1] for r in inventory if r[0].endswith((".S", ".inc")))

    doc = SimpleDocTemplate(
        str(output_path),
        pagesize=letter,
        leftMargin=42,
        rightMargin=42,
        topMargin=44,
        bottomMargin=50,
    )
    story: list = []

    # =======================================================================
    # PAGE 1: COVER / INDEX + PURE-ARM32 MODULE INVENTORY
    # =======================================================================
    story.append(Paragraph("Super Mario Bros. (NES PAL Rev A) -> 100% Pure-ARM32 Bare-Metal", st["title"]))
    story.append(
        Paragraph(
            "Guida tecnica architetturale completa: dalla scomposizione gerarchica della ROM originale 6502 (B01..B12) "
            "al kernel bare-metal <b>100% Assembly ARMv6 + VFP</b> su Raspberry Pi Zero W 1.1 (ARM1176JZF-S / <i>bm</i> kernel, zero sorgenti C nei moduli <i>nes_*</i>).",
            st["subtitle"],
        )
    )
    story.append(HRFlowable(width="100%", thickness=1, color=C_PRIMARY, spaceAfter=6))

    toc_rows = [
        ["Cap.", "Argomento", "Moduli Pure-ARM32 (.S / .inc) & Indirizzi ROM"],
        ["1", "Hardware NES (6502/2C07/2A07) vs ARM1176JZF-S, Mappa .bss & .rodata", "nes_bss.S (221.172 B), nes_data_*.S (56.491 B), nes_smb.inc"],
        ["2", "Boot, Clock PAL 50 Hz (20.000 us), Software PPU, split_y & Scaler", "nes_ppu_core_asm.S, nes_ppu_asm.S, nes_game_asm.S"],
        ["3", "Menu Iniziale ($1EC0), Schermate Nere & Macchina a Stati (0..6)", "nes_ppu_ui_asm.S, nes_game_asm.S, nes_data_levels.S"],
        ["4", "Costruzione Stage: Scenari ($92FA/$938A/$93B1/$93DC) & 34 Aree", "nes_level_asm.S, nes_data_levels.S, nes_player_asm.S"],
        ["5", "Mario: HID Rising-Edge, Pose ($EE1E) & Fisica PAL 5-Tier (0x0500)", "nes_game_asm.S, nes_ppu_ui_asm.S, nes_player_asm.S, nes_ppu_asm.S"],
        ["6", "Collisioni Tile, Corner-Pushing, AABB & Strategie No-Divide ARMv6", "nes_player_asm.S, nes_ppu_asm.S (nes_udivmod/nes_sdivmod, /16)"],
        ["7", "Power-Up (Fungo, Fiore, Stella, 1-UP, Vite) & Emersione BEHIND_BG", "nes_entities_spawn_asm.S, nes_entities_render_asm.S"],
        ["8", "Nemici, AI 31 Archetipi, Bowser 5 HP, nes_s_sin16 & Combo 11 Gradi", "nes_entities_update_asm.S, nes_entities_spawn_asm.S"],
        ["9", "Tubi, Warp Zone, Bandiera 5 Fasce, Ponte Castello & Loop ($C071)", "nes_game_asm.S (modes 3/4/5), nes_player_asm.S"],
        ["10", "Audio PAL 2A07, AAPCS Hard-Float VFP (s0) & Atlante CHR-ROM 512 Tile", "nes_audio_asm.S, nes_data_music.S, nes_data_chr.S"],
        ["App. A", "Compilazione ARMv6 VFP, ABI Stack 8-Byte, QEMU & Cover 44x44", "Makefile (-mfloat-abi=hard), carts.c, monitor.c, nes_cover_44x44"],
        ["App. B", "Mappa Gerarchica Completa B01..B12 ($8000-$FFFF) -> Call-Tree .S", "Copertura 100% PRG-ROM (32.768 B) in 14 file .S + nes_smb.inc"],
    ]
    story.append(styled_table(toc_rows, [36, 266, 226], st, hdr_color=C_PRIMARY))
    story.append(Spacer(1, 6))

    story.append(Paragraph(f"Inventario Sorgenti Pure-ARM32 ({total_asm_lines:,} righe totali in 15 file .S/.inc + 2 header ABI)".replace(",", "."), st["h2"]))
    inv_rows = [["File (core/src/kernel/)", "Righe", "Sezione / Ruolo", "Simboli & Responsabilita Principali"]]
    for fname, lines, kind, desc in inventory:
        inv_rows.append([fname, str(lines), kind, desc])
    story.append(styled_table(inv_rows, [120, 36, 86, 286], st, hdr_color=C_ACCENT, mono_cols={0, 1}))
    story.append(PageBreak())

    # =======================================================================
    # PAGE 2: CHAPTER 1 - ARCHITECTURE, ROM DECOMPOSITION & .BSS/.RODATA MAP
    # =======================================================================
    story.append(Paragraph("CAPITOLO 1 — ARCHITETTURA NES (PAL) VS ARM1176JZF-S, .BSS E .RODATA", st["h1"]))
    story.append(Paragraph("1.1 Decomposizione della ROM PAL Rev A (40.976 Byte) e Porting 100% Pure-ARM32", st["h2"]))
    story.append(
        Paragraph(
            "La ROM iNES originale di <i>Super Mario Bros. (Europe Rev A)</i> pesa 40.976 byte: 16 B di header iNES "
            "(Mapper 0 NROM-256, mirroring verticale), 32.768 B di PRG-ROM ($8000-$FFFF) e 8.192 B di CHR-ROM ($0000-$1FFF, "
            "256 tile Sprite + 256 tile Background). Il quarzo PAL Ricoh 2A07 opera a 1.662.607 Hz con frame a <b>50 Hz (20.000 us)</b>. "
            "Nel kernel <i>bm</i> l'intero motore NES e' scritto al 100% in Assembly ARMv6 + VFP (14 file <code>.S</code> e <code>nes_smb.inc</code>), "
            "senza emulazione 6502 e con zero file <code>.c</code> nei moduli <code>nes_*</code> (<code>nes_ppu.h</code> e <code>nes_cover.h</code> espongono solo i tipi/prototipi verso <code>carts.c</code> e <code>monitor.c</code>).",
            st["body"],
        )
    )
    story.append(make_arch_diagram())
    story.append(Paragraph("Figura 1 - Confronto architetturale NES PAL (6502/2C07/2A07) vs Pi Zero W 1.1 Pure-ARM32 (bm kernel).", st["caption"]))

    story.append(Paragraph("1.2 Mappa Completa della Memoria Statica (.bss 221.172 B) e .rodata (56.491 B)", st["h2"]))
    story.append(
        Paragraph(
            "In bare-metal senza allocatore dinamico nel gioco, tutto lo stato runtime vive in 10 simboli globali allineati a 16 byte (<code>.align 4</code>) in <code>nes_bss.S</code>, "
            "dimensionati con le costanti di <code>nes_smb.inc</code>. Tutte le tabelle estratte dalla ROM risiedono in <code>.rodata</code> dentro <code>nes_data_chr.S</code>, <code>nes_data_levels.S</code> e <code>nes_data_music.S</code>.",
            st["body"],
        )
    )

    mem_rows = [
        ["Simbolo", "Sezione / File", "Dimensione", "Layout & Uso Principale"],
        ["nes_fb", ".bss (nes_bss.S)", "122.880 B", "Framebuffer RGB565 256x240 compositato da nes_ppu_render_frame"],
        ["nes_bg_opaque", ".bss (nes_bss.S)", "61.440 B", "Maschera 256x240 byte (0/1) opacita BG per priorita NES_OAM_BEHIND_BG"],
        ["nes_lvl", ".bss (nes_bss.S)", "14.044 B", "LVL_SIZEOF: grid[13][512] (6.656 B), meta (6.656 B), multi_coin_left (512 B), cannoni/tubi/loop"],
        ["nes_x_idx / x_frac / row_tmp / lvl_tmp", ".bss (nes_bss.S)", "17.920 B", "8.192 B + 4.096 B (LUT scaler bilineare) + 4.096 B (riga RGB) + 1.536 B (scratch parser)"],
        ["nes_ppu", ".bss (nes_bss.S)", "2.340 B", "PPU_SIZEOF: nametable[2][960], attr[2][64], pal_bg/sp[4][4], scroll_x, split_y, oam[64]"],
        ["nes_ents", ".bss (nes_bss.S)", "2.060 B", "EMGR_SIZEOF: 64 slot entita x 32 B (2.048 B) + stomp_chain, cannon_timer, frenzy, hard_mode"],
        ["nes_ctx", ".bss (nes_bss.S)", "488 B", "CTX_SIZEOF: stato gameplay, player_phys (20 B), sfx[3] (24 B), p_save[2] (48 B), pad_out[4]"],
        ["nes_chr_tiles + pal + cover + LUT", ".rodata (nes_data_chr.S)", "36.864 B", "512 tile pre-decodificati (32.768 B), nes_master_pal (128 B), cover 44x44 (3.872 B), LUT 5/6->8 (96 B)"],
        ["34 Aree, Nemici, Scenery & Title", ".rodata (nes_data_levels.S)", "6.571 B", "87 simboli: smb_area_00..33, smb_enemy_00..33, smb_metatile_gfx, smb_title_ppu_data"],
        ["11 Brani, 14 SFX & Float VFP", ".rodata (nes_data_music.S)", "13.056 B", "44 simboli: smb_mus_*, smb_sfx_*, nes_sfx_table (120 B), nes_noise_freq_f32/gt/vol, nes_flt_*"],
    ]
    story.append(styled_table(mem_rows, [118, 102, 54, 254], st, hdr_color=C_SECONDARY, mono_cols={0, 2}))
    story.append(Spacer(1, 3))

    story.append(
        side_by_side_code(
            "NES 6502 — Vettore RESET ($8000)",
            """$8000: SEI / CLD        ; Disabilita IRQ e BCD
$8002: LDA #$10         ; BG=$1000, SP=$0000
$8004: STA $2000        ; PPUCTRL
$800A: LDA $2002 / BPL  ; Polling VBlank 1
$800F: LDA $2002 / BPL  ; Polling VBlank 2""",
            "Pure-ARM32 — Init PPU & Clear OAM (nes_ppu_core_asm.S)",
            """nes_ppu_init:
    push {r4, lr}
    mov  r4, r0
    ldr  r1, =PPU_SIZEOF    @ 2340 B -> nes_memzero
    bl   nes_memzero
    ldr  r0, =PPU_OAM       @ 2084 B offset in nes_ppu_t
    add  r0, r4, r0
    mov  r1, #64
    bl   nes_asm_clear_oam  @ strb #0xF8, [r0], #4""",
            st,
        )
    )
    story.append(PageBreak())

    # =======================================================================
    # PAGE 3: CHAPTER 2 - 50 HZ PAL CLOCK, SOFTWARE PPU & BLITTER
    # =======================================================================
    story.append(Paragraph("CAPITOLO 2 — BOOT, CLOCK PAL A 50 HZ, PPU SOFTWARE E UPSCALING", st["h1"]))
    story.append(Paragraph("2.1 Clock Unificato PAL a 50 Hz (20.000 us) e Pipeline di Composizione", st["h2"]))
    story.append(
        Paragraph(
            "L'entry point <code>nes_ppu_demo(framebuffer_t *fb)</code> in <code>nes_game_asm.S</code> esegue un loop deterministico a <b>50 Hz PAL</b>: "
            "all'inizio di ogni iterazione salva <code>CTX_T0 = timer_ticks()</code> (timer hardware BCM2835 a 1 MHz) e alla fine invoca <code>nes_present_and_wait()</code>, "
            "che renderizza <code>nes_ppu</code> in <code>nes_fb</code>, effettua il blit su <code>CTX_FB</code> e attende <code>(timer_ticks() - CTX_T0) >= NES_PAL_FRAME_US (20.000 us)</code>. "
            "Input, fisica Mario, AI nemici, OAM, HUD, coda SFX (canali 0..2) e BGM 4 canali (3..6) avanzano tutti sullo stesso tick da 20 ms.",
            st["body"],
        )
    )
    story.append(make_render_pipeline_diagram())
    story.append(Paragraph("Figura 2 - Pipeline di rendering Software PPU in nes_ppu_core_asm.S e nes_ppu_asm.S.", st["caption"]))

    story.append(Paragraph("2.2 Nametable Ring (512 px), Split-Y e Blit Hardware-Free", st["h2"]))
    story.append(
        Paragraph(
            "In <code>nes_ppu_render_frame(ppu, out_rgb565)</code> (<code>nes_ppu_core_asm.S</code>), la composizione elimina completamente i latch <code>$2000-$2007</code> e lo Sprite 0 Hit:<br/>"
            "- <b>Palette stack-cached</b>: costruisce sullo stack <code>bg_pal565[4][4]</code> e <code>hud_pal565[4][4]</code> (32+32 B, frame stack 144 B allineato a 8 B), forzando <code>hud_pal565[2][1] = nes_master_pal[0x30]</code> per testo HUD bianco anche nei castelli.<br/>"
            "- <b>Split-Y & Scroll fine</b>: le scanline con <code>py &lt; ppu->split_y (32)</code> usano <code>sx = 0</code>; il playfield scorre su 2 nametable (512 px = 64 colonne) scegliendo <code>nes_asm_draw_bg_tile_8x8</code> (tile allineato) o <code>nes_asm_draw_bg_span</code> (quando <code>scroll_x % 8 != 0</code>).<br/>"
            "- <b>Maschera <code>nes_bg_opaque[61440]</code> & OAM</b>: il loop sprite scende da slot 63 a 0 rispettando i flag <code>NES_OAM_FLIP_H</code> (0x40), <code>NES_OAM_FLIP_V</code> (0x80) e <code>NES_OAM_BEHIND_BG</code> (0x20).<br/>"
            "- <b>Aspect Blitter</b>: <code>nes_blit_scaled_to_fb</code> rileva se <code>dst_w % 256 == 0</code> e <code>dst_h % 240 == 0</code> per il percorso intero veloce, altrimenti usa il percorso bilineare con <code>nes_x_idx</code>, <code>nes_x_frac</code> e <code>nes_rgb565_to_fb32</code> (LUT 5->8 e 6->8).",
            st["body"],
        )
    )
    story.append(
        side_by_side_code(
            "NES 6502 — ClearSprites ($8223) + OAM DMA ($80B3)",
            """$8223: LDY #$04         ; Preserva Sprite 0
$8225: LDA #$F8         ; Y = 248 off-screen
$8227: STA $0200,Y
$822A: INY / INY / INY / INY
$822E: BNE $8227        ; 63 sprite in loop
$8230: RTS
; In NMI ($80B0):
$80B0: JSR $02A9        ; Prepara pagina $02
$80B3: STA $4014        ; OAM DMA (513 cicli)""",
            "ARMv6 ASM — Blit Tile 8x8 BG (nes_ppu_asm.S)",
            """nes_asm_draw_bg_tile_8x8:
    push {r4-r7, lr}
    mov  r4, #8         @ 8 righe per tile
.Lrow_loop:
    mov  r7, r0         @ dst RGB565 riga
    mov  r5, #8         @ 8 pixel per riga
.Lcol_loop:
    ldrb r6, [r2], #1   @ pixel 0..3 + inc
    lsl  r6, r6, #1
    ldrh r6, [r3, r6]   @ lookup pal4[idx]
    strh r6, [r7], #2   @ scrivi RGB565 +2 B
    subs r5, r5, #1
    bne  .Lcol_loop
    add  r0, r0, r1     @ + dst_stride_bytes
    subs r4, r4, #1
    bne  .Lrow_loop
    pop  {r4-r7, pc}""",
            st,
        )
    )
    story.append(PageBreak())

    # =======================================================================
    # PAGE 4: CHAPTER 3 - TITLE SCREEN ($1EC0), BLACK SCREENS & STATE MACHINE
    # =======================================================================
    story.append(Paragraph("CAPITOLO 3 — DAL MENU INIZIALE ($1EC0) AL PRE-STAGE (WORLD X-Y)", st["h1"]))
    story.append(Paragraph("3.1 Decodifica Pacchetti TitleScreenData ($1EC0) in nes_ppu_ui_asm.S", st["h2"]))
    story.append(
        Paragraph(
            "La schermata del titolo e' decodificata byte-per-byte dai 286 byte di <code>smb_title_ppu_data</code> (in <code>nes_data_levels.S</code>, estratti da CHR-ROM <code>$1EC0</code>) "
            "dalla routine <code>nes_draw_title_screen(ppu, menu_sel, top_score, world_sel, hard_mode)</code> in <code>nes_ppu_ui_asm.S</code>. "
            "Ogni pacchetto usa indirizzo big-endian a 16 bit, bit 7 del byte di controllo per incremento verticale (+32) vs orizzontale (+1), bit 6 per run-length encoding (RLE) e bit 0..5 per la lunghezza (0 = 64). "
            "Le colonne 4..26 vengono assegnate alla Palette 3 (attributo <code>0xFF</code> per <code>ax=1..6</code>) per includere l'intero logo e la 'O' di NINTENDO.",
            st["body"],
        )
    )
    story.append(
        code_box(
            """@ nes_ppu_ui_asm.S — Decodifica pacchetti VRAM big-endian da smb_title_ppu_data ($1EC0)
.Ldts_pkt_loop:
    ldrb r2, [r4]                   @ p[0] == 0x00 -> fine stream
    cmp  r2, #0
    beq  .Ldts_pkt_done
    ldrb r3, [r4, #1]               @ addr = (p[0] << 8) | p[1]
    orr  r5, r3, r2, lsl #8
    ldrb r6, [r4, #2]               @ ctrl: b7=v_inc(+32/+1), b6=RLE, b5..0=len
    add  r4, r4, #3
    tst  r6, #0x80
    movne r7, #32
    moveq r7, #1
    ands r8, r6, #0x3F
    moveq r8, #64                   @ len==0 codifica 64 byte""",
            st,
        )
    )
    story.append(Spacer(1, 5))

    story.append(Paragraph("3.2 Macchina a Stati (nes_game_asm.S) e Salvataggio 2 Giocatori", st["h2"]))
    state_rows = [
        ["CTX_GAME_STATE", "Handler Pure-ARM32", "Schermata / Fase", "Comportamento & Transizioni PAL (50 Hz)"],
        ["0 (TITLE)", "nes_mode_title", "Logo + Menu 1P / 2P + Attract", "Cursore fungo a (68, 140/156), Select (1P/2P), B dopo vittoria seleziona mondo, DemoEngine (s_demo_actions/timings)"],
        ["6 (PRE_STAGE)", "nes_mode_interstitial", "WORLD X-Y / TIME UP / GAME OVER", "pre_mode 0 (140 fr) / 1 (100 fr) / 2 (240 fr + smb_sfx_gameover); nes_draw_black_screen (nes_ppu_ui_asm.S)"],
        ["1 (PLAYING)", "nes_player_step", "Gameplay attivo 50 Hz", "Input, fisica PAL 5-tier, entita, collisioni, tubi, vite, ascia, bandiera, countdown timer"],
        ["3 (FLAGPOLE)", "nes_mode_flagpole", "Discesa bandiera & Fuochi 2x2", "Slide Mario + asta, bonus 5 fasce, timer -> 50 pt/s, 1/3/6 fuochi (s_fw_tiles/s_fw_pos) -> PRE_STAGE"],
        ["4 (DEATH)", "nes_mode_death", "Salto morte & Switch P1 <-> P2", "Sospensione 18 fr, parabola morte 150 fr (+B0: 0x9E/0x9F), decremento vite, switch smb_player_save_t"],
        ["5 (CASTLE_CLEAR)", "nes_mode_castle", "Ponte, Bowser & Toad / Peach", "Crollo ponte 1 tile/3 fr, Bowser in lava, testo bianco centrato via nes_nt_puts_screen"],
    ]
    story.append(styled_table(state_rows, [76, 108, 114, 230], st, hdr_color=C_PRIMARY, mono_cols={0, 1}))
    story.append(Spacer(1, 5))
    story.append(
        Paragraph(
            "In modalita 2 giocatori (<code>CTX_NUM_PLAYERS == 2</code>), l'array <code>CTX_P_SAVE</code> (2 x <code>smb_player_save_t</code> = 48 B) conserva per ciascun giocatore "
            "<code>stage_idx</code>, <code>lives</code>, <code>is_big</code>, <code>checkpoint</code>, <code>score</code> e <code>coins</code>, preservando lo stato di Big/Fire Mario allo switch.",
            st["body"],
        )
    )
    story.append(PageBreak())

    # =======================================================================
    # PAGE 5: CHAPTER 4 - LEVEL CONSTRUCTION ($92FA) & METATILES
    # =======================================================================
    story.append(Paragraph("CAPITOLO 4 — COSTRUZIONE DEGLI STAGE: SCENARI ($92FA) E METATILES", st["h1"]))
    story.append(Paragraph("4.1 Pipeline Autentica in nes_level_asm.S: Header + $92FA + $938A + $93B1 + $93DC", st["h2"]))
    story.append(
        Paragraph(
            "<code>nes_level_decode_area(lvl, area_idx)</code> (<code>nes_level_asm.S</code>, 1.414 righe) azzera <code>nes_lvl</code> (14.044 B) tramite <code>nes_memzero</code>, "
            "legge l'header di area a 2 byte da <code>smb_all_areas[area_idx]</code> (<code>nes_data_levels.S</code>) e ricostruisce la griglia 13 x 512 in 5 passaggi identici alla ROM 6502:<br/>"
            "1. <b>BackScenery ($92FA)</b>: usa <code>smb_back_scenery_ofs[3] = {0x00, 0x30, 0x60}</code> da <code>$92F7</code> per nuvole, colline e cespugli a 3 lobi.<br/>"
            "2. <b>TerrainRenderList ($93DC)</b>: decodifica le 13 righe giocabili (<code>r = 0..12</code>) da <code>smb_terrain_list[16][2]</code> (bitmask soffitto + pavimento).<br/>"
            "3. <b>Area Style</b>: imposta <code>LVL_AREA_STYLE</code> (0..3) per alberi giganti (1-3/3-3/6-3), piattaforme fungo (4-3) e stili nuvole.<br/>"
            "4. <b>ForeScenery ($93B1)</b>: applica onde acqua (2-2), muretti di mattoni o lava di castello (1-4) da <code>smb_fore_scenery[3][13]</code>.<br/>"
            "5. <b>Stream Oggetti 2-byte</b>: legge oggetti (col delta, riga 0..15), comandi su riga 14 (terreno/scenario/<code>LVL_WARP_COL</code>/cannoni), multi-moneta (<code>LVL_MULTI_COIN_LEFT = 10</code>) e tubi a gomito.",
            st["body"],
        )
    )

    lvl_rows = [
        ["Costante Metatile / Tag", "Uso nella ROM SMB1", "Dettaglio Rendering / Collisione (nes_level_asm.S)"],
        ["MT_SMB_TREE_* / BARK*", "Piattaforme alberi (1-3, 3-3, 6-3)", "Cap tondo a sinistra/destra + tronco verticale sotto"],
        ["MT_SMB_MUSH_L / M / R", "Piattaforme fungo (4-3)", "Superficie superiore solida unidirezionale"],
        ["MT_SMB_LPIPE_* (0x1E..0x21)", "Tubi orizzontali con gomito a L", "Ingresso uscita bonus / Warp sotterraneo (col 50..62 in 1-1)"],
        ["MT_SMB_SPRING_* (0x64/0x65)", "Trampolini (2-1, 3-2, 7-1)", "Impulso -0x0680 se A tenuto (altrimenti -4.5 px/f) in nes_player_asm.S"],
        ["MT_SMB_BRIDGE_ROPE / ROPE", "Ponti sospesi e funi bilanciate", "Guardrail visuale + funi puleggia 1-2/6-2"],
        ["MT_SMB_CLOUD_BLOCK (0x88)", "Pavimento soffice Cloud Heaven", "Area bonus aerea #14 accessibile tramite Pianta Vite"],
        ["MT_SMB_AXE / BRIDGE", "Castelli x-4 (Boss)", "Trigger nes_mode_castle; ponte crolla 1 tile ogni 3 frame"],
    ]
    story.append(styled_table(lvl_rows, [132, 134, 262], st, hdr_color=C_ACCENT, mono_cols={0}))
    story.append(Spacer(1, 5))

    story.append(Paragraph("4.2 Streaming delle Colonne nel Ring Buffer Nametable (64 Colonne)", st["h2"]))
    story.append(
        Paragraph(
            "Man mano che <code>CTX_CAM_X</code> avanza, <code>nes_level_stream_col(lvl, ppu, col)</code> scrive i metatile 16x16 nell'anello da 64 colonne tile "
            "(<code>vcol = (col * 2) & 63</code>, <code>nt = (vcol >> 5) & 1</code>), aggiornando sia i 4 tile 8x8 di <code>PPU_NAMETABLE</code> sia i 2 bit di attributo hardware in <code>PPU_ATTR</code>. "
            "Le funzioni <code>nes_level_is_solid()</code> e <code>nes_level_is_bumpable()</code> discriminano i blocchi solidi dai blocchi invisibili (<code>META_HIDDEN_COIN</code>, <code>META_HIDDEN_1UP</code>) attraversabili dai lati ma colpibili dal basso.",
            st["body"],
        )
    )
    story.append(
        code_box(
            """@ nes_level_asm.S — Lookup griglia e streaming 2x2 metatile -> PPU Nametable + Attribute
nes_level_is_bumpable:              @ r0=lvl, r1=col, r2=row
    cmp  r1, #0
    movlt r0, #0
    bxlt lr
    ldr  r3, [r0, #LVL_WIDTH_COLS]
    cmp  r1, r3
    movge r0, #0
    bxge lr
    cmp  r2, #0
    movlt r0, #0
    bxlt lr
    cmp  r2, #NES_LEVEL_ROWS        @ 13 righe giocabili
    movge r0, #0
    bxge lr
    add  r3, r0, r2, lsl #9         @ row * 512
    add  r3, r3, r1
    add  r3, r3, #LVL_META
    ldrb r0, [r3]                   @ tag META_* (incl. META_HIDDEN_COIN/1UP)""",
            st,
        )
    )
    story.append(PageBreak())

    # =======================================================================
    # PAGE 6: CHAPTER 5 - MARIO CONTROLS, POSES ($EE1E) & PAL 5-TIER PHYSICS
    # =======================================================================
    story.append(Paragraph("CAPITOLO 5 — MARIO: SPRITE ($EE1E), COMANDI HID E FISICA PAL 24.8", st["h1"]))
    story.append(Paragraph("5.1 Controlli NES ($4016) vs nes_poll_inputs (nes_game_asm.S) & Pose ($EE1E)", st["h2"]))
    story.append(
        Paragraph(
            "In <code>nes_poll_inputs()</code> (<code>nes_game_asm.S</code>), il kernel legge <code>input_players(pad_out, INPUT_PLAYERS, ...)</code> per i gamepad USB/BT e interroga "
            "<code>hid_usage_held()</code> per i tasti tastiera: Frecce/WASD per le direzioni, <code>o</code> (HID <code>0x12</code> -> A salto), <code>p</code> (HID <code>0x13</code> -> B corsa/fuoco), "
            "<code>,</code> (HID <code>0x36</code> -> Select) e <code>.</code> (HID <code>0x37</code> -> Start/Pausa). Con <code>edge = btn & ~prev_btn</code>, salto (<code>PHYS_JUMP_LATCH = 0</code>), fuoco, Select e Start sono edge-triggered. "
            "Le pose in <code>nes_ppu_ui_asm.S</code> usano le tabelle reali di <code>PlayerGfxTbl</code>: <code>s_small_gfx</code>, <code>s_big_gfx</code> e <code>s_med_grow</code>.",
            st["body"],
        )
    )
    story.append(
        side_by_side_code(
            "NES 6502 — ReadJoypads ($8E5C)",
            """$8E5C: LDA #$01
$8E5E: STA $4016        ; Latch shift reg
$8E61: LSR A / TAX
$8E63: STA $4016        ; Fine strobe
$8E6A: LDY #$08         ; 8 bottoni A..Right
$8E6D: LDA $4016,X      ; Leggi 1 bit/ciclo""",
            "Pure-ARM32 — Edge & Jump Tiers (nes_game_asm.S / nes_player_asm.S)",
            """@ nes_poll_inputs:
    ldr  r6, [r4, #CTX_PREV_BTN]
    bic  r6, r5, r6             @ edge = btn & ~prev_btn
    str  r5, [r4, #CTX_PREV_BTN]
@ s_pal_vy / s_pal_ghold / s_pal_gfall (nes_player_asm.S):
    mov  r1, #4
    cmp  r0, #0x0220
    movlt r1, #3
    cmp  r0, #0x01D0
    movlt r1, #2
    cmp  r0, #0x0120
    movlt r1, #1
    cmp  r0, #0x00A0
    movlt r1, #0""",
            st,
        )
    )
    story.append(Spacer(1, 5))

    story.append(Paragraph("5.2 Fisica Orizzontale e Verticale PAL Rev A in nes_ppu_asm.S", st["h2"]))
    story.append(
        Paragraph(
            "Tutte le coordinate e velocita usano virgola fissa <b>24.8 con segno</b> (256 sub-pixel = 1 pixel). "
            "<code>nes_asm_player_move_x</code> (<code>nes_ppu_asm.S</code>) implementa esattamente le costanti PAL Rev A (<code>$B440..$B449</code>, <code>$B51C..$B622</code>): "
            "corsa max <code>+/-0x0300</code> (3,00 px/f, accel <code>0x1C</code>), cammino max <code>+/-0x01C0</code> (1,75 px/f, accel <code>0x10</code>), nuoto max <code>+/-0x0130</code> / <code>+/-0x00E0</code>, "
            "decelerazione folle a terra <code>0x18</code> (se veloce) o <code>0x10</code>, frenata skid 2x (<code>0x38</code>/<code>0x20</code>) con snap a zero sotto <code>0x00D0</code>. "
            "<code>nes_asm_player_apply_gravity</code> gestisce <code>PHYS_JUMP_LATCH</code> e clampa la velocita di caduta a <b><code>0x0500</code></b> (5,00 px/f, <i>ImposeGravity</i> PAL Rev A).",
            st["body"],
        )
    )
    story.append(make_jump_curve_diagram())
    story.append(Paragraph("Figura 3 - Curva di salto 24.8 PAL 5-tier, jump_latch e clamp caduta 0x0500 in nes_ppu_asm.S.", st["caption"]))

    jump_rows = [
        ["Fascia Velocita |vel_x| (PAL Rev A)", "Impulso vy (s_pal_vy)", "grav_hold (s_pal_ghold)", "grav_fall (s_pal_gfall)"],
        ["Tier 0: |vx| < 0x00A0 (Fermo / Lento)", "-0x04CC (-4,80 px/f)", "0x0030 (0,1875 px/f2)", "0x00A8 (0,656 px/f2)"],
        ["Tier 1: 0x00A0 <= |vx| < 0x0120", "-0x04CC (-4,80 px/f)", "0x0030 (0,1875 px/f2)", "0x00A8 (0,656 px/f2)"],
        ["Tier 2: 0x0120 <= |vx| < 0x01D0 (Cammino)", "-0x04CC (-4,80 px/f)", "0x002D (0,1758 px/f2)", "0x0090 (0,562 px/f2)"],
        ["Tier 3: 0x01D0 <= |vx| < 0x0220 (Corsa)", "-0x0600 (-6,00 px/f)", "0x0038 (0,2188 px/f2)", "0x00D0 (0,8125 px/f2)"],
        ["Tier 4: |vx| >= 0x0220 (Corsa Piena)", "-0x0600 (-6,00 px/f)", "0x0038 (0,2188 px/f2)", "0x00D0 (0,8125 px/f2)"],
        ["Nuoto (< 52 px / >= 52 px)", "-0x0100 / -0x0180", "0x0004 / 0x000D", "0x0009 / 0x000A (clamp <= 0x0500)"],
    ]
    story.append(styled_table(jump_rows, [160, 118, 124, 126], st, hdr_color=C_SECONDARY, mono_cols={1, 2, 3}))
    story.append(PageBreak())

    # =======================================================================
    # PAGE 7: CHAPTER 6 - COLLISIONS, NO-DIVIDE ARMv6 STRATEGIES & AABB
    # =======================================================================
    story.append(Paragraph("CAPITOLO 6 — COLLISIONI TILE, AABB E STRATEGIE NO-DIVIDE ARMV6", st["h1"]))
    story.append(Paragraph("6.1 Corner-Pushing, Blocchi Nascosti, Mattoni Multi-Moneta e AABB", st["h2"]))
    story.append(
        Paragraph(
            "In <code>nes_player_asm.S</code>, quando la testa di Mario colpisce un blocco in salita (<code>vel_y &lt; 0</code>), la routine verifica <code>nes_level_is_bumpable()</code> "
            "su <code>c_l</code> e <code>c_r</code> applicando fino a <b>3 pixel di corner-pushing</b> (<code>((px + 3) &amp; 15) >= 13</code> oppure <code>((px + 12) &amp; 15) <= 2</code>) per far scivolare Mario oltre lo spigolo. "
            "I blocchi invisibili (<code>META_HIDDEN_COIN</code>, <code>META_HIDDEN_1UP</code>) rispondono solo a questa verifica dal basso. "
            "Su colpo valido: <code>nes_entities_on_block_bump()</code> capovolge i nemici sopra il tile, <code>META_BRICK_10COIN</code> scala <code>LVL_MULTI_COIN_LEFT</code> e <code>META_BRICK</code> da Big Mario spawna 4 detriti.",
            st["body"],
        )
    )
    story.append(
        side_by_side_code(
            "ARMv6 ASM — nes_asm_aabb_overlap (nes_ppu_asm.S)",
            """nes_asm_aabb_overlap:
    ldr   r12, [sp, #0]     @ max_dx
    sub   r0, r0, r2        @ dx = ax - bx
    cmp   r0, #0
    rsblt r0, r0, #0        @ abs(dx) branchless
    cmp   r0, r12
    movge r0, #0
    bxge  lr                @ early-exit 1 op
    ldr   r12, [sp, #4]     @ max_dy
    sub   r1, r1, r3        @ dy = ay - by
    cmp   r1, #0
    rsblt r1, r1, #0        @ abs(dy)
    cmp   r1, r12
    movlt r0, #1
    movge r0, #0
    bx    lr""",
            "ARMv6 ASM — nes_udivmod / nes_sdivmod (nes_ppu_asm.S)",
            """nes_udivmod:                @ r0=n, r1=d -> r0=q, r1=rem
    cmp   r1, #0
    moveq r0, #0
    bxeq  lr
    cmp   r0, r1
    movlo r1, r0
    movlo r0, #0
    bxlo  lr
    clz   r2, r0
    clz   r3, r1
    sub   r3, r3, r2        @ allineamento MSB via CLZ
    lsl   r1, r1, r3
    mov   r12, #1
    lsl   r12, r12, r3
    ...                     @ loop restoring subhs/orrhs""",
            st,
        )
    )
    story.append(Spacer(1, 5))

    story.append(Paragraph("6.2 Strategie ARMv6 Senza Istruzione Hardware di Divisione (No UDIV/SDIV)", st["h2"]))
    story.append(
        Paragraph(
            "Il core <b>ARM1176JZF-S (ARMv6)</b> non possiede le istruzioni hardware <code>UDIV</code> e <code>SDIV</code> (introdotte solo con ARMv7-R/M/A con estensione IDIV). "
            "Il porting pure-ARM32 evita qualsiasi chiamata a libgcc <code>__aeabi_idiv</code> adottando quattro strategie deterministiche:",
            st["body"],
        )
    )
    nodiv_rows = [
        ["Strategia No-Divide", "Dove / Simboli", "Meccanismo & Semantica Esatta"],
        ["1. Restoring Shift-Subtract con CLZ", "nes_ppu_asm.S: nes_udivmod, nes_sdivmod", "CLZ allinea il divisore al dividendo in O(log2(n/d)) iterazioni; nes_sdivmod gestisce i segni con troncamento C99 verso zero."],
        ["2. Reciproca Fixed-Point UMULL", "nes_audio_asm.S: nes_gate_ms, nes_bgm_tick", "Divisione per 3 della modalita Hurry-Up (*2 / 3) eseguita con UMULL r12, r3, r0, #0xAAAAAAAB seguito da lsr r3, #1 (zero loop)."],
        ["3. Troncamento C per Potenze di 2 (/16)", "nes_entities_render_asm.S, nes_entities_update_asm.S", "Per evitare che ASR #4 arrotondi verso -inf sui negativi (es. firebar), esegue: cmp rX, #0; addlt rX, rX, #15; asr rX, rX, #4."],
        ["4. Lookup Table Precalcolate (LUT)", "nes_s_sin16, nes_lut_5to8, nes_lut_6to8, nes_x_idx/frac", "Seno 16-step per Cheep/Blooper/Firebar, conversione RGB565->XRGB8888 e step bilineari calcolati una volta sola per frame."],
    ]
    story.append(styled_table(nodiv_rows, [132, 134, 262], st, hdr_color=C_PRIMARY, mono_cols={1}))
    story.append(PageBreak())

    # =======================================================================
    # PAGE 8: CHAPTER 7 - POWER-UPS & BEHIND_BG EMERGENCE
    # =======================================================================
    story.append(Paragraph("CAPITOLO 7 — POWER-UP ED EFFETTI (FUNGO, FIORE, STELLA, 1-UP, VITE)", st["h1"]))
    story.append(Paragraph("7.1 Emersione Dietro al Background, Palette Dinamiche e Cap 2 Fireball", st["h2"]))
    story.append(
        Paragraph(
            "In <code>nes_entities_spawn_asm.S</code>, <code>nes_entities_spawn_powerup</code> alloca uno slot in <code>nes_ents</code> (<code>EMGR_LIST</code>, 64 x 32 B) "
            "impostando <code>ENT_EMERGE = 16</code> (48 per la Pianta Rampicante in <code>nes_entities_spawn_vine</code>). Durante questi frame l'entita sale di 1 pixel/frame e "
            "<code>nes_entities_render</code> (<code>nes_entities_render_asm.S</code>) imposta il bit <code>NES_OAM_BEHIND_BG (0x20)</code> cosi da farla emergere gradualmente da dietro il blocco esaurito.<br/>"
            "In <code>nes_player_asm.S</code>, la pressione di <code>B</code> lancia una palla di fuoco (<code>nes_entities_spawn_fireball</code>) solo se <code>CTX_IS_BIG == 2</code>, non accovacciato "
            "e <code>nes_entities_count_fireballs(&nes_ents) &lt; 2</code> (limite hardware della ROM originale, routine <code>PlayerFireFlower $B66E</code>).",
            st["body"],
        )
    )

    pw_rows = [
        ["Stato Mario (CTX_IS_BIG)", "Palette ppu.pal_sp[0]", "Altezza & Capacita / Transizioni"],
        ["Mario Piccolo (0)", "0x16 Rosso, 0x27 Pelle, 0x18 Marrone", "16x16 px (4 tile OAM); fa rimbalzare i mattoni"],
        ["Super Mario (1)", "0x16/0x27/0x18 (Luigi 2P: 0x30/0x27/0x1A)", "16x32 px (8 tile OAM); rompe mattoni; Crouch 16 px (s_big_gfx)"],
        ["Fire Mario (2)", "0x30 Bianco, 0x27 Oro, 0x16 Rosso", "Lancia max 2 palle di fuoco contemporanee (ENT_FIREBALL)"],
        ["Starman (CTX_STAR_TIMER > 0)", "Ciclo ogni 2 frame: 0x2A / 0x37 / 0x16", "Uccide i nemici al contatto con combo crescente per 10 s (tema Starman)"],
    ]
    story.append(styled_table(pw_rows, [132, 160, 236], st, hdr_color=C_ACCENT))
    story.append(Spacer(1, 5))

    story.append(
        code_box(
            """@ nes_entities_spawn_asm.S — Emersione power-up e limite 2 fireball
nes_entities_spawn_powerup:       @ r0=mgr, r1=col, r2=row, r3=is_big, [sp+0]=is_1up
    ...                           @ is_1up -> ENT_1UP (23); else is_big ? ENT_FIREFLOWER : ENT_MUSHROOM
    bl   nes_ent_add_sub          @ emerge = 16 -> NES_OAM_BEHIND_BG in nes_entities_render_asm.S
nes_entities_count_fireballs:     @ conta slot attivi con ENT_TYPE == ENT_FIREBALL (26)
    @ nes_player_asm.S consente spawn solo se count < 2""",
            st,
        )
    )
    story.append(Spacer(1, 5))
    story.append(
        callout(
            "Danno da Grande -> Piccolo & Invulnerabilita (nes_entities_update_asm.S / nes_player_asm.S)",
            "Quando Mario viene colpito con <code>CTX_IS_BIG &gt; 0</code>, non entra in <code>CTX_GAME_STATE = 4</code>: "
            "passa a <code>CTX_IS_BIG = 0</code>, imposta <code>CTX_GROW_TIMER = 30</code> (animazione <code>s_med_grow</code>), "
            "<code>CTX_INVULN = 60</code> (lampeggio OAM su bit 1 di <code>invuln</code>) e attiva <code>SFX_PIPE_SHRINK</code>.",
            st,
        )
    )
    story.append(PageBreak())

    # =======================================================================
    # PAGE 9: CHAPTER 8 - ENEMIES, AI, BOWSER 5 HP & COMBO CHAIN
    # =======================================================================
    story.append(Paragraph("CAPITOLO 8 — NEMICI, AI 31 ARCHETIPI, BOWSER A 5 HP E CATENA COMBO", st["h1"]))
    story.append(Paragraph("8.1 Implementazione Pure-ARM32 in nes_entities_update_asm.S (2.321 Righe)", st["h2"]))
    en_rows = [
        ["Entita (ENT_*)", "Comportamento & Tile Principali", "Interazione / Sconfitta"],
        ["ENT_GOOMBA (1)", "Cammina a -0x0080; anim ogni 8 fr", "Schiacciato -> tile 0xEF per 30 fr (100 pt); flip se colpo dal basso"],
        ["ENT_KOOPA / RED / PARA", "4 modi volo/salto con ali 0x69/0x6B", "Stomp toglie ali -> Koopa -> ENT_SHELL (6) calciato"],
        ["ENT_BUZZY (5)", "Guscio blu in caverne/castelli", "Immune alle palle di fuoco come su ROM NES"],
        ["ENT_PIRANHA (7)", "Ciclo 114 fr (+8 px, bocca 0xAE/0xCE)", "Bloccata se Mario e' entro +/-24 px dal centro del tubo"],
        ["ENT_BULLET (14)", "Sparato da Bill Blaster ogni 150 fr", "Soppresso se |dx| < 24 px (nes_entities_update_cannons)"],
        ["ENT_LAKITU / SPINY", "Lancia ENT_SPINY_EGG -> Spiny", "Spine non calpestabili (sconfitta solo con fuoco/guscio/Star)"],
        ["ENT_CHEEP / BLOOPER", "Traiettorie via nes_s_sin16[16]", "Attivi in Underwater e Frenzy su ponti aerei (2-3/7-3)"],
        ["ENT_FIREBAR (18)", "6 o 12 sfere rotanti (angle + 16-step)", "Posizioni calcolate con nes_s_sin16 * 7 * k / 16 (C-truncating)"],
        ["ENT_BOWSER (19)", "32x32 px, salta e sputa fiamme/martelli", "5 HP contro fireball (hp=5 in spawn) o caduta ponte -> lava (5000 pt)"],
    ]
    story.append(styled_table(en_rows, [110, 178, 240], st, hdr_color=C_PRIMARY, mono_cols={0}))
    story.append(Spacer(1, 5))

    story.append(Paragraph("8.2 Tabella Seno nes_s_sin16, Soppressione Cannoni e Catena Combo (11 Gradi)", st["h2"]))
    story.append(
        code_box(
            """@ nes_entities_update_asm.S — LUT seno 16-step & tabella punti combo 11 gradi
nes_s_sin16:
    .byte   0, 6, 11, 15, 16, 15, 11, 6, 0, -6, -11, -15, -16, -15, -11, -6
s_combo_pts:
    .hword  100, 200, 400, 500, 800, 1000, 2000, 4000, 5000, 8000, 1   @ step 10 -> 1-UP!

@ nes_entities_render_asm.S — Firebar con troncamento C verso zero (/ 16):
    mul     r0, r9, r0              @ s_sin16[(angle + 4) & 15] * 7 * k
    cmp     r0, #0
    addlt   r0, r0, #15             @ correzione C-truncating per negativi
    add     r0, r10, r0, asr #4     @ fx = base_x + (prod / 16)""",
            st,
        )
    )
    story.append(Spacer(1, 4))
    story.append(
        Paragraph(
            "Schiacciando piu nemici senza toccare terra, <code>EMGR_STOMP_CHAIN</code> avanza in <code>s_combo_pts[11]</code> tramite <code>nes_ent_award_combo()</code> "
            "(<code>nes_entities_spawn_asm.S</code>), generando popup da 3 tile (es. '100', '2000', '1UP'). I nemici colpiti da gusci, fuoco o blocco dal basso chiamano <code>nes_ent_flip_kill()</code> "
            "che imposta <code>ENT_FLIPPED = 1</code> e li fa cadere capovolti (<code>NES_OAM_FLIP_V</code>).",
            st["body"],
        )
    )
    story.append(PageBreak())

    # =======================================================================
    # PAGE 10: CHAPTER 9 - PIPES, WARP ZONE, FLAGPOLE & CASTLE LOOPS
    # =======================================================================
    story.append(Paragraph("CAPITOLO 9 — TUBI, WARP ZONE, BANDIERA A 5 FASCE, CASTELLO E LABIRINTI", st["h1"]))
    story.append(Paragraph("9.1 Flagpole (State 3), Ponte del Castello (State 5) e Loop Labirinti ($C071)", st["h2"]))
    story.append(
        code_box(
            """@ nes_game_asm.S — nes_mode_castle: crollo ponte (1 tile ogni 3 frame) e Toad/Peach
@ if (bridge_step < 13 && (castle_timer % 3) == 1):
    ldr     r0, [r4, #CTX_CASTLE_TIMER]
    mov     r1, #3
    bl      nes_sdivmod                 @ r1 = castle_timer % 3
    cmp     r1, #1
    bne     .Lmc_after_bridge
    ldr     r0, [r7, #LVL_AXE_COL]
    sub     r0, r0, #1
    sub     r9, r0, r8                  @ bc = axe_col - 1 - bridge_step
    mov     r0, r7
    mov     r1, r9
    mov     r2, #8
    mov     r3, #MT_SMB_EMPTY
    mov     r12, #META_NONE
    str     r12, [sp, #0]
    bl      nes_level_set_tile
    mov     r0, r7
    mov     r1, r6
    mov     r2, r9
    bl      nes_level_stream_col""",
            st,
        )
    )
    story.append(Spacer(1, 5))

    end_rows = [
        ["Meccanica Fine Stage / Trasporto", "Regola Autentica Implementata nei Moduli .S"],
        ["Flagpole (nes_mode_flagpole)", "5 fasce altezza: 5000 (y<=72), 2000 (<=104), 800 (<=136), 400 (<=168), 100; 1/3/6 fuochi 2x2 (0x68->0x67->0x66) + flush OAM prima di WORLD X-Y."],
        ["Castello (nes_mode_castle)", "Ponte crolla 1 tile / 3 fr; Bowser cade in lava con SFX_BOWSER_FALL; testo Toad/Peach centrato in bianco via nes_nt_puts_screen."],
        ["Warp Zone (1-2 / 4-2)", "Banner WELCOME TO WARP ZONE! scritto in VRAM; 1-2 porta ai mondi 4/3/2, 4-2 al mondo 5 oppure 8/7/6."],
        ["Tubi Bonus & Cloud Heaven", "Tubo 1-1 col 50..62 -> Area #27; Pianta Vite -> Cloud Heaven smb_all_areas[14] con rientro avanzato tramite nes_stage_load."],
        ["Checkpoint & Loop Castelli", "smb_halfway_page per mondo/stage (escluso Mondo 8); i castelli 4-4/7-4/8-4 verificano s_loop_world/page/ypos e arretrano di 64 col ($C071) se errati."],
    ]
    story.append(styled_table(end_rows, [148, 380], st, hdr_color=C_SECONDARY))
    story.append(PageBreak())

    # =======================================================================
    # PAGE 11: CHAPTER 10 - PAL 2A07 AUDIO, VFP s0 ABI & MUSIC TABLES
    # =======================================================================
    story.append(Paragraph("CAPITOLO 10 — AUDIO PAL 2A07: VFP HARD-FLOAT (s0), 4 CANALI & ATLANTE CHR", st["h1"]))
    story.append(Paragraph("10.1 Estrazione PAL FreqRegLookupTbl ($FF00) e Sequenziatore 50 Hz (nes_audio_asm.S)", st["h2"]))
    story.append(
        Paragraph(
            "Le frequenze in <code>nes_data_music.S</code> derivano dalla formula PAL Ricoh 2A07 a <b>1.662.607,0 Hz</b> (<code>f = 1662607.0 / (16 * (period + 1))</code>) "
            "sui registri <code>$FF00-$FF65</code> (E5=662 Hz, C5=525 Hz, G5=787 Hz, G4=394 Hz). "
            "<code>nes_audio_asm.S</code> esegue sia i 4 canali BGM (Ch 3 Pulse 2 25% vol 74, Ch 5 Pulse 1 50% vol 66, Ch 4 Triangle vol 128, Ch 6 Noise) sia la coda SFX non bloccante su 3 slot (Ch 0..2) al tick nativo <b>50 Hz (NES_PAL_TICK_MS = 20 ms)</b>.",
            st["body"],
        )
    )
    story.append(Paragraph("10.2 AAPCS Hard-Float VFP: Passaggio di float freq in s0 verso audio_note()", st["h2"]))
    story.append(
        Paragraph(
            "Il kernel compila con <code>-mcpu=arm1176jzf-s -marm -mfpu=vfp -mfloat-abi=hard</code>. Per il prototipo C <code>void audio_note(unsigned ch, float freq, uint32_t ms, int wave, int vol)</code>, "
            "l'ABI AAPCS VFP colloca <code>freq</code> nel registro single-precision <b><code>s0</code></b> invece che in <code>r1</code>: "
            "di conseguenza tutti gli altri 4 parametri interi restano nei registri <code>r0, r1, r2, r3</code> senza alcuno spill sullo stack!",
            st["body"],
        )
    )
    story.append(
        side_by_side_code(
            "Pure-ARM32 + VFP — nes_play_music_step (nes_audio_asm.S)",
            """@ Converte p2_hz uint16 -> VFP s0 senza stack spill:
    ldrh r12, [r4, #SMB_STEP_P2_HZ]
    vmov s1, r12
    vcvt.f32.u32 s0, s1         @ s0 = (float)p2_hz
    mov  r0, #3                 @ r0 = ch (Pulse 2)
    mov  r2, #SYNTH_SQUARE      @ r2 = wave
    mov  r3, #74                @ r3 = vol
    bl   audio_note             @ r1 gia = ms da nes_gate_ms

@ Canale Noise (carica float pre-scalato da .rodata):
    ldr  r2, =nes_noise_freq_f32
    add  r2, r2, r12
    vldr s0, [r2]               @ s0 = 1400.0f / 11000.0f""",
            "Tabella Mapping Registri AAPCS Hard-Float -> audio_note",
            """Argomento C           Registro ARM32/VFP   Sorgente in nes_audio_asm.S
-------------------------------------------------------------------
unsigned ch           r0                   0..2 (SFX), 3..6 (BGM)
float freq            s0 (VFP)             vcvt.f32.u32 / vldr [r2]
uint32_t ms           r1                   nes_gate_ms (x19/x20 ms)
int wave              r2                   SYNTH_SQUARE/TRIANGLE/NOISE
int vol               r3                   74(P2), 66(P1), 128(Tri), 46..64

@ Configurazione voci (nes_audio_configure):
@   SYNTH_FLAG_RAW su ch 0..6, duty 64 (25%) su ch 0/1/3, 128 (50%) ch 5
@   nes_audio_silence_bgm chiama audio_note_off su ch 3..6""",
            st,
        )
    )
    story.append(Spacer(1, 5))

    mus_rows = [
        ["Simbolo in nes_data_music.S", "Step / Size", "Uso / Scena di Gioco"],
        ["smb_mus_overworld", "584 (7.008 B)", "Tema principale completo A+B+C a 50 Hz PAL"],
        ["smb_mus_underground / underwater", "51 / 109", "Tema caverne (1-2/4-2) e valzer acqua completo (Y=10, A+B)"],
        ["smb_mus_castle / starman", "96 / 60", "Arpeggio rapido castelli e tema invincibilita Starman"],
        ["smb_sfx_flagpole / world_clear", "30 / 40", "Fanfara asta bandiera e salvataggio Toad/Peach"],
        ["smb_sfx_death / gameover", "16 / 16", "Tema reale Mario Death ($FB73) e Game Over ($FC46)"],
        ["smb_mus_ending / smb_sfx_hurry_up", "19 / 21", "Finale Principessa Peach (8-4) e Time Running Out ($FC73)"],
        ["nes_sfx_table + s_sfx_* (14 sequenze)", "120 B + dati", "14 SFX mappati su ch 0..2 (Coin, Jump, Sprout, Power, 1UP, Stomp, Kick...)"],
    ]
    story.append(styled_table(mus_rows, [170, 74, 284], st, hdr_color=C_PRIMARY, mono_cols={0, 1}))
    story.append(PageBreak())

    # =======================================================================
    # PAGE 12: CHAPTER 10.3 - COMPLETE 512-TILE CHR-ROM VISUAL ATLAS
    # =======================================================================
    story.append(Paragraph("10.3 Atlante CHR-ROM Completo (512 Tile da nes_data_chr.S) con Assi Esadecimali", st["h1"]))
    story.append(
        Paragraph(
            "L'atlante sottostante e' generato direttamente dai 32.768 byte pre-decodificati di <code>nes_chr_tiles</code> e da <code>nes_master_pal</code> in <code>nes_data_chr.S</code>. "
            "Indicizza tutti i 512 tile della CHR-ROM: 256 tile Sprite (<code>$0000-$0FFF</code>, es. <code>0xEF</code> Goomba schiacciato, <code>0x69/0x6B</code> ali Paratroopa, "
            "<code>0x60..0x63</code> moneta 8x16, <code>0x68/0x67/0x66</code> fuochi 2x2) e 256 tile Background (<code>$1000-$1FFF</code>).",
            st["body"],
        )
    )
    sp_png = render_chr_table_png(pal, tiles, 0, (0x22, 0x16, 0x27, 0x18), scale=2)
    bg_png = render_chr_table_png(pal, tiles, 256, (0x22, 0x29, 0x1A, 0x0F), scale=2)
    sp_img = Image(io.BytesIO(sp_png), width=244, height=244)
    bg_img = Image(io.BytesIO(bg_png), width=244, height=244)
    hex_hdr = "   0  1  2  3  4  5  6  7  8  9  A  B  C  D  E  F"
    atlas_tbl = Table(
        [
            [
                Paragraph("<b>Pattern Table 0: Sprite ($0000-$0FFF, 0x00..0xFF)</b>", st["td"]),
                Paragraph("<b>Pattern Table 1: Background ($1000-$1FFF, 0x00..0xFF)</b>", st["td"]),
            ],
            [Paragraph(f"<font name='Courier' size='6.4'>{hex_hdr}</font>", st["td"]), Paragraph(f"<font name='Courier' size='6.4'>{hex_hdr}</font>", st["td"])],
            [sp_img, bg_img],
        ],
        colWidths=[264, 264],
    )
    atlas_tbl.setStyle(
        TableStyle(
            [
                ("ALIGN", (0, 0), (-1, -1), "CENTER"),
                ("BOX", (0, 0), (-1, -1), 0.5, C_BORDER),
                ("INNERGRID", (0, 0), (-1, -1), 0.3, C_BORDER),
                ("BACKGROUND", (0, 0), (-1, 0), C_CODE_BG),
                ("TOPPADDING", (0, 0), (-1, -1), 4),
                ("BOTTOMPADDING", (0, 0), (-1, -1), 4),
            ]
        )
    )
    story.append(atlas_tbl)
    story.append(Paragraph("Figura 4 - Atlante CHR-ROM 512 tile renderizzato da nes_data_chr.S (riga alta 0x0_ .. riga bassa 0xF_).", st["caption"]))
    story.append(
        callout(
            "Verifica Rapida Indici Tile in Debug",
            "Goomba squished = <code>0xEF</code> | Mario piccolo stand = <code>0x32..0x35</code> | Moneta popup 8x16 = <code>0x60..0x63</code> (+ FLIP_V) | "
            "Fuochi d'artificio 2x2 = <code>0x68/0x67/0x66</code> | Piranha bocca = <code>0xAE/0xCE</code> | Bowser = <code>0xB0..0xCF</code>.",
            st,
        )
    )
    story.append(PageBreak())

    # =======================================================================
    # PAGE 13: APPENDIX A - WSL BUILD, AAPCS STACK 8-BYTE, QEMU & COVER
    # =======================================================================
    story.append(Paragraph("APPENDICE A — COMPILAZIONE ARMv6 + VFP, ABI AAPCS E DEPLOY SU PI ZERO W", st["h1"]))
    story.append(Paragraph("A.1 Compilazione Cross ARM1176JZF-S VFP e Comandi di Verifica", st["h2"]))
    story.append(
        Paragraph(
            "Il Makefile di <i>bm</i> compila i moduli <code>core/src/kernel/nes_*.S</code> con "
            "<code>arm-none-eabi-gcc -mcpu=arm1176jzf-s -marm -mfpu=vfp -mfloat-abi=hard -g -Icore/src -Icore/src/kernel</code>, "
            "producendo l'immagine eseguibile bare-metal <code>build/kernel.img</code>. Tutti i file <code>.S</code> usano esclusivamente <code>nes_smb.inc</code> (zero header C preprocessati in Assembly).",
            st["body"],
        )
    )
    story.append(
        code_box(
            """# 1. Compilazione kernel bare-metal su Windows via WSL:
powershell -ExecutionPolicy Bypass -File core/scripts/wsl-run.ps1 -Cmd "make -j4"

# 2. Audit QEMU (-M raspi0, comando ':nesppu') o test specifici:
powershell -ExecutionPolicy Bypass -File core/scripts/wsl-run.ps1 -Cmd "python3 tests/qemu_test.py -k nes"

# 3. Rigenerazione di questo manuale (ReportLab + pypdf via uv):
python -m uv run --with pypdf --with reportlab python core/scripts/mk_nes_pdfs.py --manual""",
            st,
        )
    )
    story.append(Spacer(1, 5))

    story.append(Paragraph("A.2 Vincoli ABI AAPCS & Allineamento Stack a 8 Byte", st["h2"]))
    story.append(
        Paragraph(
            "- <b>Allineamento Stack 8-Byte</b>: ogni funzione non-leaf che chiama routine esterne (<code>audio_note</code>, <code>hid_usage_held</code>, <code>timer_ticks</code>, <code>nes_blit_scaled_to_fb</code>) "
            "mantiene <code>SP % 8 == 0</code> in ogni punto di <code>bl</code> scegliendo un numero pari di registri in <code>push {...}</code> oppure compensando con <code>sub sp, sp, #N</code> (es. <code>push {r4-r11, lr}</code> = 36 B + <code>sub sp, #108</code> = 144 B in <code>nes_ppu_render_frame</code>).<br/>"
            "- <b>Callee-saved registers</b>: <code>r4..r11</code> e <code>lr</code> preservati secondo AAPCS; i parametri oltre il 4o intero passano sullo stack a <code>[sp, #0]</code>, <code>[sp, #4]</code>, ...<br/>"
            "- <b>Cartridge Cover & Avvio</b>: <code>carts.c</code> carica <code>nes_cover_44x44</code> (3.872 B in <code>nes_data_chr.S</code>) e avvia <code>nes_ppu_demo(m->fb)</code>; da shell seriale il comando e' <code>:nesppu</code>.",
            st["body"],
        )
    )

    cov_png = render_cover_png(cover, scale=3)
    cov_img = Image(io.BytesIO(cov_png), width=116, height=116)
    cmd_tbl = styled_table(
        [
            ["Modalita Avvio", "Input / Comandi", "Note Kernel Pure-ARM32"],
            ["Menu Games (carts.c)", "D-Pad / o=A, p=B, ,=Select, .=Start", "Icona nes_cover_44x44 da box art PAL Europe Rev A"],
            ["Console (:nesppu)", "a/d, w/s, o/p, ','/'.', n=stage+1, q/Esc", "Passa framebuffer_t *fb a nes_ppu_demo (nes_game_asm.S)"],
            ["27 Correzioni PAL", "50 Hz (20.000 us), clamp 0x0500", "Coin 8x16 FLIP_V, SFX map ch 0..2, 4-ch mix, OAM flush"],
        ],
        [106, 134, 152],
        st,
        hdr_color=C_ACCENT,
    )
    cov_layout = Table([[cov_img, cmd_tbl]], colWidths=[128, 400])
    cov_layout.setStyle(TableStyle([("VALIGN", (0, 0), (-1, -1), "MIDDLE"), ("LEFTPADDING", (0, 0), (-1, -1), 2)]))
    story.append(cov_layout)
    story.append(Paragraph("Figura 5 - Cover 44x44 RGB565 (nes_cover_44x44 da nes_data_chr.S) e punti d'ingresso nel kernel.", st["caption"]))
    story.append(PageBreak())

    # =======================================================================
    # PAGE 14: APPENDIX B - HIERARCHICAL B01..B12 DIAGRAM
    # =======================================================================
    story.append(Paragraph("APPENDICE B — MAPPA GERARCHICA A BLOCCHI (B01..B12) PRG-ROM -> PURE-ARM32 .S", st["h1"]))
    story.append(
        Paragraph(
            "Diagramma esecutivo gerarchico della PRG-ROM originale <i>Super Mario Bros. (PAL Rev A)</i> (<code>$8000-$FFFF</code>, 32.768 byte) mappata "
            "sui moduli e simboli pure-ARM32 del kernel <i>bm</i>. Ogni blocco indica il sottosistema 6502 originale e l'albero delle chiamate ARMv6 + VFP corrispondente.",
            st["body"],
        )
    )
    story.append(make_b01_b12_diagram())
    story.append(Paragraph("Figura 6 - Mappa gerarchica completa B01..B12 dalla PRG-ROM ($8000-$FFFF) ai file .S del kernel bm.", st["caption"]))
    story.append(PageBreak())

    # =======================================================================
    # PAGE 15: APPENDIX B - FULL ROUTINE/SUBROUTINE TABLE (100% PRG-ROM)
    # =======================================================================
    story.append(Paragraph("APPENDICE B — TABELLA GERARCHICA ROUTINE & CALL-TREE (COPERTURA 100% PRG-ROM)", st["h1"]))
    b_rows = [
        ["Blk", "Range 6502 (Byte)", "Sottosistema", "Routine 6502 Chiave", "Moduli & Simboli Pure-ARM32 (.S)"],
        ["B01", "$8000-$8230 (561 B)", "Boot, NMI & Timer", "Start, NMI, Pause, Timers", "nes_ppu_core_asm.S (nes_ppu_init), nes_game_asm.S (nes_ppu_demo, nes_present_and_wait), nes_bss.S"],
        ["B02", "$8231-$8750 (1.312 B)", "Titolo, Demo & Vittoria", "InitializeGame, DemoEngine, ScreenRoutines", "nes_game_asm.S (nes_mode_title, nes_mode_interstitial), nes_ppu_ui_asm.S (nes_draw_title_screen, nes_draw_black_screen), nes_data_levels.S"],
        ["B03", "$8751-$8DF0 (1.696 B)", "VRAM, HUD & Palette", "VRAMBuffers, ColorShimmer, PlayerColors", "nes_ppu_core_asm.S (nes_ppu_render_frame, nes_blit_scaled_to_fb), nes_ppu_asm.S (draw_bg_tile_8x8/span), nes_ppu_ui_asm.S (nes_hud_update, set_area_palette), nes_player_asm.S (q_shimmer)"],
        ["B04", "$8DF1-$92F6 (1.286 B)", "Dispatch, Input & Scroll", "OperMode, JumpEngine, ReadJoypads, ScrollScreen", "nes_game_asm.S (nes_poll_inputs, update_scroll_cam, compute_max_scroll_x, modes 0/2/3/4/5/6)"],
        ["B05", "$92F7-$9C5B (2.405 B)", "Generazione Livelli", "AreaParser, Back/ForeScenery, TerrainList, Pipes", "nes_level_asm.S (nes_level_decode_area, nes_level_stream_col, is_solid, is_bumpable, set_tile, nes_halfway_col)"],
        ["B06", "$9C5C-$AEDB (4.736 B)", "Dati 34 Aree & Nemici", "World/Area Offsets, Area & Enemy Buffers", "nes_data_levels.S (smb_area_00..33, smb_enemy_00..33, smb_all_areas/enemies, nes_stages_tbl), nes_player_asm.S (nes_stage_load)"],
        ["B07", "$AEDC-$B9FF (2.852 B)", "Fisica & Controllo Mario", "PlayerCtrlRoutine, PAL Jump/Swim, Flagpole, Vine", "nes_player_asm.S (nes_player_step, s_pal_vy/ghold/gfall), nes_ppu_asm.S (apply_gravity 0x0500, move_x), nes_game_asm.S (modes 3/4/5)"],
        ["B08", "$BA00-$C03F (1.600 B)", "Blocchi, Monete & Power-Up", "BlockObjCore, HeadBump, BrickBreak, MultiCoin", "nes_player_asm.S (head bump, multi-coin), nes_entities_spawn_asm.S (spawn_powerup, spawn_vine, spawn_brick_debris, on_block_bump), nes_game_asm.S (s_h1up_req, s_fw_*)"],
        ["B09", "$C040-$DA06 (6.599 B)", "AI Nemici & Loop Castelli", "EnemiesAndLoopsCore, Goomba..Bowser, Loops", "nes_entities_update_asm.S (nes_entities_update, nes_s_sin16), nes_entities_spawn_asm.S (init_stage, update_cannons), nes_player_asm.S (s_loop_*)"],
        ["B10", "$DA07-$E54F (2.889 B)", "Collisioni & Fireball", "BoundingBoxes, AABB, StompCombos, Fireballs", "nes_ppu_asm.S (nes_asm_aabb_overlap), nes_entities_update_asm.S (mario_aabb_hit, s_combo_pts), nes_entities_spawn_asm.S (award_combo, flip_kill, spawn_fireball)"],
        ["B11", "$E550-$F2D0 (3.457 B)", "Renderer Sprite OAM", "PlayerGfxTbl, EnemyGfx, 8x16 CoinPop, OAM", "nes_ppu_ui_asm.S (nes_draw_mario_sprite, s_small/big_gfx, s_med_grow), nes_entities_render_asm.S (nes_entities_render), nes_ppu_asm.S (clear_oam), nes_data_chr.S"],
        ["B12", "$F2D1-$FFFF (3.375 B)", "Audio PAL 2A07 & Vettori", "SoundEngine, SFX, Music, Freq LUT, Vectors", "nes_audio_asm.S (nes_audio_configure, sfx_trigger/tick, play_music_step, bgm_tick), nes_data_music.S (smb_mus_*, nes_sfx_table, nes_noise_freq_f32)"],
    ]
    story.append(styled_table(b_rows, [28, 76, 84, 114, 226], st, hdr_color=C_PRIMARY, mono_cols={0, 1, 4}))
    story.append(Spacer(1, 6))
    story.append(
        callout(
            "Verifica Completa Pure-ARM32 & Parita PAL Rev A",
            "Tutti i 32.768 byte della PRG-ROM ($8000-$FFFF) e gli 8.192 byte della CHR-ROM ($0000-$1FFF) sono eseguiti nativamente da 14 file <code>.S</code> + <code>nes_smb.inc</code> "
            "(zero sorgenti C di logica/PPU/audio/entita), a <b>50 Hz PAL (20.000 us)</b> con gravita clampata a <b>0x0500</b> e chiamate audio VFP <code>s0</code> conformi AAPCS.",
            st,
        )
    )

    doc.build(story, canvasmaker=ManualCanvas)


# ---------------------------------------------------------------------------
# Codex builder (Letter Landscape 792x612, 1:1 6502 vs Pure-ARM32 .S)
# ---------------------------------------------------------------------------

CODEX_BLOCK_SPECS = [
    {
        "id": "B01",
        "addr": "$8000-$8230",
        "bytes": 561,
        "title": "Boot RESET, NMI Pacing, Timers, Pause, OperMode",
        "arm_summary": "nes_smb.inc + nes_bss.S + nes_ppu_core_asm.S (nes_ppu_init) + nes_game_asm.S (nes_ppu_demo, nes_present_and_wait)",
        "slices": [
            ("nes_smb.inc", 1, 495),
            ("nes_bss.S", 1, 78),
            ("nes_ppu_core_asm.S", 1, 121),
            ("nes_game_asm.S", 1, 113),
            ("nes_game_asm.S", 2191, 2396),
        ],
    },
    {
        "id": "B02",
        "addr": "$8231-$8750",
        "bytes": 1312,
        "title": "Title Screen, Attract Demo, Victory, ScreenRoutines",
        "arm_summary": "nes_ppu_ui_asm.S (nes_draw_title_screen, nes_draw_black_screen) + nes_game_asm.S (modes 0/6) + nes_data_levels.S (smb_title_ppu_data)",
        "slices": [
            ("nes_ppu_ui_asm.S", 422, 567),
            ("nes_ppu_ui_asm.S", 753, 929),
            ("nes_game_asm.S", 114, 184),
            ("nes_game_asm.S", 228, 329),
            ("nes_game_asm.S", 617, 1227),
            ("nes_data_levels.S", 930, 953),
        ],
    },
    {
        "id": "B03",
        "addr": "$8751-$8DF0",
        "bytes": 1696,
        "title": "VRAM Buffers, HUD, Color Shimmer, Metatiles, Palettes",
        "arm_summary": "nes_ppu_asm.S (draw_bg_tile_8x8/span, div/mem) + nes_ppu_core_asm.S (render_frame, blit_scaled) + nes_ppu_ui_asm.S (HUD/pal) + smb_metatile_gfx",
        "slices": [
            ("nes_ppu_asm.S", 1, 94),
            ("nes_ppu_asm.S", 305, 429),
            ("nes_ppu_core_asm.S", 122, 764),
            ("nes_ppu_ui_asm.S", 1, 421),
            ("nes_data_levels.S", 784, 857),
        ],
    },
    {
        "id": "B04",
        "addr": "$8DF1-$92F6",
        "bytes": 1286,
        "title": "OperMode Dispatch, ReadJoypads, ScrollScreen, AreaCtrl",
        "arm_summary": "nes_game_asm.S (nes_poll_inputs, update_scroll_cam, compute_max_scroll_x) + nes_player_asm.S (nes_stage_load, stream_window_at_cam)",
        "slices": [
            ("nes_game_asm.S", 185, 227),
            ("nes_game_asm.S", 330, 616),
            ("nes_player_asm.S", 1, 304),
        ],
    },
    {
        "id": "B05",
        "addr": "$92F7-$9C5B",
        "bytes": 2405,
        "title": "Scenery, TerrainList, AreaParser, Object Generators",
        "arm_summary": "nes_level_asm.S (decode_area, stream_col, is_solid, is_bumpable, set_tile, halfway_col) + nes_data_levels.S (scenery, nes_stages_tbl)",
        "slices": [
            ("nes_level_asm.S", 1, 1414),
            ("nes_data_levels.S", 858, 929),
            ("nes_data_levels.S", 954, 1004),
        ],
    },
    {
        "id": "B06",
        "addr": "$9C5C-$AEDB",
        "bytes": 4736,
        "title": "World/Area Offsets, All 34 Area & Enemy Buffers",
        "arm_summary": "nes_data_levels.S (smb_world_ofs, smb_area_00..33, smb_enemy_00..33, smb_all_areas, smb_all_enemies)",
        "slices": [
            ("nes_data_levels.S", 1, 783),
        ],
    },
    {
        "id": "B07",
        "addr": "$AEDC-$B9FF",
        "bytes": 2852,
        "title": "PlayerCtrlRoutine, PAL Physics, Swim, Pipe, Vine, Flagpole, Death",
        "arm_summary": "nes_ppu_asm.S (apply_gravity 0x0500, move_x) + nes_player_asm.S (nes_player_step, pipe/vine/events) + nes_game_asm.S (modes 3/4/5)",
        "slices": [
            ("nes_ppu_asm.S", 95, 257),
            ("nes_player_asm.S", 305, 668),
            ("nes_player_asm.S", 1617, 2936),
            ("nes_game_asm.S", 1228, 2190),
        ],
    },
    {
        "id": "B08",
        "addr": "$BA00-$C03F",
        "bytes": 1600,
        "title": "BlockObjCore, HeadBump, BrickBreak, MultiCoin, Power-Ups",
        "arm_summary": "nes_player_asm.S (nes_player_move_and_collide) + nes_entities_spawn_asm.S (spawn_powerup/vine/fireball/debris, on_block_bump)",
        "slices": [
            ("nes_player_asm.S", 669, 1616),
            ("nes_entities_spawn_asm.S", 730, 1007),
            ("nes_entities_spawn_asm.S", 1128, 1253),
        ],
    },
    {
        "id": "B09",
        "addr": "$C040-$DA06",
        "bytes": 6599,
        "title": "EnemiesAndLoopsCore, EnemyParser, All Enemy AI, Castle Loops",
        "arm_summary": "nes_entities_spawn_asm.S (init_stage, piranhas, cannons) + nes_entities_update_asm.S (nes_entities_update, nes_s_sin16)",
        "slices": [
            ("nes_entities_spawn_asm.S", 1, 86),
            ("nes_entities_spawn_asm.S", 175, 729),
            ("nes_entities_spawn_asm.S", 1033, 1127),
            ("nes_entities_update_asm.S", 1, 895),
            ("nes_entities_update_asm.S", 956, 1376),
            ("nes_entities_update_asm.S", 1578, 2028),
            ("nes_entities_update_asm.S", 2309, 2321),
        ],
    },
    {
        "id": "B10",
        "addr": "$DA07-$E54F",
        "bytes": 2889,
        "title": "Bounding Boxes, Collisions, Stomp Combos, Fireballs",
        "arm_summary": "nes_ppu_asm.S (nes_asm_aabb_overlap) + nes_entities_spawn_asm.S (award_combo, flip_kill) + nes_entities_update_asm.S (AABB/fireball)",
        "slices": [
            ("nes_ppu_asm.S", 258, 287),
            ("nes_entities_spawn_asm.S", 87, 174),
            ("nes_entities_spawn_asm.S", 1008, 1032),
            ("nes_entities_update_asm.S", 896, 955),
            ("nes_entities_update_asm.S", 1377, 1577),
            ("nes_entities_update_asm.S", 2029, 2308),
        ],
    },
    {
        "id": "B11",
        "addr": "$E550-$F2D0",
        "bytes": 3457,
        "title": "OAM Sprite Renderers, Player/Enemy/Fireworks Gfx, CHR-ROM",
        "arm_summary": "nes_ppu_asm.S (clear_oam) + nes_ppu_ui_asm.S (draw_mario_sprite, gfx tables) + nes_entities_render_asm.S + nes_data_chr.S",
        "slices": [
            ("nes_ppu_asm.S", 288, 304),
            ("nes_ppu_ui_asm.S", 568, 752),
            ("nes_ppu_ui_asm.S", 930, 1033),
            ("nes_entities_render_asm.S", 1, 833),
            ("nes_data_chr.S", 1, 4907),
        ],
    },
    {
        "id": "B12",
        "addr": "$F2D1-$FFFF",
        "bytes": 3375,
        "title": "PAL 2A07 Sound Engine, SFX, Music, Freq/Len LUT, Vectors",
        "arm_summary": "nes_audio_asm.S (sfx_trigger/tick, audio_configure, play_music_step, bgm_tick VFP s0) + nes_data_music.S",
        "slices": [
            ("nes_audio_asm.S", 1, 445),
            ("nes_data_music.S", 1, 2514),
        ],
    },
]


def _wrap_mono_lines(lines: list[str], max_cols: int, cont_indent: str = "      ") -> list[str]:
    out: list[str] = []
    for ln in lines:
        s = ln.rstrip("\r\n")
        if len(s) <= max_cols:
            out.append(s)
            continue
        out.append(s[:max_cols])
        rest = s[max_cols:]
        step = max(20, max_cols - len(cont_indent))
        while rest:
            out.append(cont_indent + rest[:step])
            rest = rest[step:]
    return out


def extract_6502_blocks_from_codex() -> dict[str, list[str]]:
    """Extract preserved 1:1 6502 Column A disassembly for B01..B12 from git commit 252d315d (or existing PDF)."""
    raw_bytes: bytes | None = None
    try:
        raw_bytes = subprocess.check_output(
            ["git", "show", "252d315d:docs/smb1-6502-vs-arm32-codex.pdf"],
            cwd=str(REPO_ROOT),
            stderr=subprocess.DEVNULL,
        )
    except Exception:
        if CODEX_OUT.exists():
            raw_bytes = CODEX_OUT.read_bytes()
    if not raw_bytes:
        raise RuntimeError("Cannot locate source 6502 disassembly in git 252d315d or docs/smb1-6502-vs-arm32-codex.pdf")

    reader = PdfReader(io.BytesIO(raw_bytes))
    blocks: dict[str, list[str]] = {}
    cur_blk: str | None = None

    for page in reader.pages:
        items: list[tuple[float, float, str]] = []

        def visitor(text, cm, tm, fontDict, fontSize):
            if text and text.strip("\r\n"):
                items.append((round(tm[4], 1), round(tm[5], 1), text.rstrip("\r\n")))

        page.extract_text(visitor_text=visitor)
        hdrs = [t for x, y, t in items if y > 555 and "BLOCCO B" in t]
        if hdrs:
            m = re.search(r"BLOCCO (B\d\d)", hdrs[0])
            if m:
                cur_blk = m.group(1)
                blocks.setdefault(cur_blk, [])
        if cur_blk is None:
            continue

        col_hdrs = [(y, t) for x, y, t in items if x < 390 and 530 < y < 555 and "COLONNA A" in t]
        if not col_hdrs:
            continue
        hdr_y, col_hdr = col_hdrs[0]
        m = re.search(r":\s*(\d+)\.\.(\d+)\s*/\s*(\d+)", col_hdr)
        if not m:
            continue
        start_ln, _end_ln, tot_ln = int(m.group(1)), int(m.group(2)), int(m.group(3))
        if start_ln > tot_ln:
            continue

        y_top = hdr_y - 14.0
        n_slots = 72 if hdr_y > 540 else 70
        page_slots = [""] * n_slots
        col_a = [(y, x, t) for x, y, t in items if 25 <= x < 390 and 35 <= y <= y_top + 2.0]
        for y, _x, t in col_a:
            slot = round((y_top - y) / 6.9)
            if 0 <= slot < n_slots:
                page_slots[slot] = (page_slots[slot] + " " + t) if page_slots[slot] else t
        n_take = min(n_slots, tot_ln - start_ln + 1)
        blocks[cur_blk].extend(page_slots[:n_take])

    for spec in CODEX_BLOCK_SPECS:
        bid = spec["id"]
        assert bid in blocks and len(blocks[bid]) > 0, f"Missing 6502 lines for {bid}"
    return blocks


def load_arm32_block_lines() -> dict[str, list[str]]:
    """Load 100% of pure-ARM32 .S and nes_smb.inc lines partitioned cleanly across B01..B12."""
    file_cache: dict[str, list[str]] = {}
    covered: dict[str, set[int]] = {}
    out: dict[str, list[str]] = {}

    for spec in CODEX_BLOCK_SPECS:
        bid = spec["id"]
        raw_lines: list[str] = []
        for fname, start_l, end_l in spec["slices"]:
            if fname not in file_cache:
                file_cache[fname] = (KERNEL_DIR / fname).read_text(encoding="utf-8").splitlines()
                covered[fname] = set()
            src = file_cache[fname]
            assert 1 <= start_l <= end_l <= len(src), f"Bad slice {fname} [{start_l}-{end_l}] (len={len(src)})"
            raw_lines.append(f"// === FILE: core/src/kernel/{fname} [L{start_l}-L{end_l}] ===")
            for ln_no in range(start_l, end_l + 1):
                assert ln_no not in covered[fname], f"Duplicate line {fname}:{ln_no}"
                covered[fname].add(ln_no)
                raw_lines.append(f"{ln_no:4d}: {src[ln_no - 1]}")
        out[bid] = _wrap_mono_lines(raw_lines, max_cols=100, cont_indent="       ")

    # Verify 100% coverage of every .S and .inc file in core/src/kernel/nes_*
    expected_files = sorted(
        [p.name for p in KERNEL_DIR.glob("nes_*.S")] + [p.name for p in KERNEL_DIR.glob("nes_*.inc")]
    )
    assert sorted(file_cache.keys()) == expected_files, (
        f"Uncovered pure-ARM32 files: {set(expected_files) - set(file_cache.keys())}"
    )
    for fname, src in file_cache.items():
        assert len(covered[fname]) == len(src), f"Missing lines in {fname}: {len(src) - len(covered[fname])}"
    return out


class CodexCanvas(canvas.Canvas):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, **kwargs)
        self._saved_page_states: list[dict] = []

    def showPage(self):
        self._saved_page_states.append(dict(self.__dict__))
        self._startPage()

    def save(self):
        total = len(self._saved_page_states)
        for state in self._saved_page_states:
            self.__dict__.update(state)
            self._draw_chrome(total)
            super().showPage()
        super().save()

    def _draw_chrome(self, total_pages: int):
        self.saveState()
        w, h = landscape(letter)
        if self._pageNumber > 1:
            self.setFont("Helvetica", 7.3)
            self.setFillColor(C_MUTED)
            self.drawString(26, h - 22, "Super Mario Bros. (PAL Rev A) Codex — 6502 ASM ($8000-$FFFF) vs 100% Pure-ARM32 (.S + nes_smb.inc)")
            self.setStrokeColor(C_BORDER)
            self.setLineWidth(0.5)
            self.line(26, h - 26, w - 26, h - 26)

        self.setStrokeColor(C_BORDER)
        self.setLineWidth(0.5)
        self.line(26, 28, w - 26, 28)
        self.setFont("Helvetica", 7.3)
        self.setFillColor(C_MUTED)
        self.drawString(26, 17, "Bare-Metal Port Audit 1:1 (Raspberry Pi Zero W / ARM1176JZF-S @ 50 Hz PAL — 100% Pure-ARM32 .S, zero .c engine files)")
        self.drawRightString(w - 26, 17, f"Pagina {self._pageNumber} di {total_pages}")
        self.restoreState()


class CodexCodePageFlowable(Flowable):
    """High-speed 2-column code page flowable matching exact 792x612 Letter Landscape geometry."""

    def __init__(
        self,
        block_id: str,
        addr: str,
        byte_count: int,
        title: str,
        arm_summary: str,
        is_first: bool,
        col_a_lines: list[str],
        a_start: int,
        a_end: int,
        a_total: int,
        col_b_lines: list[str],
        b_start: int,
        b_end: int,
        b_total: int,
    ):
        super().__init__()
        self.width = 740
        self.height = 538
        self.block_id = block_id
        self.addr = addr
        self.byte_count = byte_count
        self.title = title
        self.arm_summary = arm_summary
        self.is_first = is_first
        self.col_a_lines = col_a_lines
        self.a_start = a_start
        self.a_end = a_end
        self.a_total = a_total
        self.col_b_lines = col_b_lines
        self.b_start = b_start
        self.b_end = b_end
        self.b_total = b_total

    def draw(self):
        c = self.canv
        c.saveState()
        # Local coordinates (0,0) = (leftMargin=26, bottomMargin=34) -> page y = 34 + ly, page x = 26 + lx
        # Page y targets matching original geometry:
        #   Block title: y=564 (ly=530), subtitle: y=553 (ly=519)
        #   Col hdr: y=536.5 (first) or y=546.5 (cont) -> ly=502.5 or ly=512.5
        #   First code line: y_top = hdr_y - 14.0 -> ly_top = 488.5 or 498.5
        if self.is_first:
            c.setFillColor(C_PRIMARY)
            c.setFont("Helvetica-Bold", 9.6)
            c.drawString(4, 528, f"BLOCCO {self.block_id}: {self.addr} ({self.byte_count:,} bytes) — {self.title}")
            c.setFillColor(C_MUTED)
            c.setFont("Helvetica", 6.5)
            sub_txt = f"Mapping Pure-ARM32 (.S): {self.arm_summary} | 6502: {self.a_total:,} righe | Pure-ARM32: {self.b_total:,} righe"
            c.drawString(4, 517, sub_txt[:175])
            hdr_ly = 501.0
        else:
            c.setFillColor(C_PRIMARY)
            c.setFont("Helvetica-Bold", 9.2)
            c.drawString(4, 528, f"BLOCCO {self.block_id} (continua): {self.addr} — {self.title}")
            hdr_ly = 511.0

        # Shaded column headers
        c.setFillColor(C_CODE_BG)
        c.rect(2, hdr_ly - 3.5, 365, 13, fill=1, stroke=0)
        c.rect(373, hdr_ly - 3.5, 365, 13, fill=1, stroke=0)
        c.setStrokeColor(C_BORDER)
        c.setLineWidth(0.5)
        c.line(2, hdr_ly - 3.5, 738, hdr_ly - 3.5)
        c.line(370, 6, 370, hdr_ly + 9.5)

        c.setFillColor(C_PRIMARY)
        c.setFont("Helvetica-Bold", 7.3)
        if self.a_start <= self.a_end:
            a_lbl = f"COLONNA A — Originale 6502 ASM ({self.block_id}: {self.a_start}..{self.a_end} / {self.a_total})"
        else:
            a_lbl = f"COLONNA A — Originale 6502 ASM ({self.block_id}: fine a {self.a_total} / {self.a_total})"
        if self.b_start <= self.b_end:
            b_lbl = f"COLONNA B — Port Nativo Pure-ARM32 .S ({self.b_start}..{self.b_end} / {self.b_total})"
        else:
            b_lbl = f"COLONNA B — Port Nativo Pure-ARM32 .S (fine a {self.b_total} / {self.b_total})"
        c.drawString(5, hdr_ly, a_lbl)
        c.setFillColor(C_ACCENT)
        c.drawString(379, hdr_ly, b_lbl)

        ly_top = hdr_ly - 14.0
        n_rows = max(len(self.col_a_lines), len(self.col_b_lines))
        for i in range(n_rows):
            ly = ly_top - i * 6.9
            if i < len(self.col_a_lines):
                txt = self.col_a_lines[i]
                if txt:
                    if txt.startswith("; >>>") or txt.endswith(":") or " ; $" in txt:
                        c.setFont("Courier-Bold", 5.4)
                        c.setFillColor(C_PRIMARY)
                    elif txt.lstrip().startswith(";"):
                        c.setFont("Courier", 5.4)
                        c.setFillColor(C_MUTED)
                    else:
                        c.setFont("Courier", 5.4)
                        c.setFillColor(C_DARK)
                    c.drawString(4, ly, txt)

            if i < len(self.col_b_lines):
                txt = self.col_b_lines[i]
                if txt:
                    if txt.startswith("// === FILE:"):
                        c.setFont("Courier-Bold", 5.4)
                        c.setFillColor(C_ACCENT)
                    elif re.match(r"^\s*\d+:\s*([A-Za-z_][A-Za-z0-9_]*:|\.global\b)", txt):
                        c.setFont("Courier-Bold", 5.4)
                        c.setFillColor(C_SECONDARY)
                    elif re.match(r"^\s*\d+:\s*(@|/\*|\*)", txt):
                        c.setFont("Courier", 5.4)
                        c.setFillColor(C_MUTED)
                    else:
                        c.setFont("Courier", 5.4)
                        c.setFillColor(C_DARK)
                    c.drawString(379, ly, txt)

        c.restoreState()


def make_codex_b01_b12_diagram() -> Drawing:
    """Landscape hierarchical B01..B12 block & call-tree vector diagram (740x330)."""
    d = Drawing(740, 330)
    d.add(Rect(2, 304, 736, 22, fillColor=C_PRIMARY, strokeColor=C_PRIMARY))
    d.add(
        String(
            12,
            311,
            "MAPPA GERARCHICA B01..B12: PRG-ROM PAL Rev A ($8000-$FFFF, 32.768 B) -> 100% Pure-ARM32 (.S + nes_smb.inc)",
            fontName="Helvetica-Bold",
            fontSize=9.2,
            fillColor=colors.white,
        )
    )

    def box(x: float, y: float, w: float, h: float, title: str, lines: list[str], hdr=C_SECONDARY):
        d.add(Rect(x, y, w, h, fillColor=colors.white, strokeColor=hdr, strokeWidth=0.9))
        d.add(Rect(x, y + h - 14, w, 14, fillColor=hdr, strokeColor=hdr))
        d.add(String(x + 5, y + h - 10.5, title, fontName="Helvetica-Bold", fontSize=7.4, fillColor=colors.white))
        for i, ln in enumerate(lines):
            d.add(String(x + 5, y + h - 24 - i * 10.2, ln, fontName="Helvetica", fontSize=6.7, fillColor=C_DARK))

    # Row 1 (y=226..298, h=72): B01, B04, B02
    box(
        2, 226, 238, 72,
        "B01: Boot, NMI & Timers ($8000-$8230, 561 B)",
        [
            "6502: Start ($8000), NMI ($8082), Pause ($8182)",
            "ARM32: nes_ppu_init [nes_ppu_core_asm.S]",
            "Loop: nes_ppu_demo, nes_present_and_wait [nes_game_asm.S]",
            "Reg: r4=&nes_ctx, r6=&nes_ppu, r7=&nes_lvl | PAL 20.000 us",
            "Mem: nes_bss.S (221.172 B, 10 buf), nes_smb.inc (.equ)",
        ],
        C_PRIMARY,
    )
    box(
        251, 226, 238, 72,
        "B04: Dispatch, Input & Scroll ($8DF1-$92F6, 1.286 B)",
        [
            "6502: OperMode, JumpEngine ($8E04), ReadJoypads ($8E19)",
            "ARM32: nes_poll_inputs, update_scroll_cam [nes_game_asm.S]",
            "Stage: nes_stage_load, stream_window_at_cam [player_asm.S]",
            "Stati: 0=Title, 1=Play, 3=Flag, 4=Death, 5=Castle, 6=Inter",
            "Input: hid_usage_held + remote serial | rising-edge latch",
        ],
        C_SECONDARY,
    )
    box(
        500, 226, 238, 72,
        "B02: Titolo, Demo & Vittoria ($8231-$8750, 1.312 B)",
        [
            "6502: InitializeGame, DemoEngine ($836B), VictoryMode",
            "ARM32: nes_mode_title, nes_mode_interstitial [game_asm.S]",
            "UI: nes_draw_title_screen, draw_black_screen [ppu_ui_asm.S]",
            "Dati: smb_title_ppu_data [nes_data_levels.S] ($1EC0)",
            "Demo: s_demo_actions[21], s_demo_timings[22], HardMode",
        ],
        C_ACCENT,
    )

    # Row 2 (y=150..220, h=70): B05+B06, B07, B08
    box(
        2, 150, 238, 70,
        "B05+B06: Livelli & 34 Aree ($92F7-$AEDB, 7.141 B)",
        [
            "B05: nes_level_decode_area, stream_col, is_solid, is_bumpable,",
            "     set_tile, nes_halfway_col [nes_level_asm.S]",
            "B06: smb_area_00..33, smb_enemy_00..33, smb_all_areas/enemies,",
            "     smb_metatile_gfx, nes_stages_tbl [nes_data_levels.S]",
            "Mem: nes_lvl (14.044 B), width max 512 col (8-1/8-4)",
        ],
        C_ACCENT,
    )
    box(
        251, 150, 238, 70,
        "B07: Fisica Mario & Modi 3/4/5 ($AEDC-$B9FF, 2.852 B)",
        [
            "6502: PlayerCtrlRoutine ($AEDC), PAL Jump/Swim, Flag/Death",
            "ARM32: nes_player_step, pipe_slide, vine_climb [player_asm.S]",
            "Leaf: nes_asm_player_apply_gravity (0x0500), move_x [ppu_asm.S]",
            "Modi: nes_mode_flagpole/castle/death [nes_game_asm.S]",
            "Tab: s_pal_vy[5], s_pal_ghold[5], s_pal_gfall[5] (24.8 fx)",
        ],
        C_SECONDARY,
    )
    box(
        500, 150, 238, 70,
        "B08: Blocchi, Monete & Power-Up ($BA00-$C03F, 1.600 B)",
        [
            "6502: BlockObjCore ($BA00), HeadBump, BrickBreak, MultiCoin",
            "ARM32: nes_player_move_and_collide [nes_player_asm.S]",
            "Spawn: spawn_powerup/vine/fireball/brick_debris/popup,",
            "       nes_entities_on_block_bump [nes_entities_spawn_asm.S]",
            "Regole: CoinBlockTimer 198 fr, hidden 1-UP ($B2C2), BEHIND_BG",
        ],
        colors.HexColor("#9A3412"),
    )

    # Row 3 (y=74..144, h=70): B09+B10, B03, B11
    box(
        2, 74, 238, 70,
        "B09+B10: Nemici, Loops & AABB ($C040-$E54F, 9.488 B)",
        [
            "B09: nes_entities_update, nes_s_sin16 [entities_update_asm.S]",
            "     init_stage, pipe_piranhas, cannons [entities_spawn_asm.S]",
            "     Castle loops ($C071) s_loop_world/page/ypos [player_asm.S]",
            "B10: nes_asm_aabb_overlap [ppu_asm.S], mario_aabb_hit,",
            "     award_combo (11 gradi), flip_kill, count_fireballs",
        ],
        colors.HexColor("#9A3412"),
    )
    box(
        251, 74, 238, 70,
        "B03: VRAM, HUD & Blitter ($8751-$8DF0, 1.696 B)",
        [
            "6502: VRAMBuffers, ColorShimmer, PlayerColors ($85D7)",
            "ARM32: nes_ppu_render_frame, nes_blit_scaled_to_fb,",
            "       nes_rgb565_to_fb32 [nes_ppu_core_asm.S]",
            "Leaf: nes_asm_draw_bg_tile_8x8, bg_span [nes_ppu_asm.S]",
            "UI: nes_hud_update, set_area_palette [nes_ppu_ui_asm.S]",
        ],
        C_PRIMARY,
    )
    box(
        500, 74, 238, 70,
        "B11: OAM Sprite & CHR-ROM ($E550-$F2D0, 3.457 B)",
        [
            "6502: PlayerGfxTbl ($EE1E), EnemyGfx ($E689), Fireworks",
            "ARM32: nes_draw_mario_sprite, s_small/big_gfx [ppu_ui_asm.S]",
            "       nes_entities_render (8x16 coin, /16) [render_asm.S]",
            "       nes_asm_clear_oam [nes_ppu_asm.S] (loop 63->0)",
            "CHR: nes_chr_tiles (32 KB), nes_master_pal [data_chr.S]",
        ],
        C_PRIMARY,
    )

    # Row 4 (y=4..68, h=64): B12 + Hardware Output Pipeline
    box(
        2, 4, 364, 64,
        "B12: Audio PAL 2A07 & Vettori ($F2D1-$FFFF, 3.375 B)",
        [
            "ARM32: nes_audio_configure, nes_sfx_trigger/tick, nes_gate_ms, nes_play_music_step,",
            "       nes_bgm_tick [nes_audio_asm.S] -> audio_note(r0=ch, s0=freq, r1=ms, r2=wave, r3=vol)",
            "VFP ABI: vcvt.f32.u32 s0, s1 (Pulse/Tri) | vldr s0, [r2] (Noise nes_noise_freq_f32)",
            "Dati: 11 tracce (smb_mus_*), 14 SFX (nes_sfx_table) [nes_data_music.S] @ 50 Hz PAL",
        ],
        colors.HexColor("#4338CA"),
    )
    box(
        374, 4, 364, 64,
        "Pipeline Hardware Pi Zero W (ARM1176JZF-S @ 1 GHz) & Vincoli AAPCS",
        [
            "1. Stack 8-Byte: SP % 8 == 0 su ogni bl esterno (es. push {r4-r11,lr} + sub sp,#108 in render_frame)",
            "2. Memoria .bss: 221.172 B (nes_fb 122.880, nes_bg_opaque 61.440, nes_lvl 14.044, nes_ppu 2.340)",
            "3. Pacing: timer_ticks() - CTX_T0 >= 20.000 us (50 Hz PAL, zero jitter, ~0.4M cicli render+blit / 20M)",
            "4. Zero C nei moduli nes_*: solo nes_ppu.h / nes_cover.h per carts.c (:nesppu) & nes_cover_44x44",
        ],
        C_ACCENT,
    )
    return d


def build_codex(output_path: Path) -> None:
    st = build_styles()
    # Adjust table & body styles slightly for crisp 740pt Landscape density
    st_codex = dict(st)
    st_codex["td"] = ParagraphStyle(
        "CodexTd",
        parent=st["td"],
        fontSize=6.8,
        leading=8.6,
    )
    st_codex["td_mono"] = ParagraphStyle(
        "CodexTdMono",
        parent=st["td_mono"],
        fontSize=6.3,
        leading=8.1,
    )
    st_codex["th"] = ParagraphStyle(
        "CodexTh",
        parent=st["th"],
        fontSize=7.0,
        leading=8.8,
    )
    st_codex["body"] = ParagraphStyle(
        "CodexBody",
        parent=st["body"],
        fontSize=7.8,
        leading=10.2,
    )

    blocks_6502 = extract_6502_blocks_from_codex()
    blocks_arm32 = load_arm32_block_lines()
    inventory = collect_source_inventory()
    total_6502_lines = sum(len(v) for v in blocks_6502.values())
    total_asm_lines = sum(r[1] for r in inventory if r[0].endswith((".S", ".inc")))
    total_arm_rendered_lines = sum(len(v) for v in blocks_arm32.values())

    doc = SimpleDocTemplate(
        str(output_path),
        pagesize=landscape(letter),
        leftMargin=20,
        rightMargin=20,
        topMargin=28,
        bottomMargin=28,
    )
    story: list = []

    # =======================================================================
    # PAGE 1: EXECUTIVE SUMMARY & LIVE PURE-ARM32 SOURCE INVENTORY
    # =======================================================================
    story.append(Paragraph("Super Mario Bros. (PAL Rev A) — Codex 1:1 Pure-ARM32 (.S)", st_codex["title"]))
    story.append(
        Paragraph(
            "Audit Completo Riga-per-Riga: PRG-ROM 6502 ($8000-$FFFF, B01..B12) vs Kernel Bare-Metal <b>100% Pure-ARM32 Assembly</b> "
            "(ARMv6 + VFP, zero file <code>.c</code> di logica/PPU/audio/entita) — Target: Raspberry Pi Zero W (ARM1176JZF-S @ 50 Hz PAL).",
            st_codex["subtitle"],
        )
    )
    story.append(HRFlowable(width="100%", thickness=1, color=C_PRIMARY, spaceAfter=5))

    metrics_rows = [
        ["Metrica Verificata", "Valore Esatto nel Repository (bm-core)"],
        ["ROM Sorgente", "smb.nes — PAL Europe Rev A (40.976 B = 40 KB, Mapper 0 NROM-256)"],
        ["PRG-ROM 6502 ($8000-$FFFF)", "32.768 B (100,0% mappati su B01..B12, 0 B esclusi)"],
        ["CHR-ROM ($0000-$1FFF)", "8.192 B (512 tile pre-decodificati in nes_data_chr.S: 32.768 B)"],
        ["Disassemblato 6502 (Col. A)", f"{total_6502_lines:,} righe in 12 blocchi (B01..B12)".replace(",", ".")],
        ["Codice Pure-ARM32 (Col. B)", f"{total_asm_lines:,} righe sorgenti in 14 file .S + nes_smb.inc (zero .c)".replace(",", ".")],
        ["Memoria Statica (.bss)", "221.172 B in nes_bss.S (10 buffer .align 4, zero malloc/heap)"],
        ["Tabelle .rodata (.S)", "56.491 B in nes_data_chr/levels/music.S + LUT nei moduli .S"],
        ["Frame Pacing & Audio PAL", "50 Hz (NES_PAL_FRAME_US = 20.000 us) | audio_note VFP s0 (2A07 1.0x)"],
        ["Compilazione & ABI", "-mcpu=arm1176jzf-s -marm -mfpu=vfp -mfloat-abi=hard | SP % 8 == 0"],
        ["Correzioni Parita PAL Rev A", "27 discrepanze storiche B01-B12 verificate in puro ARMv6/VFP"],
    ]
    st_p1 = dict(st_codex)
    st_p1["th"] = ParagraphStyle("CodexP1Th", parent=st_codex["th"], fontSize=6.4, leading=7.8)
    st_p1["td"] = ParagraphStyle("CodexP1Td", parent=st_codex["td"], fontSize=6.1, leading=7.4)
    st_p1["td_mono"] = ParagraphStyle("CodexP1Mono", parent=st_codex["td_mono"], fontSize=5.8, leading=7.2)

    def _p1_table(rows, col_widths, hdr_color, mono_cols):
        t = styled_table(rows, col_widths, st_p1, hdr_color=hdr_color, mono_cols=mono_cols)
        t.setStyle(
            TableStyle(
                [
                    ("TOPPADDING", (0, 0), (-1, -1), 1.8),
                    ("BOTTOMPADDING", (0, 0), (-1, -1), 1.8),
                    ("LEFTPADDING", (0, 0), (-1, -1), 4),
                    ("RIGHTPADDING", (0, 0), (-1, -1), 4),
                ]
            )
        )
        return t

    metrics_tbl = _p1_table(metrics_rows, [124, 238], C_PRIMARY, set())

    inv_rows = [["File (core/src/kernel/)", "Righe", "Sezione", "Ruolo Pure-ARM32"]]
    for fname, lines, kind, desc in inventory:
        inv_rows.append([fname, str(lines), kind, desc])
    inv_tbl = _p1_table(inv_rows, [104, 28, 66, 172], C_ACCENT, {0, 1})

    top_grid = Table([[metrics_tbl, inv_tbl]], colWidths=[366, 374])
    top_grid.setStyle(
        TableStyle(
            [
                ("VALIGN", (0, 0), (-1, -1), "TOP"),
                ("LEFTPADDING", (0, 0), (-1, -1), 0),
                ("RIGHTPADDING", (0, 0), (-1, -1), 2),
                ("TOPPADDING", (0, 0), (-1, -1), 0),
                ("BOTTOMPADDING", (0, 0), (-1, -1), 0),
            ]
        )
    )
    story.append(top_grid)
    story.append(Spacer(1, 4))
    story.append(
        Table(
            [
                [
                    Paragraph(
                        "<b>Struttura del Codex 1:1 Pure-ARM32</b><br/>"
                        "<b>1. Pag. 2 — Tabella Indirizzi B01..B12:</b> mappatura 100% dei 32.768 B PRG-ROM verso i moduli <code>.S</code> e <code>nes_smb.inc</code>.<br/>"
                        "<b>2. Pag. 3-5 — Mappa Gerarchica &amp; Call-Tree:</b> diagramma esecutivo e tabella completa di routine 6502, simboli <code>.global</code>/interni, registri, <code>.bss</code>/<code>.rodata</code> e note sui cicli.<br/>"
                        "<b>3. Pag. 6-7 — Registro 27 Fix PAL Rev A:</b> tutte le correzioni storiche B01..B12 implementate nei file <code>.S</code> (zero sorgenti <code>.c</code> di logica/PPU/audio/entita).<br/>"
                        "<b>4. Pag. 8+ — Listato Integrale 2 Colonne:</b> Colonna A = 6502 originale (<code>$8000-$FFFF</code>); Colonna B = listato integrale verificato da <code>nes_smb.inc</code> e <code>nes_*.S</code>.",
                        st_p1["td"],
                    )
                ]
            ],
            colWidths=[740],
            style=TableStyle(
                [
                    ("BACKGROUND", (0, 0), (-1, -1), C_CALLOUT_BG),
                    ("LINEBEFORE", (0, 0), (0, -1), 3, C_SECONDARY),
                    ("BOX", (0, 0), (-1, -1), 0.4, C_BORDER),
                    ("LEFTPADDING", (0, 0), (-1, -1), 7),
                    ("RIGHTPADDING", (0, 0), (-1, -1), 7),
                    ("TOPPADDING", (0, 0), (-1, -1), 4),
                    ("BOTTOMPADDING", (0, 0), (-1, -1), 4),
                ]
            ),
        )
    )
    story.append(PageBreak())

    # =======================================================================
    # PAGE 2: B01..B12 PRG-ROM ADDRESS TABLE -> PURE-ARM32 .S
    # =======================================================================
    story.append(Paragraph("1. Mappa Architetturale a 12 Blocchi: 6502 ($8000-$FFFF) vs Pure-ARM32 (.S)", st_codex["h1"]))
    story.append(
        Paragraph(
            "Copertura verificata 100%: ogni byte dei 32.768 B PRG-ROM ricade esattamente in uno dei blocchi B01..B12 senza buchi ne sovrapposizioni, "
            "ed ogni riga dei 14 file <code>.S</code> + <code>nes_smb.inc</code> e' tracciata al rispettivo blocco funzionale.",
            st_codex["body"],
        )
    )
    b_map_rows = [
        ["ID", "Indirizzi 6502", "Byte", "6502", "Routine e Sottoblocchi Originali NES", "Moduli Pure-ARM32 (.S / .inc) & Simboli Principali", ".S"],
    ]
    for spec in CODEX_BLOCK_SPECS:
        bid = spec["id"]
        n6502 = len(blocks_6502[bid])
        nsrc = sum((e - s + 1) for _fn, s, e in spec["slices"])
        b_map_rows.append(
            [
                bid,
                spec["addr"],
                f"{spec['bytes']:,}".replace(",", "."),
                str(n6502),
                spec["title"],
                spec["arm_summary"],
                str(nsrc),
            ]
        )
    b_map_rows.append(
        [
            "TOT",
            "$8000-$FFFF",
            "32.768",
            str(total_6502_lines),
            "12 Blocchi PRG-ROM (100.0% copertura)",
            "14 file .S + nes_smb.inc (100% Pure-ARM32, zero file .c di logica/PPU/audio/entita)",
            str(total_asm_lines),
        ]
    )
    story.append(styled_table(b_map_rows, [26, 68, 36, 34, 182, 358, 36], st_codex, hdr_color=C_PRIMARY, mono_cols={0, 1, 2, 3, 6}))
    story.append(Spacer(1, 6))
    story.append(
        Paragraph(
            f"Nota: i listati nella Sezione 5 includono inoltre i banner di tracciamento file/intervallo di riga (<code>{total_arm_rendered_lines:,}</code> righe formattate in Colonna B, wrappate entro i margini di pagina).".replace(",", "."),
            st_codex["caption"],
        )
    )
    story.append(PageBreak())

    # =======================================================================
    # PAGE 3: HIERARCHICAL B01..B12 BLOCK & CALL-TREE DIAGRAM + CONVENTIONS
    # =======================================================================
    story.append(Paragraph("2. Mappa Gerarchica a Blocchi & Call-Tree (B01..B12) — Diagramma Esecutivo", st_codex["h1"]))
    story.append(make_codex_b01_b12_diagram())
    story.append(Spacer(1, 6))

    conv_rows = [
        ["Convenzione / Area", "Allocazione Registri & Stack (AAPCS + VFP)", "Simboli .bss / .rodata & Budget Cicli PAL (50 Hz = 20M cicli @ 1 GHz)"],
        [
            "Registri Globali Loop",
            "r4 = &nes_ctx (488 B), r5 = &nes_ents (2.060 B) o fb, r6 = &nes_ppu (2.340 B), r7 = &nes_lvl (14.044 B)",
            "Callee-saved r4-r11 preservati su ogni chiamata; r0-r3 e r12 scratch; parametri >=5 su [sp, #0..].",
        ],
        [
            "Allineamento Stack",
            "SP % 8 == 0 garantito su ogni bl esterno (audio_note, hid_usage_held, timer_ticks, nes_blit_scaled_to_fb)",
            "Frame es.: nes_ppu_render_frame push {r4-r11,lr} (36 B) + sub sp,#108 = 144 B; nes_ppu_demo 56 B.",
        ],
        [
            "Hard-Float VFP (Audio)",
            "audio_note(r0=ch, s0=freq, r1=ms, r2=wave, r3=vol) con -mfpu=vfp -mfloat-abi=hard",
            "vcvt.f32.u32 s0,s1 (Pulse/Tri) o vldr s0,[r2] (nes_noise_freq_f32): zero stack spill, <30 cicli/nota.",
        ],
        [
            "Buffer Statici .bss",
            "nes_bss.S (.align 4): nes_bg_opaque 61.440 B, nes_fb 122.880 B, nes_x_idx 8.192 B, nes_x_frac/row_tmp 4.096 B",
            "nes_level_tmp 1.536 B, nes_ppu 2.340 B, nes_lvl 14.044 B, nes_ents 2.060 B, nes_ctx 488 B = 221.172 B totali.",
        ],
        [
            "Tabelle .rodata (.S)",
            "nes_data_chr.S (36.864 B: pal, 512 tile, cover 44x44, LUT 5/6->8) | nes_data_levels.S (6.571 B) | nes_data_music.S (13.056 B)",
            "LUT condivise in nes_player_asm.S / nes_game_asm.S / nes_ppu_ui_asm.S / nes_entities_*.S via PC-rel / ldr =sym.",
        ],
    ]
    story.append(styled_table(conv_rows, [110, 315, 315], st_codex, hdr_color=C_ACCENT))
    story.append(PageBreak())

    # =======================================================================
    # PAGES 4-5: DETAILED B01..B12 CALL-TREE, REGISTERS, MEMORY & CYCLES
    # =======================================================================
    story.append(Paragraph("3. Tabella Gerarchica Call-Tree, Simboli .S, Registri, .bss/.rodata & Cicli (B01..B12)", st_codex["h1"]))
    ct_rows = [
        ["Blk / 6502", "Routine 6502 & Indirizzi", "File .S & Label (.global / interne)", "Registri & .bss/.rodata", "Note Cicli / PAL 50 Hz / ABI"],
        [
            "B01\n$8000-$8230",
            "RESET $8000, InitMemory, NMI $8082, Pause $8182, Timers ($077F/#$11)",
            "nes_ppu_core_asm.S: nes_ppu_init\nnes_game_asm.S: nes_ppu_demo, nes_present_and_wait\nnes_bss.S, nes_smb.inc",
            "r4=&nes_ctx, r5=fb, r6=&nes_ppu, r7=&nes_lvl; r0-r3 init args.\n.bss: nes_ctx(488B), nes_ppu(2340B)",
            "Wait loop timer_ticks()-CTX_T0 >= 20.000 us (20M cicli @ 1 GHz). Pausa debounce 0x2B (43 fr).",
        ],
        [
            "B02\n$8231-$8750",
            "InitializeGame $8231, TitleScreenMode $8245, DemoEngine $836B, ScreenRoutines $858B, VictoryMode $889D",
            "nes_ppu_ui_asm.S: nes_draw_title_screen, nes_draw_black_screen\nnes_game_asm.S: nes_mode_title, nes_mode_interstitial, hud_update_cur, draw_black_and_hud, return_to_title_reload, advance_to_next_stage",
            "r4=&nes_ctx, r6=&nes_ppu, r7=&nes_lvl.\n.rodata: smb_title_ppu_data, s_demo_actions[21], s_demo_timings[22], str_thank_*/princess_*",
            "DemoTimer 432 fr (24*18 PAL). ScreenTimer 126 fr (7*18 PAL). OAM flush prima di WORLD X-Y (~5k cicli).",
        ],
        [
            "B03\n$8751-$8DF0",
            "VRAMBuffers $8751, ColorShimmer $8A00, PlayerColors $85D7, MetatileGfx",
            "nes_ppu_core_asm.S: nes_ppu_render_frame, nes_blit_scaled_to_fb, nes_rgb565_to_fb32, get_attr_pal, blend565\nnes_ppu_asm.S: nes_asm_draw_bg_tile_8x8/span, nes_udivmod/sdivmod, nes_memzero/memset8\nnes_ppu_ui_asm.S: nes_ascii_to_chr, nes_nt_puts(_screen), nes_hud_update, nes_ppu_set_area_palette",
            "r4-r11 frame locals (sp 144 B in render_frame); r0=ppu, r1=nes_fb.\n.bss: nes_fb(122880B), nes_bg_opaque(61440B), nes_x_idx/frac, nes_row_tmp.\n.rodata: smb_metatile_gfx, nes_lut_5to8/6to8",
            "Software PPU ~350k-450k cicli/frame; scaler bilineare usa LUT precalcolate nes_x_idx/frac (zero div per pixel).",
        ],
        [
            "B04\n$8DF1-$92F6",
            "OperMode $8DF1, JumpEngine $8E04, ReadJoypads $8E19, ScrollScreen $8F00, AreaCtrl",
            "nes_game_asm.S: nes_poll_inputs, compute_max_scroll_x, update_scroll_cam\nnes_player_asm.S: nes_stage_load, render_blit_wait_frame, enter_pre_stage_screen, stream_window_at_cam",
            "r4=&nes_ctx; [sp+16]=btn/edge in nes_ppu_demo; r0=stage_idx.\n.bss: CTX_PAD_OUT[4], CTX_CAM_X, CTX_MAX_SCROLL_X.\n.rodata: nes_stages_tbl",
            "Polling USB/BT HID + UART senza allocazioni. Stream finestra iniziale 34 col via stream_window_at_cam (<20k cicli).",
        ],
        [
            "B05\n$92F7-$9C5B",
            "AreaParser $92F7, BackScenery $92FA, ForeScenery $938A, TerrainList $93B1, Castle $9806, y==13 $95D6",
            "nes_level_asm.S: nes_level_decode_area, nes_level_stream_col, nes_level_is_solid, nes_level_is_bumpable, nes_level_set_tile, nes_halfway_col + put_mt, apply_terrain/scenery_col, draw_pipe, draw_reverse_l_pipe_at, draw_castle",
            "r0=&nes_lvl, r1=stage_idx/&nes_ppu, r2=col.\n.bss: nes_lvl(14044B: LVL_GRID/META 6656B ea), nes_level_tmp(1536B).\n.rodata: smb_castle_mt[55], smb_back/fore_scenery",
            "Decode area una tantum al carico stage (~40k cicli); stream_col aggiorna 13 metatile/colonna in ~800 cicli.",
        ],
        [
            "B06\n$9C5C-$AEDB",
            "WorldOffsets $9C5C, AreaAddrs, All 34 Area & Enemy Buffers, HalfwayPageData $91BD",
            "nes_data_levels.S: smb_world_ofs, smb_area_addrs, smb_area_00..33, smb_enemy_00..33, smb_all_areas, smb_all_enemies, smb_halfway_page, nes_stage_timers, nes_h1up_req",
            "Indirizzi .rodata (6.571 B) letti via ldr =smb_all_areas / ldr =smb_all_enemies + lsl #2.",
            "Accesso O(1) a 34 aree e 512 colonne max (world 8-1=388, 8-4=317) con offset uint16_t senza troncamenti.",
        ],
        [
            "B07\n$AEDC-$B9FF",
            "PlayerCtrlRoutine $AEDC, InitPlayerJump $B424, PAL Gravity/Swim $B4DC, MoveX $B440, Pipe $B1E5, Flagpole $B800",
            "nes_ppu_asm.S: nes_asm_player_apply_gravity, nes_asm_player_move_x\nnes_player_asm.S: nes_player_step, nes_player_pipe_slide, nes_player_vine_climb, nes_player_world_events, nes_player_camera_pose_hud, trigger_death_state\nnes_game_asm.S: nes_mode_flagpole, nes_mode_castle, nes_mode_death",
            "r0=&CTX_MARIO_Y / &CTX_VEL_X; r4=&nes_ctx, r5=&nes_ents, r6=&nes_ppu, r7=&nes_lvl.\n.rodata: s_pal_vy[5], s_pal_ghold[5], s_pal_gfall[5]",
            "Leaf ASM gravity & move_x (~35 cicli): add + cmp/movgt clamp 0x0500 (24.8 fx). Flagpole 5 fasce; ponte crolla 1 tile/3 fr.",
        ],
        [
            "B08\n$BA00-$C03F",
            "BlockObjCore $BA00, HeadBump $BB50, BrickBreak, MultiCoin $BD31, Hidden1Up $B2C2",
            "nes_player_asm.S: nes_player_move_and_collide\nnes_entities_spawn_asm.S: nes_entities_spawn_powerup, spawn_vine, spawn_fireball, spawn_brick_debris, spawn_npc, spawn_popup, on_block_bump",
            "r0=&nes_ents, r1=col, r2=row, r3=is_big, [sp+0]=is_1up.\n.bss: CTX_BUMP_*, CTX_COIN_BLOCK_TIMER(198f), LVL_MULTI_COIN_LEFT",
            "Multi-coin timer 198 fr PAL; 4 detriti mattoni (s_debris_vx/vy); power-up emerge 16 px BEHIND_BG.",
        ],
        [
            "B09\n$C040-$DA06",
            "EnemiesAndLoopsCore $C040, CastleMazeLoops $C071-$C132, EnemyParser $C274, FakeBowser $D736, HardMode $C1F9/$C312",
            "nes_entities_spawn_asm.S: nes_ent_add_sub, nes_entities_init_stage, spawn_pipe_piranhas, update_cannons\nnes_entities_update_asm.S: nes_entities_update, is_walking_type, nes_s_sin16, s_fake_types\nnes_player_asm.S: s_loop_world/page/ypos",
            "r5/r4=&nes_ents (2060B, 64 slot x 32B ENT_SIZEOF); ldrsh per home_x/pos_x/vel.\n.rodata: nes_s_sin16[16], s_loop_*[11]",
            "Loop 64 slot O(N) con early-exit ENT_ACTIVE==0 (~20k-60k cicli). Rewind 64 col su loop errati.",
        ],
        [
            "B10\n$DA07-$E54F",
            "BoundingBoxes $DA07, StompCombos $DE00, FireballCollision $E100",
            "nes_ppu_asm.S: nes_asm_aabb_overlap\nnes_entities_spawn_asm.S: nes_ent_award_combo, nes_ent_flip_kill, nes_entities_count_fireballs\nnes_entities_update_asm.S: mario_aabb_hit, is_enemy_collidable",
            "r0..r3=boxA, [sp+0..12]=boxB in aabb_overlap; r4=ent ptr.\n.bss: EMGR_STOMP_CHAIN.\n.rodata: s_combo_pts[11]",
            "AABB leaf pure-ARM32 in ~18 cicli (4 confronti senza branch costosi). Combo 11 gradi (step 10 -> 1-UP).",
        ],
        [
            "B11\n$E550-$F2D0",
            "PlayerGfxTbl $EE1E, EnemyGfx $E689, CoinPop $E689, Fireworks $ED0D, Peach $E7EC",
            "nes_ppu_asm.S: nes_asm_clear_oam\nnes_ppu_ui_asm.S: nes_emit_oam_ppu, emit_mario_row, nes_draw_mario_sprite, nes_draw_small_stand, s_small/big_gfx, s_med_grow\nnes_entities_render_asm.S: nes_entities_render, emit_oam, emit_2x2(_sym)\nnes_data_chr.S: nes_chr_tiles, nes_master_pal, nes_cover_44x44",
            "r6=&nes_ppu (PPU_OAM +2084), r5=&nes_ents.\n.rodata: nes_chr_tiles (32.768 B), nes_cover_44x44 (3.872 B), s_big_gfx[13][8]",
            "Firebar /16 con addlt #15 + asr #4 (troncamento C senza div, 3 cicli). Coin 8x16 (2 OAM, FLIP_V). 64 OAM max.",
        ],
        [
            "B12\n$F2D1-$FFFF",
            "SoundEngine $F2D1, PAL FreqRegLookupTbl $FF00-$FF65, Death $FB73, GameOver $FC46, Hurry $FC73, Vectors $FFFA",
            "nes_audio_asm.S: nes_audio_configure, nes_sfx_trigger, nes_sfx_tick, nes_audio_silence_bgm, nes_gate_ms, nes_play_music_step, nes_bgm_tick\nnes_data_music.S: smb_mus_*, smb_sfx_*, s_sfx_*, nes_sfx_table, nes_noise_freq_f32",
            "r0=ch, s0=float freq (VFP), r1=ms, r2=wave, r3=vol; r4=&sfx[3]/step.\n.bss: CTX_SFX[3](24B), CTX_MUSIC_STEP/TIMER.\n.rodata: 13.056 B",
            "Tick 50 Hz (20 ms, gate 19/20 ms). Ch 0..2 SFX, Ch 3..6 BGM. Zero divisioni, VFP vcvt/vldr diretto.",
        ],
    ]
    story.append(styled_table(ct_rows, [56, 134, 210, 178, 162], st_codex, hdr_color=C_PRIMARY, mono_cols={0}))
    story.append(PageBreak())

    # =======================================================================
    # PAGES 6-7: COMPLETE 27-FIX PAL REV A PARITY LOG (100% PURE-ARM32 .S)
    # =======================================================================
    story.append(Paragraph("4. Registro Completo Discrepanze & Correzioni 1:1 PAL Rev A (Pure-ARM32 .S)", st_codex["h1"]))
    fix_rows = [
        ["Blk", "Indirizzo / Routine", "Comportamento Originale PAL Rev A", "Discrepanza Storica", "Fix Implementato nei Moduli Pure-ARM32 (.S)"],
        ["B01", "$8000-$8230\nNMI / FramePacing", "PAL Rev A a 50 Hz (20.000 us); IntervalTimerControl $077F ricarica #$11 (18 fr).", "Main loop a 60 Hz (16.667 us) con GameTimer 24 fr fisso.", "nes_smb.inc (NES_PAL_FRAME_US=20000), nes_game_asm.S (nes_present_and_wait, CTX_INTERVAL_TIMER 17->0, CTX_GAME_TIMER_TICKS 20)."],
        ["B01", "$8182-$81C5\nPauseRoutine", "Debounce #$2B ($0777) + PauseSoundQueue ($FA) a 4 note.", "Nessun debounce; attivava SFX_COIN in pausa.", "nes_game_asm.S (CTX_PAUSE_DEBOUNCE=0x2B, 43 fr) + nes_data_music.S (s_sfx_pause) via nes_sfx_trigger."],
        ["B02", "$825C-$838A\nTitle / DemoEngine", "DemoTimer ($07A2=#$18 -> 432 fr PAL) avvia attract demo 1-1 ($8340/$8355).", "Title Screen statico senza Attract Demo.", "nes_game_asm.S (nes_mode_title, s_demo_actions[21], s_demo_timings[22]) e nes_player_asm.S con audio BGM silenziato."],
        ["B02", "$826C-$849E\nVictory / HardMode", "8-4 stampa dialogo sequenziale + Luigi + PUSH BUTTON B; attiva Primary/SecondaryHardMode.", "Testo in blocco unico senza variante Luigi o World Select B.", "nes_game_asm.S (nes_mode_castle: str_thank_luigi/mario, str_push_b, CTX_PRIMARY_HARD_MODE, CTX_WORLD_SEL + B+Start)."],
        ["B02", "$88A5\nScreenTimer", "ScreenTimer ($07A0=#$07) attende 7*18 = 126 fr PAL su World X-Y / Time Up.", "Attese arbitrarie 140/100/240 fr a 60 Hz.", "nes_game_asm.S (nes_mode_interstitial): attese allineate a 126 fr PAL (Game Over = 200 fr, Start-skippable)."],
        ["B03", "$85D7-$85E2\nPlayerColors", "Luigi = {0x30, 0x27, 0x19}; Fire Mario/Luigi = {0x37, 0x27, 0x16}.", "Usava 0x1A per Luigi e 0x30 per tuta Fire.", "nes_ppu_ui_asm.S (nes_ppu_set_area_palette / nes_draw_black_screen): byte esatti ROM 0x19 e 0x37."],
        ["B04", "$96F2 / $87F2\nWarpZoneControl", "World 1 -> 4-3-2, 4-2 Underground -> 5, 4-2 Vine Overworld -> 8-7-6.", "4-2 disegnava sempre '8 7 6' anche sottoterra.", "nes_player_asm.S (nes_player_world_events: str_warp_welcome/432/876/5) distingue area_type e mondo."],
        ["B05", "$9806 / $97CF\nCastleObject", "Matrice 11x5 ($97CF): 0x20 castello alto 11 righe, 0x26 piccolo 5 righe.", "Ignorava tall_top_row disegnando sempre 5 righe.", "nes_data_levels.S (smb_castle_mt[55]) + nes_level_asm.S (draw_castle) con gestione tall_top_row."],
        ["B05", "$95D6 / $972B\nAreaParser y==13", "Comandi 0x48=Cheep frenzy, 0x49=Bullet frenzy, 0x4A=Stop, 0x4B=Loop.", "Comandi 0x48..0x4B ignorati nel parser.", "nes_level_asm.S (nes_level_decode_area) popola LVL_FRENZY_COLS/TYPES e LVL_LOOP_COLS in nes_lvl."],
        ["B06", "$A537..$A88E\nBuffer Width 8-1/8-4", "8-1 raggiunge col 388 e 8-4 col 317 (> 256 colonne).", "NES_LEVEL_MAX_COLS=256 e array col uint8_t troncavano i finali.", "nes_smb.inc (NES_LEVEL_MAX_COLS=512, LVL_GRID/META 6656 B) + nes_level_asm.S con indici 16-bit."],
        ["B06", "$91BD-$91CC\nHalfwayPageData", "Tabella nibble-packed 16 byte per World/Stage (World 8 & X-4 = 0).", "Usava meta' livello width_cols/2 anche per World 8.", "nes_data_levels.S (smb_halfway_page[16]) + nes_level_asm.S (nes_halfway_col)."],
        ["B07", "$B424-$B43F\nPAL Jump & Gravity", "5 fasce |vel_x|, init vy -0x04CC/-0x0600, hold 0x30..0x38, fall 0xA8..0xD0, clamp 0x0500.", "Usava 3 fasce NTSC con clamp 0x0480 (salti piu bassi).", "nes_player_asm.S (s_pal_vy, s_pal_ghold, s_pal_gfall) + nes_ppu_asm.S (nes_asm_player_apply_gravity clamp 0x0500)."],
        ["B07", "$B4DC-$B4FB\nPlayerSwim", "2 fasce nuoto PAL: -0x0180 (0x0D/0x0A) e -0x0100 (0x04/0x09) vicino superficie.", "Singola fascia -0x0180 senza distinzione superficie.", "nes_player_asm.S (nes_player_step) applica entrambe le fasce PAL in base a pos_y < 52 px."],
        ["B07", "$B440-$B449\nPlayerMoveX", "Max run +/-0x0300, walk +/-0x01C0, acqua +/-0x0130/0x00E0, snap <0x00D0, 10-fr B hold.", "Cap 0x0290/0x0190 e nessun grace timer B.", "nes_ppu_asm.S (nes_asm_player_move_x) + nes_player_asm.S (CTX_RUN_HOLD_TIMER = 10 fr)."],
        ["B07", "$B1E5-$B212\nPipeEnterAnimation", "Scorrimento fluido (+1 px/f o +0.5 px/f) dietro il tubo per ~32 frame.", "Warp istantaneo in 1 frame senza animazione.", "nes_player_asm.S (nes_player_pipe_slide, CTX_PIPE_ANIM_TIMER) + nes_ppu_ui_asm.S (NES_OAM_BEHIND_BG)."],
        ["B08", "$BD31-$BD45\nCoinBlockTimer", "Blocco multi-moneta usa timer 11*18 = 198 fr PAL prima di diventare usato.", "Conteggio fisso 10 colpi indipendente dal tempo.", "nes_player_asm.S (nes_player_move_and_collide, CTX_COIN_BLOCK_TIMER = 198 fr PAL)."],
        ["B08", "$B2C2 / $B30D\nHidden1UpFlag", "1-UP nascosto presente in -1 solo a inizio gioco o se stage_coins >= $B2C2.", "1-UP nascosto attivo in ogni livello -1.", "nes_game_asm.S (s_h1up_req) + nes_data_levels.S (nes_h1up_req {21,35,22,27,23,24,35,99}) + nes_player_asm.S."],
        ["B09", "$C071-$C132\nCastleMazeLoops", "Tabella 11 entry ($C071/$C07C/$C087), contatore 3-step 7-4, rewind 64 col.", "Colonne hardcoded con rewind 32 col.", "nes_player_asm.S (s_loop_world, s_loop_page, s_loop_ypos, CTX_CASTLE_LOOP_OK/CHECKS, rewind 64 col)."],
        ["B09", "$D736 / $C312\nFakeBowser / Hard", "PrimaryHardMode scambia Goomba->Buzzy & accelera; FakeBowser decoys 1-7; martelli W6+.", "Nessun swap/speedup HardMode ne FakeBowser morph.", "nes_entities_spawn_asm.S (EMGR_HARD_MODE/BOWSER_WORLD) + nes_entities_update_asm.S (s_fake_types, martelli >=6)."],
        ["B09", "$C274 / $D9B5\nFrenzy / Firebars", "EnemyData 0x15/0x17/0x34/0x35, Frenzy $48..$4A, Firebar 6/12 sfere, Spring -0x0900.", "Frenzy ignorato; Firebar max 5/6; Spring fisso -0x0580.", "nes_entities_spawn_asm.S + nes_entities_update_asm.S + nes_entities_render_asm.S (firebar /16 C-truncating)."],
        ["B10-11", "$EE1E / $E7EC\nPlayerGfx & Peach", "Big Mario ha Swim 1..3 & Fire Throw (+58); fine 8-4 mostra Princess Peach ($E7EC).", "s_big_gfx privo di Swim/Fire Throw; 8-4 mostrava Toad.", "nes_ppu_ui_asm.S (s_big_gfx[13][8], CTX_FIRE_THROW_TIMER) + nes_entities_render_asm.S (Peach 7D/7C D1/8C D3/D2)."],
        ["B12", "$F2D1-$FFFF\nSoundEngine PAL", "Musica e SFX girano nativamente a 50 Hz (1.0x durate, 20 ms/frame).", "Precedente script 1.2x con gate 15/16 ms.", "nes_data_music.S (1.0x da smb.nes PAL Rev A) + nes_audio_asm.S (NES_PAL_TICK_MS=20, nes_gate_ms 19/20 ms)."],
        ["B02/07", "$8567 / $88A5\nOAM Flush Clear", "Sprite RAM $0200 azzerata prima di disegnare WORLD X-Y.", "Sprite bandiera/NPC restavano visibili su schermo nero.", "nes_game_asm.S (nes_mode_flagpole/castle) chiama nes_asm_clear_oam + render immediato su transizione stato 6/0."],
        ["B11", "$E689-$E6C4\nENT_COIN_POP 8x16", "Moneta popup usa 2 tile OAM impilati 8x16 (meta' inferiore FLIP_V).", "Emesso solo il mezzo tile superiore 8x8.", "nes_entities_render_asm.S (emit_oam con s_pop_l e NES_OAM_FLIP_V su sy+8)."],
        ["B11", "$ED0D-$ED67\nFireworks 2x2", "Esplosione 2x2 specchiata 0x68 -> 0x67 -> 0x66 (palette 2).", "Renderizzati tile errati 0x64/0x65.", "nes_game_asm.S (nes_mode_flagpole, s_fw_tiles, s_fw_pos) + nes_ppu_ui_asm.S (nes_emit_oam_ppu)."],
        ["B12", "$F493\nEntity SFX Map", "Stomp/kick/1-UP separati dal tintinnio moneta (SFX_COIN=1).", "NES_SFX_STOMP=1 collideva con SFX_COIN=1.", "nes_player_asm.S (s_sfx_map) mappa NES_SFX_* -> SFX_* prima di chiamare nes_sfx_trigger in nes_audio_asm.S."],
        ["B12", "$F896-$FFA2\nAPU 4-Ch PAL Mix", "Bilanciamento 4 canali: P2 25% (74), P1 50% (66), Tri (128), Noise (46..64).", "Basso e armonia coperti dal canale lead.", "nes_audio_asm.S (nes_audio_configure, nes_play_music_step) + nes_data_music.S (nes_noise_freq_f32/gt/vol, VFP s0)."],
    ]
    story.append(styled_table(fix_rows, [36, 92, 198, 174, 240], st_codex, hdr_color=C_SECONDARY, mono_cols={0}))
    story.append(PageBreak())

    # =======================================================================
    # PAGES 8+: FULL 2-COLUMN LISTINGS (B01..B12: 6502 ASM vs PURE-ARM32 .S)
    # =======================================================================
    for spec in CODEX_BLOCK_SPECS:
        bid = spec["id"]
        lines_a = _wrap_mono_lines(blocks_6502[bid], max_cols=102, cont_indent="    ")
        lines_b = blocks_arm32[bid]
        a_tot = len(lines_a)
        b_tot = len(lines_b)
        max_lines = max(a_tot, b_tot)
        idx = 0
        first = True
        while idx < max_lines:
            per_page = 70 if first else 72
            chunk_a = lines_a[idx : idx + per_page]
            chunk_b = lines_b[idx : idx + per_page]
            a_start = idx + 1
            a_end = min(idx + per_page, a_tot)
            b_start = idx + 1
            b_end = min(idx + per_page, b_tot)
            story.append(
                CodexCodePageFlowable(
                    block_id=bid,
                    addr=spec["addr"],
                    byte_count=spec["bytes"],
                    title=spec["title"],
                    arm_summary=spec["arm_summary"],
                    is_first=first,
                    col_a_lines=chunk_a,
                    a_start=a_start,
                    a_end=a_end,
                    a_total=a_tot,
                    col_b_lines=chunk_b,
                    b_start=b_start,
                    b_end=b_end,
                    b_total=b_tot,
                )
            )
            story.append(PageBreak())
            idx += per_page
            first = False

    # Remove trailing PageBreak so we don't emit a blank last page
    if story and isinstance(story[-1], PageBreak):
        story.pop()

    doc.build(story, canvasmaker=CodexCanvas)


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate pure-ARM32 NES/SMB1 PDF documentation.")
    parser.add_argument("--manual", action="store_true", help="Generate docs/nes-arm32-manual.pdf")
    parser.add_argument("--codex", action="store_true", help="Generate docs/smb1-6502-vs-arm32-codex.pdf")
    args = parser.parse_args()

    if not args.manual and not args.codex:
        parser.print_help()
        return 1

    if args.manual:
        DOCS_DIR.mkdir(parents=True, exist_ok=True)
        build_manual(MANUAL_OUT)
        print(f"Generated {MANUAL_OUT}")

    if args.codex:
        DOCS_DIR.mkdir(parents=True, exist_ok=True)
        build_codex(CODEX_OUT)
        print(f"Generated {CODEX_OUT}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
