#!/usr/bin/env python3
"""Generates original 64x88 box-cover artwork for NES and SNES ROMs,
converted to authentic NES (2C02 16-color + Bayer) and SNES (BGR555 32-color + Bayer) equivalents.

Usage:
  python3 core/scripts/mkromcovers.py --out build/romcovers [--preview build/romcovers/sheet.png]
"""
import argparse
import math
import os
from PIL import Image, ImageDraw, ImageFont, ImageOps

S = 4
BW, BH = 64, 88
W, H = BW * S, BH * S
FONT_PATH = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"

# Authentic NES 2C02 PPU Master Palette (RGB)
NES_2C02 = [
    (84, 84, 84), (0, 30, 116), (8, 16, 144), (48, 0, 136), (68, 0, 100), (92, 0, 48), (84, 4, 0), (60, 24, 0),
    (32, 42, 0), (8, 58, 0), (0, 64, 0), (0, 60, 0), (0, 50, 60), (0, 0, 0),
    (152, 150, 152), (8, 76, 196), (48, 50, 236), (92, 30, 228), (136, 20, 176), (160, 20, 100), (152, 34, 32), (120, 60, 0),
    (84, 90, 0), (40, 114, 0), (8, 124, 0), (0, 118, 40), (0, 102, 120),
    (236, 238, 236), (76, 154, 236), (120, 124, 236), (176, 98, 236), (228, 84, 236), (236, 88, 180), (236, 106, 100), (212, 136, 32),
    (160, 170, 0), (116, 196, 0), (76, 208, 32), (56, 204, 108), (56, 180, 204), (60, 60, 60),
    (168, 204, 236), (188, 188, 236), (212, 178, 236), (236, 174, 236), (236, 174, 212), (236, 180, 176), (228, 196, 144),
    (204, 210, 120), (180, 222, 120), (168, 226, 144), (152, 226, 180), (160, 214, 228), (160, 162, 160),
]

BAYER4 = [
    [0, 8, 2, 10],
    [12, 4, 14, 6],
    [3, 11, 1, 9],
    [15, 7, 13, 5],
]


def rgb(c):
    return (c >> 16 & 255, c >> 8 & 255, c & 255)


def rgba(c, a=255):
    return rgb(c) + (a,)


def pt(x, y):
    return (x * S, y * S)


def bx(x, y, w, h):
    return (x * S, y * S, (x + w) * S, (y + h) * S)


def pts(lst):
    return [(x * S, y * S) for x, y in lst]


def dist2(c1, c2):
    dr, dg, db = c1[0] - c2[0], c1[1] - c2[1], c1[2] - c2[2]
    return 2 * dr * dr + 4 * dg * dg + 3 * db * db


def nearest_color(c, palette):
    return min(palette, key=lambda p: dist2(c, p))


def snap_bgr555(c):
    return ((c[0] >> 3) << 3, (c[1] >> 3) << 3, (c[2] >> 3) << 3)


def make_sky(w, h, top, bot):
    m = Image.linear_gradient("L").resize((w * S, h * S))
    return Image.composite(
        Image.new("RGB", (w * S, h * S), rgb(bot)),
        Image.new("RGB", (w * S, h * S), rgb(top)),
        m,
    ).convert("RGBA")


def add_glow(im, cx, cy, r, col, a=0.7):
    g = ImageOps.invert(Image.radial_gradient("L")).resize((int(2 * r * S), int(2 * r * S)))
    g = g.point(lambda v: int(v * a))
    lay = Image.new("RGBA", im.size, (0, 0, 0, 0))
    lay.paste(Image.new("RGBA", g.size, rgba(col)), (int((cx - r) * S), int((cy - r) * S)), g)
    im.alpha_composite(lay)


def draw_star(d, cx, cy, r_out, r_in, fill, outline=None, points=5, rot=-math.pi / 2):
    p = []
    for i in range(points * 2):
        r = r_out if i % 2 == 0 else r_in
        ang = rot + i * math.pi / points
        p.append(((cx + r * math.cos(ang)) * S, (cy + r * math.sin(ang)) * S))
    d.polygon(p, fill=fill, outline=outline)


def fit_text(d, text, max_w, start_sz, min_sz=4.2):
    sz = start_sz
    while sz > min_sz:
        f = ImageFont.truetype(FONT_PATH, int(sz * S))
        if d.textlength(text, font=f) <= max_w * S:
            return f
        sz -= 0.4
    return ImageFont.truetype(FONT_PATH, int(min_sz * S))


def wrap_two_lines(d, title, max_w, sz):
    f = ImageFont.truetype(FONT_PATH, int(sz * S))
    if d.textlength(title, font=f) <= max_w * S:
        return [title], f
    words = title.split()
    if len(words) >= 2:
        best = None
        for i in range(1, len(words)):
            l1, l2 = " ".join(words[:i]), " ".join(words[i:])
            w = max(d.textlength(l1, font=f), d.textlength(l2, font=f))
            if best is None or w < best[0]:
                best = (w, l1, l2)
        if best and best[0] <= max_w * S:
            return [best[1], best[2]], f
        # shrink font for 2 lines
        f2 = fit_text(d, best[1] if len(best[1]) > len(best[2]) else best[2], max_w, sz - 0.5, 4.0)
        return [best[1], best[2]], f2
    return [title], fit_text(d, title, max_w, sz, 4.0)


# ------------------------------------------------------------------ NES / SNES Box Frames & Quantizers

def frame_nes(art_im, top_title, sub_title=None, box_col=0x0E1018, badge_col=0xC81E28):
    # Artwork window: x=3..61 (58), y=21..74 (53)
    im = Image.new("RGBA", (W, H), rgba(box_col))
    im.paste(art_im, (3 * S, 21 * S))
    d = ImageDraw.Draw(im)
    d.rectangle(bx(3, 21, 58, 53), outline=rgba(0xC8D0E0, 190), width=S)

    if sub_title:
        f_sub = fit_text(d, sub_title, 56, 5.2, 3.8)
        f_main = fit_text(d, top_title, 56, 7.2, 4.2)
        d.text((BW * S / 2 + S, 5.5 * S + S), sub_title, font=f_sub, fill=rgba(0x000000), anchor="mm")
        d.text((BW * S / 2, 5.5 * S), sub_title, font=f_sub, fill=rgba(0xFFD840), anchor="mm")
        d.text((BW * S / 2 + S, 13.5 * S + S), top_title, font=f_main, fill=rgba(0x000000), anchor="mm")
        d.text((BW * S / 2, 13.5 * S), top_title, font=f_main, fill=rgba(0xFFFFFF), anchor="mm")
    else:
        lines, f = wrap_two_lines(d, top_title, 56, 6.8)
        if len(lines) == 1:
            d.text((BW * S / 2 + S, 10.5 * S + S), lines[0], font=f, fill=rgba(0x000000), anchor="mm")
            d.text((BW * S / 2, 10.5 * S), lines[0], font=f, fill=rgba(0xFFFFFF), anchor="mm")
        else:
            d.text((BW * S / 2 + S, 6.2 * S + S), lines[0], font=f, fill=rgba(0x000000), anchor="mm")
            d.text((BW * S / 2, 6.2 * S), lines[0], font=f, fill=rgba(0xFFD840), anchor="mm")
            d.text((BW * S / 2 + S, 14.0 * S + S), lines[1], font=f, fill=rgba(0x000000), anchor="mm")
            d.text((BW * S / 2, 14.0 * S), lines[1], font=f, fill=rgba(0xFFFFFF), anchor="mm")

    for sy in (77, 80, 83):
        d.rectangle(bx(24, sy, 37, 1.2), fill=rgba(0x484E60))
    f_nes = ImageFont.truetype(FONT_PATH, int(5.4 * S))
    d.rounded_rectangle(bx(3, 76.5, 17, 8.5), radius=1.2 * S, fill=rgba(badge_col))
    d.text((11.5 * S, 80.8 * S), "NES", font=f_nes, fill=rgba(0xFFFFFF), anchor="mm")
    d.rounded_rectangle((0, 0, W - 1, H - 1), 2 * S, outline=rgba(0xFFFFFF, 45), width=S)
    return quantize_nes(im)


