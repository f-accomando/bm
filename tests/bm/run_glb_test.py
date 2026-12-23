#!/usr/bin/env python3
"""
The .glb reader of the console (core/src/bm/glb.c, through build/host/test_glb)
on the test .glb of tests/ai/glbfix.py: the box textured (red left, blue
right on the sheet, the texture corners on the faces), the pyramid's
vertex colours, every face showing from outside, a mirrored node, the
JPEG texture (with Pillow), the reducer above --faces, the flat twin with
the colours of the texture under each face.

  run_glb_test.py build/host/test_glb build/glb
"""
import os
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "core", "scripts"))
sys.path.insert(0, os.path.join(HERE, "..", "ai"))
import bmmesh  # noqa: E402
import glbfix  # noqa: E402

tool, out_dir = sys.argv[1], sys.argv[2]
os.makedirs(out_dir, exist_ok=True)


def convert(name, data, *args):
    path = os.path.join(out_dir, name + ".glb")
    open(path, "wb").write(data)
    prefix = os.path.join(out_dir, name)
    r = subprocess.run([tool, path, "--out", prefix] + list(args), capture_output=True, text=True)
    assert r.returncode == 0, r.stdout + r.stderr
    rec = open(prefix + ".rec", "rb").read()
    model = bmmesh.decode(struct.pack("<HHI", 1, 0, 0) + rec)[0][0]
    flat = bmmesh.decode(struct.pack("<HHI", 1, 0, 0) + open(prefix + ".flat", "rb").read())[0][0] \
        if os.path.exists(prefix + ".flat") else None
    rgba = open(prefix + ".rgba", "rb").read() if os.path.exists(prefix + ".rgba") else None
    return model, flat, rgba, r.stdout.strip()


for texture in ("png", "jpeg"):
    if texture == "jpeg":
        try:
            import PIL  # noqa: F401
        except ImportError:
            print("glb: no Pillow, the JPEG texture is not tried")
            continue
    m, flat, rgba, info = convert("box_" + texture, glbfix.build(texture))
    tex_faces = [f for f in m["faces"] if f[3] == bmmesh.TEXTURED]
    flat_faces = [f for f in m["faces"] if f[3] != bmmesh.TEXTURED]
    assert len(tex_faces) == 12 and len(flat_faces) == 6, (info, len(tex_faces), len(flat_faces))
    assert len(m["verts"]) == 13, len(m["verts"])                   # 8 of the box + 5 of the pyramid
    ys = [v[1] for v in m["verts"]]
    assert abs(min(ys)) < 1e-4 and abs(max(ys) - 2) < 1e-4, (min(ys), max(ys))   # framed: feet at 0, 2 tall
    assert rgba is not None and len(rgba) == 256 * 256 * 4
    left = rgba[(128 * 256 + 10) * 4:(128 * 256 + 10) * 4 + 3]
    right = rgba[(128 * 256 + 250) * 4:(128 * 256 + 250) * 4 + 3]
    assert left[0] > 240 and left[2] < 16, ("the sheet: red on the left", left)        # JPEG: near enough
    assert right[2] > 240 and right[0] < 16, ("the sheet: blue on the right", right)
    # the texture corners: sheet pixels, on the box's sides u goes 0..256
    us = sorted({round(f[4][k]) for f in tex_faces for k in (0, 2, 4)})
    assert us == [0, 256], us
    # the pyramid's vertex colours (sRGB of 1,0,0 ...): the faces carry a colour
    cols = {f[3] for f in flat_faces}
    assert len(cols) >= 3 and all(c <= 0xFFFFFF for c in cols), cols
    # every face shows from outside its solid
    box_faces = [f for f in m["faces"] if f[3] == bmmesh.TEXTURED]
    assert glbfix.outward(m, box_faces, (0, 0.5, 0)) == 0, "the box's faces show from outside"
    assert glbfix.outward(m, flat_faces, (0, 1.6, 0)) == 0, "the pyramid's faces show from outside"
    # the flat twin: the colour under each textured face is red or blue
    assert flat is not None and len(flat["faces"]) == len(m["faces"])
    reds = sum(1 for f in flat["faces"] if f[3] >> 16 > 200 and f[3] & 0xFF < 50)
    blues = sum(1 for f in flat["faces"] if f[3] & 0xFF > 200 and f[3] >> 16 < 50)
    assert reds >= 4 and blues >= 4, (reds, blues)
    print(f"glb ({texture} texture): {info}, the sheet, the corners, the colours and the winding ok")

