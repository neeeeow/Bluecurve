#!/usr/bin/env python3
"""
Convert Adobe Illustrator (.ai / PDF 1.4+) icon sprite sheets defined by an
.icontheme file into individual QtSVG-compliant SVGs suitable for KDE Plasma,
with alias symlinks.

Usage:
    python3 icontheme_to_svg.py <icons.icontheme> <output_dir> [--image-dir DIR] [--workers N] [--threads N]

Key features:
  - Reads exact artboard/page dimensions dynamically from each .ai PDF
    (CropBox / MediaBox) and exact cell sizes/dirs from .icontheme.
  - Zero <clipPath> elements:
      * Single-path gradient fills collapse directly into <path fill="url(#...)"/>.
      * Full-canvas trivial clips are elided.
      * Remaining clip paths and PDF soft masks become standard SVG
        <mask maskUnits="userSpaceOnUse"> elements (supported by QtSVG).
  - QtSVG-safe gradients:
      * Every <linearGradient> and <radialGradient> is self-contained
        (zero href/xlink:href inheritance).
      * Accurately evaluates PDF FunctionType 0, 2 (including N != 1
        exponential midpoints), and 3 (stitching with arbitrary Encode).
  - Exact complex blend modes & transparency groups:
      * Grayscale Multiply, Screen, and HardLight over opaque backdrops are
        analytically converted into 100% pure-vector Normal-blended shapes/gradients.
      * Non-decomposable blends (Hue, Color, Overlay, colored Multiply/Screen,
        or blends over transparent/semi-transparent backdrops) are solved via
        the exact Normal-blend equivalent layer theorem using a lockstep
        high-resolution Cairo canvas and embedded as tight, lossless PNG crops.
  - Slicing & pruning:
      * Converts each .ai sheet once into a structured scene graph with exact
        bounding boxes, then slices every icon cell in parallel, discarding all
        off-cell geometry, cropping/trimming images to visible pixels, shifting
        all coordinates into clean [0, size] x [0, size] local space, and
        pruning all unreferenced <defs> (gradients and masks).
      * Creates relative symlinks for all <alias> entries defined in .icontheme
        (both same-typedir and cross-typedir e.g. ../apps/icon-foo.svg).
"""

from __future__ import annotations

import os
import sys

sys.dont_write_bytecode = True
os.environ["PYTHONDONTWRITEBYTECODE"] = "1"

import argparse
import base64
import copy
import hashlib
import io
import math
import re
import time
import zlib
from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor, as_completed
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Dict, List, Optional, Set, Tuple
from xml.etree import ElementTree as ET
from xml.sax.saxutils import escape

import cairo
import numpy as np
from PIL import Image


# ---------------------------------------------------------------------------
# Formatting & Math Helpers
# ---------------------------------------------------------------------------

def fmt(v: float, prec: int = 3) -> str:
    """Format a float compactly without trailing zeros or '-0'."""
    if abs(v) < 10 ** (-(prec + 1)):
        return "0"
    s = f"{v:.{prec}f}"
    if "." in s:
        s = s.rstrip("0").rstrip(".")
    if s == "-0":
        return "0"
    return s


def rgb_to_hex(r: float, g: float, b: float) -> str:
    ri = max(0, min(255, int(round(r * 255.0))))
    gi = max(0, min(255, int(round(g * 255.0))))
    bi = max(0, min(255, int(round(b * 255.0))))
    if (ri >> 4) == (ri & 0xF) and (gi >> 4) == (gi & 0xF) and (bi >> 4) == (bi & 0xF):
        return f"#{ri & 0xF:x}{gi & 0xF:x}{bi & 0xF:x}"
    return f"#{ri:02x}{gi:02x}{bi:02x}"


def cmyk_to_rgb(c: float, m: float, y: float, k: float) -> Tuple[float, float, float]:
    r = 1.0 - min(1.0, c + k)
    g = 1.0 - min(1.0, m + k)
    b = 1.0 - min(1.0, y + k)
    return (max(0.0, min(1.0, r)), max(0.0, min(1.0, g)), max(0.0, min(1.0, b)))


def mat_mul(m1: Tuple[float, ...], m2: Tuple[float, ...]) -> Tuple[float, float, float, float, float, float]:
    a1, b1, c1, d1, e1, f1 = m1
    a2, b2, c2, d2, e2, f2 = m2
    return (
        a1 * a2 + c1 * b2,
        b1 * a2 + d1 * b2,
        a1 * c2 + c1 * d2,
        b1 * c2 + d1 * d2,
        a1 * e2 + c1 * f2 + e1,
        b1 * e2 + d1 * f2 + f1,
    )


def mat_apply(m: Tuple[float, ...], x: float, y: float) -> Tuple[float, float]:
    return (m[0] * x + m[2] * y + m[4], m[1] * x + m[3] * y + m[5])


def mat_scale_factor(m: Tuple[float, ...]) -> float:
    sx = math.hypot(m[0], m[1])
    sy = math.hypot(m[2], m[3])
    return math.sqrt(sx * sy) if sx * sy > 0 else 1.0


def is_grayscale(rgb: Tuple[float, float, float], tol: float = 0.015) -> bool:
    return max(abs(rgb[0] - rgb[1]), abs(rgb[1] - rgb[2]), abs(rgb[0] - rgb[2])) <= tol


def bbox_intersects(
    a: Optional[Tuple[float, float, float, float]],
    b: Tuple[float, float, float, float],
    eps: float = 1e-3,
) -> bool:
    if a is None:
        return False
    return (a[2] > b[0] + eps) and (a[0] < b[2] - eps) and (a[3] > b[1] + eps) and (a[1] < b[3] - eps)


def bbox_center_in_box(
    a: Optional[Tuple[float, float, float, float]],
    box: Tuple[float, float, float, float],
) -> bool:
    """Return True iff the geometric centre of bbox `a` lies inside `box`."""
    if a is None:
        return False
    cx = 0.5 * (a[0] + a[2])
    cy = 0.5 * (a[1] + a[3])
    return (box[0] <= cx < box[2]) and (box[1] <= cy < box[3])


def bbox_intersect(
    a: Optional[Tuple[float, float, float, float]],
    b: Optional[Tuple[float, float, float, float]],
) -> Optional[Tuple[float, float, float, float]]:
    if a is None or b is None:
        return None
    x0 = max(a[0], b[0])
    y0 = max(a[1], b[1])
    x1 = min(a[2], b[2])
    y1 = min(a[3], b[3])
    if x1 <= x0 or y1 <= y0:
        return None
    return (x0, y0, x1, y1)


def bbox_union(
    a: Optional[Tuple[float, float, float, float]],
    b: Optional[Tuple[float, float, float, float]],
) -> Optional[Tuple[float, float, float, float]]:
    if a is None:
        return b
    if b is None:
        return a
    return (min(a[0], b[0]), min(a[1], b[1]), max(a[2], b[2]), max(a[3], b[3]))


def cmds_to_svg_d(cmds: List[Tuple[Any, ...]], dx: float = 0.0, dy: float = 0.0) -> str:
    """Serialize SVG-space path commands into compact 'd' string, shifted by (-dx, -dy)."""
    parts: List[str] = []
    prev_op = ""
    for cmd in cmds:
        op = cmd[0]
        if op == "M":
            parts.append(f"M{fmt(cmd[1] - dx)} {fmt(cmd[2] - dy)}")
            prev_op = "M"
        elif op == "L":
            prefix = " " if prev_op == "L" else "L"
            parts.append(f"{prefix}{fmt(cmd[1] - dx)} {fmt(cmd[2] - dy)}")
            prev_op = "L"
        elif op == "C":
            prefix = " " if prev_op == "C" else "C"
            parts.append(
                f"{prefix}{fmt(cmd[1] - dx)} {fmt(cmd[2] - dy)} "
                f"{fmt(cmd[3] - dx)} {fmt(cmd[4] - dy)} "
                f"{fmt(cmd[5] - dx)} {fmt(cmd[6] - dy)}"
            )
            prev_op = "C"
        elif op == "Z":
            parts.append("Z")
            prev_op = "Z"
    return "".join(parts)


# ---------------------------------------------------------------------------
# Pure-Python PDF 1.4+ Parser
# ---------------------------------------------------------------------------

class PDFRef:
    __slots__ = ("num", "gen")

    def __init__(self, num: int, gen: int = 0):
        self.num = num
        self.gen = gen

    def __repr__(self) -> str:
        return f"PDFRef({self.num}, {self.gen})"


class PDFName(str):
    pass


class PDFStream:
    __slots__ = ("dict", "raw", "_decoded")

    def __init__(self, d: Dict[str, Any], raw: bytes):
        self.dict = d
        self.raw = raw
        self._decoded: Optional[bytes] = None

    def get_data(self, pdf: "PDFDocument") -> bytes:
        if self._decoded is not None:
            return self._decoded
        data = self.raw
        flt = pdf.resolve(self.dict.get("Filter"))
        parms = pdf.resolve(self.dict.get("DecodeParms"))
        if flt is None:
            self._decoded = data
            return data
        filters = flt if isinstance(flt, list) else [flt]
        parms_list = parms if isinstance(parms, list) else [parms] * len(filters)
        for f, p in zip(filters, parms_list):
            fname = str(f)
            if fname in ("FlateDecode", "Fl"):
                data = _flate_decode(data, pdf.resolve(p))
            elif fname in ("ASCIIHexDecode", "AHx"):
                cleaned = re.sub(rb"\s+", b"", data).rstrip(b">")
                if len(cleaned) % 2 == 1:
                    cleaned += b"0"
                data = bytes.fromhex(cleaned.decode("ascii"))
            elif fname in ("ASCII85Decode", "A85"):
                data = base64.a85decode(data, adobe=True)
            elif fname in ("DCTDecode", "DCT"):
                pass
        self._decoded = data
        return data


def _flate_decode(raw: bytes, parms: Optional[Dict[str, Any]] = None) -> bytes:
    try:
        out = zlib.decompress(raw)
    except zlib.error:
        try:
            d = zlib.decompressobj()
            out = d.decompress(raw)
        except zlib.error:
            try:
                d = zlib.decompressobj(-zlib.MAX_WBITS)
                out = d.decompress(raw)
            except zlib.error:
                out = raw

    if isinstance(parms, dict):
        predictor = int(parms.get("Predictor", 1))
        if predictor >= 10:
            colors = int(parms.get("Colors", 1))
            bpc = int(parms.get("BitsPerComponent", 8))
            columns = int(parms.get("Columns", 1))
            out = _undo_png_predictor(out, colors, bpc, columns)
        elif predictor == 2:
            colors = int(parms.get("Colors", 1))
            bpc = int(parms.get("BitsPerComponent", 8))
            columns = int(parms.get("Columns", 1))
            out = _undo_tiff_predictor(out, colors, bpc, columns)
    return out