def frame_snes(art_im, title, sub_title=None):
    # SNES PAL/JP light box, dark top band with 4 ABXY dots, art window x=3..61 (58), y=14..69 (55)
    im = Image.new("RGBA", (W, H), rgba(0xDCDCD4))
    d = ImageDraw.Draw(im)
    d.rectangle(bx(0, 0, BW, 11), fill=rgba(0x3C3E4A))
    f_snes = ImageFont.truetype(FONT_PATH, int(5.2 * S))
    d.text((3 * S, 5.5 * S), "SNES", font=f_snes, fill=rgba(0xF0F0F4), anchor="lm")
    for i, col in enumerate([0xDC2828, 0xF0C828, 0x28AA46, 0x3250D2]):
        d.ellipse(bx(36 + i * 6.5, 3.2, 4.4, 4.4), fill=rgba(col))

    im.paste(art_im, (3 * S, 14 * S))
    d = ImageDraw.Draw(im)
    d.rectangle(bx(3, 14, 58, 55), outline=rgba(0x505464), width=S)

    # Bottom title band
    if sub_title:
        f_sub = fit_text(d, sub_title, 58, 4.8, 3.6)
        f_main = fit_text(d, title, 58, 6.2, 4.0)
        d.text((BW * S / 2, 74.0 * S), sub_title, font=f_sub, fill=rgba(0x505060), anchor="mm")
        d.text((BW * S / 2, 81.2 * S), title, font=f_main, fill=rgba(0x181A24), anchor="mm")
    else:
        lines, f = wrap_two_lines(d, title, 58, 6.0)
        if len(lines) == 1:
            d.text((BW * S / 2, 78.2 * S), lines[0], font=f, fill=rgba(0x181A24), anchor="mm")
        else:
            d.text((BW * S / 2, 74.2 * S), lines[0], font=f, fill=rgba(0x181A24), anchor="mm")
            d.text((BW * S / 2, 81.6 * S), lines[1], font=f, fill=rgba(0x181A24), anchor="mm")

    d.rounded_rectangle((0, 0, W - 1, H - 1), 2 * S, outline=rgba(0x181A24, 90), width=S)
    return quantize_snes(im)


def quantize_nes(hd_im):
    small = hd_im.convert("RGB").resize((BW, BH), Image.LANCZOS)
    src_px = small.load()
    art_crop = small.crop((3, 21, 61, 74))
    q = art_crop.quantize(colors=24, method=Image.Quantize.MEDIANCUT)
    raw_pal = q.getpalette()[: 24 * 3]
    sub_pal = []
    for i in range(0, len(raw_pal), 3):
        nc = nearest_color((raw_pal[i], raw_pal[i + 1], raw_pal[i + 2]), NES_2C02)
        if nc not in sub_pal:
            sub_pal.append(nc)
    sub_pal = sub_pal[:14]
    for ess in [(0, 0, 0), (236, 238, 236)]:
        if ess not in sub_pal:
            sub_pal.append(ess)

    out = Image.new("RGB", (BW, BH))
    dst_px = out.load()
    for y in range(BH):
        for x in range(BW):
            r, g, b = src_px[x, y]
            if 3 <= x < 61 and 21 <= y < 74:
                t = (BAYER4[y & 3][x & 3] / 16.0) - 0.5
                cand = (
                    max(0, min(255, int(r + t * 14))),
                    max(0, min(255, int(g + t * 14))),
                    max(0, min(255, int(b + t * 14))),
                )
                dst_px[x, y] = nearest_color(cand, sub_pal)
            else:
                dst_px[x, y] = nearest_color((r, g, b), NES_2C02)
    return out


def quantize_snes(hd_im):
    small = hd_im.convert("RGB").resize((BW, BH), Image.LANCZOS)
    src_px = small.load()
    art_crop = small.crop((3, 14, 61, 69))
    q = art_crop.quantize(colors=40, method=Image.Quantize.MEDIANCUT)
    raw_pal = q.getpalette()[: 40 * 3]
    sub_pal = []
    for i in range(0, len(raw_pal), 3):
        nc = snap_bgr555((raw_pal[i], raw_pal[i + 1], raw_pal[i + 2]))
        if nc not in sub_pal:
            sub_pal.append(nc)
    sub_pal = sub_pal[:32]
    for ess in [(0, 0, 0), (248, 248, 248)]:
        if ess not in sub_pal:
            sub_pal.append(ess)

    out = Image.new("RGB", (BW, BH))
    dst_px = out.load()
    for y in range(BH):
        for x in range(BW):
            r, g, b = src_px[x, y]
            if 3 <= x < 61 and 14 <= y < 69:
                t = (BAYER4[y & 3][x & 3] / 16.0) - 0.5
                cand = (
                    max(0, min(255, int(r + t * 8))),
                    max(0, min(255, int(g + t * 8))),
                    max(0, min(255, int(b + t * 8))),
                )
                dst_px[x, y] = nearest_color(cand, sub_pal)
            else:
                dst_px[x, y] = snap_bgr555((r, g, b))
    return out


# ------------------------------------------------------------------ NES Artworks (58 x 53)

