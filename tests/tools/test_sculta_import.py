#!/usr/bin/env python3
"""Unit tests for core/tools/sculta_import.py (pure-Python clean-room importer)."""
import contextlib
import io
import json
import os
import stat
import struct
import sys
import tempfile
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "core", "scripts"))
sys.path.insert(0, os.path.join(ROOT, "core", "tools"))

import bmmesh  # noqa: E402
import bmres  # noqa: E402
import sculta_import  # noqa: E402


def _read_bmm(path):
    fobj = bmres.read(path)
    sec = dict(fobj.sections)[bmres.SEC_MESH]
    models, _inset = bmmesh.decode(sec)
    return models


def _cube_obj_and_mtl(dirpath):
    mtl = os.path.join(dirpath, "cube.mtl")
    obj = os.path.join(dirpath, "cube.obj")
    with open(mtl, "w", encoding="utf-8") as f:
        f.write("newmtl red\nKd 1.0 0.0 0.0\n")
    with open(obj, "w", encoding="utf-8") as f:
        f.write(
            "mtllib cube.mtl\n"
            "usemtl red\n"
            "v 0 0 0\nv 1 0 0\nv 1 0 1\nv 0 0 1\n"
            "v 0 1 0\nv 1 1 0\nv 1 1 1\nv 0 1 1\n"
            "f 1 3 2\nf 1 4 3\n"
            "f 5 6 7\nf 5 7 8\n"
            "f 1 2 6\nf 1 6 5\n"
            "f 2 3 7\nf 2 7 6\n"
            "f 3 4 8\nf 3 8 7\n"
            "f 4 1 5\nf 4 5 8\n"
        )
    return obj