def _undo_png_predictor(data: bytes, colors: int, bpc: int, columns: int) -> bytes:
    bpp = max(1, (colors * bpc + 7) // 8)
    row_bytes = (columns * colors * bpc + 7) // 8
    stride = row_bytes + 1
    if stride <= 1 or len(data) < stride:
        return data
    n_rows = len(data) // stride
    out = bytearray(n_rows * row_bytes)
    prev = bytearray(row_bytes)
    for r in range(n_rows):
        off = r * stride
        ftype = data[off]
        row = bytearray(data[off + 1: off + stride])
        if ftype == 1:
            for i in range(bpp, row_bytes):
                row[i] = (row[i] + row[i - bpp]) & 0xFF
        elif ftype == 2:
            for i in range(row_bytes):
                row[i] = (row[i] + prev[i]) & 0xFF
        elif ftype == 3:
            for i in range(row_bytes):
                a = row[i - bpp] if i >= bpp else 0
                b = prev[i]
                row[i] = (row[i] + ((a + b) >> 1)) & 0xFF
        elif ftype == 4:
            for i in range(row_bytes):
                a = row[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                row[i] = (row[i] + pr) & 0xFF
        out[r * row_bytes: (r + 1) * row_bytes] = row
        prev = row
    return bytes(out)


def _undo_tiff_predictor(data: bytes, colors: int, bpc: int, columns: int) -> bytes:
    if bpc != 8:
        return data
    row_bytes = columns * colors
    n_rows = len(data) // row_bytes
    out = bytearray(data)
    for r in range(n_rows):
        base = r * row_bytes
        for i in range(colors, row_bytes):
            out[base + i] = (out[base + i] + out[base + i - colors]) & 0xFF
    return bytes(out)


_DELIMS = set(b" \t\r\n\f\x00()<>[]{}/%")


class PDFTokenizer:
    def __init__(self, data: bytes, pos: int = 0):
        self.data = data
        self.n = len(data)
        self.pos = pos

    def skip_ws(self) -> None:
        d = self.data
        n = self.n
        p = self.pos
        while p < n:
            b = d[p]
            if b in (32, 9, 10, 13, 12, 0):
                p += 1
            elif b == 37:
                nl = d.find(b"\n", p)
                cr = d.find(b"\r", p)
                if nl == -1 and cr == -1:
                    p = n
                elif nl == -1:
                    p = cr + 1
                elif cr == -1:
                    p = nl + 1
                else:
                    p = min(nl, cr) + 1
            else:
                break
        self.pos = p

    def read_object(self) -> Any:
        self.skip_ws()
        if self.pos >= self.n:
            return None
        d = self.data
        b = d[self.pos]
        if b == 60:
            if self.pos + 1 < self.n and d[self.pos + 1] == 60:
                return self.read_dict()
            return self.read_hex_string()
        if b == 91:
            return self.read_array()
        if b == 40:
            return self.read_literal_string()
        if b == 47:
            return self.read_name()
        if b in (62, 93, 41):
            self.pos += 1
            return None
        tok = self.read_token()
        if tok is None:
            return None
        if tok == b"true":
            return True
        if tok == b"false":
            return False
        if tok == b"null":
            return None
        if _is_number_bytes(tok):
            if b"." not in tok and b"e" not in tok and b"E" not in tok:
                val = int(tok)
                saved = self.pos
                self.skip_ws()
                if self.pos < self.n and (48 <= d[self.pos] <= 57):
                    tok2 = self.read_token()
                    if tok2 is not None and tok2.isdigit():
                        self.skip_ws()
                        if self.pos < self.n and d[self.pos] == 82:
                            nxt = self.pos + 1
                            if nxt >= self.n or d[nxt] in _DELIMS:
                                self.pos = nxt
                                return PDFRef(val, int(tok2))
                self.pos = saved
                return val
            return float(tok)
        return tok.decode("latin1")

    def read_token(self) -> Optional[bytes]:
        self.skip_ws()
        d = self.data
        n = self.n
        start = self.pos
        if start >= n:
            return None
        p = start
        while p < n and d[p] not in _DELIMS:
            p += 1
        self.pos = p
        return d[start:p]

    def read_name(self) -> PDFName:
        self.pos += 1
        d = self.data
        n = self.n
        out = bytearray()
        p = self.pos
        while p < n and d[p] not in _DELIMS:
            if d[p] == 35 and p + 2 < n:
                try:
                    out.append(int(d[p + 1: p + 3], 16))
                    p += 3
                    continue
                except ValueError:
                    pass
            out.append(d[p])
            p += 1
        self.pos = p
        return PDFName(out.decode("latin1"))

    def read_literal_string(self) -> bytes:
        self.pos += 1
        d = self.data
        n = self.n
        depth = 1
        out = bytearray()
        p = self.pos
        while p < n and depth > 0:
            c = d[p]
            if c == 92:
                p += 1
                if p >= n:
                    break
                ec = d[p]
                if ec == 110: out.append(10)
                elif ec == 114: out.append(13)
                elif ec == 116: out.append(9)
                elif ec == 98: out.append(8)
                elif ec == 102: out.append(12)
                elif ec in (10, 13):
                    if ec == 13 and p + 1 < n and d[p + 1] == 10:
                        p += 1
                elif 48 <= ec <= 55:
                    oct_bytes = bytes([ec])
                    for _ in range(2):
                        if p + 1 < n and 48 <= d[p + 1] <= 55:
                            p += 1
                            oct_bytes += bytes([d[p]])
                        else:
                            break
                    out.append(int(oct_bytes, 8) & 0xFF)
                else:
                    out.append(ec)
                p += 1
            elif c == 40:
                depth += 1
                out.append(c)
                p += 1
            elif c == 41:
                depth -= 1
                if depth > 0:
                    out.append(c)
                p += 1
            else:
                out.append(c)
                p += 1
        self.pos = p
        return bytes(out)

    def read_hex_string(self) -> bytes:
        self.pos += 1
        end = self.data.find(b">", self.pos)
        if end == -1:
            end = self.n
        raw = re.sub(rb"\s+", b"", self.data[self.pos:end])
        self.pos = min(self.n, end + 1)
        if len(raw) % 2 == 1:
            raw += b"0"
        try:
            return bytes.fromhex(raw.decode("ascii"))
        except ValueError:
            return b""

    def read_array(self) -> List[Any]:
        self.pos += 1
        arr = []
        while True:
            self.skip_ws()
            if self.pos >= self.n:
                break
            if self.data[self.pos] == 93:
                self.pos += 1
                break
            arr.append(self.read_object())
        return arr

    def read_dict(self) -> Dict[str, Any]:
        self.pos += 2
        res: Dict[str, Any] = {}
        while True:
            self.skip_ws()
            if self.pos >= self.n:
                break
            if self.data[self.pos] == 62 and self.pos + 1 < self.n and self.data[self.pos + 1] == 62:
                self.pos += 2
                break
            key = self.read_object()
            if key is None:
                break
            val = self.read_object()
            res[str(key)] = val
        return res


def _is_number_bytes(tok: bytes) -> bool:
    if not tok:
        return False
    b0 = tok[0]
    if not (48 <= b0 <= 57 or b0 in (43, 45, 46)):
        return False
    try:
        float(tok)
        return True
    except ValueError:
        return False


class PDFDocument:
    def __init__(self, path: str | Path):
        self.data = Path(path).read_bytes()
        self._obj_offsets: Dict[int, int] = {}
        self._cache: Dict[int, Any] = {}
        self._index_objects()

    def _index_objects(self) -> None:
        for m in re.finditer(rb"(?:^|[\r\n])(\d+)\s+(\d+)\s+obj(?:\s|<<|\[|/|\(|<|%)", self.data):
            num = int(m.group(1))
            obj_kw = self.data.find(b"obj", m.start())
            self._obj_offsets[num] = obj_kw + 3
        for num in list(self._obj_offsets.keys()):
            obj = self.get_object(num)
            if isinstance(obj, PDFStream) and obj.dict.get("Type") == "ObjStm":
                self._unpack_objstm(obj)

    def _unpack_objstm(self, stm: PDFStream) -> None:
        n = int(self.resolve(stm.dict.get("N", 0)))
        first = int(self.resolve(stm.dict.get("First", 0)))
        raw = stm.get_data(self)
        tok = PDFTokenizer(raw, 0)
        pairs = []
        for _ in range(n):
            onum = tok.read_object()
            off = tok.read_object()
            if isinstance(onum, int) and isinstance(off, int):
                pairs.append((onum, first + off))
        for onum, off in pairs:
            if onum not in self._cache and onum not in self._obj_offsets:
                sub_tok = PDFTokenizer(raw, off)
                self._cache[onum] = sub_tok.read_object()

    def get_object(self, num: int) -> Any:
        if num in self._cache:
            return self._cache[num]
        off = self._obj_offsets.get(num)
        if off is None:
            return None
        tok = PDFTokenizer(self.data, off)
        val = tok.read_object()
        tok.skip_ws()
        if isinstance(val, dict) and self.data[tok.pos: tok.pos + 6] == b"stream":
            p = tok.pos + 6
            if p < len(self.data) and self.data[p] == 13:
                p += 1
            if p < len(self.data) and self.data[p] == 10:
                p += 1
            length_obj = val.get("Length")
            length = self.resolve(length_obj) if length_obj is not None else None
            if isinstance(length, int) and p + length <= len(self.data):
                raw = self.data[p: p + length]
            else:
                end_pos = self.data.find(b"endstream", p)
                if end_pos == -1:
                    end_pos = len(self.data)
                raw = self.data[p:end_pos].rstrip(b"\r\n")
            val = PDFStream(val, raw)
        self._cache[num] = val
        return val

    def resolve(self, obj: Any) -> Any:
        seen = 0
        while isinstance(obj, PDFRef) and seen < 16:
            obj = self.get_object(obj.num)
            seen += 1
        return obj

    def get_pages(self) -> List[Dict[str, Any]]:
        catalog = None
        all_nums = sorted(set(self._obj_offsets.keys()) | set(self._cache.keys()))
        for num in all_nums:
            obj = self.get_object(num)
            if isinstance(obj, dict) and obj.get("Type") == "Catalog":
                catalog = obj
                break
        if catalog is None:
            raise ValueError("Not a valid PDF-compatible Adobe Illustrator (.ai) file: missing Catalog.")
        pages_root = self.resolve(catalog.get("Pages"))
        pages: List[Dict[str, Any]] = []

        def walk(node: Dict[str, Any], inherited: Dict[str, Any]) -> None:
            if not isinstance(node, dict):
                return
            merged = dict(inherited)
            for k in ("MediaBox", "CropBox", "Resources", "Rotate"):
                if k in node:
                    merged[k] = self.resolve(node[k])
            ntype = node.get("Type")
            if ntype == "Page":
                page = dict(node)
                for k, v in merged.items():
                    page.setdefault(k, v)
                pages.append(page)
            elif ntype == "Pages":
                kids = self.resolve(node.get("Kids", []))
                for kid in kids:
                    walk(self.resolve(kid), merged)

        walk(pages_root, {})
        return pages


def tokenize_content_stream(data: bytes) -> List[Tuple[str, List[Any]]]:
    tok = PDFTokenizer(data, 0)
    ops: List[Tuple[str, List[Any]]] = []
    stack: List[Any] = []
    n = len(data)
    while True:
        tok.skip_ws()
        if tok.pos >= n:
            break
        b = data[tok.pos]
        if b == 60:
            if tok.pos + 1 < n and data[tok.pos + 1] == 60:
                stack.append(tok.read_dict())
            else:
                stack.append(tok.read_hex_string())
        elif b == 91:
            stack.append(tok.read_array())
        elif b == 40:
            stack.append(tok.read_literal_string())
        elif b == 47:
            stack.append(tok.read_name())
        elif b in (62, 93, 41):
            tok.pos += 1
        else:
            raw = tok.read_token()
            if not raw:
                break
            if raw == b"true": stack.append(True)
            elif raw == b"false": stack.append(False)
            elif raw == b"null": stack.append(None)
            elif _is_number_bytes(raw):
                if b"." not in raw and b"e" not in raw and b"E" not in raw:
                    stack.append(int(raw))
                else:
                    stack.append(float(raw))
            else:
                op = raw.decode("latin1")
                if op == "BI":
                    end_ei = data.find(b"EI", tok.pos)
                    tok.pos = end_ei + 2 if end_ei != -1 else n
                    stack.clear()
                    continue
                ops.append((op, stack))
                stack = []
    return ops


# ---------------------------------------------------------------------------
# PDF Function Evaluator
# ---------------------------------------------------------------------------

def eval_pdf_function(pdf: PDFDocument, fn_obj: Any, t: float) -> List[float]:
    fn = pdf.resolve(fn_obj)
    if isinstance(fn, PDFStream):
        d = fn.dict
        ftype = int(d.get("FunctionType", 0))
    elif isinstance(fn, dict):
        d = fn
        ftype = int(d.get("FunctionType", 2))
    else:
        return [0.0, 0.0, 0.0]

    dom = [float(x) for x in pdf.resolve(d.get("Domain", [0.0, 1.0]))]
    t = max(dom[0], min(dom[1], t))

    if ftype == 2:
        c0 = [float(x) for x in pdf.resolve(d.get("C0", [0.0]))]
        c1 = [float(x) for x in pdf.resolve(d.get("C1", [1.0]))]
        n_exp = float(d.get("N", 1.0))
        u = (t - dom[0]) / (dom[1] - dom[0]) if dom[1] != dom[0] else 0.0
        u = max(0.0, min(1.0, u))
        w = u ** n_exp if u > 0.0 else (1.0 if n_exp == 0 else 0.0)
        return [a + w * (b - a) for a, b in zip(c0, c1)]

    if ftype == 3:
        funcs = pdf.resolve(d.get("Functions", []))
        bounds = [float(x) for x in pdf.resolve(d.get("Bounds", []))]
        encode = [float(x) for x in pdf.resolve(d.get("Encode", []))]
        k = len(funcs)
        if k == 0:
            return [0.0, 0.0, 0.0]
        idx = 0
        for bval in bounds:
            if t < bval:
                break
            idx += 1
        if idx >= k:
            idx = k - 1
        d0 = dom[0] if idx == 0 else bounds[idx - 1]
        d1 = dom[1] if idx == k - 1 else bounds[idx]
        e0 = encode[2 * idx] if 2 * idx < len(encode) else 0.0
        e1 = encode[2 * idx + 1] if 2 * idx + 1 < len(encode) else 1.0
        frac = (t - d0) / (d1 - d0) if d1 != d0 else 0.0
        t_sub = e0 + frac * (e1 - e0)
        return eval_pdf_function(pdf, funcs[idx], t_sub)

    if ftype == 0 and isinstance(fn, PDFStream):
        sizes = [int(x) for x in pdf.resolve(d.get("Size", [2]))]
        bpc = int(d.get("BitsPerSample", 8))
        rng = [float(x) for x in pdf.resolve(d.get("Range", [0.0, 1.0]))]
        enc = [float(x) for x in pdf.resolve(d.get("Encode", [0.0, sizes[0] - 1]))]
        dec = [float(x) for x in pdf.resolve(d.get("Decode", rng))]
        n_out = len(rng) // 2
        raw = fn.get_data(pdf)
        u = (t - dom[0]) / (dom[1] - dom[0]) if dom[1] != dom[0] else 0.0
        pos = max(0.0, min(sizes[0] - 1.0, enc[0] + u * (enc[1] - enc[0])))
        i0 = int(math.floor(pos))
        i1 = min(sizes[0] - 1, i0 + 1)
        frac = pos - i0
        max_val = float((1 << bpc) - 1)

        def sample(idx: int) -> List[float]:
            vals = []
            for ch in range(n_out):
                if bpc == 8:
                    s = raw[idx * n_out + ch]
                elif bpc == 16:
                    off = (idx * n_out + ch) * 2
                    s = (raw[off] << 8) | raw[off + 1]
                else:
                    s = 0
                v = dec[2 * ch] + (s / max_val) * (dec[2 * ch + 1] - dec[2 * ch])
                vals.append(max(rng[2 * ch], min(rng[2 * ch + 1], v)))
            return vals

        v0, v1 = sample(i0), sample(i1)
        return [a + frac * (b - a) for a, b in zip(v0, v1)]

    return [0.0, 0.0, 0.0]


def sample_pdf_function_stops(
    pdf: PDFDocument, fn_obj: Any, cs_name: str, cs_obj: Any = None
) -> List[Tuple[float, Tuple[float, float, float]]]:
    fn = pdf.resolve(fn_obj)

    def to_rgb(vals: List[float]) -> Tuple[float, float, float]:
        if len(vals) == 1:
            if cs_name == "Separation" and cs_obj is not None:
                return eval_separation_color(pdf, cs_obj, vals[0])
            g = max(0.0, min(1.0, vals[0]))
            return (g, g, g)
        if len(vals) == 4:
            return cmyk_to_rgb(vals[0], vals[1], vals[2], vals[3])
        if len(vals) >= 3:
            return (max(0.0, min(1.0, vals[0])), max(0.0, min(1.0, vals[1])), max(0.0, min(1.0, vals[2])))
        return (0.0, 0.0, 0.0)

    def collect_breakpoints(f_obj: Any, t_start: float, t_end: float, out_ts: List[float]) -> None:
        f = pdf.resolve(f_obj)
        d = f.dict if isinstance(f, PDFStream) else (f if isinstance(f, dict) else {})
        ft = int(d.get("FunctionType", 2))
        if ft == 2:
            n_exp = float(d.get("N", 1.0))
            out_ts.append(t_start)
            if abs(n_exp - 1.0) > 1e-3:
                for k in range(1, 7):
                    out_ts.append(t_start + (t_end - t_start) * (k / 7.0))
            out_ts.append(t_end)
        elif ft == 3:
            dom = [float(x) for x in pdf.resolve(d.get("Domain", [0.0, 1.0]))]
            bounds = [float(x) for x in pdf.resolve(d.get("Bounds", []))]
            funcs = pdf.resolve(d.get("Functions", []))
            edges = [dom[0]] + bounds + [dom[1]]
            span = dom[1] - dom[0] if dom[1] != dom[0] else 1.0
            for idx, subf in enumerate(funcs):
                a = t_start + ((edges[idx] - dom[0]) / span) * (t_end - t_start)
                b = t_start + ((edges[idx + 1] - dom[0]) / span) * (t_end - t_start)
                collect_breakpoints(subf, a, b, out_ts)
        else:
            for k in range(17):
                out_ts.append(t_start + (t_end - t_start) * (k / 16.0))

    ts: List[float] = []
    if isinstance(fn, (dict, PDFStream)):
        d = fn.dict if isinstance(fn, PDFStream) else fn
        dom = [float(x) for x in pdf.resolve(d.get("Domain", [0.0, 1.0]))]
        collect_breakpoints(fn, dom[0], dom[1], ts)
    else:
        dom = [0.0, 1.0]
        ts = [0.0, 1.0]

    ts.sort()
    clean_ts: List[float] = []
    for v in ts:
        if not clean_ts or abs(v - clean_ts[-1]) > 1e-6:
            clean_ts.append(v)

    span = dom[1] - dom[0] if dom[1] != dom[0] else 1.0
    stops: List[Tuple[float, Tuple[float, float, float]]] = []
    for t in clean_ts:
        offset = max(0.0, min(1.0, (t - dom[0]) / span))
        rgb = to_rgb(eval_pdf_function(pdf, fn_obj, t))
        stops.append((offset, rgb))

    if len(stops) > 2:
        pruned = [stops[0]]
        for i in range(1, len(stops) - 1):
            t0, c0 = pruned[-1]
            t1, c1 = stops[i]
            t2, c2 = stops[i + 1]
            if t2 > t0:
                frac = (t1 - t0) / (t2 - t0)
                interp = tuple(c0[k] + frac * (c2[k] - c0[k]) for k in range(3))
                if max(abs(c1[k] - interp[k]) for k in range(3)) < 0.002:
                    continue
            pruned.append(stops[i])
        pruned.append(stops[-1])
        stops = pruned

    return stops


def eval_separation_color(pdf: PDFDocument, cs_arr: List[Any], tint: float) -> Tuple[float, float, float]:
    if len(cs_arr) >= 4:
        alt = pdf.resolve(cs_arr[2])
        fn = cs_arr[3]
        vals = eval_pdf_function(pdf, fn, tint)
        alt_name = str(alt[0]) if isinstance(alt, list) and alt else str(alt)
        if alt_name == "DeviceCMYK" and len(vals) >= 4:
            return cmyk_to_rgb(vals[0], vals[1], vals[2], vals[3])
        if len(vals) >= 3:
            return (max(0.0, min(1.0, vals[0])), max(0.0, min(1.0, vals[1])), max(0.0, min(1.0, vals[2])))
        if len(vals) == 1:
            g = max(0.0, min(1.0, vals[0]))
            return (g, g, g)
    g = max(0.0, min(1.0, 1.0 - tint))
    return (g, g, g)


# ---------------------------------------------------------------------------
# Path Builder & Structured Scene Graph Nodes (enables exact fast slicing!)
# ---------------------------------------------------------------------------

class PathBuilder:
    def __init__(self) -> None:
        self.cmds: List[Tuple[Any, ...]] = []
        self.cur: Optional[Tuple[float, float]] = None
        self.start: Optional[Tuple[float, float]] = None

    def is_empty(self) -> bool:
        return len(self.cmds) == 0

    def move_to(self, x: float, y: float) -> None:
        self.cmds.append(("M", x, y))
        self.cur = (x, y)
        self.start = (x, y)

    def line_to(self, x: float, y: float) -> None:
        if self.cur is None:
            self.move_to(x, y)
            return
        self.cmds.append(("L", x, y))
        self.cur = (x, y)

    def curve_to(self, x1: float, y1: float, x2: float, y2: float, x3: float, y3: float) -> None:
        if self.cur is None:
            self.move_to(x1, y1)
        self.cmds.append(("C", x1, y1, x2, y2, x3, y3))
        self.cur = (x3, y3)

    def curve_v(self, x2: float, y2: float, x3: float, y3: float) -> None:
        cx, cy = self.cur if self.cur is not None else (0.0, 0.0)
        self.curve_to(cx, cy, x2, y2, x3, y3)

    def curve_y(self, x1: float, y1: float, x3: float, y3: float) -> None:
        self.curve_to(x1, y1, x3, y3, x3, y3)

    def close(self) -> None:
        self.cmds.append(("Z",))
        self.cur = self.start

    def rect(self, x: float, y: float, w: float, h: float) -> None:
        self.move_to(x, y)
        self.line_to(x + w, y)
        self.line_to(x + w, y + h)
        self.line_to(x, y + h)
        self.close()

    def project(self, ctm: Tuple[float, ...]) -> Tuple[List[Tuple[Any, ...]], Optional[Tuple[float, float, float, float]]]:
        """Project local PDF path commands into SVG coordinate space and compute bbox."""
        svg_cmds: List[Tuple[Any, ...]] = []
        minx = miny = float("inf")
        maxx = maxy = float("-inf")

        def acc(px: float, py: float) -> None:
            nonlocal minx, miny, maxx, maxy
            if px < minx: minx = px
            if px > maxx: maxx = px
            if py < miny: miny = py
            if py > maxy: maxy = py

        for cmd in self.cmds:
            op = cmd[0]
            if op in ("M", "L"):
                x, y = mat_apply(ctm, cmd[1], cmd[2])
                acc(x, y)
                svg_cmds.append((op, x, y))
            elif op == "C":
                x1, y1 = mat_apply(ctm, cmd[1], cmd[2])
                x2, y2 = mat_apply(ctm, cmd[3], cmd[4])
                x3, y3 = mat_apply(ctm, cmd[5], cmd[6])
                acc(x1, y1); acc(x2, y2); acc(x3, y3)
                svg_cmds.append(("C", x1, y1, x2, y2, x3, y3))
            elif op == "Z":
                svg_cmds.append(("Z",))

        bbox = (minx, miny, maxx, maxy) if minx <= maxx and miny <= maxy else None
        return (svg_cmds, bbox)

    def apply_to_cairo(self, ctx: cairo.Context, ctm: Tuple[float, ...]) -> None:
        ctx.new_path()
        for cmd in self.cmds:
            op = cmd[0]
            if op == "M":
                ctx.move_to(*mat_apply(ctm, cmd[1], cmd[2]))
            elif op == "L":
                ctx.line_to(*mat_apply(ctm, cmd[1], cmd[2]))
            elif op == "C":
                x1, y1 = mat_apply(ctm, cmd[1], cmd[2])
                x2, y2 = mat_apply(ctm, cmd[3], cmd[4])
                x3, y3 = mat_apply(ctm, cmd[5], cmd[6])
                ctx.curve_to(x1, y1, x2, y2, x3, y3)
            elif op == "Z":
                ctx.close_path()


@dataclass
class GradDef:
    gid: str
    tag: str  # "linearGradient" or "radialGradient"
    # Linear: (x1, y1, x2, y2); Radial: (cx, cy, r, fx, fy)
    coords: Tuple[float, ...]
    ctm: Tuple[float, float, float, float, float, float]
    stops: List[Tuple[float, str, float]]  # (offset, hex_color, opacity)

    def to_xml(self, local_id: str, dx: float = 0.0, dy: float = 0.0) -> str:
        a, b, c, d, e, f = self.ctm
        gt = f"matrix({fmt(a, 5)} {fmt(b, 5)} {fmt(c, 5)} {fmt(d, 5)} {fmt(e - dx, 4)} {fmt(f - dy, 4)})"
        stop_xml = "".join(
            f'<stop offset="{fmt(off, 4)}" stop-color="{col}"'
            + (f' stop-opacity="{fmt(op, 4)}"' if op < 0.9995 else "")
            + "/>"
            for off, col, op in self.stops
        )
        if self.tag == "linearGradient":
            x1, y1, x2, y2 = self.coords
            return (
                f'<linearGradient id="{local_id}" '
                f'x1="{fmt(x1, 4)}" y1="{fmt(y1, 4)}" x2="{fmt(x2, 4)}" y2="{fmt(y2, 4)}" '
                f'gradientUnits="userSpaceOnUse" gradientTransform="{gt}">{stop_xml}</linearGradient>'
            )
        cx, cy, r, fx, fy = self.coords
        fx_attr = f' fx="{fmt(fx, 4)}" fy="{fmt(fy, 4)}"' if (abs(fx - cx) > 1e-4 or abs(fy - cy) > 1e-4) else ""
        return (
            f'<radialGradient id="{local_id}" '
            f'cx="{fmt(cx, 4)}" cy="{fmt(cy, 4)}" r="{fmt(r, 4)}"{fx_attr} '
            f'gradientUnits="userSpaceOnUse" gradientTransform="{gt}">{stop_xml}</radialGradient>'
        )


@dataclass
class MaskDef:
    mid: str
    bx0: float
    by0: float
    bx1: float
    by1: float
    # Either a clip path mask (cmds + fill_rule) OR a luminosity SMask (sub_nodes)
    cmds: Optional[List[Tuple[Any, ...]]] = None
    fill_rule: str = "nonzero"
    sub_nodes: Optional[List[Any]] = None


@dataclass
class ClipItem:
    fill_rule: str
    bbox: Tuple[float, float, float, float]
    svg_cmds: List[Tuple[Any, ...]]
    mask_id: Optional[str] = None


@dataclass
class PathNode:
    cmds: List[Tuple[Any, ...]]
    bbox: Tuple[float, float, float, float]
    style_attrs: List[str]
    fill_grad_id: Optional[str] = None
    clips: List[str] = field(default_factory=list)  # mask IDs (outer -> inner)
    smask_id: Optional[str] = None


@dataclass
class RectNode:
    x: float
    y: float
    w: float
    h: float
    bbox: Tuple[float, float, float, float]
    fill_grad_id: str
    fill_opacity: float = 1.0
    clips: List[str] = field(default_factory=list)
    smask_id: Optional[str] = None


@dataclass
class ImageNode:
    rgba: np.ndarray  # uint8 [H, W, 4] straight RGBA (already trimmed of alpha=0 borders)
    # Transform mapping pixel [0..W, 0..H] -> SVG space
    matrix: Tuple[float, float, float, float, float, float]
    bbox: Tuple[float, float, float, float]
    opacity: float = 1.0
    clips: List[str] = field(default_factory=list)
    smask_id: Optional[str] = None
    _full_b64: Optional[str] = None


@dataclass
class TextNode:
    glyphs: List[Tuple[str, float, float]]  # (char, svg_x, svg_y) when is_simple
    full_text: str
    is_simple: bool
    matrix: Tuple[float, float, float, float, float, float]  # for non-simple fallback
    font_family: str
    font_size: float
    font_weight: str
    font_style: str
    fill: str
    fill_opacity: float
    bbox: Tuple[float, float, float, float]
    clips: List[str] = field(default_factory=list)
    smask_id: Optional[str] = None


@dataclass
class GroupNode:
    children: List[Any]
    bbox: Optional[Tuple[float, float, float, float]]
    opacity: float = 1.0
    clips: List[str] = field(default_factory=list)
    smask_id: Optional[str] = None


# ---------------------------------------------------------------------------
# Graphics State
# ---------------------------------------------------------------------------

@dataclass
class GState:
    ctm: Tuple[float, float, float, float, float, float]
    fill_rgb: Tuple[float, float, float] = (0.0, 0.0, 0.0)
    stroke_rgb: Tuple[float, float, float] = (0.0, 0.0, 0.0)
    fill_cs: Any = "DeviceGray"
    stroke_cs: Any = "DeviceGray"
    fill_alpha: float = 1.0
    stroke_alpha: float = 1.0
    blend_mode: str = "Normal"
    smask: Any = None
    ais: bool = False
    line_width: float = 1.0
    line_cap: int = 0
    line_join: int = 0
    miter_limit: float = 10.0
    dash_array: List[float] = field(default_factory=list)
    dash_phase: float = 0.0
    clips: List[ClipItem] = field(default_factory=list)
    font_name: Optional[str] = None
    font_size: float = 12.0
    char_space: float = 0.0
    word_space: float = 0.0
    horiz_scale: float = 100.0
    leading: float = 0.0
    text_rise: float = 0.0
    render_mode: int = 0

    def clone(self) -> "GState":
        g = copy.copy(self)
        g.dash_array = list(self.dash_array)
        g.clips = list(self.clips)
        return g


CAIRO_BLEND_MODES: Dict[str, Any] = {
    "Normal": cairo.OPERATOR_OVER,
    "Compatible": cairo.OPERATOR_OVER,
    "Multiply": cairo.OPERATOR_MULTIPLY,
    "Screen": cairo.OPERATOR_SCREEN,
    "Overlay": cairo.OPERATOR_OVERLAY,
    "Darken": cairo.OPERATOR_DARKEN,
    "Lighten": cairo.OPERATOR_LIGHTEN,
    "ColorDodge": cairo.OPERATOR_COLOR_DODGE,
    "ColorBurn": cairo.OPERATOR_COLOR_BURN,
    "HardLight": cairo.OPERATOR_HARD_LIGHT,
    "SoftLight": cairo.OPERATOR_SOFT_LIGHT,
    "Difference": cairo.OPERATOR_DIFFERENCE,
    "Exclusion": cairo.OPERATOR_EXCLUSION,
    "Hue": cairo.OPERATOR_HSL_HUE,
    "Saturation": cairo.OPERATOR_HSL_SATURATION,
    "Color": cairo.OPERATOR_HSL_COLOR,
    "Luminosity": cairo.OPERATOR_HSL_LUMINOSITY,
}

SVG_LINECAP = {0: "butt", 1: "round", 2: "square"}
SVG_LINEJOIN = {0: "miter", 1: "round", 2: "bevel"}
CAIRO_LINECAP = {0: cairo.LINE_CAP_BUTT, 1: cairo.LINE_CAP_ROUND, 2: cairo.LINE_CAP_SQUARE}
CAIRO_LINEJOIN = {0: cairo.LINE_JOIN_MITER, 1: cairo.LINE_JOIN_ROUND, 2: cairo.LINE_JOIN_BEVEL}


# ---------------------------------------------------------------------------
# PDF Image XObject Decoder & Helpers
# ---------------------------------------------------------------------------

def decode_pdf_image(pdf: PDFDocument, img_stm: PDFStream) -> Image.Image:
    d = img_stm.dict
    w = int(pdf.resolve(d["Width"]))
    h = int(pdf.resolve(d["Height"]))
    bpc = int(pdf.resolve(d.get("BitsPerComponent", 8)))
    cs = pdf.resolve(d.get("ColorSpace"))
    flt = pdf.resolve(d.get("Filter"))
    filters = flt if isinstance(flt, list) else ([flt] if flt else [])

    if any(str(f) in ("DCTDecode", "DCT") for f in filters):
        im = Image.open(io.BytesIO(img_stm.get_data(pdf))).convert("RGBA")
    else:
        raw = img_stm.get_data(pdf)
        im = _raw_bytes_to_pil(pdf, raw, w, h, bpc, cs, pdf.resolve(d.get("Decode")))

    smask_ref = d.get("SMask")
    if smask_ref is not None:
        smask_stm = pdf.resolve(smask_ref)
        if isinstance(smask_stm, PDFStream):
            sm_w = int(pdf.resolve(smask_stm.dict["Width"]))
            sm_h = int(pdf.resolve(smask_stm.dict["Height"]))
            sm_bpc = int(pdf.resolve(smask_stm.dict.get("BitsPerComponent", 8)))
            sm_raw = smask_stm.get_data(pdf)
            alpha_im = _raw_bytes_to_pil(pdf, sm_raw, sm_w, sm_h, sm_bpc, "DeviceGray", None).convert("L")
            if alpha_im.size != im.size:
                alpha_im = alpha_im.resize(im.size, Image.Resampling.BILINEAR)
            r, g, b, _ = im.convert("RGBA").split()
            im = Image.merge("RGBA", (r, g, b, alpha_im))

    return im.convert("RGBA")


def _raw_bytes_to_pil(
    pdf: PDFDocument, raw: bytes, w: int, h: int, bpc: int, cs: Any, decode: Any
) -> Image.Image:
    if isinstance(cs, list) and len(cs) >= 4 and str(cs[0]) == "Indexed":
        base = pdf.resolve(cs[1])
        hival = int(pdf.resolve(cs[2]))
        lookup_obj = pdf.resolve(cs[3])
        if isinstance(lookup_obj, PDFStream):
            pal = lookup_obj.get_data(pdf)
        elif isinstance(lookup_obj, bytes):
            pal = lookup_obj
        else:
            pal = bytes(lookup_obj)
        arr = np.frombuffer(raw[: w * h], dtype=np.uint8)
        if arr.size < w * h:
            arr = np.pad(arr, (0, w * h - arr.size))
        arr = np.clip(arr.reshape((h, w)), 0, hival)
        base_name = str(base[0]) if isinstance(base, list) else str(base)
        if base_name == "DeviceRGB":
            pal_arr = np.frombuffer(pal, dtype=np.uint8)
            if pal_arr.size < (hival + 1) * 3:
                pal_arr = np.pad(pal_arr, (0, (hival + 1) * 3 - pal_arr.size))
            pal_arr = pal_arr[: (hival + 1) * 3].reshape((hival + 1, 3))
            return Image.fromarray(pal_arr[arr], mode="RGB").convert("RGBA")
        if base_name == "DeviceGray":
            pal_arr = np.frombuffer(pal, dtype=np.uint8)[: hival + 1]
            return Image.fromarray(pal_arr[arr], mode="L").convert("RGBA")

    cs_name = str(cs[0]) if isinstance(cs, list) and cs else str(cs)
    if cs_name == "ICCBased" and isinstance(cs, list) and len(cs) >= 2:
        icc = pdf.resolve(cs[1])
        n_comp = int(icc.dict.get("N", 3)) if isinstance(icc, PDFStream) else 3
        cs_name = {1: "DeviceGray", 3: "DeviceRGB", 4: "DeviceCMYK"}.get(n_comp, "DeviceRGB")

    if cs_name == "DeviceGray":
        need = w * h
        buf = raw[:need] if len(raw) >= need else raw + b"\x00" * (need - len(raw))
        arr = np.frombuffer(buf, dtype=np.uint8).reshape((h, w))
        if isinstance(decode, list) and len(decode) >= 2 and float(decode[0]) > float(decode[1]):
            arr = 255 - arr
        return Image.fromarray(arr, mode="L").convert("RGBA")

    if cs_name == "DeviceCMYK":
        need = w * h * 4
        buf = raw[:need] if len(raw) >= need else raw + b"\x00" * (need - len(raw))
        cmyk = np.frombuffer(buf, dtype=np.uint8).reshape((h, w, 4)).astype(np.float32) / 255.0
        k = cmyk[:, :, 3:4]
        rgb = np.clip(1.0 - np.minimum(1.0, cmyk[:, :, :3] + k), 0.0, 1.0)
        return Image.fromarray((rgb * 255.0 + 0.5).astype(np.uint8), mode="RGB").convert("RGBA")

    need = w * h * 3
    buf = raw[:need] if len(raw) >= need else raw + b"\x00" * (need - len(raw))
    arr = np.frombuffer(buf, dtype=np.uint8).reshape((h, w, 3))
    return Image.fromarray(arr, mode="RGB").convert("RGBA")


def pil_to_cairo_surface(im: Image.Image) -> cairo.ImageSurface:
    rgba = np.array(im.convert("RGBA"), dtype=np.uint8)
    h, w, _ = rgba.shape
    a = rgba[:, :, 3:4].astype(np.uint16)
    r = ((rgba[:, :, 0:1].astype(np.uint16) * a + 127) // 255).astype(np.uint8)
    g = ((rgba[:, :, 1:2].astype(np.uint16) * a + 127) // 255).astype(np.uint8)
    b = ((rgba[:, :, 2:3].astype(np.uint16) * a + 127) // 255).astype(np.uint8)
    bgra = np.concatenate([b, g, r, rgba[:, :, 3:4]], axis=2)
    buf = bytearray(np.ascontiguousarray(bgra).tobytes())
    return cairo.ImageSurface.create_for_data(buf, cairo.FORMAT_ARGB32, w, h, w * 4)


def cairo_surface_to_premul_rgba(surf: cairo.ImageSurface) -> np.ndarray:
    surf.flush()
    w, h = surf.get_width(), surf.get_height()
    stride = surf.get_stride()
    raw = np.frombuffer(surf.get_data(), dtype=np.uint8).reshape((h, stride))
    bgra = raw[:, : w * 4].reshape((h, w, 4))
    return bgra[:, :, [2, 1, 0, 3]].astype(np.float32) / 255.0


def rgba_to_png_b64(rgba_u8: np.ndarray) -> str:
    im = Image.fromarray(rgba_u8, mode="RGBA")
    buf = io.BytesIO()
    im.save(buf, format="PNG", optimize=True, compress_level=9)
    return base64.b64encode(buf.getvalue()).decode("ascii")


# ---------------------------------------------------------------------------
# Scene Graph Serializer (supports BOTH full sheet AND cropped icon cells!)
# ---------------------------------------------------------------------------

class SceneSerializer:
    """Serializes a cropped icon cell [cx0, cy0, cx1, cy1] from the structured
    scene graph into a compact, QtSVG-compliant SVG, shifting all coordinates
    into [0, w] x [0, h] and pruning unused <defs>."""

    def __init__(
        self,
        nodes: List[Any],
        grads: Dict[str, GradDef],
        masks: Dict[str, MaskDef],
    ) -> None:
        self.nodes = nodes
        self.grads = grads
        self.masks = masks

    def render_svg(self, crop: Tuple[float, float, float, float]) -> str:
        cx0, cy0, cx1, cy1 = crop
        out_w = cx1 - cx0
        out_h = cy1 - cy0
        dx, dy = cx0, cy0
        crop_box = (cx0, cy0, cx1, cy1)

        # Per-output local ID mapping & <defs> accumulator
        grad_id_map: Dict[str, str] = {}
        mask_id_map: Dict[str, str] = {}
        defs_out: List[str] = []

        def ensure_grad(orig_gid: str) -> str:
            if orig_gid in grad_id_map:
                return grad_id_map[orig_gid]
            local_id = f"g{len(grad_id_map) + 1}"
            grad_id_map[orig_gid] = local_id
            gdef = self.grads[orig_gid]
            defs_out.append(gdef.to_xml(local_id, dx, dy))
            return local_id

        def ensure_mask(orig_mid: str) -> str:
            if orig_mid in mask_id_map:
                return mask_id_map[orig_mid]
            local_id = f"m{len(mask_id_map) + 1}"
            mask_id_map[orig_mid] = local_id
            mdef = self.masks[orig_mid]
            # Clamp mask bounds tightly to output viewport
            mx0 = max(0.0, math.floor(mdef.bx0 - dx) - 1.0)
            my0 = max(0.0, math.floor(mdef.by0 - dy) - 1.0)
            mx1 = min(out_w, math.ceil(mdef.bx1 - dx) + 1.0)
            my1 = min(out_h, math.ceil(mdef.by1 - dy) + 1.0)
            mw = max(1.0, mx1 - mx0)
            mh = max(1.0, my1 - my0)
            if mdef.cmds is not None:
                d_str = cmds_to_svg_d(mdef.cmds, dx, dy)
                fr_attr = ' fill-rule="evenodd"' if mdef.fill_rule == "evenodd" else ""
                defs_out.append(
                    f'<mask id="{local_id}" maskUnits="userSpaceOnUse" '
                    f'x="{fmt(mx0)}" y="{fmt(my0)}" width="{fmt(mw)}" height="{fmt(mh)}">'
                    f'<path d="{d_str}" fill="#fff"{fr_attr}/></mask>'
                )
            elif mdef.sub_nodes is not None:
                inner_xml = []
                for sn in mdef.sub_nodes:
                    x = emit_node(sn, require_center=False)
                    if x:
                        inner_xml.append(x)
                defs_out.append(
                    f'<mask id="{local_id}" maskUnits="userSpaceOnUse" '
                    f'x="{fmt(mx0)}" y="{fmt(my0)}" width="{fmt(mw)}" height="{fmt(mh)}">'
                    + "".join(inner_xml)
                    + "</mask>"
                )
            return local_id

        def wrap_masks(xml_str: str, clip_mids: List[str], smask_mid: Optional[str]) -> str:
            res = xml_str
            if smask_mid is not None:
                lmid = ensure_mask(smask_mid)
                res = f'<g mask="url(#{lmid})">{res}</g>'
            for mid in reversed(clip_mids):
                lmid = ensure_mask(mid)
                res = f'<g mask="url(#{lmid})">{res}</g>'
            return res

        def emit_node(node: Any, require_center: bool = True) -> Optional[str]:
            if isinstance(node, GroupNode):
                if not bbox_intersects(node.bbox, crop_box):
                    return None
                child_xmls = []
                for ch in node.children:
                    cx = emit_node(ch, require_center=require_center)
                    if cx:
                        child_xmls.append(cx)
                if not child_xmls:
                    return None
                inner = "\n".join(child_xmls)
                op_attr = f' opacity="{fmt(node.opacity, 4)}"' if node.opacity < 0.999 else ""
                wrapped = f"<g{op_attr}>\n{inner}\n</g>" if (op_attr or node.smask_id or node.clips) else inner
                return wrap_masks(wrapped, node.clips, node.smask_id)

            if require_center:
                if not bbox_center_in_box(node.bbox, crop_box):
                    return None
            elif not bbox_intersects(node.bbox, crop_box):
                return None

            if isinstance(node, PathNode):
                d_str = cmds_to_svg_d(node.cmds, dx, dy)
                if not d_str:
                    return None
                attrs = [f'd="{d_str}"']
                if node.fill_grad_id is not None:
                    lgid = ensure_grad(node.fill_grad_id)
                    attrs.append(f'fill="url(#{lgid})"')
                attrs.extend(node.style_attrs)
                return wrap_masks(f'<path {" ".join(attrs)}/>', node.clips, node.smask_id)

            if isinstance(node, RectNode):
                lgid = ensure_grad(node.fill_grad_id)
                rx = max(0.0, node.x - dx)
                ry = max(0.0, node.y - dy)
                rx1 = min(out_w, node.x + node.w - dx)
                ry1 = min(out_h, node.y + node.h - dy)
                if rx1 <= rx or ry1 <= ry:
                    return None
                op_attr = f' fill-opacity="{fmt(node.fill_opacity, 4)}"' if node.fill_opacity < 0.999 else ""
                elem = (
                    f'<rect x="{fmt(rx)}" y="{fmt(ry)}" width="{fmt(rx1 - rx)}" height="{fmt(ry1 - ry)}" '
                    f'fill="url(#{lgid})"{op_attr}/>'
                )
                return wrap_masks(elem, node.clips, node.smask_id)

            if isinstance(node, ImageNode):
                a, b, c, d, e, f = node.matrix
                ih, iw = node.rgba.shape[:2]
                op_attr = f' opacity="{fmt(node.opacity, 4)}"' if node.opacity < 0.999 else ""
                axis_aligned = abs(b) < 1e-4 and abs(c) < 1e-4 and a > 0 and d > 0

                if axis_aligned:
                    img_x0, img_y0 = e, f
                    img_x1, img_y1 = e + a * iw, f + d * ih
                    if img_x0 < cx0 - 1e-3 or img_y0 < cy0 - 1e-3 or img_x1 > cx1 + 1e-3 or img_y1 > cy1 + 1e-3:
                        # Crop pixel array tightly to this icon cell and discard if empty!
                        px0 = max(0, int(math.floor((cx0 - img_x0) / a)))
                        py0 = max(0, int(math.floor((cy0 - img_y0) / d)))
                        px1 = min(iw, int(math.ceil((cx1 - img_x0) / a)))
                        py1 = min(ih, int(math.ceil((cy1 - img_y0) / d)))
                        if px1 <= px0 or py1 <= py0:
                            return None
                        sub = node.rgba[py0:py1, px0:px1]
                        ys, xs = np.where(sub[:, :, 3] > 0)
                        if ys.size == 0:
                            return None
                        ty0, ty1 = int(ys.min()), int(ys.max()) + 1
                        tx0, tx1 = int(xs.min()), int(xs.max()) + 1
                        sub = sub[ty0:ty1, tx0:tx1]
                        nx = (img_x0 + (px0 + tx0) * a) - dx
                        ny = (img_y0 + (py0 + ty0) * d) - dy
                        nw = (tx1 - tx0) * a
                        nh = (ty1 - ty0) * d
                        b64 = rgba_to_png_b64(sub)
                    else:
                        if node._full_b64 is None:
                            node._full_b64 = rgba_to_png_b64(node.rgba)
                        b64 = node._full_b64
                        nx = img_x0 - dx
                        ny = img_y0 - dy
                        nw = a * iw
                        nh = d * ih
                    elem = (
                        f'<image x="{fmt(nx, 3)}" y="{fmt(ny, 3)}" width="{fmt(nw, 3)}" height="{fmt(nh, 3)}" '
                        f'preserveAspectRatio="none"{op_attr} xlink:href="data:image/png;base64,{b64}"/>'
                    )
                else:
                    if node._full_b64 is None:
                        node._full_b64 = rgba_to_png_b64(node.rgba)
                    b64 = node._full_b64
                    elem = (
                        f'<image x="0" y="0" width="{iw}" height="{ih}" preserveAspectRatio="none" '
                        f'transform="matrix({fmt(a, 5)} {fmt(b, 5)} {fmt(c, 5)} {fmt(d, 5)} {fmt(e - dx, 4)} {fmt(f - dy, 4)})"'
                        f'{op_attr} xlink:href="data:image/png;base64,{b64}"/>'
                    )
                return wrap_masks(elem, node.clips, node.smask_id)

            if isinstance(node, TextNode):
                op_attr = f' fill-opacity="{fmt(node.fill_opacity, 4)}"' if node.fill_opacity < 0.999 else ""
                w_attr = f' font-weight="{node.font_weight}"' if node.font_weight != "normal" else ""
                s_attr = f' font-style="{node.font_style}"' if node.font_style != "normal" else ""
                if node.is_simple and node.glyphs:
                    parts = []
                    for ch, gx, gy in node.glyphs:
                        if not ch.strip():
                            continue
                        parts.append(
                            f'<text x="{fmt(gx - dx, 3)}" y="{fmt(gy - dy, 3)}" '
                            f'font-family="{escape(node.font_family)}" font-size="{fmt(node.font_size, 3)}"'
                            f'{w_attr}{s_attr} fill="{node.fill}"{op_attr}>{escape(ch)}</text>'
                        )
                    if not parts:
                        return None
                    elem = "\n".join(parts)
                elif node.is_simple:
                    elem = (
                        f'<text x="{fmt(node.matrix[4] - dx)}" y="{fmt(node.matrix[5] - dy)}" '
                        f'font-family="{escape(node.font_family)}" font-size="{fmt(node.font_size, 3)}"'
                        f'{w_attr}{s_attr} fill="{node.fill}"{op_attr}>{escape(node.full_text)}</text>'
                    )
                else:
                    a, b, c, d, e, f = node.matrix
                    elem = (
                        f'<text x="0" y="0" transform="matrix({fmt(a, 5)} {fmt(b, 5)} {fmt(c, 5)} {fmt(d, 5)} {fmt(e - dx, 4)} {fmt(f - dy, 4)})" '
                        f'font-family="{escape(node.font_family)}" font-size="{fmt(node.font_size, 3)}"'
                        f'{w_attr}{s_attr} fill="{node.fill}"{op_attr}>{escape(node.full_text)}</text>'
                    )
                return wrap_masks(elem, node.clips, node.smask_id)

            return None

        body_out: List[str] = []
        for n in self.nodes:
            xml = emit_node(n)
            if xml:
                body_out.append(xml)

        defs_block = f"<defs>\n" + "\n".join(defs_out) + "\n</defs>\n" if defs_out else ""
        body_block = "\n".join(body_out)
        return (
            '<?xml version="1.0" encoding="UTF-8"?>\n'
            f'<svg xmlns="http://www.w3.org/2000/svg" '
            f'xmlns:xlink="http://www.w3.org/1999/xlink" '
            f'width="{fmt(out_w)}" height="{fmt(out_h)}" '
            f'viewBox="0 0 {fmt(out_w)} {fmt(out_h)}">\n'
            f'{defs_block}'
            f'{body_block}\n'
            '</svg>\n'
        )


# ---------------------------------------------------------------------------
# Main AI/PDF -> Structured Scene Graph Converter
# ---------------------------------------------------------------------------

class AIToQtSVGConverter:
    def __init__(self, pdf: PDFDocument, page_index: int = 0, blend_scale: float = 4.0):
        self.pdf = pdf
        pages = pdf.get_pages()
        if not pages or page_index >= len(pages):
            raise ValueError(f"Page {page_index} not found in document.")
        self.page = pages[page_index]

        box = self.page.get("CropBox") or self.page.get("MediaBox")
        self.x0, self.y0, self.x1, self.y1 = [float(pdf.resolve(v)) for v in box]
        self.width = self.x1 - self.x0
        self.height = self.y1 - self.y0

        max_dim = max(self.width, self.height, 1.0)
        self.scale = min(blend_scale, 4096.0 / max_dim) if max_dim * blend_scale > 4096.0 else blend_scale
        self.px_w = max(1, int(math.ceil(self.width * self.scale)))
        self.px_h = max(1, int(math.ceil(self.height * self.scale)))

        self.surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, self.px_w, self.px_h)
        self.ctx = cairo.Context(self.surface)
        self.ctx.scale(self.scale, self.scale)

        self.grads: Dict[str, GradDef] = {}
        self.masks: Dict[str, MaskDef] = {}
        self._grad_cache: Dict[str, str] = {}
        self._mask_cache: Dict[str, str] = {}
        self._grad_counter = 0
        self._mask_counter = 0

        self.stats = {
            "direct_shadings": 0,
            "masks_created": 0,
            "analytic_blends": 0,
            "composited_blends": 0,
            "images": 0,
            "paths": 0,
            "texts": 0,
        }

    def build_scene(self) -> SceneSerializer:
        contents = self.pdf.resolve(self.page.get("Contents"))
        if isinstance(contents, list):
            raw = b"\n".join(self.pdf.resolve(c).get_data(self.pdf) for c in contents)
        elif isinstance(contents, PDFStream):
            raw = contents.get_data(self.pdf)
        else:
            raw = b""

        resources = self.pdf.resolve(self.page.get("Resources", {})) or {}
        root_ctm = (1.0, 0.0, 0.0, -1.0, -self.x0, self.y1)
        state = GState(ctm=root_ctm)

        nodes: List[Any] = []
        self._exec_stream(raw, resources, state, nodes, cairo_ctx=self.ctx, emit_svg=True, analytic_mode=None)
        return SceneSerializer(nodes, self.grads, self.masks)

    # --- Defs management ---

    def _get_or_create_mask(self, clip: ClipItem) -> str:
        if clip.mask_id is not None:
            return clip.mask_id
        d_str = cmds_to_svg_d(clip.svg_cmds)
        key = f"{clip.fill_rule}|{d_str}"
        hkey = hashlib.sha1(key.encode("ascii")).hexdigest()
        if hkey in self._mask_cache:
            clip.mask_id = self._mask_cache[hkey]
            return clip.mask_id
        self._mask_counter += 1
        mid = f"m{self._mask_counter}"
        self._mask_cache[hkey] = mid
        clip.mask_id = mid
        self.masks[mid] = MaskDef(
            mid=mid,
            bx0=clip.bbox[0],
            by0=clip.bbox[1],
            bx1=clip.bbox[2],
            by1=clip.bbox[3],
            cmds=clip.svg_cmds,
            fill_rule=clip.fill_rule,
        )
        self.stats["masks_created"] += 1
        return mid

    def _clip_ids_and_bbox(
        self, raw_bbox: Optional[Tuple[float, float, float, float]], clips: List[ClipItem]
    ) -> Tuple[List[str], Optional[Tuple[float, float, float, float]]]:
        eff_bbox = raw_bbox
        mids: List[str] = []
        for c in clips:
            mids.append(self._get_or_create_mask(c))
            if eff_bbox is not None:
                eff_bbox = bbox_intersect(eff_bbox, c.bbox)
        return (mids, eff_bbox)

    def _create_gradient(
        self,
        shading_dict: Dict[str, Any],
        ctm: Tuple[float, ...],
        analytic_mode: Optional[Tuple[str, float]] = None,
    ) -> Optional[str]:
        stype = int(self.pdf.resolve(shading_dict.get("ShadingType", 0)))
        if stype not in (2, 3):
            return None

        coords = [float(self.pdf.resolve(v)) for v in self.pdf.resolve(shading_dict["Coords"])]
        cs = self.pdf.resolve(shading_dict.get("ColorSpace", "DeviceRGB"))
        cs_name = str(cs[0]) if isinstance(cs, list) and cs else str(cs)
        stops = sample_pdf_function_stops(self.pdf, shading_dict.get("Function"), cs_name, cs)

        svg_stops: List[Tuple[float, str, float]] = []
        for off, (r, g, b) in stops:
            if analytic_mode is not None:
                bm, ca = analytic_mode
                gray = (r + g + b) / 3.0
                if bm == "Multiply":
                    col, op = "#000", max(0.0, min(1.0, ca * (1.0 - gray)))
                elif bm == "Screen":
                    col, op = "#fff", max(0.0, min(1.0, ca * gray))
                elif bm == "HardLight_dark":
                    col, op = "#000", max(0.0, min(1.0, ca * (1.0 - 2.0 * gray)))
                elif bm == "HardLight_light":
                    col, op = "#fff", max(0.0, min(1.0, ca * (2.0 * gray - 1.0)))
                else:
                    col, op = rgb_to_hex(r, g, b), ca
                svg_stops.append((off, col, op))
            else:
                svg_stops.append((off, rgb_to_hex(r, g, b), 1.0))

        if stype == 2:
            tag = "linearGradient"
            gcoords = (coords[0], coords[1], coords[2], coords[3])
        else:
            tag = "radialGradient"
            x0, y0, r0, x1, y1, r1 = coords[:6]
            if r1 > 0 and r0 > 1e-6 and r0 < r1:
                ratio = r0 / r1
                remapped = []
                if svg_stops:
                    remapped.append((0.0, svg_stops[0][1], svg_stops[0][2]))
                for off, col, op in svg_stops:
                    remapped.append((ratio + off * (1.0 - ratio), col, op))
                svg_stops = remapped
            elif r0 > r1 and r0 > 0:
                x0, y0, r0, x1, y1, r1 = x1, y1, r1, x0, y0, r0
                svg_stops = [(1.0 - off, col, op) for off, col, op in reversed(svg_stops)]
            gcoords = (x1, y1, r1, x0, y0)

        gdef = GradDef(gid="", tag=tag, coords=gcoords, ctm=tuple(ctm), stops=svg_stops)
        sig = gdef.to_xml("_")
        hkey = hashlib.sha1(sig.encode("ascii")).hexdigest()
        if hkey in self._grad_cache:
            return self._grad_cache[hkey]
        self._grad_counter += 1
        gid = f"g{self._grad_counter}"
        gdef.gid = gid
        self._grad_cache[hkey] = gid
        self.grads[gid] = gdef
        return gid

    def _make_cairo_shading_pattern(
        self, shading_dict: Dict[str, Any], ctm: Tuple[float, ...]
    ) -> Optional[cairo.Pattern]:
        stype = int(self.pdf.resolve(shading_dict.get("ShadingType", 0)))
        if stype not in (2, 3):
            return None
        coords = [float(self.pdf.resolve(v)) for v in self.pdf.resolve(shading_dict["Coords"])]
        cs = self.pdf.resolve(shading_dict.get("ColorSpace", "DeviceRGB"))
        cs_name = str(cs[0]) if isinstance(cs, list) and cs else str(cs)
        stops = sample_pdf_function_stops(self.pdf, shading_dict.get("Function"), cs_name, cs)

        if stype == 2:
            pat = cairo.LinearGradient(coords[0], coords[1], coords[2], coords[3])
        else:
            pat = cairo.RadialGradient(coords[0], coords[1], coords[2], coords[3], coords[4], coords[5])
        for off, (r, g, b) in stops:
            pat.add_color_stop_rgb(off, r, g, b)
        pat.set_extend(cairo.EXTEND_PAD)
        m = cairo.Matrix(ctm[0], ctm[1], ctm[2], ctm[3], ctm[4], ctm[5])
        try:
            m.invert()
            pat.set_matrix(m)
        except cairo.Error:
            return None
        return pat

    def _is_full_canvas_rect(self, pb: PathBuilder, ctm: Tuple[float, ...]) -> bool:
        if len(pb.cmds) != 5 or [c[0] for c in pb.cmds] != ["M", "L", "L", "L", "Z"]:
            return False
        pts = [mat_apply(ctm, c[1], c[2]) for c in pb.cmds[:4]]
        ux = sorted(set(round(p[0], 2) for p in pts))
        uy = sorted(set(round(p[1], 2) for p in pts))
        return (
            len(ux) == 2 and len(uy) == 2
            and ux[0] <= 0.1 and uy[0] <= 0.1
            and ux[1] >= self.width - 0.1 and uy[1] >= self.height - 0.1
        )

    def _apply_clips_to_cairo(self, ctx: cairo.Context, clips: List[ClipItem]) -> None:
        for clip in clips:
            ctx.new_path()
            for cmd in clip.svg_cmds:
                op = cmd[0]
                if op == "M": ctx.move_to(cmd[1], cmd[2])
                elif op == "L": ctx.line_to(cmd[1], cmd[2])
                elif op == "C": ctx.curve_to(cmd[1], cmd[2], cmd[3], cmd[4], cmd[5], cmd[6])
                elif op == "Z": ctx.close_path()
            ctx.set_fill_rule(cairo.FILL_RULE_EVEN_ODD if clip.fill_rule == "evenodd" else cairo.FILL_RULE_WINDING)
            ctx.clip()

    def _check_form_analytic_blend(
        self, form_stm: PDFStream, bm: str, ca: float
    ) -> Optional[Tuple[str, float]]:
        if bm not in ("Multiply", "Screen", "HardLight"):
            return None
        d = form_stm.dict
        res = self.pdf.resolve(d.get("Resources", {})) or {}
        ops = tokenize_content_stream(form_stm.get_data(self.pdf))

        grays: List[float] = []
        for op, args in ops:
            if op == "Do":
                return None
            if op == "gs" and args:
                gs_dict = self.pdf.resolve(self.pdf.resolve(res.get("ExtGState", {})).get(str(args[-1])))
                if isinstance(gs_dict, dict):
                    if str(self.pdf.resolve(gs_dict.get("BM", "Normal"))) != "Normal":
                        return None
                    if gs_dict.get("SMask") not in (None, "None"):
                        return None
                    if abs(float(self.pdf.resolve(gs_dict.get("ca", 1.0))) - 1.0) > 1e-3:
                        return None
            elif op in ("rg", "RG") and len(args) >= 3:
                rgb = (float(args[-3]), float(args[-2]), float(args[-1]))
                if not is_grayscale(rgb):
                    return None
                grays.append((rgb[0] + rgb[1] + rgb[2]) / 3.0)
            elif op in ("g", "G") and len(args) >= 1:
                grays.append(float(args[-1]))
            elif op in ("k", "K") and len(args) >= 4:
                rgb = cmyk_to_rgb(float(args[-4]), float(args[-3]), float(args[-2]), float(args[-1]))
                if not is_grayscale(rgb):
                    return None
                grays.append((rgb[0] + rgb[1] + rgb[2]) / 3.0)
            elif op == "sh" and args:
                sh_dict = self.pdf.resolve(self.pdf.resolve(res.get("Shading", {})).get(str(args[-1])))
                if not isinstance(sh_dict, dict):
                    return None
                cs = self.pdf.resolve(sh_dict.get("ColorSpace", "DeviceRGB"))
                cs_name = str(cs[0]) if isinstance(cs, list) and cs else str(cs)
                for _, rgb in sample_pdf_function_stops(self.pdf, sh_dict.get("Function"), cs_name, cs):
                    if not is_grayscale(rgb):
                        return None
                    grays.append((rgb[0] + rgb[1] + rgb[2]) / 3.0)

        if bm == "HardLight":
            if not grays:
                return None
            if all(g <= 0.5005 for g in grays):
                return ("HardLight_dark", ca)
            if all(g >= 0.4995 for g in grays):
                return ("HardLight_light", ca)
            return None
        return (bm, ca)

    # --- Execute Content Stream ---

    def _exec_stream(
        self,
        raw: bytes,
        resources: Dict[str, Any],
        init_state: GState,
        out_nodes: List[Any],
        cairo_ctx: Optional[cairo.Context],
        emit_svg: bool,
        analytic_mode: Optional[Tuple[str, float]] = None,
    ) -> None:
        ops = tokenize_content_stream(raw)
        n_ops = len(ops)
        stack: List[GState] = []
        st = init_state.clone()
        pb = PathBuilder()
        pending_clip: Optional[str] = None
        in_text = False
        tm = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
        tlm = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)

        def get_res(category: str, name: str) -> Any:
            cat = self.pdf.resolve(resources.get(category))
            if isinstance(cat, dict):
                return self.pdf.resolve(cat.get(name))
            return None

        direct_sh_ranges = self._find_direct_shading_blocks(ops)

        i = 0
        while i < n_ops:
            if i in direct_sh_ranges:
                end_q = direct_sh_ranges[i]
                self._exec_direct_shading_block(
                    ops[i: end_q + 1], resources, st, out_nodes, cairo_ctx, emit_svg, analytic_mode
                )
                i = end_q + 1
                continue

            op, args = ops[i]
            i += 1

            if op == "q":
                stack.append(st.clone())
                if cairo_ctx is not None:
                    cairo_ctx.save()
            elif op == "Q":
                if stack:
                    st = stack.pop()
                if cairo_ctx is not None:
                    cairo_ctx.restore()
            elif op == "cm" and len(args) >= 6:
                st.ctm = mat_mul(st.ctm, tuple(float(a) for a in args[-6:]))
            elif op == "w" and args:
                st.line_width = float(args[-1])
            elif op == "J" and args:
                st.line_cap = int(args[-1])
            elif op == "j" and args:
                st.line_join = int(args[-1])
            elif op == "M" and args:
                st.miter_limit = float(args[-1])
            elif op == "d" and len(args) >= 2:
                st.dash_array = [float(x) for x in args[-2]] if isinstance(args[-2], list) else []
                st.dash_phase = float(args[-1])
            elif op == "gs" and args:
                gs_dict = get_res("ExtGState", str(args[-1]))
                if isinstance(gs_dict, dict):
                    if "ca" in gs_dict: st.fill_alpha = float(self.pdf.resolve(gs_dict["ca"]))
                    if "CA" in gs_dict: st.stroke_alpha = float(self.pdf.resolve(gs_dict["CA"]))
                    if "BM" in gs_dict:
                        bm_val = self.pdf.resolve(gs_dict["BM"])
                        st.blend_mode = str(bm_val[0]) if isinstance(bm_val, list) else str(bm_val)
                    if "SMask" in gs_dict:
                        sm_val = self.pdf.resolve(gs_dict["SMask"])
                        st.smask = None if (sm_val is None or str(sm_val) == "None") else sm_val
                    if "AIS" in gs_dict: st.ais = bool(self.pdf.resolve(gs_dict["AIS"]))
                    if "LW" in gs_dict: st.line_width = float(self.pdf.resolve(gs_dict["LW"]))
                    if "LC" in gs_dict: st.line_cap = int(self.pdf.resolve(gs_dict["LC"]))
                    if "LJ" in gs_dict: st.line_join = int(self.pdf.resolve(gs_dict["LJ"]))
                    if "ML" in gs_dict: st.miter_limit = float(self.pdf.resolve(gs_dict["ML"]))

            elif op == "g" and args:
                v = max(0.0, min(1.0, float(args[-1])))
                st.fill_cs = "DeviceGray"
                st.fill_rgb = (v, v, v)
            elif op == "G" and args:
                v = max(0.0, min(1.0, float(args[-1])))
                st.stroke_cs = "DeviceGray"
                st.stroke_rgb = (v, v, v)
            elif op == "rg" and len(args) >= 3:
                st.fill_cs = "DeviceRGB"
                st.fill_rgb = tuple(max(0.0, min(1.0, float(a))) for a in args[-3:])
            elif op == "RG" and len(args) >= 3:
                st.stroke_cs = "DeviceRGB"
                st.stroke_rgb = tuple(max(0.0, min(1.0, float(a))) for a in args[-3:])
            elif op == "k" and len(args) >= 4:
                st.fill_cs = "DeviceCMYK"
                st.fill_rgb = cmyk_to_rgb(*(float(a) for a in args[-4:]))
            elif op == "K" and len(args) >= 4:
                st.stroke_cs = "DeviceCMYK"
                st.stroke_rgb = cmyk_to_rgb(*(float(a) for a in args[-4:]))
            elif op == "cs" and args:
                cname = str(args[-1])
                cs_obj = get_res("ColorSpace", cname)
                st.fill_cs = cs_obj if cs_obj is not None else cname
            elif op == "CS" and args:
                cname = str(args[-1])
                cs_obj = get_res("ColorSpace", cname)
                st.stroke_cs = cs_obj if cs_obj is not None else cname
            elif op in ("sc", "scn") and args:
                st.fill_rgb = self._eval_sc_color(st.fill_cs, args)
            elif op in ("SC", "SCN") and args:
                st.stroke_rgb = self._eval_sc_color(st.stroke_cs, args)

            elif op == "m" and len(args) >= 2:
                pb.move_to(float(args[-2]), float(args[-1]))
            elif op == "l" and len(args) >= 2:
                pb.line_to(float(args[-2]), float(args[-1]))
            elif op == "c" and len(args) >= 6:
                pb.curve_to(*(float(a) for a in args[-6:]))
            elif op == "v" and len(args) >= 4:
                pb.curve_v(*(float(a) for a in args[-4:]))
            elif op == "y" and len(args) >= 4:
                pb.curve_y(*(float(a) for a in args[-4:]))
            elif op == "h":
                pb.close()
            elif op == "re" and len(args) >= 4:
                pb.rect(*(float(a) for a in args[-4:]))

            elif op == "W":
                pending_clip = "nonzero"
            elif op == "W*":
                pending_clip = "evenodd"

            elif op in ("S", "s", "f", "F", "f*", "B", "B*", "b", "b*", "n"):
                if op in ("s", "b", "b*"):
                    pb.close()
                do_fill = op in ("f", "F", "f*", "B", "B*", "b", "b*")
                do_stroke = op in ("S", "s", "B", "B*", "b", "b*")
                fill_rule = "evenodd" if op in ("f*", "B*", "b*") else "nonzero"

                if (do_fill or do_stroke) and not pb.is_empty():
                    self._paint_path(
                        pb, st, do_fill, do_stroke, fill_rule,
                        out_nodes, cairo_ctx, emit_svg, analytic_mode
                    )

                if pending_clip is not None and not pb.is_empty():
                    if not self._is_full_canvas_rect(pb, st.ctm):
                        svg_cmds, bbox = pb.project(st.ctm)
                        if bbox is not None:
                            st.clips.append(ClipItem(fill_rule=pending_clip, bbox=bbox, svg_cmds=svg_cmds))
                            if cairo_ctx is not None:
                                pb.apply_to_cairo(cairo_ctx, st.ctm)
                                cairo_ctx.set_fill_rule(
                                    cairo.FILL_RULE_EVEN_ODD if pending_clip == "evenodd" else cairo.FILL_RULE_WINDING
                                )
                                cairo_ctx.clip()
                    pending_clip = None
                pb = PathBuilder()

            elif op == "sh" and args:
                sh_dict = get_res("Shading", str(args[-1]))
                if isinstance(sh_dict, dict):
                    self._paint_shading(sh_dict, st, out_nodes, cairo_ctx, emit_svg, analytic_mode)

            elif op == "Do" and args:
                xobj = get_res("XObject", str(args[-1]))
                if isinstance(xobj, PDFStream):
                    sub = str(self.pdf.resolve(xobj.dict.get("Subtype", "")))
                    if sub == "Form":
                        self._exec_form(xobj, st, out_nodes, cairo_ctx, emit_svg, analytic_mode)
                    elif sub == "Image":
                        self._paint_image(xobj, st, out_nodes, cairo_ctx, emit_svg)

            elif op == "BT":
                in_text = True
                tm = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
                tlm = (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
            elif op == "ET":
                in_text = False
            elif op == "Tf" and len(args) >= 2:
                st.font_name = str(args[-2])
                st.font_size = float(args[-1])
            elif op == "Tc" and args: st.char_space = float(args[-1])
            elif op == "Tw" and args: st.word_space = float(args[-1])
            elif op == "Tz" and args: st.horiz_scale = float(args[-1])
            elif op == "TL" and args: st.leading = float(args[-1])
            elif op == "Ts" and args: st.text_rise = float(args[-1])
            elif op == "Tr" and args: st.render_mode = int(args[-1])
            elif op == "Tm" and len(args) >= 6:
                tm = tuple(float(a) for a in args[-6:])
                tlm = tm
            elif op in ("Td", "TD") and len(args) >= 2:
                tx, ty = float(args[-2]), float(args[-1])
                if op == "TD": st.leading = -ty
                tlm = mat_mul(tlm, (1.0, 0.0, 0.0, 1.0, tx, ty))
                tm = tlm
            elif op == "T*":
                tlm = mat_mul(tlm, (1.0, 0.0, 0.0, 1.0, 0.0, -st.leading))
                tm = tlm
            elif op in ("Tj", "TJ", "'", '"') and in_text:
                if op in ("'", '"'):
                    tlm = mat_mul(tlm, (1.0, 0.0, 0.0, 1.0, 0.0, -st.leading))
                    tm = tlm
                tm = self._paint_text(op, args, tm, st, resources, out_nodes, cairo_ctx, emit_svg)

    # --- Direct Shading Block Optimizer ---

    def _find_direct_shading_blocks(self, ops: List[Tuple[str, List[Any]]]) -> Dict[int, int]:
        ranges: Dict[int, int] = {}
        n = len(ops)
        i = 0
        while i < n:
            if ops[i][0] != "q":
                i += 1
                continue
            depth = 1
            j = i + 1
            path_phase = True
            has_path = False
            clip_op = None
            sh_count = 0
            valid = True
            while j < n and depth > 0:
                op = ops[j][0]
                if op == "q":
                    depth += 1
                    if path_phase:
                        valid = False
                        break
                elif op == "Q":
                    depth -= 1
                elif path_phase:
                    if op in ("m", "l", "c", "v", "y", "h", "re"):
                        has_path = True
                    elif op in ("W", "W*") and clip_op is None:
                        clip_op = op
                    elif op == "n" and clip_op is not None:
                        path_phase = False
                    else:
                        valid = False
                        break
                else:
                    if op == "sh":
                        sh_count += 1
                        if sh_count > 1:
                            valid = False
                            break
                    elif op in ("cm", "g", "G", "rg", "RG", "gs", "BX", "EX", "Tc", "Tw", "Ts", "Tz", "Tr", "TL", "w", "M", "j", "J", "d"):
                        pass
                    else:
                        valid = False
                        break
                j += 1
            if valid and depth == 0 and has_path and clip_op is not None and sh_count == 1:
                ranges[i] = j - 1
                i = j
            else:
                i += 1
        return ranges

    def _exec_direct_shading_block(
        self,
        block_ops: List[Tuple[str, List[Any]]],
        resources: Dict[str, Any],
        outer_st: GState,
        out_nodes: List[Any],
        cairo_ctx: Optional[cairo.Context],
        emit_svg: bool,
        analytic_mode: Optional[Tuple[str, float]],
    ) -> None:
        st = outer_st.clone()
        pb = PathBuilder()
        fill_rule = "nonzero"
        sh_name = None
        sh_ctm = st.ctm

        for op, args in block_ops[1:-1]:
            if op == "m" and len(args) >= 2: pb.move_to(float(args[-2]), float(args[-1]))
            elif op == "l" and len(args) >= 2: pb.line_to(float(args[-2]), float(args[-1]))
            elif op == "c" and len(args) >= 6: pb.curve_to(*(float(a) for a in args[-6:]))
            elif op == "v" and len(args) >= 4: pb.curve_v(*(float(a) for a in args[-4:]))
            elif op == "y" and len(args) >= 4: pb.curve_y(*(float(a) for a in args[-4:]))
            elif op == "h": pb.close()
            elif op == "re" and len(args) >= 4: pb.rect(*(float(a) for a in args[-4:]))
            elif op == "W*": fill_rule = "evenodd"
            elif op == "cm" and len(args) >= 6:
                st.ctm = mat_mul(st.ctm, tuple(float(a) for a in args[-6:]))
            elif op == "gs" and args:
                cat = self.pdf.resolve(resources.get("ExtGState"))
                if isinstance(cat, dict):
                    gs_dict = self.pdf.resolve(cat.get(str(args[-1])))
                    if isinstance(gs_dict, dict):
                        if "ca" in gs_dict: st.fill_alpha = float(self.pdf.resolve(gs_dict["ca"]))
                        if "BM" in gs_dict:
                            bm_val = self.pdf.resolve(gs_dict["BM"])
                            st.blend_mode = str(bm_val[0]) if isinstance(bm_val, list) else str(bm_val)
            elif op == "sh" and args:
                sh_name = str(args[-1])
                sh_ctm = st.ctm

        if sh_name is None or pb.is_empty():
            return
        sh_cat = self.pdf.resolve(resources.get("Shading"))
        if not isinstance(sh_cat, dict):
            return
        sh_dict = self.pdf.resolve(sh_cat.get(sh_name))
        if not isinstance(sh_dict, dict):
            return

        if cairo_ctx is not None:
            pat = self._make_cairo_shading_pattern(sh_dict, sh_ctm)
            if pat is not None:
                cairo_ctx.save()
                pb.apply_to_cairo(cairo_ctx, outer_st.ctm)
                cairo_ctx.set_fill_rule(
                    cairo.FILL_RULE_EVEN_ODD if fill_rule == "evenodd" else cairo.FILL_RULE_WINDING
                )
                cairo_ctx.set_source(pat)
                cairo_ctx.set_operator(CAIRO_BLEND_MODES.get(st.blend_mode, cairo.OPERATOR_OVER))
                if st.fill_alpha < 0.999:
                    cairo_ctx.clip()
                    cairo_ctx.paint_with_alpha(st.fill_alpha)
                else:
                    cairo_ctx.fill()
                cairo_ctx.restore()

        if emit_svg:
            svg_cmds, raw_bbox = pb.project(outer_st.ctm)
            gid = self._create_gradient(sh_dict, sh_ctm, analytic_mode=analytic_mode)
            if gid is not None and svg_cmds and raw_bbox is not None:
                clip_mids, eff_bbox = self._clip_ids_and_bbox(raw_bbox, outer_st.clips)
                if eff_bbox is not None:
                    style_attrs: List[str] = []
                    if fill_rule == "evenodd":
                        style_attrs.append('fill-rule="evenodd"')
                    if analytic_mode is None and st.fill_alpha < 0.999:
                        style_attrs.append(f'fill-opacity="{fmt(st.fill_alpha, 4)}"')
                    out_nodes.append(PathNode(
                        cmds=svg_cmds, bbox=eff_bbox, style_attrs=style_attrs,
                        fill_grad_id=gid, clips=clip_mids
                    ))
                    self.stats["direct_shadings"] += 1

    # --- Color Evaluation ---

    def _eval_sc_color(self, cs: Any, args: List[Any]) -> Tuple[float, float, float]:
        nums = [float(a) for a in args if isinstance(a, (int, float))]
        if isinstance(cs, list) and cs:
            cname = str(cs[0])
            if cname == "Separation" and nums:
                return eval_separation_color(self.pdf, cs, nums[-1])
            if cname == "ICCBased" and len(nums) >= 3:
                return tuple(max(0.0, min(1.0, v)) for v in nums[:3])
        if len(nums) == 1:
            g = max(0.0, min(1.0, nums[0]))
            return (g, g, g)
        if len(nums) == 3:
            return tuple(max(0.0, min(1.0, v)) for v in nums)
        if len(nums) >= 4:
            return cmyk_to_rgb(*nums[:4])
        return (0.0, 0.0, 0.0)

    def _transform_color_analytic(
        self, rgb: Tuple[float, float, float], alpha: float, analytic_mode: Optional[Tuple[str, float]]
    ) -> Tuple[str, float]:
        if analytic_mode is None:
            return (rgb_to_hex(*rgb), alpha)
        bm, ca = analytic_mode
        gray = (rgb[0] + rgb[1] + rgb[2]) / 3.0
        if bm == "Multiply": return ("#000", max(0.0, min(1.0, alpha * ca * (1.0 - gray))))
        if bm == "Screen": return ("#fff", max(0.0, min(1.0, alpha * ca * gray)))
        if bm == "HardLight_dark": return ("#000", max(0.0, min(1.0, alpha * ca * (1.0 - 2.0 * gray))))
        if bm == "HardLight_light": return ("#fff", max(0.0, min(1.0, alpha * ca * (2.0 * gray - 1.0))))
        return (rgb_to_hex(*rgb), alpha * ca)

    # --- Paint Path ---

    def _paint_path(
        self,
        pb: PathBuilder,
        st: GState,
        do_fill: bool,
        do_stroke: bool,
        fill_rule: str,
        out_nodes: List[Any],
        cairo_ctx: Optional[cairo.Context],
        emit_svg: bool,
        analytic_mode: Optional[Tuple[str, float]],
    ) -> None:
        scale_f = mat_scale_factor(st.ctm)
        sw = st.line_width * scale_f

        if cairo_ctx is not None:
            cairo_ctx.save()
            cairo_ctx.set_operator(CAIRO_BLEND_MODES.get(st.blend_mode, cairo.OPERATOR_OVER))
            pb.apply_to_cairo(cairo_ctx, st.ctm)
            if do_fill:
                cairo_ctx.set_source_rgba(st.fill_rgb[0], st.fill_rgb[1], st.fill_rgb[2], st.fill_alpha)
                cairo_ctx.set_fill_rule(
                    cairo.FILL_RULE_EVEN_ODD if fill_rule == "evenodd" else cairo.FILL_RULE_WINDING
                )
                if do_stroke: cairo_ctx.fill_preserve()
                else: cairo_ctx.fill()
            if do_stroke:
                cairo_ctx.set_source_rgba(st.stroke_rgb[0], st.stroke_rgb[1], st.stroke_rgb[2], st.stroke_alpha)
                cairo_ctx.set_line_width(sw)
                cairo_ctx.set_line_cap(CAIRO_LINECAP.get(st.line_cap, cairo.LINE_CAP_BUTT))
                cairo_ctx.set_line_join(CAIRO_LINEJOIN.get(st.line_join, cairo.LINE_JOIN_MITER))
                cairo_ctx.set_miter_limit(st.miter_limit)
                if st.dash_array:
                    cairo_ctx.set_dash([d * scale_f for d in st.dash_array], st.dash_phase * scale_f)
                cairo_ctx.stroke()
            cairo_ctx.restore()

        if not emit_svg:
            return
        svg_cmds, raw_bbox = pb.project(st.ctm)
        if not svg_cmds or raw_bbox is None:
            return

        pad = (sw * 0.6) if do_stroke else 0.0
        padded_bbox = (raw_bbox[0] - pad, raw_bbox[1] - pad, raw_bbox[2] + pad, raw_bbox[3] + pad)
        clip_mids, eff_bbox = self._clip_ids_and_bbox(padded_bbox, st.clips)
        if eff_bbox is None:
            return

        eff_analytic = analytic_mode
        if eff_analytic is None and st.blend_mode != "Normal":
            if st.blend_mode in ("Multiply", "Screen") and (not do_fill or is_grayscale(st.fill_rgb)) and (not do_stroke or is_grayscale(st.stroke_rgb)):
                eff_analytic = (st.blend_mode, 1.0)
            elif st.blend_mode == "HardLight" and (not do_fill or is_grayscale(st.fill_rgb)) and (not do_stroke or is_grayscale(st.stroke_rgb)):
                ref_rgb = st.fill_rgb if do_fill else st.stroke_rgb
                eff_analytic = ("HardLight_dark" if sum(ref_rgb) / 3.0 <= 0.5 else "HardLight_light", 1.0)

        attrs: List[str] = []
        if do_fill:
            fcol, fop = self._transform_color_analytic(st.fill_rgb, st.fill_alpha, eff_analytic)
            attrs.append(f'fill="{fcol}"')
            if fop < 0.999: attrs.append(f'fill-opacity="{fmt(fop, 4)}"')
            if fill_rule == "evenodd": attrs.append('fill-rule="evenodd"')
        else:
            attrs.append('fill="none"')

        if do_stroke:
            scol, sop = self._transform_color_analytic(st.stroke_rgb, st.stroke_alpha, eff_analytic)
            attrs.append(f'stroke="{scol}"')
            if sop < 0.999: attrs.append(f'stroke-opacity="{fmt(sop, 4)}"')
            attrs.append(f'stroke-width="{fmt(sw, 3)}"')
            if st.line_cap != 0: attrs.append(f'stroke-linecap="{SVG_LINECAP[st.line_cap]}"')
            if st.line_join != 0: attrs.append(f'stroke-linejoin="{SVG_LINEJOIN[st.line_join]}"')
            if st.line_join == 0 and abs(st.miter_limit - 4.0) > 0.05:
                attrs.append(f'stroke-miterlimit="{fmt(st.miter_limit, 2)}"')
            if st.dash_array:
                da = " ".join(fmt(d * scale_f, 2) for d in st.dash_array)
                attrs.append(f'stroke-dasharray="{da}"')
                if abs(st.dash_phase) > 1e-4:
                    attrs.append(f'stroke-dashoffset="{fmt(st.dash_phase * scale_f, 2)}"')

        out_nodes.append(PathNode(cmds=svg_cmds, bbox=eff_bbox, style_attrs=attrs, clips=clip_mids))
        self.stats["paths"] += 1

    # --- Paint Shading ---

    def _paint_shading(
        self,
        sh_dict: Dict[str, Any],
        st: GState,
        out_nodes: List[Any],
        cairo_ctx: Optional[cairo.Context],
        emit_svg: bool,
        analytic_mode: Optional[Tuple[str, float]],
    ) -> None:
        if cairo_ctx is not None:
            pat = self._make_cairo_shading_pattern(sh_dict, st.ctm)
            if pat is not None:
                cairo_ctx.save()
                cairo_ctx.set_source(pat)
                cairo_ctx.set_operator(CAIRO_BLEND_MODES.get(st.blend_mode, cairo.OPERATOR_OVER))
                if st.fill_alpha < 0.999: cairo_ctx.paint_with_alpha(st.fill_alpha)
                else: cairo_ctx.paint()
                cairo_ctx.restore()

        if not emit_svg:
            return
        gid = self._create_gradient(sh_dict, st.ctm, analytic_mode=analytic_mode)
        if gid is None:
            return
        if st.clips:
            bx0, by0, bx1, by1 = st.clips[-1].bbox
            rx, ry, rw, rh = bx0 - 1, by0 - 1, (bx1 - bx0) + 2, (by1 - by0) + 2
        else:
            rx, ry, rw, rh = 0.0, 0.0, self.width, self.height
        raw_bbox = (rx, ry, rx + rw, ry + rh)
        clip_mids, eff_bbox = self._clip_ids_and_bbox(raw_bbox, st.clips)
        if eff_bbox is None:
            return
        out_nodes.append(RectNode(
            x=rx, y=ry, w=rw, h=rh, bbox=eff_bbox, fill_grad_id=gid,
            fill_opacity=(st.fill_alpha if analytic_mode is None else 1.0),
            clips=clip_mids,
        ))

    # --- Paint Image XObject (auto-trims transparent borders!) ---

    def _paint_image(
        self,
        img_stm: PDFStream,
        st: GState,
        out_nodes: List[Any],
        cairo_ctx: Optional[cairo.Context],
        emit_svg: bool,
    ) -> None:
        pil_im = decode_pdf_image(self.pdf, img_stm)
        iw, ih = pil_im.size
        m_img_to_unit = (1.0 / iw, 0.0, 0.0, -1.0 / ih, 0.0, 1.0)
        m_img_to_svg = mat_mul(st.ctm, m_img_to_unit)

        img_has_own_smask = img_stm.dict.get("SMask") is not None
        apply_gs_smask = (st.smask is not None) and (not img_has_own_smask)

        if cairo_ctx is not None:
            surf = pil_to_cairo_surface(pil_im)
            cairo_ctx.save()
            cairo_ctx.set_operator(CAIRO_BLEND_MODES.get(st.blend_mode, cairo.OPERATOR_OVER))
            if apply_gs_smask:
                mask_surf = self._render_cairo_smask(st.smask)
                cairo_ctx.push_group()
                cairo_ctx.transform(cairo.Matrix(*m_img_to_svg))
                cairo_ctx.set_source_surface(surf, 0, 0)
                cairo_ctx.paint()
                cairo_ctx.pop_group_to_source()
                cairo_ctx.identity_matrix()
                if mask_surf is not None: cairo_ctx.mask_surface(mask_surf, 0, 0)
                else: cairo_ctx.paint_with_alpha(st.fill_alpha)
            else:
                cairo_ctx.transform(cairo.Matrix(*m_img_to_svg))
                cairo_ctx.set_source_surface(surf, 0, 0)
                if st.fill_alpha < 0.999: cairo_ctx.paint_with_alpha(st.fill_alpha)
                else: cairo_ctx.paint()
            cairo_ctx.restore()

        if not emit_svg:
            return

        # Trim fully transparent padding around the image so it never bleeds into adjacent icon cells!
        rgba = np.array(pil_im, dtype=np.uint8)
        ys, xs = np.where(rgba[:, :, 3] > 0)
        if ys.size == 0:
            return
        ty0, ty1 = int(ys.min()), int(ys.max()) + 1
        tx0, tx1 = int(xs.min()), int(xs.max()) + 1
        trimmed = np.ascontiguousarray(rgba[ty0:ty1, tx0:tx1])
        tw, th = tx1 - tx0, ty1 - ty0
        # Shift image origin in pixel space by (tx0, ty0)
        m_trimmed = mat_mul(m_img_to_svg, (1.0, 0.0, 0.0, 1.0, float(tx0), float(ty0)))

        pts = [mat_apply(m_trimmed, px, py) for px in (0.0, float(tw)) for py in (0.0, float(th))]
        raw_bbox = (min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts))
        clip_mids, eff_bbox = self._clip_ids_and_bbox(raw_bbox, st.clips)
        if eff_bbox is None:
            return

        smask_id = self._build_svg_smask(st.smask, st.ctm) if apply_gs_smask else None
        out_nodes.append(ImageNode(
            rgba=trimmed, matrix=m_trimmed, bbox=eff_bbox,
            opacity=st.fill_alpha, clips=clip_mids, smask_id=smask_id,
        ))
        self.stats["images"] += 1

    def _build_svg_smask(self, smask_dict: Any, ctm: Tuple[float, ...]) -> Optional[str]:
        if not isinstance(smask_dict, dict):
            return None
        g_form = self.pdf.resolve(smask_dict.get("G"))
        if not isinstance(g_form, PDFStream):
            return None
        bbox_arr = self.pdf.resolve(g_form.dict.get("BBox"))
        fmat = self.pdf.resolve(g_form.dict.get("Matrix"))
        m = tuple(float(v) for v in fmat) if isinstance(fmat, list) and len(fmat) == 6 else (1, 0, 0, 1, 0, 0)
        root_ctm = (1.0, 0.0, 0.0, -1.0, -self.x0, self.y1)
        form_ctm = mat_mul(root_ctm, m)

        res = self.pdf.resolve(g_form.dict.get("Resources", {})) or {}
        sub_nodes: List[Any] = []
        self._exec_stream(g_form.get_data(self.pdf), res, GState(ctm=form_ctm), sub_nodes, cairo_ctx=None, emit_svg=True)
        if not sub_nodes:
            return None

        if isinstance(bbox_arr, list) and len(bbox_arr) == 4:
            bx0, by0, bx1, by1 = [float(self.pdf.resolve(v)) for v in bbox_arr]
            pts = [mat_apply(form_ctm, x, y) for x in (bx0, bx1) for y in (by0, by1)]
            mx0, my0 = min(p[0] for p in pts), min(p[1] for p in pts)
            mx1, my1 = max(p[0] for p in pts), max(p[1] for p in pts)
        else:
            mx0, my0, mx1, my1 = 0.0, 0.0, self.width, self.height

        self._mask_counter += 1
        mid = f"m{self._mask_counter}"
        self.masks[mid] = MaskDef(mid=mid, bx0=mx0, by0=my0, bx1=mx1, by1=my1, sub_nodes=sub_nodes)
        self.stats["masks_created"] += 1
        return mid

    # --- Execute Form XObject ---

    def _form_svg_bbox(self, form_stm: PDFStream, form_ctm: Tuple[float, ...]) -> Tuple[float, float, float, float]:
        bbox_arr = self.pdf.resolve(form_stm.dict.get("BBox"))
        if isinstance(bbox_arr, list) and len(bbox_arr) == 4:
            bx0, by0, bx1, by1 = [float(self.pdf.resolve(v)) for v in bbox_arr]
            pts = [mat_apply(form_ctm, x, y) for x in (bx0, bx1) for y in (by0, by1)]
            return (min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts))
        return (0.0, 0.0, self.width, self.height)

    def _exec_form(
        self,
        form_stm: PDFStream,
        st: GState,
        out_nodes: List[Any],
        cairo_ctx: Optional[cairo.Context],
        emit_svg: bool,
        analytic_mode: Optional[Tuple[str, float]],
    ) -> None:
        d = form_stm.dict
        fmat_raw = self.pdf.resolve(d.get("Matrix"))
        fmat = tuple(float(self.pdf.resolve(v)) for v in fmat_raw) if isinstance(fmat_raw, list) and len(fmat_raw) == 6 else (1.0, 0.0, 0.0, 1.0, 0.0, 0.0)
        form_ctm = mat_mul(st.ctm, fmat)
        form_res = self.pdf.resolve(d.get("Resources", {})) or {}
        form_raw = form_stm.get_data(self.pdf)

        bm = st.blend_mode
        ca = st.fill_alpha

        # --- CASE 1: Non-Normal Blend Mode ---
        if bm != "Normal" and emit_svg and cairo_ctx is not None:
            fx0, fy0, fx1, fy1 = self._form_svg_bbox(form_stm, form_ctm)
            for clip in st.clips:
                fx0 = max(fx0, clip.bbox[0]); fy0 = max(fy0, clip.bbox[1])
                fx1 = min(fx1, clip.bbox[2]); fy1 = min(fy1, clip.bbox[3])
            fx0 = max(0.0, fx0 - 2.0); fy0 = max(0.0, fy0 - 2.0)
            fx1 = min(self.width, fx1 + 2.0); fy1 = min(self.height, fy1 + 2.0)

            px0 = max(0, int(math.floor(fx0 * self.scale)))
            py0 = max(0, int(math.floor(fy0 * self.scale)))
            px1 = min(self.px_w, int(math.ceil(fx1 * self.scale)))
            py1 = min(self.px_h, int(math.ceil(fy1 * self.scale)))
            cw, ch = px1 - px0, py1 - py0
            if cw <= 0 or ch <= 0:
                return

            src_surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, cw, ch)
            src_ctx = cairo.Context(src_surf)
            src_ctx.translate(-px0, -py0)
            src_ctx.scale(self.scale, self.scale)
            self._apply_clips_to_cairo(src_ctx, st.clips)

            if ca < 0.999:
                src_ctx.push_group()
            self._exec_stream(form_raw, form_res, GState(ctm=form_ctm), [], cairo_ctx=src_ctx, emit_svg=False)
            if ca < 0.999:
                src_ctx.pop_group_to_source()
                src_ctx.paint_with_alpha(ca)

            self.surface.flush()
            bg_surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, cw, ch)
            bg_ctx = cairo.Context(bg_surf)
            bg_ctx.set_source_surface(self.surface, -px0, -py0)
            bg_ctx.set_operator(cairo.OPERATOR_SOURCE)
            bg_ctx.paint()

            B_pre = cairo_surface_to_premul_rgba(bg_surf)
            S_pre = cairo_surface_to_premul_rgba(src_surf)
            a_s = S_pre[:, :, 3]
            a_b = B_pre[:, :, 3]

            # Update live Cairo canvas with exact PDF 1.4 blend
            cairo_ctx.save()
            cairo_ctx.identity_matrix()
            cairo_ctx.set_operator(CAIRO_BLEND_MODES.get(bm, cairo.OPERATOR_OVER))
            cairo_ctx.set_source_surface(src_surf, px0, py0)
            cairo_ctx.paint()
            cairo_ctx.restore()

            active_mask = a_s > 0.02
            if not np.any(active_mask):
                return

            # Try Analytic Pure-Vector Conversion first
            candidate_analytic = self._check_form_analytic_blend(form_stm, bm, ca)
            if candidate_analytic is not None:
                if float(np.mean(a_b[active_mask] >= 0.96)) >= 0.985:
                    sub_nodes: List[Any] = []
                    self._exec_stream(
                        form_raw, form_res, GState(ctm=form_ctm, clips=list(st.clips)),
                        sub_nodes, cairo_ctx=None, emit_svg=True, analytic_mode=candidate_analytic
                    )
                    out_nodes.extend(sub_nodes)
                    self.stats["analytic_blends"] += 1
                    return

            # Exact Normal-Blend Equivalent Layer Theorem
            res_surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, cw, ch)
            res_ctx = cairo.Context(res_surf)
            res_ctx.set_source_surface(bg_surf, 0, 0)
            res_ctx.set_operator(cairo.OPERATOR_SOURCE)
            res_ctx.paint()
            res_ctx.set_source_surface(src_surf, 0, 0)
            res_ctx.set_operator(CAIRO_BLEND_MODES.get(bm, cairo.OPERATOR_OVER))
            res_ctx.paint()
            R_pre = cairo_surface_to_premul_rgba(res_surf)

            nz = a_s > 1e-4
            a_s3 = a_s[:, :, None]
            num = R_pre[:, :, :3] - (1.0 - a_s3) * B_pre[:, :, :3]
            c_l = np.zeros_like(num)
            c_l[nz] = np.clip(num[nz] / a_s3[nz], 0.0, 1.0)
            out_rgba = np.zeros((ch, cw, 4), dtype=np.uint8)
            out_rgba[:, :, :3] = np.clip(np.round(c_l * 255.0), 0, 255).astype(np.uint8)
            out_rgba[:, :, 3] = np.clip(np.round(a_s * 255.0), 0, 255).astype(np.uint8)

            ys, xs = np.where(out_rgba[:, :, 3] > 0)
            if ys.size == 0:
                return
            ty0, ty1 = int(ys.min()), int(ys.max()) + 1
            tx0, tx1 = int(xs.min()), int(xs.max()) + 1
            cropped = np.ascontiguousarray(out_rgba[ty0:ty1, tx0:tx1])

            ix = (px0 + tx0) / self.scale
            iy = (py0 + ty0) / self.scale
            iw_svg = (tx1 - tx0) / self.scale
            ih_svg = (ty1 - ty0) / self.scale
            inv_s = 1.0 / self.scale
            out_nodes.append(ImageNode(
                rgba=cropped,
                matrix=(inv_s, 0.0, 0.0, inv_s, ix, iy),
                bbox=(ix, iy, ix + iw_svg, iy + ih_svg),
            ))
            self.stats["composited_blends"] += 1
            return

        # --- CASE 2: Normal Blend Mode (with optional group opacity ca < 1 or SMask) ---
        smask_id = self._build_svg_smask(st.smask, st.ctm) if (emit_svg and st.smask is not None) else None
        sub_nodes = []

        if cairo_ctx is not None and (ca < 0.999 or st.smask is not None):
            saved_surface, saved_ctx = self.surface, self.ctx
            grp_surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, self.px_w, self.px_h)
            grp_ctx = cairo.Context(grp_surf)
            grp_ctx.scale(self.scale, self.scale)
            self._apply_clips_to_cairo(grp_ctx, st.clips)

            self.surface, self.ctx = grp_surf, grp_ctx
            self._exec_stream(form_raw, form_res, GState(ctm=form_ctm), sub_nodes, cairo_ctx=grp_ctx, emit_svg=emit_svg, analytic_mode=analytic_mode)
            self.surface, self.ctx = saved_surface, saved_ctx

            cairo_ctx.save()
            cairo_ctx.identity_matrix()
            cairo_ctx.set_operator(CAIRO_BLEND_MODES.get(bm, cairo.OPERATOR_OVER))
            cairo_ctx.set_source_surface(grp_surf, 0, 0)
            if st.smask is not None:
                mask_surf = self._render_cairo_smask(st.smask)
                if mask_surf is not None: cairo_ctx.mask_surface(mask_surf, 0, 0)
                else: cairo_ctx.paint_with_alpha(ca)
            elif ca < 0.999:
                cairo_ctx.paint_with_alpha(ca)
            else:
                cairo_ctx.paint()
            cairo_ctx.restore()
        else:
            self._exec_stream(form_raw, form_res, GState(ctm=form_ctm, clips=list(st.clips)), sub_nodes, cairo_ctx=cairo_ctx, emit_svg=emit_svg, analytic_mode=analytic_mode)

        if emit_svg and sub_nodes:
            if ca < 0.999 or smask_id is not None:
                grp_bbox: Optional[Tuple[float, float, float, float]] = None
                for ch in sub_nodes:
                    grp_bbox = bbox_union(grp_bbox, ch.bbox)
                clip_mids, eff_bbox = self._clip_ids_and_bbox(grp_bbox, st.clips)
                if eff_bbox is not None:
                    out_nodes.append(GroupNode(
                        children=sub_nodes, bbox=eff_bbox, opacity=ca,
                        clips=clip_mids, smask_id=smask_id
                    ))
            else:
                out_nodes.extend(sub_nodes)

    def _render_cairo_smask(self, smask_dict: Any) -> Optional[cairo.ImageSurface]:
        if not isinstance(smask_dict, dict):
            return None
        g_form = self.pdf.resolve(smask_dict.get("G"))
        if not isinstance(g_form, PDFStream):
            return None
        fmat_raw = self.pdf.resolve(g_form.dict.get("Matrix"))
        fmat = tuple(float(self.pdf.resolve(v)) for v in fmat_raw) if isinstance(fmat_raw, list) and len(fmat_raw) == 6 else (1, 0, 0, 1, 0, 0)
        root_ctm = (1.0, 0.0, 0.0, -1.0, -self.x0, self.y1)
        form_ctm = mat_mul(root_ctm, fmat)
        res = self.pdf.resolve(g_form.dict.get("Resources", {})) or {}

        surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, self.px_w, self.px_h)
        ctx = cairo.Context(surf)
        ctx.scale(self.scale, self.scale)
        self._exec_stream(g_form.get_data(self.pdf), res, GState(ctm=form_ctm), [], cairo_ctx=ctx, emit_svg=False)

        rgba = cairo_surface_to_premul_rgba(surf)
        lum = np.clip(0.2126 * rgba[:, :, 0] + 0.7152 * rgba[:, :, 1] + 0.0722 * rgba[:, :, 2], 0.0, 1.0)
        alpha_u8 = np.clip(np.round(lum * 255.0), 0, 255).astype(np.uint8)
        bgra = np.zeros((self.px_h, self.px_w, 4), dtype=np.uint8)
        bgra[:, :, 3] = alpha_u8
        buf = bytearray(np.ascontiguousarray(bgra).tobytes())
        return cairo.ImageSurface.create_for_data(buf, cairo.FORMAT_ARGB32, self.px_w, self.px_h, self.px_w * 4)

    # --- Paint Text ---

    def _paint_text(
        self,
        op: str,
        args: List[Any],
        tm: Tuple[float, ...],
        st: GState,
        resources: Dict[str, Any],
        out_nodes: List[Any],
        cairo_ctx: Optional[cairo.Context],
        emit_svg: bool,
    ) -> Tuple[float, ...]:
        if not args:
            return tm
        items = args[-1] if (op == "TJ" and isinstance(args[-1], list)) else [args[-1]]
        text_str = "".join(it.decode("cp1252", errors="replace") for it in items if isinstance(it, bytes))
        if not text_str:
            return tm

        font_family = "Liberation Sans"
        font_weight = "normal"
        font_style = "normal"
        first_char = 0
        widths: Optional[List[float]] = None
        font_cat = self.pdf.resolve(resources.get("Font"))
        if isinstance(font_cat, dict) and st.font_name:
            fdict = self.pdf.resolve(font_cat.get(st.font_name))
            if isinstance(fdict, dict):
                bf = str(self.pdf.resolve(fdict.get("BaseFont", "")))
                if "+" in bf: bf = bf.split("+", 1)[1]
                low = bf.lower()
                if "bold" in low: font_weight = "bold"
                if "italic" in low or "oblique" in low: font_style = "italic"
                if "mono" in low or "courier" in low: font_family = "Liberation Mono"
                elif ("times" in low or "serif" in low) and "sans" not in low: font_family = "Liberation Serif"
                w_arr = self.pdf.resolve(fdict.get("Widths"))
                if isinstance(w_arr, list):
                    first_char = int(self.pdf.resolve(fdict.get("FirstChar", 0)))
                    widths = [float(self.pdf.resolve(v)) for v in w_arr]

        glyphs_local: List[Tuple[str, float]] = []
        cursor_x = 0.0
        hz = st.horiz_scale / 100.0
        for it in items:
            if isinstance(it, (int, float)):
                cursor_x -= (float(it) / 1000.0) * hz
            elif isinstance(it, bytes):
                for b in it:
                    ch = bytes([b]).decode("cp1252", errors="replace")
                    glyphs_local.append((ch, cursor_x))
                    adv = (widths[b - first_char] / 1000.0) if (widths is not None and first_char <= b < first_char + len(widths)) else 0.5
                    cursor_x += (adv + st.char_space / max(st.font_size, 1e-6)) * hz
                    if b == 32:
                        cursor_x += (st.word_space / max(st.font_size, 1e-6)) * hz

        m_full = mat_mul(st.ctm, tm)
        fs = st.font_size
        m_text = mat_mul(m_full, (fs, 0.0, 0.0, -fs, 0.0, 0.0))
        sx = math.hypot(m_text[0], m_text[1])
        sy = math.hypot(m_text[2], m_text[3])
        eff_size = sy if sy > 0 else fs

        if cairo_ctx is not None:
            cairo_ctx.save()
            cairo_ctx.set_source_rgba(st.fill_rgb[0], st.fill_rgb[1], st.fill_rgb[2], st.fill_alpha)
            cairo_ctx.select_font_face(
                font_family,
                cairo.FONT_SLANT_ITALIC if font_style == "italic" else cairo.FONT_SLANT_NORMAL,
                cairo.FONT_WEIGHT_BOLD if font_weight == "bold" else cairo.FONT_WEIGHT_NORMAL,
            )
            cairo_ctx.set_font_size(eff_size)
            for ch, gx in glyphs_local:
                px, py = mat_apply(m_text, gx, 0.0)
                cairo_ctx.move_to(px, py)
                cairo_ctx.show_text(ch)
            cairo_ctx.restore()

        if emit_svg:
            is_simple = (
                abs(m_text[1]) < 1e-4 and abs(m_text[2]) < 1e-4
                and abs(sx - sy) < 1e-2 and m_text[0] > 0 and m_text[3] > 0
            )
            svg_glyphs = [(ch, *mat_apply(m_text, gx, 0.0)) for ch, gx in glyphs_local] if (is_simple and widths is not None) else []
            # Conservative text bounding box in SVG coordinates
            p0 = mat_apply(m_text, 0.0, -1.0)
            p1 = mat_apply(m_text, max(cursor_x, 0.5), 0.3)
            raw_bbox = (min(p0[0], p1[0]), min(p0[1], p1[1]), max(p0[0], p1[0]), max(p0[1], p1[1]))
            clip_mids, eff_bbox = self._clip_ids_and_bbox(raw_bbox, st.clips)
            if eff_bbox is not None:
                norm_mat = (
                    m_text[0] / eff_size, m_text[1] / eff_size,
                    m_text[2] / eff_size, m_text[3] / eff_size,
                    m_text[4], m_text[5],
                )
                out_nodes.append(TextNode(
                    glyphs=svg_glyphs, full_text=text_str, is_simple=is_simple,
                    matrix=norm_mat, font_family=font_family, font_size=eff_size,
                    font_weight=font_weight, font_style=font_style,
                    fill=rgb_to_hex(*st.fill_rgb), fill_opacity=st.fill_alpha,
                    bbox=eff_bbox, clips=clip_mids,
                ))
                self.stats["texts"] += 1

        return mat_mul(tm, (1.0, 0.0, 0.0, 1.0, cursor_x * fs, 0.0))