def art_smb(patched=False):
    aw, ah = 58, 53
    im = make_sky(aw, ah, 0x1E56C8, 0x74C8FF)
    add_glow(im, 30, 22, 26, 0xFFE880, 0.65)
    d = ImageDraw.Draw(im)
    for cx, cy, r in [(10, 12, 5), (15, 10, 6), (20, 12, 4.5), (44, 9, 4.5), (49, 8, 5.5), (53, 10, 4)]:
        d.ellipse(bx(cx - r, cy - r * 0.7, r * 2, r * 1.4), fill=rgba(0xFFFFFF, 235))
    d.ellipse(bx(-6, 30, 32, 26), fill=rgba(0x289838))
    d.ellipse(bx(28, 34, 34, 24), fill=rgba(0x208430))
    d.rectangle(bx(0, 43, aw, 10), fill=rgba(0xB84420))
    d.rectangle(bx(0, 43, aw, 1.5), fill=rgba(0xE87848))
    for row in range(2):
        ry = 43 + row * 5
        d.line([pt(0, ry + 5), pt(aw, ry + 5)], fill=rgba(0x581808), width=S)
        off = 0 if row % 2 == 0 else 5
        for x in range(-off, aw, 10):
            d.line([pt(x + 10, ry), pt(x + 10, ry + 5)], fill=rgba(0x581808), width=S)
    # Pipe
    d.rectangle(bx(43, 32, 11, 11), fill=rgba(0x189828), outline=rgba(0x0A3810), width=S)
    d.rectangle(bx(44.5, 32, 2.5, 11), fill=rgba(0x68E858))
    d.rounded_rectangle(bx(42, 27, 13, 5.5), radius=S, fill=rgba(0x24B034), outline=rgba(0x0A3810), width=S)
    # Coin + ? block
    d.ellipse(bx(33, 3.5, 5.5, 7.5), fill=rgba(0xFFD830), outline=rgba(0x905000), width=S)
    d.rounded_rectangle(bx(30, 12.5, 11.5, 11.5), radius=1.2 * S, fill=rgba(0xF8A818), outline=rgba(0x683000), width=S)
    qf = ImageFont.truetype(FONT_PATH, int(8.5 * S))
    d.text(pt(35.7, 18.4), "?", font=qf, fill=rgba(0xFFF8D0), anchor="mm")
    # Goomba
    d.chord(bx(45.5, 35.5, 9, 8), 180, 360, fill=rgba(0x984818), outline=rgba(0x381404), width=S)
    d.rounded_rectangle(bx(47.8, 40.5, 4.4, 3), radius=S, fill=rgba(0xF0C898))
    d.rectangle(bx(48.2, 38.1, 1.2, 1.8), fill=rgba(0xFFFFFF))
    d.rectangle(bx(50.6, 38.1, 1.2, 1.8), fill=rgba(0xFFFFFF))
    # Hero
    mx, my = 15, 22
    d.line([pt(mx + 8, my + 7), pt(mx + 13, my + 1)], fill=rgba(0xD82020), width=int(3.2 * S))
    d.ellipse(bx(mx + 11.5, my - 1, 3.8, 3.8), fill=rgba(0xFFCCA0))
    d.line([pt(mx + 4, my + 13), pt(mx + 1, my + 17)], fill=rgba(0x1E48C8), width=int(3.2 * S))
    d.line([pt(mx + 7, my + 13), pt(mx + 11, my + 16)], fill=rgba(0x1E48C8), width=int(3.2 * S))
    d.rounded_rectangle(bx(mx + 2, my + 6.5, 8, 7.5), radius=2 * S, fill=rgba(0xD82020))
    d.rounded_rectangle(bx(mx + 2.5, my + 9, 7, 5.5), radius=1.5 * S, fill=rgba(0x1E48C8))
    d.ellipse(bx(mx + 2.2, my + 1, 7.2, 6.8), fill=rgba(0xFFCCA0))
    d.chord(bx(mx + 1.5, my - 0.5, 8.2, 6.0), 180, 360, fill=rgba(0xE82020))
    d.rectangle(bx(mx + 6.5, my + 1.8, 4.5, 1.3), fill=rgba(0xB81414))
    d.ellipse(bx(mx + 4.4, my + 0.2, 2.6, 2.2), fill=rgba(0xFFFFFF))
    if patched:
        draw_star(d, 9, 9, 5.5, 2.4, rgba(0xFFE030), outline=rgba(0x683000))
    return im


def art_smb3():
    aw, ah = 58, 53
    im = make_sky(aw, ah, 0xF8D020, 0xFFE860)
    add_glow(im, 29, 26, 26, 0xFFFFFF, 0.55)
    d = ImageDraw.Draw(im)
    # Iconic black ground strip + floating blocks
    d.rectangle(bx(0, 47, aw, 6), fill=rgba(0x282018))
    # Raccoon Mario flying with red cape/tail & ears
    mx, my = 22, 16
    # Striped tail
    d.ellipse(bx(mx - 8, my + 12, 11, 5), fill=rgba(0xB85818), outline=rgba(0x401800), width=S)
    d.rectangle(bx(mx - 5, my + 12.5, 2.5, 4), fill=rgba(0xF8C888))
    # Flying body
    d.line([pt(mx + 12, my + 7), pt(mx + 19, my + 3)], fill=rgba(0xD82020), width=int(3.2 * S))
    d.ellipse(bx(mx + 17.5, my + 1, 3.8, 3.8), fill=rgba(0xFFCCA0))
    d.rounded_rectangle(bx(mx + 2, my + 7, 11, 8), radius=2 * S, fill=rgba(0xD82020))
    d.rounded_rectangle(bx(mx + 1, my + 10, 9, 6), radius=2 * S, fill=rgba(0x1E48C8))
    # Head + raccoon ears + red cap
    d.polygon(pts([(mx + 4, my + 2), (mx + 2, my - 3), (mx + 6.5, my + 0.5)]), fill=rgba(0xB85818))
    d.polygon(pts([(mx + 9, my + 2), (mx + 10.5, my - 3), (mx + 11.5, my + 1.5)]), fill=rgba(0xB85818))
    d.ellipse(bx(mx + 4, my + 1.5, 8.5, 7.5), fill=rgba(0xFFCCA0))
    d.chord(bx(mx + 3.5, my + 0.5, 9, 6), 180, 360, fill=rgba(0xE82020))
    d.ellipse(bx(mx + 8.5, my + 4.8, 3.5, 1.5), fill=rgba(0x381808))
    # Big "3" badge
    f3 = ImageFont.truetype(FONT_PATH, int(16 * S))
    d.text(pt(46, 35), "3", font=f3, fill=rgba(0x000000), anchor="mm")
    d.text(pt(45, 34), "3", font=f3, fill=rgba(0xE82020), anchor="mm")
    return im


def art_z1():
    aw, ah = 58, 53
    im = make_sky(aw, ah, 0x181208, 0x584010)
    add_glow(im, 29, 26, 28, 0xFFE040, 0.75)
    d = ImageDraw.Draw(im)
    # Ornate dark shield
    d.polygon(pts([(13, 8), (45, 8), (45, 31), (29, 46), (13, 31)]), fill=rgba(0x282218), outline=rgba(0xF8D030), width=int(1.5 * S))
    # Sword behind Triforce
    d.rectangle(bx(27.5, 10, 3, 31), fill=rgba(0xD8E8F8))
    d.rectangle(bx(23, 16, 12, 2.5), fill=rgba(0xF8C820))
    # Golden Triforce
    d.polygon(pts([(29, 13), (22, 24), (36, 24)]), fill=rgba(0xFFE030), outline=rgba(0x986000), width=S)
    d.polygon(pts([(22, 24), (15, 35), (29, 35)]), fill=rgba(0xFFE030), outline=rgba(0x986000), width=S)
    d.polygon(pts([(36, 24), (29, 35), (43, 35)]), fill=rgba(0xFFE030), outline=rgba(0x986000), width=S)
    return im