# a mirrored node: its faces still show from outside
m, _, _, info = convert("mirrored", glbfix.build("png", mirrored=True))
flat_faces = [f for f in m["faces"] if f[3] != bmmesh.TEXTURED]
assert glbfix.outward(m, flat_faces, (0, 1.6, 0)) == 0, "a mirrored node's faces show from outside"
print("glb: a mirrored node ok")

# the reducer above --faces
m, flat, _, info = convert("fewer", glbfix.build("png"), "--faces", "8")
assert 1 <= len(m["faces"]) <= 8, info
assert any(f[3] == bmmesh.TEXTURED for f in m["faces"]), "the texture stays through the reducer"
print(f"glb: --faces 8: {info}")

# not a glb
bad = os.path.join(out_dir, "bad.glb")
open(bad, "wb").write(b"not a glb at all")
r = subprocess.run([tool, bad], capture_output=True, text=True)
assert r.returncode != 0 and "not a .glb" in r.stdout, r.stdout
print("glb: a broken file is refused")

# the format's limits only (--limit, the Lua glb3d): 39200 triangles stay (the old cap was 16384);
# 80000 are refused with a clear message, or reduced if faces are given
m, _, _, info = convert("grid140", glbfix.grid(140), "--limit")
assert len(m["faces"]) == 2 * 140 * 140 and len(m["verts"]) == 141 * 141, info
print(f"glb: --limit keeps {len(m['faces'])} triangles (more than the 16384 of the picture flow)")
big = os.path.join(out_dir, "grid200.glb")
open(big, "wb").write(glbfix.grid(200))
r = subprocess.run([tool, big, "--limit"], capture_output=True, text=True)
assert r.returncode != 0 and "more than 65535 triangles" in r.stdout and "faces" in r.stdout, r.stdout
r = subprocess.run([tool, big, "--limit", "--faces", "5000"], capture_output=True, text=True)
assert r.returncode == 0, r.stdout + r.stderr
print("glb: --limit refuses 80000 triangles with a message, reduces them with --faces")

# keep_parts: two touching mesh nodes stay separate with --parts and weld without it
import json as _json
pos = struct.pack("<18f",
                  0, 0, 0,  1, 0, 0,  0, 1, 0,
                  0, 0, 0,  0, 1, 0, -1, 0, 0)
js = _json.dumps({
    "asset": {"version": "2.0"},
    "buffers": [{"byteLength": len(pos)}],
    "bufferViews": [
        {"buffer": 0, "byteOffset": 0, "byteLength": 36},
        {"buffer": 0, "byteOffset": 36, "byteLength": 36},
    ],
    "accessors": [
        {"bufferView": 0, "componentType": 5126, "count": 3, "type": "VEC3"},
        {"bufferView": 1, "componentType": 5126, "count": 3, "type": "VEC3"},
    ],
    "meshes": [
        {"primitives": [{"attributes": {"POSITION": 0}}]},
        {"primitives": [{"attributes": {"POSITION": 1}}]},
    ],
    "nodes": [{"mesh": 0}, {"mesh": 1}],
    "scenes": [{"nodes": [0, 1]}],
    "scene": 0,
}).encode("utf-8")
js += b" " * ((4 - len(js) % 4) % 4)
bin_c = pos + b"\x00" * ((4 - len(pos) % 4) % 4)
two_glb = (struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(js) + 8 + len(bin_c))
           + struct.pack("<II", len(js), 0x4E4F534A) + js
           + struct.pack("<II", len(bin_c), 0x004E4942) + bin_c)
mw, _, _, infow = convert("two_weld", two_glb)
mp, _, _, infop = convert("two_parts", two_glb, "--parts")
assert len(mw["verts"]) == 4 and len(mw["faces"]) == 2, infow
assert len(mp["verts"]) == 6 and len(mp["faces"]) == 2, infop
print(f"glb: --parts keeps touching nodes separate ({infow} vs {infop})")