# ---------------------------------------------------------------------------
# .icontheme Parser & Parallel Sheet Slicer / Symlinker
# ---------------------------------------------------------------------------

@dataclass
class IconSourceSpec:
    size: int
    sizedir: str
    ai_path: Path


@dataclass
class IconAliasSpec:
    name: str
    target: str
    typedir: str  # effective typedir (defaults to theme.typedir)


@dataclass
class IconThemeSpec:
    theme_name: str
    typedir: str
    sources: List[IconSourceSpec]
    layout: List[List[Optional[str]]]  # rows of icon names (None = empty cell)
    aliases: List[IconAliasSpec]


def parse_icontheme(icontheme_path: Path, image_dir: Path) -> IconThemeSpec:
    tree = ET.parse(icontheme_path)
    root = tree.getroot()
    if root.tag != "theme":
        raise ValueError(f"Expected <theme> root in {icontheme_path}, got <{root.tag}>")

    theme_name = root.get("name", "Theme")
    theme_typedir = root.get("typedir", "apps")
    stem = icontheme_path.stem  # e.g. "icons-apps"

    sources: List[IconSourceSpec] = []
    for src_el in root.findall("source"):
        size = int(src_el.get("size", "48"))
        sizedir = src_el.get("sizedir") or f"{size}x{size}"
        ai_path: Optional[Path] = None

        # Check explicit <image file="..."/> children (ignore attachpoints / embeddedrect)
        for img_el in src_el.findall("image"):
            if img_el.get("use"):
                continue
            fname = img_el.get("file", "")
            if fname:
                cand = image_dir / Path(fname).with_suffix(".ai").name
                if cand.is_file():
                    ai_path = cand
                    break
                cand2 = image_dir / fname
                if cand2.is_file():
                    ai_path = cand2
                    break

        if ai_path is None:
            ai_path = image_dir / f"{stem}-{size}.ai"

        sources.append(IconSourceSpec(size=size, sizedir=sizedir, ai_path=ai_path))

    layout: List[List[Optional[str]]] = []
    layout_el = root.find("layout")
    if layout_el is not None:
        for row_el in layout_el.findall("row"):
            row: List[Optional[str]] = []
            for icon_el in row_el.findall("icon"):
                nm = (icon_el.get("name") or "").strip()
                row.append(nm if nm else None)
            layout.append(row)

    aliases: List[IconAliasSpec] = []
    for al_el in root.findall("alias"):
        name = (al_el.get("name") or "").strip()
        target = (al_el.get("target") or "").strip()
        atypedir = (al_el.get("typedir") or theme_typedir).strip()
        if name and target:
            aliases.append(IconAliasSpec(name=name, target=target, typedir=atypedir))

    return IconThemeSpec(
        theme_name=theme_name,
        typedir=theme_typedir,
        sources=sources,
        layout=layout,
        aliases=aliases,
    )