def art_z2():
    aw, ah = 58, 53
    im = make_sky(aw, ah, 0x701010, 0xE8A820)
    add_glow(im, 29, 20, 24, 0xFFF080, 0.6)
    d = ImageDraw.Draw(im)
    # Palace silhouette
    d.rectangle(bx(0, 36, aw, 17), fill=rgba(0x201008))
    for px in (6, 16, 36, 46):
        d.rectangle(bx(px, 26, 6, 12), fill=rgba(0x201008))
    # Link raising sword
    d.polygon(pts([(28, 12), (24, 34), (34, 34)]), fill=rgba(0x188830))
    d.ellipse(bx(25, 8, 7, 7), fill=rgba(0xFFCCA0))
    d.polygon(pts([(24, 10), (32, 8), (22, 4)]), fill=rgba(0x188830))
    d.line([pt(32, 20), pt(40, 6)], fill=rgba(0xF0F8FF), width=int(2 * S))
    d.rectangle(bx(19, 19, 6, 9), fill=rgba(0xD8B020), outline=rgba(0x503000), width=S)
    return im


def art_batman():
    aw, ah = 58, 53
    im = make_sky(aw, ah, 0x100828, 0x581878)
    add_glow(im, 29, 18, 22, 0xFFE860, 0.7)
    d = ImageDraw.Draw(im)
    # Full yellow moon
    d.ellipse(bx(16, 4, 26, 26), fill=rgba(0xFFE040))
    # Gotham skyline
    for x, h in [(0, 20), (8, 30), (16, 18), (24, 26), (34, 32), (42, 22), (50, 28)]:
        d.rectangle(bx(x, 53 - h, 8, h), fill=rgba(0x10101C))
    # Batman silhouette with horned cowl & cape
    d.polygon(pts([(29, 18), (15, 45), (43, 45)]), fill=rgba(0x080810))
    d.ellipse(bx(25, 13, 8, 8), fill=rgba(0x080810))
    d.polygon(pts([(25, 15), (25, 9), (27.5, 14)]), fill=rgba(0x080810))
    d.polygon(pts([(33, 15), (33, 9), (30.5, 14)]), fill=rgba(0x080810))
    # Purple Joker grin card in corner
    d.ellipse(bx(39, 11, 14, 7), fill=rgba(0xC020D0), outline=rgba(0xFFFFFF), width=S)
    return im


def art_cndrr(seq=1):
    aw, ah = 58, 53
    im = make_sky(aw, ah, 0x1860C8 if seq == 1 else 0x181848, 0x60C8FF if seq == 1 else 0x8838A8)
    add_glow(im, 29, 26, 22, 0xFFE870, 0.5)
    d = ImageDraw.Draw(im)
    # Giant Rescue Rangers red/white wing plane or clock
    if seq == 2:
        d.ellipse(bx(15, 4, 28, 28), fill=rgba(0xF8E8A0), outline=rgba(0x885010), width=S)
        d.line([pt(29, 18), pt(29, 9)], fill=rgba(0x202030), width=S)
        d.line([pt(29, 18), pt(36, 18)], fill=rgba(0x202030), width=S)
    else:
        d.polygon(pts([(4, 24), (54, 18), (48, 30), (10, 30)]), fill=rgba(0xD82028), outline=rgba(0xFFFFFF), width=S)
    # Chip (brown, fedora) & Dale (tan, red shirt)
    for cx, col, hat in [(18, 0x985020, 0xC89030), (40, 0xC06828, 0xD82020)]:
        d.ellipse(bx(cx - 6, 24, 12, 13), fill=rgba(col), outline=rgba(0x381808), width=S)
        d.ellipse(bx(cx - 4, 26, 8, 7), fill=rgba(0xF8D0A8))
        d.ellipse(bx(cx - 1.5, 29, 3, 2), fill=rgba(0xD82020 if cx == 40 else 0x201008))
        d.rounded_rectangle(bx(cx - 7, 21, 14, 4), radius=S, fill=rgba(hat))
        d.rectangle(bx(cx - 6, 36, 12, 13), fill=rgba(hat))
    return im


def art_kirby():
    aw, ah = 58, 53
    im = make_sky(aw, ah, 0x2048B8, 0x98D8FF)
    add_glow(im, 29, 27, 25, 0xFFF8A0, 0.85)
    d = ImageDraw.Draw(im)
    # Rainbow arc
    for i, col in enumerate([0xF83030, 0xF89820, 0xF8E020, 0x40C840, 0x4098F8]):
        d.arc(bx(-4 + i * 2, 12 + i * 2, 66 - i * 4, 60 - i * 4), 190, 350, fill=rgba(col), width=int(2.2 * S))
    # Fluffy clouds
    for cx, cy in [(10, 44), (48, 42)]:
        d.ellipse(bx(cx - 10, cy - 5, 20, 12), fill=rgba(0xFFFFFF))
    # Golden Warp Star
    draw_star(d, 30, 32, 14, 6.5, rgba(0xFFE030), outline=rgba(0xB86800))
    # Pink Kirby
    d.ellipse(bx(19, 15, 16, 16), fill=rgba(0xFF98B8), outline=rgba(0x982850), width=S)
    d.ellipse(bx(21, 28, 6, 4), fill=rgba(0xE02050))
    d.ellipse(bx(29, 28, 6, 4), fill=rgba(0xE02050))
    d.ellipse(bx(24, 19, 1.8, 3.5), fill=rgba(0x101020))
    d.ellipse(bx(28.5, 19, 1.8, 3.5), fill=rgba(0x101020))
    d.ellipse(bx(25.5, 24, 3, 2.2), fill=rgba(0xC82040))
    return im


def art_little_samson():
    aw, ah = 58, 53
    im = make_sky(aw, ah, 0x281048, 0xD85820)
    add_glow(im, 30, 22, 24, 0xFFE070, 0.6)
    d = ImageDraw.Draw(im)
    # Green dragon silhouette behind
    d.polygon(pts([(32, 6), (50, 14), (44, 28), (54, 42), (34, 46)]), fill=rgba(0x188838))
    d.ellipse(bx(36, 9, 11, 8), fill=rgba(0x28B848))
    # Little Samson in golden helmet & blue tunic
    d.rounded_rectangle(bx(14, 24, 13, 18), radius=2 * S, fill=rgba(0x2060D8))
    d.ellipse(bx(15, 13, 11, 11), fill=rgba(0xFFCCA0))
    d.chord(bx(13.5, 10, 14, 10), 180, 360, fill=rgba(0xF8B820), outline=rgba(0x784000), width=S)
    d.ellipse(bx(18, 17, 1.8, 2.2), fill=rgba(0x101018))
    d.ellipse(bx(22, 17, 1.8, 2.2), fill=rgba(0x101018))
    return im


def art_mm4():
    aw, ah = 58, 53
    im = make_sky(aw, ah, 0x0A1848, 0x2068C8)
    add_glow(im, 42, 22, 18, 0x80F8FF, 0.85)
    d = ImageDraw.Draw(im)
    # Snowy fortress silhouette
    d.polygon(pts([(0, 36), (14, 20), (26, 36), (38, 18), (58, 36), (58, 53), (0, 53)]), fill=rgba(0x182858))
    # Mega Man (cyan/blue armor) firing Mega Buster
    d.rounded_rectangle(bx(12, 22, 14, 18), radius=2 * S, fill=rgba(0x1048C8))
    d.ellipse(bx(13, 10, 12, 12), fill=rgba(0xFFCCA0))
    d.chord(bx(12, 9, 14, 11), 160, 380, fill=rgba(0x1058E8))
    d.rectangle(bx(16, 9, 6, 4), fill=rgba(0x40C8FF))
    # Buster cannon + glowing energy blast
    d.rounded_rectangle(bx(23, 23, 12, 7), radius=2 * S, fill=rgba(0x30A8F8))
    d.ellipse(bx(36, 19, 14, 14), fill=rgba(0x80F8FF))
    d.ellipse(bx(39, 22, 8, 8), fill=rgba(0xFFFFFF))
    return im


