#!/usr/bin/env python3
"""
sculta_import.py - Clean-room host 3D converter and optional external Sculta CLI bridge -> BMRES .bmm.

Pure Python 3 standard library only (zero GPL code inside bm).
Supports natively:
  .obj (+ .mtl Kd colours), .stl (binary and ASCII), .ply (ASCII + vertex RGB), .glb,
  and .pipe / .sculta parametric subset scripts (box, cyl, cone, sphere, torus, revolve + pipe ops).

For .fbx, .step, .stp, .3mf, .vox, .svg, .dxf, .usda, .usdz, or full .sculta scripts,
if --sculta-bin PATH is passed (or `sculta` is on PATH), this script invokes the external
CLI as a separate process (`sculta convert` / `sculta eval --strict`) to emit a temporary .glb
and packs it into a verified .bmm resource file.

Usage:
  python3 core/tools/sculta_import.py INPUT -o OUT.bmm [--name NAME] [--height 2.0]
      [--faces MAX] [--lint] [--lods] [--hull box|cylinder|hull] [--sculta-bin PATH]
"""
import argparse
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "scripts"))
import bmmesh  # noqa: E402
import bmres  # noqa: E402

EXT_VIA_SCULTA = {".fbx", ".step", ".stp", ".3mf", ".vox", ".svg", ".dxf", ".usda", ".usdz"}
SOLID_FLAG = 2


# ------------------------------------------------------------------ geometry helpers

def _sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def _cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def _dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def _normal(verts, tri):
    p0, p1, p2 = verts[tri[0]], verts[tri[1]], verts[tri[2]]
    return _cross(_sub(p1, p0), _sub(p2, p0))


def _bounds(verts):
    if not verts:
        return (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)
    lo = [min(p[k] for p in verts) for k in range(3)]
    hi = [max(p[k] for p in verts) for k in range(3)]
    return tuple(lo), tuple(hi)


def _weld(verts, faces, tol=1e-4):
    inv = 1.0 / tol if tol > 0 else 0.0
    seen, vmap, nverts = {}, {}, []
    for i, p in enumerate(verts):
        key = (round(p[0] * inv), round(p[1] * inv), round(p[2] * inv)) if tol > 0 else p
        if key in seen:
            vmap[i] = seen[key]
        else:
            idx = len(nverts)
            seen[key] = idx
            vmap[i] = idx
            nverts.append(tuple(p))
    nfaces = []
    for f in faces:
        a, b, c = vmap[f[0]], vmap[f[1]], vmap[f[2]]
        if a != b and b != c and c != a:
            nfaces.append((a, b, c, f[3] & 0xFFFFFF, None))
    return nverts, nfaces


def _frame(model, height=2.0):
    verts = model["verts"]
    if not verts:
        return model
    lo, hi = _bounds(verts)
    span_y = hi[1] - lo[1]
    scale = (height / span_y) if (height and height > 0 and span_y > 1e-6) else 1.0
    cx, cz = (lo[0] + hi[0]) * 0.5, (lo[2] + hi[2]) * 0.5
    model["verts"] = [((p[0] - cx) * scale, (p[1] - lo[1]) * scale, (p[2] - cz) * scale) for p in verts]
    return model


def lint_model(model):
    verts, faces = model["verts"], model["faces"]
    edges = {}
    deg = 0
    vol = 0.0
    for f in faces:
        a, b, c = f[0], f[1], f[2]
        if a == b or b == c or c == a:
            deg += 1
            continue
        n = _normal(verts, f)
        if _dot(n, n) < 1e-16:
            deg += 1
        p1, p2, p3 = verts[a], verts[b], verts[c]
        vol += _dot(p1, _cross(p2, p3)) / 6.0
        for u, v in ((a, b), (b, c), (c, a)):
            k = (u, v) if u < v else (v, u)
            cnt, dr = edges.get(k, (0, 0))
            edges[k] = (cnt + 1, dr + (1 if u < v else -1))
    bnd = sum(1 for cnt, _ in edges.values() if cnt == 1)
    nm = sum(1 for cnt, _ in edges.values() if cnt > 2)
    consistent = all(cnt != 2 or dr == 0 for cnt, dr in edges.values()) and nm == 0
    watertight = bool(faces) and bnd == 0 and nm == 0 and deg == 0 and consistent
    return {
        "verts": len(verts),
        "faces": len(faces),
        "boundary_edges": bnd,
        "non_manifold_edges": nm,
        "degenerate_faces": deg,
        "consistent_winding": consistent,
        "watertight": watertight,
        "volume": vol,
    }