def _process_one_source_sheet(
    src: IconSourceSpec,
    theme_typedir: str,
    layout: List[List[Optional[str]]],
    aliases: List[IconAliasSpec],
    output_dir: Path,
    blend_scale: float,
    io_threads: int,
) -> Dict[str, Any]:
    """Worker function (runs in its own process) that converts ONE .ai sheet,
    slices every icon in <layout> into output_dir/<sizedir>/<typedir>/<name>.svg
    using multithreading, and creates all <alias> symlinks."""
    t0 = time.perf_counter()
    if not src.ai_path.is_file():
        return {
            "sizedir": src.sizedir,
            "size": src.size,
            "skipped": True,
            "reason": f"missing {src.ai_path}",
        }

    pdf = PDFDocument(src.ai_path)
    conv = AIToQtSVGConverter(pdf, page_index=0, blend_scale=blend_scale)
    scene = conv.build_scene()

    target_dir = output_dir / src.sizedir / theme_typedir
    target_dir.mkdir(parents=True, exist_ok=True)

    # Collect (icon_name, crop_box) tasks
    tasks: List[Tuple[str, Tuple[float, float, float, float]]] = []
    sz = float(src.size)
    for r, row in enumerate(layout):
        for c, name in enumerate(row):
            if not name:
                continue
            cx0, cy0 = c * sz, r * sz
            cx1, cy1 = cx0 + sz, cy0 + sz
            if cx0 < conv.width and cy0 < conv.height:
                tasks.append((name, (cx0, cy0, cx1, cy1)))

    def write_icon(item: Tuple[str, Tuple[float, float, float, float]]) -> Tuple[str, int]:
        name, crop_box = item
        svg_text = scene.render_svg(crop=crop_box)
        out_file = target_dir / f"{name}.svg"
        data = svg_text.encode("utf-8")
        out_file.write_bytes(data)
        return (name, len(data))

    written: Dict[str, int] = {}
    if io_threads > 1 and len(tasks) > 1:
        with ThreadPoolExecutor(max_workers=io_threads) as pool:
            for name, nbytes in pool.map(write_icon, tasks):
                written[name] = nbytes
    else:
        for item in tasks:
            name, nbytes = write_icon(item)
            written[name] = nbytes

    # Create symlinks for all <alias> entries whose target was written
    link_tasks: List[Tuple[Path, str]] = []
    seen_links: Set[Tuple[str, str]] = set()
    for al in aliases:
        if al.target not in written:
            continue
        link_key = (al.typedir, al.name)
        if link_key in seen_links:
            continue
        seen_links.add(link_key)

        alias_dir = output_dir / src.sizedir / al.typedir
        alias_dir.mkdir(parents=True, exist_ok=True)
        link_path = alias_dir / f"{al.name}.svg"
        rel_target = f"{al.target}.svg" if al.typedir == theme_typedir else f"../{theme_typedir}/{al.target}.svg"
        link_tasks.append((link_path, rel_target))

    def create_symlink(item: Tuple[Path, str]) -> None:
        link_path, rel_target = item
        if link_path.is_symlink() or link_path.exists():
            link_path.unlink()
        os.symlink(rel_target, link_path)

    if io_threads > 1 and len(link_tasks) > 1:
        with ThreadPoolExecutor(max_workers=io_threads) as pool:
            list(pool.map(create_symlink, link_tasks))
    else:
        for item in link_tasks:
            create_symlink(item)
    symlinks_created = len(link_tasks)

    max_name, max_bytes = max(written.items(), key=lambda kv: kv[1]) if written else ("", 0)
    total_bytes = sum(written.values())
    return {
        "sizedir": src.sizedir,
        "size": src.size,
        "ai_file": src.ai_path.name,
        "skipped": False,
        "icons": len(written),
        "symlinks": symlinks_created,
        "total_kb": total_bytes / 1024.0,
        "max_icon": max_name,
        "max_kb": max_bytes / 1024.0,
        "elapsed": time.perf_counter() - t0,
    }