def art_punchout():
    aw, ah = 58, 53
    im = make_sky(aw, ah, 0x0A0818, 0x201848)
    add_glow(im, 29, 12, 26, 0xFFE880, 0.75)
    d = ImageDraw.Draw(im)
    # Ring canvas & ropes
    d.rectangle(bx(0, 38, aw, 15), fill=rgba(0x187898))
    for ry in (22, 29, 36):
        d.line([pt(0, ry), pt(aw, ry)], fill=rgba(0xD82028 if ry == 22 else 0xE8E8F0), width=S)
    # Opponent silhouette & Little Mac throwing green boxing glove uppercut
    d.ellipse(bx(28, 10, 14, 14), fill=rgba(0x482818))
    d.rounded_rectangle(bx(24, 24, 22, 18), radius=3 * S, fill=rgba(0x583020))
    # Little Mac in green tank & big green glove
    d.rounded_rectangle(bx(10, 26, 12, 16), radius=2 * S, fill=rgba(0x189830))
    d.ellipse(bx(12, 17, 8, 8), fill=rgba(0xF8C090))
    d.ellipse(bx(21, 14, 11, 10), fill=rgba(0x28C840), outline=rgba(0x084810), width=S)
    return im


def art_retro_test(kind="game1"):
    aw, ah = 58, 53
    im = make_sky(aw, ah, 0x101428, 0x281048)
    add_glow(im, 29, 24, 22, 0x40E8FF, 0.65)
    d = ImageDraw.Draw(im)
    if kind == "test":
        cols = [0xE82020, 0xF8D020, 0x28C840, 0x30A8F8, 0xC830E8, 0xFFFFFF]
        for i, c in enumerate(cols):
            d.rectangle(bx(5 + i * 8, 8, 8, 22), fill=rgba(c))
        d.rectangle(bx(5, 34, 48, 12), fill=rgba(0x101820), outline=rgba(0x80F8FF), width=S)
        d.line(pts([(7, 40), (15, 36), (23, 44), (31, 36), (39, 44), (47, 38), (51, 40)]), fill=rgba(0x40FF80), width=S)
    else:
        for gx in range(0, aw + 8, 8):
            d.line([pt(29, 28), pt(gx, 53)], fill=rgba(0xD030E8), width=S)
        for gy in (32, 37, 43, 50):
            d.line([pt(0, gy), pt(aw, gy)], fill=rgba(0xD030E8), width=S)
        d.polygon(pts([(29, 8), (43, 24), (29, 36), (15, 24)]), fill=rgba(0x40E8FF), outline=rgba(0xFFFFFF), width=S)
    return im


# ------------------------------------------------------------------ SNES Artworks (58 x 55)

def art_smw():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x2880F8, 0x98E8FF)
    add_glow(im, 28, 24, 24, 0xFFF8A0, 0.6)
    d = ImageDraw.Draw(im)
    d.ellipse(bx(-8, 36, 40, 26), fill=rgba(0x28A838))
    d.ellipse(bx(26, 39, 38, 24), fill=rgba(0x1E882C))
    # Green Yoshi
    d.ellipse(bx(20, 24, 18, 16), fill=rgba(0x38D040), outline=rgba(0x105818), width=S)
    d.ellipse(bx(31, 14, 15, 13), fill=rgba(0x38D040), outline=rgba(0x105818), width=S)
    d.ellipse(bx(39, 17, 9, 8), fill=rgba(0x48E850))  # snout
    d.ellipse(bx(34, 11, 5, 6), fill=rgba(0xFFFFFF))
    d.ellipse(bx(36, 13, 2, 3), fill=rgba(0x101020))
    d.ellipse(bx(22, 26, 8, 6), fill=rgba(0xE83020))  # red saddle
    # Cape Mario on Yoshi
    d.polygon(pts([(22, 18), (6, 24), (10, 33), (24, 27)]), fill=rgba(0xF8D020))  # yellow cape
    d.rounded_rectangle(bx(21, 16, 9, 10), radius=2 * S, fill=rgba(0xE82020))
    d.ellipse(bx(22, 9, 8, 8), fill=rgba(0xFFCCA0))
    d.chord(bx(21, 8, 9, 6), 180, 360, fill=rgba(0xE82020))
    return im


def art_alttp():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x0A2818, 0x208848)
    add_glow(im, 29, 25, 25, 0xFFE850, 0.85)
    d = ImageDraw.Draw(im)
    # Master Sword & Triforce
    d.polygon(pts([(29, 8), (19, 24), (39, 24)]), fill=rgba(0xFFE030))
    d.polygon(pts([(19, 24), (9, 40), (29, 40)]), fill=rgba(0xFFE030))
    d.polygon(pts([(39, 24), (29, 40), (49, 40)]), fill=rgba(0xFFE030))
    d.rectangle(bx(27, 6, 4, 38), fill=rgba(0xE0F0FF), outline=rgba(0x305080), width=S)
    d.polygon(pts([(20, 16), (38, 16), (35, 19), (23, 19)]), fill=rgba(0x3858D8))
    d.rectangle(bx(27.5, 9, 3, 7), fill=rgba(0x3858D8))
    return im


def art_dkc():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x104018, 0x389828)
    add_glow(im, 29, 28, 22, 0xFFE860, 0.65)
    d = ImageDraw.Draw(im)
    # Jungle leaves
    for lx, ly in [(0, 0), (42, 0), (0, 40), (42, 42)]:
        d.ellipse(bx(lx, ly, 18, 15), fill=rgba(0x186820))
    # Donkey Kong
    d.ellipse(bx(14, 16, 28, 28), fill=rgba(0x783814), outline=rgba(0x301004), width=S)
    d.ellipse(bx(19, 12, 18, 16), fill=rgba(0x783814))
    d.ellipse(bx(21, 18, 14, 10), fill=rgba(0xE8B888))  # face muzzle
    d.ellipse(bx(23, 14, 4, 4), fill=rgba(0xFFFFFF))
    d.ellipse(bx(29, 14, 4, 4), fill=rgba(0xFFFFFF))
    d.polygon(pts([(28, 28), (24, 42), (32, 42)]), fill=rgba(0xE82020))  # red tie
    # Golden banana bunch
    d.arc(bx(36, 30, 18, 18), 20, 150, fill=rgba(0xFFE020), width=int(4 * S))
    return im


def art_doom():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x480804, 0xF05810)
    add_glow(im, 29, 26, 26, 0xFF8820, 0.85)
    d = ImageDraw.Draw(im)
    # Hellish jagged mountains
    d.polygon(pts([(0, 55), (0, 34), (14, 24), (28, 36), (42, 22), (58, 34), (58, 55)]), fill=rgba(0x280804))
    # Space Marine green helmet silhouette + glowing yellow visor
    d.rounded_rectangle(bx(17, 12, 24, 26), radius=5 * S, fill=rgba(0x385038), outline=rgba(0x182018), width=S)
    d.polygon(pts([(20, 22), (38, 22), (35, 29), (23, 29)]), fill=rgba(0xFFE040))
    d.rectangle(bx(22, 31, 14, 6), fill=rgba(0x202820))
    return im