class TestScultaImport(unittest.TestCase):
    def test_obj_mtl_lint_hull_lods(self):
        with tempfile.TemporaryDirectory() as td:
            obj = _cube_obj_and_mtl(td)
            out = os.path.join(td, "cube.bmm")
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = sculta_import.main([obj, "-o", out, "--lint", "--hull", "hull", "--lods"])
            self.assertEqual(rc, 0)
            self.assertIn("WT=OK", buf.getvalue())
            models = _read_bmm(out)
            names = [m["name"] for m in models]
            self.assertIn("cube", names)
            self.assertIn("cube_l1", names)
            self.assertIn("cube_l2", names)
            self.assertIn("cube_col", names)
            cube = next(m for m in models if m["name"] == "cube")
            self.assertEqual(len(cube["faces"]), 12)
            # Red material Kd 1 0 0 -> 0xFF0000
            self.assertEqual(cube["faces"][0][3], 0xFF0000)
            # Check raw MESH model flags for cube_col (solid bit = 2)
            raw_sec = dict(bmres.read(out).sections)[bmres.SEC_MESH]
            cnt = struct.unpack_from("<H", raw_sec, 0)[0]
            off = 8
            col_flags = 0
            for _ in range(cnt):
                mname = raw_sec[off:off + bmmesh.NAME_LEN].split(b"\0")[0].decode()
                nv, nf, mflags = struct.unpack_from("<HHI", raw_sec, off + bmmesh.NAME_LEN)
                if mname == "cube_col":
                    col_flags = mflags
                off += bmmesh.NAME_LEN + 8 + nv * 12 + nf * 24
            self.assertEqual(col_flags & 2, 2)

    def test_stl_ascii_and_binary(self):
        with tempfile.TemporaryDirectory() as td:
            ascii_stl = os.path.join(td, "tri_a.stl")
            with open(ascii_stl, "w", encoding="utf-8") as f:
                f.write(
                    "solid tri\n"
                    "  facet normal 0 0 1\n"
                    "    outer loop\n"
                    "      vertex 0 0 0\n"
                    "      vertex 1 0 0\n"
                    "      vertex 0 1 0\n"
                    "    endloop\n"
                    "  endfacet\n"
                    "endsolid tri\n"
                )
            out_a = os.path.join(td, "tri_a.bmm")
            self.assertEqual(sculta_import.main([ascii_stl, "-o", out_a, "--height", "0"]), 0)
            ma = _read_bmm(out_a)
            self.assertEqual(len(ma[0]["faces"]), 1)

            bin_stl = os.path.join(td, "tri_b.stl")
            with open(bin_stl, "wb") as f:
                f.write(b"binary stl".ljust(80, b"\x00"))
                f.write(struct.pack("<I", 1))
                f.write(struct.pack("<12fH", 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0))
            out_b = os.path.join(td, "tri_b.bmm")
            self.assertEqual(sculta_import.main([bin_stl, "-o", out_b, "--height", "0"]), 0)
            mb = _read_bmm(out_b)
            self.assertEqual(len(mb[0]["faces"]), 1)

    def test_ply_with_vertex_colors(self):
        with tempfile.TemporaryDirectory() as td:
            ply = os.path.join(td, "rgb.ply")
            with open(ply, "w", encoding="utf-8") as f:
                f.write(
                    "ply\n"
                    "format ascii 1.0\n"
                    "element vertex 3\n"
                    "property float x\nproperty float y\nproperty float z\n"
                    "property uchar red\nproperty uchar green\nproperty uchar blue\n"
                    "element face 1\n"
                    "property list uchar int vertex_indices\n"
                    "end_header\n"
                    "0 0 0 0 255 0\n"
                    "1 0 0 0 255 0\n"
                    "0 1 0 0 255 0\n"
                    "3 0 1 2\n"
                )
            out = os.path.join(td, "rgb.bmm")
            self.assertEqual(sculta_import.main([ply, "-o", out]), 0)
            models = _read_bmm(out)
            self.assertEqual(len(models[0]["faces"]), 1)
            self.assertEqual(models[0]["faces"][0][3], 0x00FF00)

    def test_pipe_script_import(self):
        with tempfile.TemporaryDirectory() as td:
            pipe = os.path.join(td, "pillar.pipe")
            with open(pipe, "w", encoding="utf-8") as f:
                f.write("cyl 0.5 2.0 8 | color 336699 | ground\n")
            out = os.path.join(td, "pillar.bmm")
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = sculta_import.main([pipe, "-o", out, "--lint", "--hull", "cylinder"])
            self.assertEqual(rc, 0)
            models = _read_bmm(out)
            names = [m["name"] for m in models]
            self.assertIn("pillar", names)
            self.assertIn("pillar_col", names)
            pillar = next(m for m in models if m["name"] == "pillar")
            self.assertGreaterEqual(len(pillar["faces"]), 16)

    def test_mock_sculta_bin_subprocess(self):
        with tempfile.TemporaryDirectory() as td:
            # Build a tiny single-triangle GLB inside the mock sculta CLI script.
            mock_bin = os.path.join(td, "mock_sculta.py")
            with open(mock_bin, "w", encoding="utf-8") as f:
                f.write(
                    "#!/usr/bin/env python3\n"
                    "import json, struct, sys\n"
                    "out = sys.argv[sys.argv.index('--out') + 1]\n"
                    "pos = struct.pack('<9f', 0,0,0, 1,0,0, 0,1,0)\n"
                    "js = json.dumps({\n"
                    "  'asset': {'version': '2.0'},\n"
                    "  'buffers': [{'byteLength': len(pos)}],\n"
                    "  'bufferViews': [{'buffer': 0, 'byteOffset': 0, 'byteLength': len(pos)}],\n"
                    "  'accessors': [{'bufferView': 0, 'componentType': 5126, 'count': 3, 'type': 'VEC3'}],\n"
                    "  'meshes': [{'primitives': [{'attributes': {'POSITION': 0}}]}],\n"
                    "  'nodes': [{'mesh': 0}], 'scenes': [{'nodes': [0]}], 'scene': 0\n"
                    "}).encode('utf-8')\n"
                    "js += b' ' * ((4 - len(js) % 4) % 4)\n"
                    "glb = (struct.pack('<III', 0x46546C67, 2, 12+8+len(js)+8+len(pos))\n"
                    "       + struct.pack('<II', len(js), 0x4E4F534A) + js\n"
                    "       + struct.pack('<II', len(pos), 0x004E4942) + pos)\n"
                    "open(out, 'wb').write(glb)\n"
                )
            os.chmod(mock_bin, os.stat(mock_bin).st_mode | stat.S_IEXEC)
            src = os.path.join(td, "demo.sculta")
            with open(src, "w", encoding="utf-8") as f:
                f.write("box 1 1 1\n")
            out = os.path.join(td, "demo.bmm")
            rc = sculta_import.main([src, "-o", out, "--sculta-bin", mock_bin, "--height", "0"])
            self.assertEqual(rc, 0)
            models = _read_bmm(out)
            self.assertEqual(len(models), 1)
            self.assertEqual(models[0]["name"], "demo")
            self.assertEqual(len(models[0]["faces"]), 1)


if __name__ == "__main__":
    unittest.main()