def _decimate_grid_cluster(model, target_faces):
    """Simple deterministic vertex-clustering decimation for LOD generation (clean-room)."""
    verts, faces = model["verts"], model["faces"]
    if len(faces) <= target_faces or target_faces < 4:
        return {"name": model["name"], "verts": list(verts), "faces": list(faces), "flags": model.get("flags", 0)}
    lo, hi = _bounds(verts)
    span = max(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2], 1e-5)
    best_v, best_f = verts, faces
    ratio = target_faces / max(1, len(faces))
    for mult in (1.0, 0.8, 0.65, 0.5, 0.4, 0.3, 0.2):
        cells = max(2, int(round(max(2.0, math.sqrt(max(4, target_faces)) * 0.85 * mult))))
        step = span / cells
        buckets = {}
        vmap = {}
        for i, p in enumerate(verts):
            key = (int((p[0] - lo[0]) / step), int((p[1] - lo[1]) / step), int((p[2] - lo[2]) / step))
            if key not in buckets:
                buckets[key] = [0.0, 0.0, 0.0, 0, len(buckets)]
            b = buckets[key]
            b[0] += p[0]; b[1] += p[1]; b[2] += p[2]; b[3] += 1
            vmap[i] = b[4]
        nverts = [None] * len(buckets)
        for b in buckets.values():
            n = b[3]
            nverts[b[4]] = (b[0] / n, b[1] / n, b[2] / n)
        nfaces = []
        seen_f = set()
        for f in faces:
            a, b, c = vmap[f[0]], vmap[f[1]], vmap[f[2]]
            if a != b and b != c and c != a:
                sk = tuple(sorted((a, b, c)))
                if sk not in seen_f:
                    seen_f.add(sk)
                    nfaces.append((a, b, c, f[3], None))
        if nfaces:
            best_v, best_f = nverts, nfaces
            if len(nfaces) <= target_faces:
                break
    return {"name": model["name"], "verts": best_v, "faces": best_f, "flags": model.get("flags", 0)}


def _prim_box(cx, cy, cz, sx, sy, sz, col=0x8090A0):
    hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
    v = [
        (cx - hx, cy - hy, cz - hz), (cx + hx, cy - hy, cz - hz),
        (cx + hx, cy + hy, cz - hz), (cx - hx, cy + hy, cz - hz),
        (cx - hx, cy - hy, cz + hz), (cx + hx, cy - hy, cz + hz),
        (cx + hx, cy + hy, cz + hz), (cx - hx, cy + hy, cz + hz),
    ]
    tris = [
        (0, 3, 2), (0, 2, 1), (4, 5, 6), (4, 6, 7),
        (0, 1, 5), (0, 5, 4), (3, 7, 6), (3, 6, 2),
        (0, 4, 7), (0, 7, 3), (1, 2, 6), (1, 6, 5),
    ]
    f = []
    for a, b, c in tris:
        n = _normal(v, (a, b, c))
        mid = tuple((v[a][k] + v[b][k] + v[c][k]) / 3.0 - (cx, cy, cz)[k] for k in range(3))
        if _dot(n, mid) < 0:
            b, c = c, b
        f.append((a, b, c, col, None))
    return v, f


def _prim_cyl(cx, cy, cz, r0, r1, h, segs=8, col=0x8090A0):
    segs = max(3, min(32, int(segs)))
    y0, y1 = cy - h * 0.5, cy + h * 0.5
    v = []
    for s in range(segs):
        a = s / segs * 2.0 * math.pi
        v.append((cx + r1 * math.cos(a), y1, cz + r1 * math.sin(a)))
    for s in range(segs):
        a = s / segs * 2.0 * math.pi
        v.append((cx + r0 * math.cos(a), y0, cz + r0 * math.sin(a)))
    top, bot = len(v), len(v) + 1
    v.append((cx, y1, cz))
    v.append((cx, y0, cz))
    f = []
    def add_t(a, b, c):
        n = _normal(v, (a, b, c))
        mid = tuple((v[a][k] + v[b][k] + v[c][k]) / 3.0 - (cx, cy, cz)[k] for k in range(3))
        if _dot(n, mid) < 0:
            b, c = c, b
        f.append((a, b, c, col, None))
    for s in range(segs):
        sn = (s + 1) % segs
        if r1 > 1e-6:
            add_t(top, s, sn)
        if r0 > 1e-6:
            add_t(bot, segs + sn, segs + s)
        add_t(s, segs + s, segs + sn)
        add_t(s, segs + sn, sn)
    return _weld(v, f, 1e-5)