def art_mmx3():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x0A1030, 0x2048A0)
    add_glow(im, 34, 24, 22, 0x60F8FF, 0.85)
    d = ImageDraw.Draw(im)
    # Zero red silhouette behind
    d.rounded_rectangle(bx(30, 12, 18, 26), radius=3 * S, fill=rgba(0xC81828))
    d.line([pt(45, 20), pt(54, 6)], fill=rgba(0x40FF80), width=int(2.5 * S))  # Z-saber
    # Mega Man X in blue/gold armor
    d.rounded_rectangle(bx(12, 20, 18, 24), radius=2 * S, fill=rgba(0x1860E0))
    d.ellipse(bx(15, 10, 12, 12), fill=rgba(0xFFCCA0))
    d.chord(bx(14, 8, 14, 10), 170, 370, fill=rgba(0x1870F8))
    d.polygon(pts([(21, 8), (19, 14), (23, 14)]), fill=rgba(0xF82030))
    d.ellipse(bx(28, 24, 10, 10), fill=rgba(0x80F8FF))
    return im


def art_castlevania(drac_x=False):
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x180828, 0x901830 if drac_x else 0x482068)
    add_glow(im, 38, 16, 20, 0xFFE8A0 if not drac_x else 0xFF6040, 0.8)
    d = ImageDraw.Draw(im)
    # Full moon
    d.ellipse(bx(28, 4, 20, 20), fill=rgba(0xFFF0C0 if not drac_x else 0xFF5838))
    # Castle spires
    d.polygon(pts([(26, 55), (30, 24), (34, 24), (38, 55)]), fill=rgba(0x181020))
    d.polygon(pts([(40, 55), (44, 18), (48, 18), (52, 55)]), fill=rgba(0x181020))
    # Belmont with whip
    col = 0x2050D0 if drac_x else 0x985020
    d.polygon(pts([(12, 55), (16, 28), (22, 28), (26, 55)]), fill=rgba(col))
    d.ellipse(bx(15, 20, 7, 7), fill=rgba(0xFFCCA0))
    d.arc(bx(14, 12, 34, 26), 200, 350, fill=rgba(0xFFE880), width=int(1.6 * S))
    return im


def art_yoshis_island():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x60C0FF, 0xFFE898)
    add_glow(im, 29, 25, 22, 0xFFFFFF, 0.5)
    d = ImageDraw.Draw(im)
    d.ellipse(bx(-4, 38, 66, 22), fill=rgba(0x50C848))
    # Spotted Yoshi egg
    d.ellipse(bx(36, 22, 16, 20), fill=rgba(0xFFFFFF), outline=rgba(0x388830), width=S)
    d.ellipse(bx(39, 26, 5, 5), fill=rgba(0x38C040))
    d.ellipse(bx(45, 33, 4, 4), fill=rgba(0x38C040))
    # Yoshi + Baby Mario
    d.ellipse(bx(10, 26, 18, 14), fill=rgba(0x40D048))
    d.ellipse(bx(20, 17, 13, 12), fill=rgba(0x40D048))
    d.ellipse(bx(14, 16, 8, 8), fill=rgba(0xFFCCA0))
    d.chord(bx(13, 14, 9, 6), 180, 360, fill=rgba(0xE82020))
    return im


def art_gundam():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x080C24, 0x182868)
    add_glow(im, 29, 25, 22, 0x40C0FF, 0.7)
    d = ImageDraw.Draw(im)
    # Stars
    for sx, sy in [(8, 8), (48, 10), (12, 42), (50, 44)]:
        d.ellipse(bx(sx, sy, 2, 2), fill=rgba(0xFFFFFF))
    # SD Gundam head & V-fin
    d.rounded_rectangle(bx(16, 14, 26, 22), radius=4 * S, fill=rgba(0xF0F4F8), outline=rgba(0x304060), width=S)
    d.polygon(pts([(29, 17), (10, 6), (22, 15)]), fill=rgba(0xFFD820))
    d.polygon(pts([(29, 17), (48, 6), (36, 15)]), fill=rgba(0xFFD820))
    d.rectangle(bx(26, 12, 6, 6), fill=rgba(0xE82028))
    # Glowing green eyes
    d.polygon(pts([(19, 23), (26, 25), (20, 27)]), fill=rgba(0x40FF80))
    d.polygon(pts([(39, 23), (32, 25), (38, 27)]), fill=rgba(0x40FF80))
    # Blue chest
    d.rectangle(bx(14, 36, 30, 14), fill=rgba(0x1848C8))
    d.rectangle(bx(22, 39, 14, 6), fill=rgba(0xFFD820))
    return im


def art_starfox():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x040614, 0x182858)
    add_glow(im, 29, 32, 22, 0x4098FF, 0.7)
    d = ImageDraw.Draw(im)
    # Corneria planet
    d.ellipse(bx(34, 4, 22, 22), fill=rgba(0x2878D8))
    d.ellipse(bx(37, 8, 12, 8), fill=rgba(0x40C860))
    # Arwing fighter banking
    d.polygon(pts([(29, 10), (50, 42), (34, 36), (29, 44), (24, 36), (8, 42)]), fill=rgba(0xE8F0F8), outline=rgba(0x406090), width=S)
    d.polygon(pts([(29, 16), (34, 28), (24, 28)]), fill=rgba(0x2068E0))
    d.polygon(pts([(14, 38), (22, 28), (20, 38)]), fill=rgba(0x2068E0))
    d.polygon(pts([(44, 38), (36, 28), (38, 38)]), fill=rgba(0x2068E0))
    # Thruster glow
    d.ellipse(bx(26, 42, 6, 8), fill=rgba(0x60F8FF))
    return im


def art_sf(alpha=False):
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x200838 if alpha else 0x901808, 0xD82040 if alpha else 0xF89820)
    add_glow(im, 38, 26, 20, 0x60E8FF if not alpha else 0xFF4060, 0.9)
    d = ImageDraw.Draw(im)
    # Ryu silhouette in white gi & red headband
    d.rounded_rectangle(bx(10, 22, 18, 26), radius=2 * S, fill=rgba(0xF0F0F8 if not alpha else 0x202038))
    d.ellipse(bx(13, 12, 11, 11), fill=rgba(0xF8C090))
    d.rectangle(bx(12, 14, 13, 3), fill=rgba(0xE82020))
    # Hadouken fireball
    c_out = 0x30A8FF if not alpha else 0xFF3050
    d.ellipse(bx(30, 18, 20, 20), fill=rgba(c_out))
    d.ellipse(bx(34, 22, 12, 12), fill=rgba(0xFFFFFF))
    return im