def convert_icontheme(
    icontheme_path: str | Path,
    output_dir: str | Path,
    image_dir: Optional[str | Path] = None,
    blend_scale: float = 4.0,
    workers: Optional[int] = None,
    threads: Optional[int] = None,
) -> List[Dict[str, Any]]:
    it_path = Path(icontheme_path).resolve()
    img_dir = Path(image_dir).resolve() if image_dir else it_path.parent
    out_dir = Path(output_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    spec = parse_icontheme(it_path, img_dir)
    cpu_cnt = os.cpu_count() or 4
    n_procs = min(len(spec.sources), max(1, workers if workers is not None else cpu_cnt)) if spec.sources else 1
    # Multithreading is enabled by default for slicing, PNG encoding, SVG writing, and symlinking
    io_threads = max(1, threads) if threads is not None else max(4, (cpu_cnt + max(1, n_procs) - 1) // max(1, n_procs))

    results: List[Dict[str, Any]] = []
    if n_procs > 1:
        with ProcessPoolExecutor(max_workers=n_procs) as pool:
            futs = [
                pool.submit(
                    _process_one_source_sheet,
                    src, spec.typedir, spec.layout, spec.aliases, out_dir, blend_scale, io_threads,
                )
                for src in spec.sources
            ]
            for fut in as_completed(futs):
                results.append(fut.result())
    else:
        for src in spec.sources:
            results.append(
                _process_one_source_sheet(
                    src, spec.typedir, spec.layout, spec.aliases, out_dir, blend_scale, io_threads
                )
            )

    results.sort(key=lambda r: r["size"])
    return results


# ---------------------------------------------------------------------------
# CLI Entry Point
# ---------------------------------------------------------------------------

def main() -> int:
    parser = argparse.ArgumentParser(
        description=(
            "Convert Adobe Illustrator (.ai) sheets referenced by an .icontheme "
            "file into individual QtSVG-compliant SVGs with alias symlinks."
        )
    )
    parser.add_argument("icontheme", help="Path to the .icontheme file")
    parser.add_argument(
        "output",
        nargs="?",
        help="Required output directory (unless --output-dir/-o is provided)",
    )
    parser.add_argument(
        "--output-dir", "-o",
        help="Required output directory (alternative to positional output)",
    )
    parser.add_argument(
        "--image-dir", "-i",
        help="Directory containing the .ai sheets (default: directory of .icontheme)",
    )
    parser.add_argument(
        "--blend-scale",
        type=float,
        default=4.0,
        help="Oversampling scale factor for non-decomposable complex blend modes (default: 4.0)",
    )
    parser.add_argument(
        "--workers", "-j",
        type=int,
        default=None,
        help="Number of parallel worker processes across sheets (default: CPU count)",
    )
    parser.add_argument(
        "--threads", "-t",
        type=int,
        default=None,
        help="Number of worker threads per sheet for slicing/writing/symlinking (default: auto, multithreaded)",
    )
    args = parser.parse_args()

    out_arg = args.output_dir or args.output
    if not out_arg:
        parser.error("an output directory must be specified (via <output> or --output-dir/-o)")

    in_path = Path(args.icontheme)
    if not in_path.is_file():
        print(f"Error: .icontheme file not found: {in_path}", file=sys.stderr)
        return 1

    out_dir = Path(out_arg)
    t0 = time.perf_counter()
    results = convert_icontheme(
        in_path,
        output_dir=out_dir,
        image_dir=args.image_dir,
        blend_scale=args.blend_scale,
        workers=args.workers,
        threads=args.threads,
    )
    total_icons = 0
    total_links = 0
    for r in results:
        if r.get("skipped"):
            print(f"  [SKIP] {r['sizedir']}: {r['reason']}")
        else:
            total_icons += r["icons"]
            total_links += r["symlinks"]
            print(
                f"  [OK] {r['sizedir']} ({r['ai_file']}): "
                f"{r['icons']} icons, {r['symlinks']} symlinks, "
                f"total={r['total_kb']/1024:.2f} MB [{r['elapsed']:.2f}s]"
            )
    print(
        f"Done in {time.perf_counter() - t0:.2f}s: "
        f"{total_icons} icons + {total_links} symlinks written to {out_dir}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