def make_collision_hull(model, kind="box", name="col"):
    lo, hi = _bounds(model["verts"])
    cx, cy, cz = (lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, (lo[2] + hi[2]) * 0.5
    sx, sy, sz = max(0.01, hi[0] - lo[0]), max(0.01, hi[1] - lo[1]), max(0.01, hi[2] - lo[2])
    if kind == "cylinder":
        r = max(0.01, max(math.hypot(p[0] - cx, p[2] - cz) for p in model["verts"]))
        v, f = _prim_cyl(cx, cy, cz, r, r, sy, 8, 0x40C080)
    elif kind == "hull":
        # Support-vertex convex hull fallback: 8-octant prism / incremental hull on extreme points
        pts = []
        dirs = []
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    if dx or dy or dz:
                        ln = math.sqrt(dx * dx + dy * dy + dz * dz)
                        dirs.append((dx / ln, dy / ln, dz / ln))
        seen = set()
        for d in dirs:
            p = max(model["verts"], key=lambda q: _dot(q, d))
            k = (round(p[0], 4), round(p[1], 4), round(p[2], 4))
            if k not in seen:
                seen.add(k)
                pts.append(p)
        v, f = _convex_hull_3d(pts, 0x40C080)
        if not v:
            v, f = _prim_box(cx, cy, cz, sx, sy, sz, 0x40C080)
    else:
        v, f = _prim_box(cx, cy, cz, sx, sy, sz, 0x40C080)
    return {"name": name[:15], "verts": v, "faces": f, "flags": SOLID_FLAG}


def _convex_hull_3d(pts, col=0x40C080):
    """Clean-room incremental 3D convex hull."""
    if len(pts) < 4:
        return [], []
    # Find 4 non-coplanar seed points
    p0 = min(pts, key=lambda p: p[0])
    p1 = max(pts, key=lambda p: _dot(_sub(p, p0), _sub(p, p0)))
    e1 = _sub(p1, p0)
    if _dot(e1, e1) < 1e-10:
        return [], []
    def dist_line(p):
        c = _cross(_sub(p, p0), e1)
        return _dot(c, c)
    p2 = max(pts, key=dist_line)
    n0 = _cross(e1, _sub(p2, p0))
    if _dot(n0, n0) < 1e-10:
        return [], []
    p3 = max(pts, key=lambda p: abs(_dot(_sub(p, p0), n0)))
    if abs(_dot(_sub(p3, p0), n0)) < 1e-6:
        return [], []
    verts = [p0, p1, p2, p3]
    cen = tuple(sum(p[k] for p in verts) / 4.0 for k in range(3))
    faces = []
    def add_face(a, b, c):
        n = _normal(verts, (a, b, c))
        if _dot(n, _sub(verts[a], cen)) < 0:
            b, c = c, b
        faces.append((a, b, c))
    add_face(0, 1, 2)
    add_face(0, 2, 3)
    add_face(0, 3, 1)
    add_face(1, 3, 2)
    seed_set = {(round(p[0], 4), round(p[1], 4), round(p[2], 4)) for p in verts}
    for p in pts:
        k = (round(p[0], 4), round(p[1], 4), round(p[2], 4))
        if k in seed_set:
            continue
        vis = [i for i, f in enumerate(faces) if _dot(_normal(verts, f), _sub(p, verts[f[0]])) > 1e-6]
        if not vis:
            continue
        vis_set = set(vis)
        ec = {}
        for i in vis:
            a, b, c = faces[i]
            for u, v in ((a, b), (b, c), (c, a)):
                ec[(u, v)] = ec.get((u, v), 0) + 1
        horizon = [(u, v) for (u, v) in ec if (v, u) not in ec]
        faces = [f for i, f in enumerate(faces) if i not in vis_set]
        vi = len(verts)
        verts.append(p)
        for u, v in horizon:
            add_face(u, v, vi)
    out_f = [(a, b, c, col, None) for a, b, c in faces]
    return verts, out_f


# ------------------------------------------------------------------ native importers

def _parse_mtl(path):
    mats = {}
    if not os.path.exists(path):
        return mats
    cur = None
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        for line in fh:
            tok = line.strip().split()
            if not tok:
                continue
            if tok[0] == "newmtl" and len(tok) >= 2:
                cur = tok[1]
            elif tok[0] == "Kd" and cur and len(tok) >= 4:
                r, g, b = (max(0, min(255, round(float(tok[i]) * 255))) for i in (1, 2, 3))
                mats[cur] = (r << 16) | (g << 8) | b
    return mats


def load_obj(path, name):
    raw_v, faces, mats, cur_col = [], [], {}, 0xA0A8B8
    base = os.path.dirname(path)
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        for line in fh:
            tok = line.strip().split()
            if not tok or tok[0].startswith("#"):
                continue
            if tok[0] == "mtllib" and len(tok) >= 2:
                mats.update(_parse_mtl(os.path.join(base, " ".join(tok[1:]))))
            elif tok[0] == "usemtl" and len(tok) >= 2:
                cur_col = mats.get(tok[1], cur_col)
            elif tok[0] == "v" and len(tok) >= 4:
                raw_v.append((float(tok[1]), float(tok[2]), float(tok[3])))
            elif tok[0] == "f" and len(tok) >= 4:
                idx = []
                for t in tok[1:]:
                    vi = int(t.split("/")[0])
                    idx.append(vi - 1 if vi > 0 else len(raw_v) + vi)
                for k in range(1, len(idx) - 1):
                    faces.append((idx[0], idx[k], idx[k + 1], cur_col, None))
    v, f = _weld(raw_v, faces)
    return [{"name": name[:15], "verts": v, "faces": f, "flags": 0}]


def load_stl(path, name):
    with open(path, "rb") as fh:
        data = fh.read()
    verts, faces = [], []
    is_bin = False
    if len(data) >= 84:
        ntri = struct.unpack_from("<I", data, 80)[0]
        if len(data) == 84 + ntri * 50:
            is_bin = True
    if is_bin:
        ntri = struct.unpack_from("<I", data, 80)[0]
        off = 84
        for _ in range(ntri):
            vals = struct.unpack_from("<12fH", data, off)
            off += 50
            b = len(verts)
            verts.extend([vals[3:6], vals[6:9], vals[9:12]])
            faces.append((b, b + 1, b + 2, 0xA0A8B8, None))
    else:
        txt = data.decode("utf-8", errors="replace")
        tri = []
        for line in txt.splitlines():
            tok = line.strip().split()
            if len(tok) >= 4 and tok[0].lower() == "vertex":
                tri.append((float(tok[1]), float(tok[2]), float(tok[3])))
                if len(tri) == 3:
                    b = len(verts)
                    verts.extend(tri)
                    faces.append((b, b + 1, b + 2, 0xA0A8B8, None))
                    tri = []
    v, f = _weld(verts, faces)
    return [{"name": name[:15], "verts": v, "faces": f, "flags": 0}]


def load_ply(path, name):
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        lines = [ln.strip() for ln in fh]
    nv, nf, i, props = 0, 0, 0, []
    in_vert = False
    while i < len(lines):
        ln = lines[i]; i += 1
        if ln == "end_header":
            break
        tok = ln.split()
        if not tok:
            continue
        if tok[0] == "element" and len(tok) >= 3:
            if tok[1] == "vertex":
                nv = int(tok[2]); in_vert = True
            elif tok[1] == "face":
                nf = int(tok[2]); in_vert = False
        elif tok[0] == "property" and in_vert and len(tok) >= 3:
            props.append(tok[-1])
    raw_v, vcols = [], []
    ri = props.index("red") if "red" in props else -1
    gi = props.index("green") if "green" in props else -1
    bi = props.index("blue") if "blue" in props else -1
    for _ in range(nv):
        tok = lines[i].split(); i += 1
        raw_v.append((float(tok[0]), float(tok[1]), float(tok[2])))
        if ri >= 0 and gi >= 0 and bi >= 0 and max(ri, gi, bi) < len(tok):
            c = (int(float(tok[ri])) << 16) | (int(float(tok[gi])) << 8) | int(float(tok[bi]))
            vcols.append(c)
        else:
            vcols.append(0xA0A8B8)
    faces = []
    for _ in range(nf):
        tok = lines[i].split(); i += 1
        cnt = int(tok[0])
        idx = [int(tok[1 + k]) for k in range(cnt)]
        for k in range(1, len(idx) - 1):
            col = vcols[idx[0]] if idx[0] < len(vcols) else 0xA0A8B8
            faces.append((idx[0], idx[k], idx[k + 1], col, None))
    v, f = _weld(raw_v, faces)
    return [{"name": name[:15], "verts": v, "faces": f, "flags": 0}]


def eval_pipe_script(text, name):
    """Minimal clean-room parametric pipe script evaluator (box, cyl, cone, sphere, torus)."""
    parts = {}
    all_v, all_f = [], []
    def merge_into(dst_v, dst_f, v, f):
        b = len(dst_v)
        dst_v.extend(v)
        for t in f:
            dst_f.append((t[0] + b, t[1] + b, t[2] + b, t[3], None))
    def parse_call(s):
        m = re.match(r"^\s*([a-zA-Z_]\w*)\s*\((.*)\)\s*$", s)
        if m:
            fn, arg_s = m.group(1), m.group(2).strip()
            raw_args = [a.strip() for a in arg_s.split(",")] if arg_s else []
        else:
            toks = s.strip().split()
            if not toks or not re.match(r"^[a-zA-Z_]\w*$", toks[0]):
                raise ValueError(f"bad pipe expression: {s!r}")
            fn, raw_args = toks[0], toks[1:]
        args = []
        for a in raw_args:
            if a.startswith("0x") or a.startswith("0X"):
                args.append(int(a, 16))
            elif fn in ("color", "colour") and re.match(r"^#?[0-9a-fA-F]{6}$", a):
                args.append(int(a.lstrip("#"), 16))
            else:
                try:
                    args.append(float(a))
                except ValueError:
                    args.append(a)
        return fn, args

    last_part = None
    for raw_stmt in re.split(r"[;\n]+", text):
        stmt = raw_stmt.split("#", 1)[0].strip()
        if not stmt:
            continue
        assign = None
        if "=" in stmt and not stmt.startswith("="):
            left, right = stmt.split("=", 1)
            if re.match(r"^[a-zA-Z_]\w*$", left.strip()):
                assign, stmt = left.strip(), right.strip()
        stages = [st.strip() for st in stmt.split("|") if st.strip()]
        fn, args = parse_call(stages[0])
        if fn == "box":
            w = args[0] if len(args) > 0 else 1.0
            h = args[1] if len(args) > 1 else w
            d = args[2] if len(args) > 2 else w
            v, f = _prim_box(0, 0, 0, w, h, d)
        elif fn == "cyl":
            r = args[0] if len(args) > 0 else 0.5
            h = args[1] if len(args) > 1 else 1.0
            segs = args[2] if len(args) > 2 else 8
            v, f = _prim_cyl(0, 0, 0, r, r, h, segs)
        elif fn == "cone":
            r0 = args[0] if len(args) > 0 else 0.5
            r1 = args[1] if len(args) > 1 else 0.0
            h = args[2] if len(args) > 2 else 1.0
            segs = args[3] if len(args) > 3 else 8
            v, f = _prim_cyl(0, 0, 0, r0, r1, h, segs)
        elif fn == "sphere":
            r = args[0] if len(args) > 0 else 0.5
            segs = max(4, min(24, int(args[1] if len(args) > 1 else 8)))
            rings = max(3, segs // 2)
            v = [(0.0, r, 0.0)]
            for ri in range(1, rings):
                a = ri / rings * math.pi
                for s in range(segs):
                    b = s / segs * 2.0 * math.pi
                    v.append((r * math.sin(a) * math.cos(b), r * math.cos(a), r * math.sin(a) * math.sin(b)))
            v.append((0.0, -r, 0.0))
            last = len(v) - 1
            f = []
            def at(ri, s): return 1 + (ri - 1) * segs + (s % segs)
            for s in range(segs):
                f.append((0, at(1, s), at(1, s + 1), 0x8090A0, None))
                f.append((last, at(rings - 1, s + 1), at(rings - 1, s), 0x8090A0, None))
                for ri in range(1, rings - 1):
                    f.append((at(ri, s), at(ri + 1, s), at(ri + 1, s + 1), 0x8090A0, None))
                    f.append((at(ri, s), at(ri + 1, s + 1), at(ri, s + 1), 0x8090A0, None))
        elif fn == "torus":
            R = args[0] if len(args) > 0 else 0.35
            r = args[1] if len(args) > 1 else 0.15
            segs = max(6, min(24, int(args[2] if len(args) > 2 else 12)))
            rings = max(4, int(args[3] if len(args) > 3 else 6))
            v, f = [], []
            for s in range(segs):
                a = s / segs * 2.0 * math.pi
                ca, sa = math.cos(a), math.sin(a)
                for j in range(rings):
                    b = j / rings * 2.0 * math.pi
                    rr = R + r * math.cos(b)
                    v.append((rr * ca, r * math.sin(b), rr * sa))
            for s in range(segs):
                sn = (s + 1) % segs
                ac = (s + 0.5) / segs * 2.0 * math.pi
                hint = (R * math.cos(ac), 0.0, R * math.sin(ac))
                for j in range(rings):
                    jn = (j + 1) % rings
                    i00, i10, i11, i01 = s * rings + j, sn * rings + j, sn * rings + jn, s * rings + jn
                    for a, b, c in ((i00, i10, i11), (i00, i11, i01)):
                        n = _normal(v, (a, b, c))
                        mid = tuple((v[a][k] + v[b][k] + v[c][k]) / 3.0 - hint[k] for k in range(3))
                        if _dot(n, mid) < 0:
                            b, c = c, b
                        f.append((a, b, c, 0x8090A0, None))
        else:
            raise ValueError(f"unsupported primitive in native pipe evaluator: {fn}")

        for st in stages[1:]:
            op, oargs = parse_call(st)
            if op == "move":
                dx = oargs[0] if len(oargs) > 0 else 0.0
                dy = oargs[1] if len(oargs) > 1 else 0.0
                dz = oargs[2] if len(oargs) > 2 else 0.0
                v = [(p[0] + dx, p[1] + dy, p[2] + dz) for p in v]
            elif op == "scale":
                sx = oargs[0] if len(oargs) > 0 else 1.0
                sy = oargs[1] if len(oargs) > 1 else sx
                sz = oargs[2] if len(oargs) > 2 else sx
                v = [(p[0] * sx, p[1] * sy, p[2] * sz) for p in v]
            elif op in ("color", "colour"):
                col = int(oargs[0]) & 0xFFFFFF
                f = [(t[0], t[1], t[2], col, None) for t in f]
            elif op == "ground":
                y0 = oargs[0] if len(oargs) > 0 else 0.0
                lo, _ = _bounds(v)
                dy = y0 - lo[1]
                v = [(p[0], p[1] + dy, p[2]) for p in v]
            elif op == "on":
                ref = parts.get(oargs[0]) if oargs else last_part
                if ref:
                    _, rhi = _bounds(ref[0])
                    lo, _ = _bounds(v)
                    dy = rhi[1] - lo[1]
                    v = [(p[0], p[1] + dy, p[2]) for p in v]
            elif op == "array":
                cnt = max(2, min(32, int(oargs[0])))
                dx = oargs[1] if len(oargs) > 1 else 1.0
                dy = oargs[2] if len(oargs) > 2 else 0.0
                dz = oargs[3] if len(oargs) > 3 else 0.0
                bv, bf = list(v), list(f)
                for c in range(1, cnt):
                    sv = [(p[0] + dx * c, p[1] + dy * c, p[2] + dz * c) for p in bv]
                    merge_into(v, f, sv, bf)
            elif op == "radial":
                cnt = max(2, min(32, int(oargs[0])))
                bv, bf = list(v), list(f)
                for c in range(1, cnt):
                    ang = c / cnt * 2.0 * math.pi
                    ca, sa = math.cos(ang), math.sin(ang)
                    sv = [(p[0] * ca + p[2] * sa, p[1], -p[0] * sa + p[2] * ca) for p in bv]
                    merge_into(v, f, sv, bf)
        if assign:
            parts[assign] = (v, f)
        last_part = (v, f)
        merge_into(all_v, all_f, v, f)
    if not all_f:
        raise ValueError("empty pipe script")
    return [{"name": name[:15], "verts": all_v, "faces": all_f, "flags": 0}]


# ------------------------------------------------------------------ optional external sculta bridge

def _convert_via_sculta(src, sculta_bin, ext, name):
    with tempfile.TemporaryDirectory() as td:
        tmp_glb = os.path.join(td, "out.glb")
        if ext == ".sculta":
            cmd = [sculta_bin, "eval", "--strict", "--out", tmp_glb, src]
        else:
            cmd = [sculta_bin, "convert", src, "-o", tmp_glb]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            raise RuntimeError(f"external sculta failed ({r.returncode}): {r.stderr or r.stdout}")
        with open(tmp_glb, "rb") as fh:
            data = fh.read()
        models = bmmesh.glb_models(data)[0]
        if not models:
            raise RuntimeError("external sculta produced no meshes")
        if len(models) == 1:
            models[0]["name"] = name[:15]
        return models


def main(argv=None):
    ap = argparse.ArgumentParser(description="Convert 3D models or parametric pipe scripts to BMRES .bmm")
    ap.add_argument("input", help="Input file (.obj, .stl, .ply, .glb, .pipe, .sculta, or Sculta format)")
    ap.add_argument("-o", "--output", required=True, help="Output .bmm path")
    ap.add_argument("--name", help="Model name (default: input stem, max 15 chars)")
    ap.add_argument("--height", type=float, default=2.0, help="Target height in blocks (0 keeps scale)")
    ap.add_argument("--faces", type=int, default=0, help="Optional max triangle budget (simple clustering)")
    ap.add_argument("--lint", action="store_true", help="Print watertight/winding diagnostics")
    ap.add_argument("--lods", action="store_true", help="Emit _l1 (50%%) and _l2 (25%%) LOD models")
    ap.add_argument("--hull", choices=("box", "cylinder", "hull"), help="Emit _col solid collision hull")
    ap.add_argument("--sculta-bin", help="Optional path to external sculta CLI binary")
    args = ap.parse_args(argv)

    ext = os.path.splitext(args.input)[1].lower()
    stem = (args.name or os.path.splitext(os.path.basename(args.input))[0])[:15]
    sculta_bin = args.sculta_bin or shutil.which("sculta")

    if ext in EXT_VIA_SCULTA or (ext == ".sculta" and args.sculta_bin):
        if not sculta_bin:
            sys.stderr.write(f"error: {ext} requires external sculta CLI (--sculta-bin or PATH)\n")
            return 2
        models = _convert_via_sculta(args.input, sculta_bin, ext, stem)
    elif ext == ".obj":
        models = load_obj(args.input, stem)
    elif ext == ".stl":
        models = load_stl(args.input, stem)
    elif ext == ".ply":
        models = load_ply(args.input, stem)
    elif ext == ".glb":
        with open(args.input, "rb") as fh:
            models = bmmesh.glb_models(fh.read())[0]
        if len(models) == 1:
            models[0]["name"] = stem
    elif ext in (".pipe", ".sculta"):
        with open(args.input, "r", encoding="utf-8") as fh:
            models = eval_pipe_script(fh.read(), stem)
    else:
        sys.stderr.write(f"error: unsupported extension {ext}\n")
        return 2

    out_models = []
    for m in models:
        _frame(m, args.height)
        if args.faces and args.faces > 0 and len(m["faces"]) > args.faces:
            m = _decimate_grid_cluster(m, args.faces)
        if args.lint:
            info = lint_model(m)
            wt = "OK" if info["watertight"] else f"OPEN(b={info['boundary_edges']},nm={info['non_manifold_edges']},deg={info['degenerate_faces']})"
            print(f"lint {m['name']}: V={info['verts']} F={info['faces']} WT={wt} vol={info['volume']:.4f}")
        out_models.append(m)
        base = m["name"][:11]
        if args.lods and len(m["faces"]) >= 8:
            l1 = _decimate_grid_cluster(m, max(4, len(m["faces"]) // 2))
            l1["name"] = base + "_l1"
            l2 = _decimate_grid_cluster(m, max(4, len(m["faces"]) // 4))
            l2["name"] = base + "_l2"
            out_models.extend([l1, l2])
        if args.hull:
            out_models.append(make_collision_hull(m, args.hull, base + "_col"))

    mesh_body = bmmesh.encode(out_models, inset=0.25)
    fobj = bmres.File(bmres.MODEL, name=stem, author="", sections=[[bmres.SEC_MESH, mesh_body]])
    bmres.check(fobj, args.output)
    os.makedirs(os.path.dirname(os.path.abspath(args.output)), exist_ok=True)
    bmres.write(args.output, fobj)
    print(f"wrote {args.output}: {len(out_models)} model(s)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