def art_smk():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x2070E8, 0x80D8FF)
    add_glow(im, 29, 30, 20, 0xFFE860, 0.5)
    d = ImageDraw.Draw(im)
    # Track curve
    d.polygon(pts([(0, 55), (12, 32), (46, 32), (58, 55)]), fill=rgba(0x505460))
    d.line([pt(29, 32), pt(29, 55)], fill=rgba(0xF8F8F8), width=S)
    # Mario in red kart
    d.rounded_rectangle(bx(17, 29, 24, 13), radius=3 * S, fill=rgba(0xE82020), outline=rgba(0x400808), width=S)
    d.ellipse(bx(14, 36, 7, 7), fill=rgba(0x181820))
    d.ellipse(bx(37, 36, 7, 7), fill=rgba(0x181820))
    d.ellipse(bx(24, 17, 10, 10), fill=rgba(0xFFCCA0))
    d.chord(bx(23, 15, 12, 7), 180, 360, fill=rgba(0xE82020))
    # Red shell
    d.ellipse(bx(43, 41, 9, 8), fill=rgba(0xE82020), outline=rgba(0xFFFFFF), width=S)
    return im


def art_smrpg():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x101440, 0x5828A0)
    add_glow(im, 29, 24, 24, 0xFFE840, 0.85)
    d = ImageDraw.Draw(im)
    # Giant Exor sword & 7 stars
    d.polygon(pts([(29, 4), (34, 40), (29, 48), (24, 40)]), fill=rgba(0x90A0C0), outline=rgba(0x202840), width=S)
    d.rectangle(bx(20, 16, 18, 4), fill=rgba(0xE8B820))
    for i in range(5):
        ang = -math.pi / 2 + (i - 2) * 0.55
        draw_star(d, 29 + 20 * math.cos(ang), 28 + 16 * math.sin(ang), 4.5, 2.0, rgba(0xFFE030))
    return im


def art_starocean():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x0A0828, 0x382088)
    add_glow(im, 29, 24, 24, 0x80C8FF, 0.8)
    d = ImageDraw.Draw(im)
    d.ellipse(bx(8, 8, 16, 16), fill=rgba(0x60A8FF))
    d.ellipse(bx(36, 12, 12, 12), fill=rgba(0xE880D8))
    # Energy sword & star
    d.line([pt(16, 44), pt(42, 14)], fill=rgba(0xE0F8FF), width=int(3 * S))
    draw_star(d, 29, 28, 7, 3, rgba(0xFFE880))
    return im


def art_tg3k():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x080418, 0x301060)
    add_glow(im, 29, 22, 22, 0xFF40A0, 0.75)
    d = ImageDraw.Draw(im)
    # Ringed planet
    d.ellipse(bx(20, 6, 18, 18), fill=rgba(0xF87830))
    d.arc(bx(12, 12, 34, 8), 0, 180, fill=rgba(0x80F0FF), width=int(1.5 * S))
    # Neon grid road + red supercar
    d.polygon(pts([(0, 55), (18, 28), (40, 28), (58, 55)]), fill=rgba(0x181830))
    d.polygon(pts([(16, 48), (22, 36), (36, 36), (42, 48)]), fill=rgba(0xE82030), outline=rgba(0xFFFFFF), width=S)
    d.rectangle(bx(23, 38, 12, 4), fill=rgba(0x40E8FF))
    return im


def art_dungeon_master():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x100C10, 0x382018)
    add_glow(im, 29, 26, 22, 0xFF7820, 0.85)
    d = ImageDraw.Draw(im)
    # Stone archway
    d.arc(bx(6, 6, 46, 54), 180, 360, fill=rgba(0x504850), width=int(6 * S))
    # Glowing fireball & skull eyes
    d.ellipse(bx(20, 18, 18, 18), fill=rgba(0xFF6010))
    d.ellipse(bx(24, 22, 10, 10), fill=rgba(0xFFE860))
    return im


def art_feoez():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0xB81818, 0xF8B830)
    add_glow(im, 29, 24, 22, 0xFFE880, 0.7)
    d = ImageDraw.Draw(im)
    # Red sun
    d.ellipse(bx(15, 8, 28, 28), fill=rgba(0xD82020))
    # Torii gate silhouette
    d.rectangle(bx(12, 18, 34, 4), fill=rgba(0x180808))
    d.rectangle(bx(16, 25, 26, 3), fill=rgba(0x180808))
    d.rectangle(bx(18, 20, 4, 30), fill=rgba(0x180808))
    d.rectangle(bx(36, 20, 4, 30), fill=rgba(0x180808))
    return im


def art_kss():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x183098, 0x60C8FF)
    add_glow(im, 29, 26, 24, 0xFFE850, 0.85)
    d = ImageDraw.Draw(im)
    draw_star(d, 29, 28, 18, 8, rgba(0xFFE030), outline=rgba(0xC86000))
    # Kirby with golden sword/crown
    d.ellipse(bx(20, 16, 18, 18), fill=rgba(0xFF98B8), outline=rgba(0x982850), width=S)
    d.polygon(pts([(24, 17), (26, 10), (29, 15), (32, 10), (34, 17)]), fill=rgba(0xFFD820))
    d.ellipse(bx(25, 21, 2, 4), fill=rgba(0x101020))
    d.ellipse(bx(30, 21, 2, 4), fill=rgba(0x101020))
    return im


def art_metal_combat():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x101830, 0xD85020)
    add_glow(im, 32, 22, 20, 0x60E8FF, 0.75)
    d = ImageDraw.Draw(im)
    # Battle mech ST-800 Falcon
    d.rounded_rectangle(bx(16, 16, 26, 24), radius=3 * S, fill=rgba(0x3068C8), outline=rgba(0x102050), width=S)
    d.rectangle(bx(21, 21, 16, 5), fill=rgba(0x40F8FF))
    d.rectangle(bx(36, 26, 18, 5), fill=rgba(0xB8C8D8))
    d.line([pt(52, 28), pt(58, 28)], fill=rgba(0xFF4040), width=int(2 * S))
    return im


def art_pilotwings():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x2088F8, 0xA8E8FF)
    add_glow(im, 29, 20, 22, 0xFFFFFF, 0.5)
    d = ImageDraw.Draw(im)
    d.ellipse(bx(-10, 40, 78, 20), fill=rgba(0x28A848))
    # Floating sky ring
    d.ellipse(bx(26, 10, 22, 22), outline=rgba(0xFF9820), width=int(3 * S))
    # Yellow biplane
    d.polygon(pts([(10, 28), (34, 22), (30, 32), (12, 32)]), fill=rgba(0xFFE020), outline=rgba(0x885000), width=S)
    d.rectangle(bx(16, 19, 16, 3), fill=rgba(0xE82020))
    return im


def art_fzero():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x080C28, 0x203890)
    add_glow(im, 29, 28, 22, 0x40A8FF, 0.8)
    d = ImageDraw.Draw(im)
    # Mute City skyline + neon track
    for x, h in [(4, 16), (14, 22), (38, 20), (48, 14)]:
        d.rectangle(bx(x, 30 - h, 8, h), fill=rgba(0x101840))
    d.polygon(pts([(0, 55), (14, 30), (44, 30), (58, 55)]), fill=rgba(0x383850))
    # Blue Falcon
    d.polygon(pts([(29, 24), (44, 46), (29, 42), (14, 46)]), fill=rgba(0x2070F8), outline=rgba(0xFFFFFF), width=S)
    d.ellipse(bx(25, 32, 8, 6), fill=rgba(0xFFE030))
    return im


def art_chrono():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x101848, 0x4078E0)
    add_glow(im, 29, 24, 24, 0x60F8FF, 0.85)
    d = ImageDraw.Draw(im)
    # Glowing time gate spiral
    d.ellipse(bx(11, 6, 36, 36), outline=rgba(0x80F8FF), width=int(3 * S))
    d.ellipse(bx(17, 12, 24, 24), outline=rgba(0xFFFFFF), width=int(2 * S))
    # Crono spiky red hair + katana
    d.rounded_rectangle(bx(22, 24, 14, 20), radius=2 * S, fill=rgba(0x2068D8))
    d.polygon(pts([(20, 18), (24, 8), (28, 15), (32, 7), (36, 15), (40, 12), (36, 22), (22, 22)]), fill=rgba(0xE83020))
    d.line([pt(35, 32), pt(48, 14)], fill=rgba(0xF0F8FF), width=int(2 * S))
    return im


def art_allstars():
    aw, ah = 58, 55
    im = make_sky(aw, ah, 0x881018, 0xD82030)
    add_glow(im, 29, 26, 24, 0xFFE860, 0.8)
    d = ImageDraw.Draw(im)
    # 4 golden stars
    for sx, sy in [(11, 12), (47, 12), (11, 40), (47, 40)]:
        draw_star(d, sx, sy, 6, 2.8, rgba(0xFFE030))
    # Mario emblem
    d.ellipse(bx(17, 12, 24, 24), fill=rgba(0xFFCCA0))
    d.chord(bx(16, 9, 26, 16), 180, 360, fill=rgba(0xE82020))
    d.ellipse(bx(25, 11, 8, 7), fill=rgba(0xFFFFFF))
    d.ellipse(bx(23, 25, 12, 5), fill=rgba(0x381808))
    return im


# ------------------------------------------------------------------ Catalog of all 38 ROMs

NES_ROMS = [
    ("brj", "RETURN OF THE JOKER", "BATMAN", art_batman),
    ("cndrr", "RESCUE RANGERS", "CHIP 'N DALE", lambda: art_cndrr(1)),
    ("cndrr2", "RESCUE RANGERS 2", "CHIP 'N DALE", lambda: art_cndrr(2)),
    ("ka", "ADVENTURE", "KIRBY'S", art_kirby),
    ("ls", "LITTLE SAMSON", None, art_little_samson),
    ("mm4", "MEGA MAN 4", None, art_mm4),
    ("po", "PUNCH-OUT!!", None, art_punchout),
    ("smb3", "MARIO BROS. 3", "SUPER", art_smb3),
    ("z1", "THE LEGEND OF ZELDA", None, art_z1),
    ("z2", "THE ADVENTURE OF LINK", "ZELDA II", art_z2),
    ("game1", "GAME 1", "HOMEBREW", lambda: art_retro_test("game1")),
    ("super mario bros", "MARIO BROS.", "SUPER", lambda: art_smb(False)),
    ("super mario bros (patched)", "MARIO BROS. (P)", "SUPER", lambda: art_smb(True)),
    ("test", "TEST ROM", "NES", lambda: art_retro_test("test")),
]

SNES_ROMS = [
    ("smw", "SUPER MARIO WORLD", None, art_smw),
    ("alttp", "A LINK TO THE PAST", "ZELDA", art_alttp),
    ("dkc", "DONKEY KONG COUNTRY", None, art_dkc),
    ("doom", "DOOM", None, art_doom),
    ("mmx3", "MEGA MAN X3", None, art_mmx3),
    ("sc4", "CASTLEVANIA IV", "SUPER", lambda: art_castlevania(False)),
    ("smw2", "YOSHI'S ISLAND", "SUPER MARIO WORLD 2", art_yoshis_island),
    ("sdggx", "SD GUNDAM GX", None, art_gundam),
    ("sf", "STAR FOX", None, art_starfox),
    ("sf2t", "STREET FIGHTER II TURBO", None, lambda: art_sf(False)),
    ("sfa2", "STREET FIGHTER ALPHA 2", None, lambda: art_sf(True)),
    ("smk", "SUPER MARIO KART", None, art_smk),
    ("smrpg", "SUPER MARIO RPG", None, art_smrpg),
    ("so", "STAR OCEAN", None, art_starocean),
    ("tg3k", "TOP GEAR 3000", None, art_tg3k),
    ("dm", "DUNGEON MASTER", None, art_dungeon_master),
    ("feoez", "FAR EAST OF EDEN ZERO", None, art_feoez),
    ("kss", "KIRBY SUPER STAR", None, art_kss),
    ("mcfr", "METAL COMBAT", "FALCON'S REVENGE", art_metal_combat),
    ("castlevaniadx", "DRACULA X", "CASTLEVANIA", lambda: art_castlevania(True)),
    ("pilotwings", "PILOTWINGS", None, art_pilotwings),
    ("f-zero", "F-ZERO", None, art_fzero),
    ("chrono trigger", "CHRONO TRIGGER", None, art_chrono),
    ("Super Mario All-Stars", "MARIO ALL-STARS", "SUPER", art_allstars),
]


def fnv1a32(s):
    h = 2166136261
    for b in s.lower().encode("utf-8"):
        h = ((h ^ b) * 16777619) & 0xFFFFFFFF
    return f"{h:08x}"


def cover_filename(stem):
    if 1 <= len(stem) <= 8 and all(c.isalnum() or c in "_-" for c in stem):
        return stem + ".png"
    return fnv1a32(stem) + ".png"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="build/romcovers", help="Output folder")
    ap.add_argument("--preview", help="Optional contact sheet PNG path")
    args = ap.parse_args()

    nes_dir = os.path.join(args.out, "nes")
    snes_dir = os.path.join(args.out, "snes")
    os.makedirs(nes_dir, exist_ok=True)
    os.makedirs(snes_dir, exist_ok=True)

    thumbs = []
    for stem, title, sub, fn in NES_ROMS:
        im = frame_nes(fn(), title, sub)
        p = os.path.join(nes_dir, cover_filename(stem))
        im.save(p)
        thumbs.append(im)

    for stem, title, sub, fn in SNES_ROMS:
        im = frame_snes(fn(), title, sub)
        p = os.path.join(snes_dir, cover_filename(stem))
        im.save(p)
        thumbs.append(im)

    print(f"Generated {len(NES_ROMS)} NES + {len(SNES_ROMS)} SNES covers in {args.out}")

    if args.preview:
        cols = 8
        rows = (len(thumbs) + cols - 1) // cols
        pad = 6
        sc = 2
        cw, ch = BW * sc, BH * sc
        sheet = Image.new("RGB", (cols * (cw + pad) + pad, rows * (ch + pad) + pad), (18, 22, 32))
        for idx, t in enumerate(thumbs):
            r, c = divmod(idx, cols)
            sheet.paste(t.resize((cw, ch), Image.NEAREST), (pad + c * (cw + pad), pad + r * (ch + pad)))
        sheet.save(args.preview)
        print(f"Saved contact sheet: {args.preview}")


if __name__ == "__main__":
    main()
