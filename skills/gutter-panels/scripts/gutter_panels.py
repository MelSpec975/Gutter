#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""
Makes Gutter panel files (.gut) from comic archives, without Gutter.

A .gut file lists the panels on each page of one comic, in reading order,
and names the comic by the SHA-256 of its file so Gutter only accepts it for
that exact file. This tool finds panels with simple image processing, draws
them over the pages so they can be checked by eye, lets you fix them, and
writes the .gut file.

Needs Python 3.9+, Pillow and numpy. Reads CBZ/ZIP and CBT/TAR directly, and
CBR/CB7 when bsdtar (libarchive) or 7z is installed.

    gutter_panels.py inspect COMIC --work DIR     read the comic, start a work folder
    gutter_panels.py detect  --work DIR           propose panels for every page
    gutter_panels.py render  --work DIR           draw them for review
    gutter_panels.py zoom    --work DIR PAGE X,Y,W,H   close-up with a fine grid
    gutter_panels.py set     --work DIR PAGE "x,y,w,h; ..." [--snap]
    gutter_panels.py order   --work DIR PAGE 2,1,3
    gutter_panels.py reviewed --work DIR PAGES
    gutter_panels.py status  --work DIR
    gutter_panels.py write   --work DIR -o OUT.gut
    gutter_panels.py verify  OUT.gut COMIC

Rectangles are [x, y, w, h] in page fractions (0 to 1), measured on the page
the right way up (EXIF rotation applied), which is how Gutter shows it.
Pages count from 1. An empty list means "read this page whole".

Run any command with --help for its options.
"""

from __future__ import annotations

import argparse
import hashlib
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import unicodedata
import zipfile
from pathlib import Path

try:
    import numpy as np
    from PIL import Image, ImageDraw, ImageFont, ImageOps
except ImportError as error:  # pragma: no cover
    sys.exit(f"Needs Pillow and numpy ({error}). Try: pip install pillow numpy")

Image.MAX_IMAGE_PIXELS = None

PANEL_FILE_FORMAT = "gutter-panels"
PANEL_FILE_VERSION = 1

# The same list Gutter uses (src/archivereader.cpp, isImageFile).
IMAGE_EXTENSIONS = {"jpg", "jpeg", "png", "gif", "webp", "bmp", "avif", "jxl"}

# Detection works on a copy of the page this tall.
WORK_HEIGHT = 1600


# --------------------------------------------------------------------------
# Page order: a faithful copy of Gutter's, so page N here is page N there.
# --------------------------------------------------------------------------

def _units(s: str) -> list[int]:
    """UTF-16 code units, which is what QString compares."""
    data = s.encode("utf-16-be", "surrogatepass")
    return [int.from_bytes(data[i:i + 2], "big") for i in range(0, len(data), 2)]


def _fold(u: int) -> int:
    # QChar::toCaseFolded: simple (one to one) case folding.
    if 0xD800 <= u <= 0xDFFF:
        return u
    c = chr(u)
    f = c.casefold()
    if len(f) == 1:
        return ord(f)
    lower = c.lower()
    return ord(lower) if len(lower) == 1 else u


def _digit(u: int) -> bool:
    # QChar::isDigit is the Unicode "decimal digit" category (Nd).
    if u < 0x80:
        return 0x30 <= u <= 0x39
    if 0xD800 <= u <= 0xDFFF:
        return False
    return unicodedata.category(chr(u)) == "Nd"


def natural_compare(left: str, right: str) -> int:
    """ArchiveReader::naturalCompare from Gutter, step for step."""
    a = _units(left)
    b = _units(right)
    i = j = 0
    while i < len(a) and j < len(b):
        if _digit(a[i]) and _digit(b[j]):
            i_end, j_end = i, j
            while i_end < len(a) and _digit(a[i_end]):
                i_end += 1
            while j_end < len(b) and _digit(b[j_end]):
                j_end += 1
            i_start, j_start = i, j
            while i_start + 1 < i_end and a[i_start] == 0x30:
                i_start += 1
            while j_start + 1 < j_end and b[j_start] == 0x30:
                j_start += 1
            length_diff = (i_end - i_start) - (j_end - j_start)
            if length_diff != 0:
                return -1 if length_diff < 0 else 1
            da, db = a[i_start:i_end], b[j_start:j_end]
            if da != db:
                return -1 if da < db else 1
            i, j = i_end, j_end
            continue
        fa, fb = _fold(a[i]), _fold(b[j])
        if fa != fb:
            return -1 if fa < fb else 1
        i += 1
        j += 1
    if i < len(a) or j < len(b):
        return 1 if i < len(a) else -1
    if a == b:
        return 0
    return -1 if a < b else 1


def is_page_entry(name: str) -> bool:
    """ArchiveReader's isSkippedPath and isImageFile, together."""
    if name.startswith("__MACOSX/") or "/__MACOSX/" in name:
        return False
    base = name.rsplit("/", 1)[-1]
    if base.startswith("."):
        return False
    suffix = base.rsplit(".", 1)[-1].lower() if "." in base else ""
    return suffix in IMAGE_EXTENSIONS


def sort_pages(names: list[str]) -> list[str]:
    import functools
    return sorted(names, key=functools.cmp_to_key(natural_compare))


# --------------------------------------------------------------------------
# Archives
# --------------------------------------------------------------------------

def _zip_name(info: zipfile.ZipInfo) -> str:
    # Names without the UTF-8 flag: libarchive reads them in the locale's
    # encoding, which is UTF-8 on any modern Linux.
    if info.flag_bits & 0x800:
        return info.filename
    try:
        return info.filename.encode("cp437").decode("utf-8")
    except (UnicodeEncodeError, UnicodeDecodeError):
        return info.filename


class Archive:
    """Reads page images from a comic archive."""

    def __init__(self, path: Path, work: Path | None = None):
        self.path = path
        self.kind = None
        self._zip = None
        self._members: dict[str, object] = {}
        self._extracted: Path | None = None
        if zipfile.is_zipfile(path):
            self.kind = "zip"
            self._zip = zipfile.ZipFile(path)
            for info in self._zip.infolist():
                if not info.is_dir():
                    self._members[_zip_name(info)] = info
        elif tarfile.is_tarfile(path):
            self.kind = "tar"
            self._tar = tarfile.open(path)
            for member in self._tar.getmembers():
                if member.isfile():
                    self._members[member.name] = member
        else:
            self.kind = "extracted"
            self._extracted = (work or path.parent) / ".extracted"
            self._extract_with_tools()

    def _extract_with_tools(self):
        target = self._extracted
        if not target.exists() or not any(target.rglob("*")):
            target.mkdir(parents=True, exist_ok=True)
            commands = []
            if shutil.which("bsdtar"):
                commands.append(["bsdtar", "-xf", str(self.path), "-C", str(target)])
            if shutil.which("7z"):
                commands.append(["7z", "x", "-y", f"-o{target}", str(self.path)])
            if shutil.which("unrar"):
                commands.append(["unrar", "x", "-o+", str(self.path), str(target) + "/"])
            for command in commands:
                if subprocess.run(command, capture_output=True).returncode == 0:
                    break
            else:
                sys.exit(f"Can't open {self.path.name}: it isn't a ZIP or TAR archive, and no "
                         "tool to unpack it (bsdtar, 7z or unrar) worked or is installed.")
        for file in target.rglob("*"):
            if file.is_file():
                self._members[file.relative_to(target).as_posix()] = file

    def entries(self) -> list[str]:
        return list(self._members)

    def pages(self) -> list[str]:
        return sort_pages([n for n in self._members if is_page_entry(n)])

    def read(self, name: str) -> bytes:
        member = self._members[name]
        if self.kind == "zip":
            return self._zip.read(member)
        if self.kind == "tar":
            return self._tar.extractfile(member).read()
        return Path(member).read_bytes()


def comic_info_rtl(archive: Archive) -> bool:
    for name in archive.entries():
        if name.lower() == "comicinfo.xml":
            text = archive.read(name).decode("utf-8", "replace")
            match = re.search(r"<Manga>\s*(.*?)\s*</Manga>", text, re.S | re.I)
            return bool(match) and match.group(1).strip().lower() == "yesandrighttoleft"
    return False


def open_page(archive: Archive, name: str) -> Image.Image:
    image = Image.open(io.BytesIO(archive.read(name)))
    image = ImageOps.exif_transpose(image)
    return image.convert("RGB")


def sha256_of(path: Path) -> str:
    digest = hashlib.sha256()
    with open(path, "rb") as file:
        for block in iter(lambda: file.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


# --------------------------------------------------------------------------
# Work folder
# --------------------------------------------------------------------------

def load_work(work: Path) -> dict:
    file = work / "panels.json"
    if not file.exists():
        sys.exit(f"No work folder at {work}. Run: gutter_panels.py inspect COMIC --work {work}")
    return json.loads(file.read_text())


def save_work(work: Path, data: dict):
    file = work / "panels.json"
    temp = file.with_suffix(".tmp")
    temp.write_text(json.dumps(data, indent=1, ensure_ascii=False))
    temp.replace(file)


def parse_pages(spec: str | None, count: int) -> list[int]:
    """'1-5,8,10-' to page numbers (from 1). None or 'all' is every page."""
    if not spec or spec == "all":
        return list(range(1, count + 1))
    pages = []
    for part in spec.split(","):
        part = part.strip()
        if not part:
            continue
        if "-" in part:
            start, _, end = part.partition("-")
            first = int(start) if start else 1
            last = int(end) if end else count
            pages.extend(range(first, last + 1))
        else:
            pages.append(int(part))
    bad = [p for p in pages if p < 1 or p > count]
    if bad:
        sys.exit(f"No page {bad[0]}: the comic has {count} pages.")
    return list(dict.fromkeys(pages))


def page_ranges(pages: list[int]) -> str:
    out = []
    for p in sorted(pages):
        if out and out[-1][1] == p - 1:
            out[-1][1] = p
        else:
            out.append([p, p])
    return ", ".join(str(a) if a == b else f"{a}-{b}" for a, b in out) or "none"


def archive_for(data: dict, work: Path) -> Archive:
    path = Path(data["book"]["path"])
    if not path.exists():
        sys.exit(f"The comic has moved: {path} is gone. Run inspect again.")
    return Archive(path, work)


def r4(v: float) -> float:
    # Gutter keeps four decimals: a tenth of a pixel on a 1,000-pixel page.
    v = round(min(max(v, 0.0), 1.0) * 10000) / 10000
    return 0.0 if v == 0 else v


def clean_rect(rect) -> list[float]:
    x, y, w, h = (float(v) for v in rect)
    if w < 0:
        x, w = x + w, -w
    if h < 0:
        y, h = y + h, -h
    x0, y0 = max(0.0, x), max(0.0, y)
    x1, y1 = min(1.0, x + w), min(1.0, y + h)
    return [r4(x0), r4(y0), r4(x1 - x0), r4(y1 - y0)]


# --------------------------------------------------------------------------
# Detection
# --------------------------------------------------------------------------

def _propagate(reached: np.ndarray, open_: np.ndarray) -> np.ndarray:
    """Floods 'reached' through 'open_' pixels (4-connected), along runs."""
    reached = reached & open_
    h, w = open_.shape
    while True:
        before = int(reached.sum())
        for axis in (1, 0):
            o = open_ if axis == 1 else open_.T
            r = reached if axis == 1 else reached.T
            # A closed pixel (or the row end) starts a new run; label the runs.
            padded = np.concatenate([o, np.zeros((o.shape[0], 1), bool)], axis=1).ravel()
            run = np.cumsum(~padded)
            hit = np.zeros(run[-1] + 2, bool)
            rp = np.concatenate([r, np.zeros((r.shape[0], 1), bool)], axis=1).ravel()
            hit[run[rp]] = True
            grown = (hit[run] & padded).reshape(o.shape[0], o.shape[1] + 1)[:, :-1]
            reached = grown if axis == 1 else grown.T
            reached = np.ascontiguousarray(reached)
        if int(reached.sum()) == before:
            return reached


class Page:
    """One page prepared for detection: where the gutters (background) are."""

    def __init__(self, image: Image.Image):
        self.full_size = image.size
        scale = min(1.0, WORK_HEIGHT / image.height)
        small = image if scale == 1.0 else image.resize(
            (max(1, round(image.width * scale)), max(1, round(image.height * scale))), Image.LANCZOS)
        gray = np.asarray(small.convert("L"), dtype=np.int16)
        self.h, self.w = gray.shape
        border = np.concatenate([gray[:3].ravel(), gray[-3:].ravel(), gray[:, :3].ravel(), gray[:, -3:].ravel()])
        # The gutter colour: usually white or black, read from the page edge.
        # Art that bleeds off the edge covers much of it, so take the light or
        # dark shade that shows up most there rather than the average.
        light = border[border >= 215]
        dark = border[border <= 40]
        # White gutters are far more common, so dark wins only when it clearly
        # dominates (dark art that bleeds off the page shouldn't count).
        best = dark if dark.size > 3 * light.size or light.size < 0.08 * border.size else light
        if best.size >= 0.08 * border.size:
            self.background = int(np.median(best))
            share = best.size / border.size
        else:
            values, counts = np.unique(border // 8, return_counts=True)
            self.background = int(values[counts.argmax()]) * 8 + 4
            share = counts.max() / border.size
        near = np.abs(gray - self.background) <= 28
        seed = np.zeros_like(near)
        seed[0, :] = seed[-1, :] = True
        seed[:, 0] = seed[:, -1] = True
        # Gutter: background colour that can be reached from the page edge.
        self.gutter = _propagate(seed, near)
        self.near = near
        self.art = ~self.gutter
        self.has_background = share >= 0.08

    def frac(self, box) -> list[float]:
        x0, y0, x1, y1 = box
        return clean_rect([x0 / self.w, y0 / self.h, (x1 - x0) / self.w, (y1 - y0) / self.h])

    def trim(self, box):
        x0, y0, x1, y1 = box
        region = self.art[y0:y1, x0:x1]
        rows = np.flatnonzero(region.any(axis=1))
        cols = np.flatnonzero(region.any(axis=0))
        if rows.size == 0 or cols.size == 0:
            return None
        return (x0 + cols[0], y0 + rows[0], x0 + cols[-1] + 1, y0 + rows[-1] + 1)

    def _cuts(self, box, axis: int, limit: float, min_gap: int, enclosed=False):
        """Runs of nearly empty rows (axis 0) or columns (axis 1) inside box.

        With enclosed, any line of background colour counts, even one the
        flood from the page edge couldn't reach (a gutter boxed in by art
        that bleeds off the page)."""
        x0, y0, x1, y1 = box
        region = ~self.near[y0:y1, x0:x1] if enclosed else self.art[y0:y1, x0:x1]
        share = region.mean(axis=1 if axis == 0 else 0)
        empty = share <= limit
        cuts = []
        start = None
        for i, e in enumerate(np.append(empty, False)):
            if e and start is None:
                start = i
            elif not e and start is not None:
                # A gutter boxed in by art is a thin line; a wide band of
                # background colour there is more likely a pale panel.
                thin = not enclosed or i - start <= max(3, 0.015 * self.h)
                if start > 0 and i < len(empty) and i - start >= min_gap and thin:
                    cuts.append((start, i))
                start = None
        return cuts

    def split(self, box, depth=0) -> list:
        box = self.trim(box)
        if box is None:
            return []
        if depth > 10:
            return [box]
        # Clean gutters first; then gutters crossed by a little art (a
        # balloon or a sound effect), which must be wider to count.
        for limit, gap, enclosed in ((0.004, 0.0, False), (0.01, 0.0, True), (0.06, 0.004, False), (0.08, 0.0, True), (0.4, 0.008, False)):
            min_gap = max(1, round(self.h * gap))
            for axis in (0, 1):
                cuts = self._cuts(box, axis, limit, min_gap, enclosed)
                if not cuts:
                    continue
                x0, y0, x1, y1 = box
                edges = [0] + [(a + b) // 2 for a, b in cuts] + [(y1 - y0) if axis == 0 else (x1 - x0)]
                parts = []
                for a, b in zip(edges, edges[1:]):
                    sub = (x0, y0 + a, x1, y0 + b) if axis == 0 else (x0 + a, y0, x0 + b, y1)
                    parts.extend(self.split(sub, depth + 1))
                return parts
        return [box]

    def pieces(self, box, limit=40):
        """Separate pieces of art inside box (on a coarse copy), as boxes."""
        x0, y0, x1, y1 = box
        k = 3
        art = self.art[y0:y1, x0:x1]
        h, w = art.shape[0] // k, art.shape[1] // k
        if h < 4 or w < 4:
            return [box]
        coarse = art[:h * k, :w * k].reshape(h, k, w, k).mean(axis=(1, 3)) > 0.5
        left = coarse.copy()
        found = []
        while left.any() and len(found) < limit:
            ys, xs = np.nonzero(left)
            seed = np.zeros_like(left)
            seed[ys[0], xs[0]] = True
            piece = _propagate(seed, left)
            left &= ~piece
            rows = np.flatnonzero(piece.any(axis=1))
            cols = np.flatnonzero(piece.any(axis=0))
            if piece.sum() >= 0.002 * (self.w * self.h) / (k * k):
                found.append((x0 + cols[0] * k, y0 + rows[0] * k,
                              x0 + min((cols[-1] + 1) * k, x1 - x0), y0 + min((rows[-1] + 1) * k, y1 - y0)))
        return found or [box]

    def detect(self) -> list[list[float]]:
        if not self.has_background:
            return []
        boxes = []
        for leaf in self.split((0, 0, self.w, self.h)):
            # Panels whose gutters aren't straight lines all the way across
            # (staggered rows, slanted panels) come apart as separate pieces.
            parts = self.pieces(leaf)
            if len(parts) > 1:
                for part in parts:
                    boxes.extend(self.split(part))
            else:
                boxes.append(leaf)
        page_area = self.w * self.h
        kept = []
        for x0, y0, x1, y1 in boxes:
            w, h = x1 - x0, y1 - y0
            # Captions, page numbers and stray marks are too small to be panels.
            if w * h < 0.015 * page_area or w < 0.06 * self.w or h < 0.04 * self.h:
                continue
            # Mostly empty boxes are balloons or text floating in the gutter.
            if self.art[y0:y1, x0:x1].mean() < 0.35:
                continue
            kept.append((x0, y0, x1, y1))

        def inside(a, b):
            ix = max(0, min(a[2], b[2]) - max(a[0], b[0]))
            iy = max(0, min(a[3], b[3]) - max(a[1], b[1]))
            return ix * iy >= 0.9 * (a[2] - a[0]) * (a[3] - a[1])

        # A box almost entirely inside a bigger one is part of it.
        kept.sort(key=lambda b: (b[2] - b[0]) * (b[3] - b[1]), reverse=True)
        final = []
        for b in kept:
            if not any(inside(b, f) for f in final):
                final.append(b)
        panels = [self.frac(b) for b in final]
        if len(panels) == 1 and panels[0][2] * panels[0][3] > 0.8:
            return []
        return panels

    def snap(self, rect, reach=0.03, limit=0.05) -> list[float]:
        """Moves each edge of a rough rectangle onto the nearest gutter."""
        x, y, w, h = rect
        x0, y0 = round(x * self.w), round(y * self.h)
        x1, y1 = round((x + w) * self.w), round((y + h) * self.h)
        ry, rx = max(2, round(reach * self.h)), max(2, round(reach * self.w))

        out = [x0, y0, x1, y1]
        # Top and bottom: rows judged across the rectangle's width.
        def row_empty(i):
            return 0 <= i < self.h and self.art[i, max(0, x0):min(self.w, x1)].mean() <= limit

        def col_empty(i):
            return 0 <= i < self.w and self.art[max(0, y0):min(self.h, y1), i].mean() <= limit

        for idx, edge, size, empty, inward in (
            (1, y0, self.h, row_empty, +1), (3, y1, self.h, row_empty, -1),
            (0, x0, self.w, col_empty, +1), (2, x1, self.w, col_empty, -1),
        ):
            span = ry if idx in (1, 3) else rx
            pos = edge if inward > 0 else edge - 1
            # The nearest nearly empty line to the rough edge, then step
            # inwards over the gutter to where the art starts.
            cands = [i for i in range(pos - span, pos + span + 1) if empty(i)]
            if not cands:
                continue
            i = min(cands, key=lambda c: abs(c - pos))
            while 0 <= i < size and empty(i) and abs(i - pos) <= 3 * span:
                i += inward
            out[idx] = i if inward > 0 else i + 1
        nx0, ny0, nx1, ny1 = out
        if nx1 - nx0 < 4 or ny1 - ny0 < 4:
            return clean_rect(rect)
        return self.frac((nx0, ny0, nx1, ny1))


# --------------------------------------------------------------------------
# Reading order: Gutter's PanelDetector::readingOrder, ported.
# --------------------------------------------------------------------------

SLACK = 0.02
LOOSE_CUT = 0.4


def _left(p): return p[0]
def _top(p): return p[1]
def _right(p): return p[0] + p[2]
def _bottom(p): return p[1] + p[3]


def _order_into(panels, rtl, rows_first, depth, out):
    import functools
    if len(panels) <= 1 or depth > 12:
        if len(panels) > 1:
            def cmp(a, b):
                if abs(_top(a) - _top(b)) > SLACK:
                    return -1 if _top(a) < _top(b) else (1 if _top(b) < _top(a) else 0)
                if rtl:
                    return -1 if _right(a) > _right(b) else (1 if _right(b) > _right(a) else 0)
                return -1 if _left(a) < _left(b) else (1 if _left(b) < _left(a) else 0)
            panels = sorted(panels, key=functools.cmp_to_key(cmp))
        out.extend(panels)
        return

    def groups(rows):
        if rows:
            ordered = sorted(panels, key=_top)
        elif rtl:
            ordered = sorted(panels, key=lambda p: -_right(p))
        else:
            ordered = sorted(panels, key=_left)
        bands = []
        edge = 0.0
        for p in ordered:
            if rows:
                starts = not bands or _top(p) >= edge - SLACK
            elif rtl:
                starts = not bands or _right(p) <= edge + SLACK
            else:
                starts = not bands or _left(p) >= edge - SLACK
            if starts:
                bands.append([])
                edge = _bottom(p) if rows else (_left(p) if rtl else _right(p))
            else:
                edge = max(edge, _bottom(p)) if rows else (min(edge, _left(p)) if rtl else max(edge, _right(p)))
            bands[-1].append(p)
        return bands

    for rows in (rows_first, not rows_first):
        bands = groups(rows)
        if len(bands) > 1:
            for band in bands:
                _order_into(band, rtl, not rows, depth + 1, out)
            return

    for rows in (True, False):
        best_cut, best_straddle = -1.0, LOOSE_CUT
        for at in panels:
            cut = _top(at) if rows else _left(at)
            before, straddle = 0, 0.0
            for p in panels:
                lo = _top(p) if rows else _left(p)
                hi = _bottom(p) if rows else _right(p)
                centre = (lo + hi) / 2
                wrong = hi - cut if centre < cut else cut - lo
                straddle = max(straddle, max(0.0, wrong) / max(hi - lo, 1e-6))
                before += 1 if centre < cut else 0
            if 0 < before < len(panels) and straddle < best_straddle:
                best_cut, best_straddle = cut, straddle
        if best_cut >= 0:
            first, second = [], []
            for p in panels:
                centre = (_top(p) + _bottom(p)) / 2 if rows else (_left(p) + _right(p)) / 2
                is_before = centre < best_cut
                (first if is_before != ((not rows) and rtl) else second).append(p)
            _order_into(first, rtl, not rows, depth + 1, out)
            _order_into(second, rtl, not rows, depth + 1, out)
            return
    _order_into(panels, rtl, rows_first, 99, out)


def reading_order(panels, rtl=False):
    out = []
    _order_into([list(p) for p in panels], rtl, True, 0, out)
    return out


# --------------------------------------------------------------------------
# Drawing
# --------------------------------------------------------------------------

COLOURS = ["#e6194b", "#3cb44b", "#4363d8", "#f58231", "#911eb4", "#00a6a6",
           "#f032e6", "#9a6324", "#808000", "#000075"]


def _font(size):
    for name in ("DejaVuSans-Bold.ttf", "LiberationSans-Bold.ttf", "Arial Bold.ttf", "arialbd.ttf"):
        try:
            return ImageFont.truetype(name, size)
        except OSError:
            continue
    try:
        return ImageFont.load_default(size)
    except TypeError:
        return ImageFont.load_default()


def draw_review(image: Image.Image, panels, page_no: int, rtl: bool, height=1100, note="") -> Image.Image:
    """The page with numbered panel outlines and a 0-1 ruler around it."""
    scale = height / image.height
    page = image.resize((max(1, round(image.width * scale)), height), Image.LANCZOS)
    margin = 44
    canvas = Image.new("RGB", (page.width + 2 * margin, page.height + 2 * margin + 30), "white")
    canvas.paste(page, (margin, margin + 30))
    draw = ImageDraw.Draw(canvas, "RGBA")
    W, H = page.width, page.height
    ox, oy = margin, margin + 30
    small = _font(13)
    for i in range(11):
        t = i / 10
        x, y = ox + t * W, oy + t * H
        draw.line([(x, oy - 8), (x, oy)], fill="black", width=2)
        draw.line([(x, oy + H), (x, oy + H + 8)], fill="black", width=2)
        draw.line([(ox - 8, y), (ox, y)], fill="black", width=2)
        draw.line([(ox + W, y), (ox + W + 8, y)], fill="black", width=2)
        label = f"{t:.1f}"
        draw.text((x - 9, oy - 24), label, fill="black", font=small)
        draw.text((x - 9, oy + H + 10), label, fill="black", font=small)
        draw.text((2, y - 7), label, fill="black", font=small)
        draw.text((ox + W + 10, y - 7), label, fill="black", font=small)
    title = f"Page {page_no}  ·  {len(panels)} panel{'s' if len(panels) != 1 else ''}  ·  {'right to left' if rtl else 'left to right'}"
    if not panels:
        title = f"Page {page_no}  ·  read whole (no panels)  ·  {'right to left' if rtl else 'left to right'}"
    if note:
        title += f"  ·  {note}"
    draw.text((ox, 6), title, fill="black", font=_font(18))
    number = _font(max(22, height // 30))
    for n, (x, y, w, h) in enumerate(panels, 1):
        colour = COLOURS[(n - 1) % len(COLOURS)]
        box = [ox + x * W, oy + y * H, ox + (x + w) * W, oy + (y + h) * H]
        draw.rectangle(box, outline=colour, width=5)
        r = max(16, height // 45)
        cx, cy = box[0] + r + 6, box[1] + r + 6
        draw.ellipse([cx - r, cy - r, cx + r, cy + r], fill=colour, outline="white", width=3)
        text = str(n)
        tw = draw.textlength(text, font=number)
        draw.text((cx - tw / 2, cy - r * 0.8), text, fill="white", font=number)
    return canvas


def contact_sheet(tiles: list[Image.Image], columns=3) -> Image.Image:
    rows = (len(tiles) + columns - 1) // columns
    w = max(t.width for t in tiles)
    h = max(t.height for t in tiles)
    sheet = Image.new("RGB", (columns * w, rows * h), "#dddddd")
    for i, tile in enumerate(tiles):
        sheet.paste(tile, ((i % columns) * w, (i // columns) * h))
    return sheet


# --------------------------------------------------------------------------
# Commands
# --------------------------------------------------------------------------

def cmd_inspect(args):
    comic = Path(args.comic).resolve()
    work = Path(args.work).resolve()
    work.mkdir(parents=True, exist_ok=True)
    archive = Archive(comic, work)
    pages = archive.pages()
    if not pages:
        sys.exit(f"{comic.name} has no page images Gutter would read.")
    rtl = comic_info_rtl(archive)
    book = {
        "path": str(comic),
        "name": comic.name,
        "size": comic.stat().st_size,
        "sha256": sha256_of(comic),
        "pages": len(pages),
        "entries": pages,
        "comicinfo_rtl": rtl,
    }
    existing = {}
    if (work / "panels.json").exists():
        old = json.loads((work / "panels.json").read_text())
        if old["book"]["sha256"] == book["sha256"]:
            existing = old.get("pages", {})
        else:
            print("The work folder held another comic; starting over.")
    data = {"book": book, "rtl": rtl if args.rtl is None else args.rtl, "pages": existing}
    save_work(work, data)
    print(f"Comic:     {book['name']}")
    print(f"Pages:     {book['pages']}")
    print(f"Size:      {book['size']} bytes")
    print(f"SHA-256:   {book['sha256']}")
    print(f"Direction: {'right to left (manga)' if data['rtl'] else 'left to right'}"
          + ("  (from ComicInfo.xml)" if rtl and args.rtl is None else ""))
    print(f"First pages: {', '.join(pages[:3])}{' ...' if len(pages) > 3 else ''}")
    if existing:
        print(f"Kept work on {len(existing)} pages from before.")


def cmd_detect(args):
    work = Path(args.work)
    data = load_work(work)
    if args.rtl is not None:
        data["rtl"] = args.rtl
    archive = archive_for(data, work)
    entries = data["book"]["entries"]
    wanted = parse_pages(args.pages, len(entries))
    done = 0
    for n in wanted:
        key = str(n)
        old = data["pages"].get(key)
        if old and not args.redo and (old.get("source") == "edited" or "detected" in old):
            continue
        image = open_page(archive, entries[n - 1])
        page = Page(image)
        found = reading_order(page.detect(), data["rtl"])
        entry = data["pages"].setdefault(key, {})
        entry["detected"] = found
        if entry.get("source") != "edited" or args.redo:
            entry["panels"] = found
            entry["source"] = "detected"
            entry["reviewed"] = False
        entry["size"] = list(image.size)
        done += 1
        if done % 5 == 0:
            save_work(work, data)
        print(f"page {n}/{len(entries)}: {len(found) if found else 'whole'}", flush=True)
    save_work(work, data)
    print(f"Detected {done} page(s). Next: render --work {args.work}")


def cmd_render(args):
    work = Path(args.work)
    data = load_work(work)
    archive = archive_for(data, work)
    entries = data["book"]["entries"]
    out = work / "review"
    out.mkdir(exist_ok=True)
    wanted = parse_pages(args.pages, len(entries))
    if args.unreviewed:
        wanted = [n for n in wanted if not data["pages"].get(str(n), {}).get("reviewed")]
    tiles, sheet_pages, written = [], [], []

    def flush():
        if tiles:
            name = out / f"sheet-p{sheet_pages[0]:03d}-p{sheet_pages[-1]:03d}.jpg"
            contact_sheet(tiles, args.columns).save(name, quality=85)
            written.append(name)
            tiles.clear()
            sheet_pages.clear()

    for n in wanted:
        entry = data["pages"].get(str(n))
        if entry is None:
            print(f"page {n}: not detected yet, skipped")
            continue
        image = open_page(archive, entries[n - 1])
        note = "edited" if entry.get("source") == "edited" else ""
        if args.sheet:
            tiles.append(draw_review(image, entry["panels"], n, data["rtl"], height=args.sheet_height, note=note))
            sheet_pages.append(n)
            if len(tiles) == args.per_sheet:
                flush()
        else:
            name = out / f"p{n:03d}.jpg"
            draw_review(image, entry["panels"], n, data["rtl"], height=args.height, note=note).save(name, quality=88)
            written.append(name)
    flush()
    for name in written:
        print(name)


def cmd_zoom(args):
    work = Path(args.work)
    data = load_work(work)
    archive = archive_for(data, work)
    n = args.page
    image = open_page(archive, data["book"]["entries"][n - 1])
    x, y, w, h = clean_rect([float(v) for v in args.region.split(",")])
    W, H = image.size
    crop = image.crop((round(x * W), round(y * H), round((x + w) * W), round((y + h) * H)))
    target = args.size
    scale = target / max(crop.width, crop.height)
    crop = crop.resize((max(1, round(crop.width * scale)), max(1, round(crop.height * scale))), Image.LANCZOS)
    margin = 60
    canvas = Image.new("RGB", (crop.width + 2 * margin, crop.height + 2 * margin), "white")
    canvas.paste(crop, (margin, margin))
    draw = ImageDraw.Draw(canvas, "RGBA")
    font = _font(13)
    step = args.step
    # Grid lines at round page fractions, labelled with the page position.
    # Labels go on every line there's room for (every 1st, 2nd, 5th or 10th).
    import math

    def every(pixels_per_step):
        return next((m for m in (1, 2, 5, 10, 20, 50) if m * pixels_per_step >= 44), 100)

    def grid(start, length, pixels, horizontal):
        label_every = every(step / length * pixels)
        i = math.ceil(start / step - 1e-9)
        while i * step <= start + length + 1e-9:
            t = i * step
            pos = margin + (t - start) / length * pixels
            strong = i % label_every == 0
            colour = (255, 0, 255, 170 if strong else 70)
            text = f"{t:.3f}".rstrip("0").rstrip(".")
            if horizontal:
                draw.line([(margin, pos), (margin + crop.width, pos)], fill=colour, width=1)
                if strong:
                    draw.text((4, pos - 7), text, fill="black", font=font)
                    draw.text((margin + crop.width + 4, pos - 7), text, fill="black", font=font)
            else:
                draw.line([(pos, margin), (pos, margin + crop.height)], fill=colour, width=1)
                if strong:
                    draw.text((pos - 14, margin - 20), text, fill="black", font=font)
                    draw.text((pos - 14, margin + crop.height + 6), text, fill="black", font=font)
            i += 1

    grid(x, w, crop.width, False)
    grid(y, h, crop.height, True)
    entry = data["pages"].get(str(n), {})
    for k, (px_, py_, pw, ph) in enumerate(entry.get("panels", []), 1):
        colour = COLOURS[(k - 1) % len(COLOURS)]
        box = [margin + (px_ - x) / w * crop.width, margin + (py_ - y) / h * crop.height,
               margin + (px_ + pw - x) / w * crop.width, margin + (py_ + ph - y) / h * crop.height]
        draw.rectangle(box, outline=colour, width=3)
        draw.text((box[0] + 6, box[1] + 4), str(k), fill=colour, font=_font(22))
    out = work / "review"
    out.mkdir(exist_ok=True)
    name = out / f"zoom-p{n:03d}.jpg"
    canvas.save(name, quality=90)
    print(name)


def parse_rects(spec: str) -> list[list[float]]:
    spec = spec.strip()
    if spec.lower() in ("", "whole", "none", "[]"):
        return []
    if spec.startswith("["):
        return [clean_rect(r) for r in json.loads(spec)]
    rects = []
    for part in re.split(r"[;\n]+", spec):
        part = part.strip()
        if part:
            values = [float(v) for v in re.split(r"[,\s]+", part) if v]
            if len(values) != 4:
                sys.exit(f"'{part}' isn't x,y,w,h")
            rects.append(clean_rect(values))
    return rects


def cmd_set(args):
    work = Path(args.work)
    data = load_work(work)
    n = args.page
    if n < 1 or n > data["book"]["pages"]:
        sys.exit(f"No page {n}: the comic has {data['book']['pages']} pages.")
    rects = parse_rects(args.rects)
    if args.corners:
        rects = [clean_rect([x0, y0, x1 - x0, y1 - y0]) for x0, y0, x1, y1 in
                 ([r[0], r[1], r[0] + r[2], r[1] + r[3]] for r in rects)]
    if args.snap and rects:
        archive = archive_for(data, work)
        page = Page(open_page(archive, data["book"]["entries"][n - 1]))
        rects = [page.snap(r) for r in rects]
    rects = [r for r in rects if r[2] > 0 and r[3] > 0]
    if args.auto_order:
        rects = reading_order(rects, data["rtl"])
    entry = data["pages"].setdefault(str(n), {})
    entry["panels"] = rects
    entry["source"] = "edited"
    entry["reviewed"] = True
    save_work(work, data)
    print(f"page {n}: {json.dumps(rects) if rects else 'read whole'}")


def cmd_order(args):
    work = Path(args.work)
    data = load_work(work)
    entry = data["pages"].get(str(args.page))
    if not entry:
        sys.exit(f"Page {args.page} has no panels yet.")
    panels = entry["panels"]
    order = [int(v) for v in args.order.split(",")]
    if sorted(order) != list(range(1, len(panels) + 1)):
        sys.exit(f"Give each of the {len(panels)} panel numbers once, in the order to read them.")
    entry["panels"] = [panels[i - 1] for i in order]
    entry["source"] = "edited"
    entry["reviewed"] = True
    save_work(work, data)
    print(f"page {args.page}: reordered {args.order}")


def cmd_reviewed(args):
    work = Path(args.work)
    data = load_work(work)
    pages = parse_pages(args.pages, data["book"]["pages"])
    missing = [n for n in pages if str(n) not in data["pages"]]
    for n in pages:
        if str(n) in data["pages"]:
            data["pages"][str(n)]["reviewed"] = not args.undo
    save_work(work, data)
    print(f"Marked {page_ranges([n for n in pages if n not in missing])} as {'not ' if args.undo else ''}reviewed.")
    if missing:
        print(f"No panels yet for {page_ranges(missing)}; run detect on them first.")


def cmd_status(args):
    work = Path(args.work)
    data = load_work(work)
    count = data["book"]["pages"]
    pages = data["pages"]
    detected = [n for n in range(1, count + 1) if str(n) in pages]
    reviewed = [n for n in detected if pages[str(n)].get("reviewed")]
    edited = [n for n in detected if pages[str(n)].get("source") == "edited"]
    whole = [n for n in detected if not pages[str(n)]["panels"]]
    print(f"{data['book']['name']}: {count} pages, {'right to left' if data['rtl'] else 'left to right'}")
    print(f"  have panels:  {len(detected)}  ({page_ranges(detected)})")
    print(f"  reviewed:     {len(reviewed)}")
    print(f"  edited:       {len(edited)}  ({page_ranges(edited)})")
    print(f"  read whole:   {len(whole)}  ({page_ranges(whole)})")
    todo = [n for n in range(1, count + 1) if n not in reviewed]
    print(f"  still to review: {page_ranges(todo)}")


def build_gut(data: dict, pages: list[int]) -> dict:
    book = data["book"]
    return {
        "format": PANEL_FILE_FORMAT,
        "version": PANEL_FILE_VERSION,
        "book": {"name": book["name"], "size": book["size"], "sha256": book["sha256"], "pages": book["pages"]},
        "pages": {str(n): [clean_rect(r) for r in data["pages"][str(n)]["panels"]] for n in pages},
    }


def cmd_write(args):
    work = Path(args.work)
    data = load_work(work)
    comic = Path(data["book"]["path"])
    if comic.exists() and comic.stat().st_size != data["book"]["size"]:
        sys.exit(f"{comic.name} changed since inspect. Run inspect again.")
    count = data["book"]["pages"]
    pages = [n for n in range(1, count + 1) if str(n) in data["pages"]]
    if args.reviewed_only:
        pages = [n for n in pages if data["pages"][str(n)].get("reviewed")]
    if not pages:
        sys.exit("No pages to write yet.")
    unreviewed = [n for n in pages if not data["pages"][str(n)].get("reviewed")]
    missing = [n for n in range(1, count + 1) if n not in pages]
    out = Path(args.output) if args.output else work / (Path(data["book"]["name"]).stem + ".gut")
    gut = build_gut(data, pages)
    text = json.dumps(gut, indent=4, ensure_ascii=False) + "\n"
    out.write_text(text, encoding="utf-8")
    panels = sum(len(v) for v in gut["pages"].values())
    print(f"Wrote {out}: {len(pages)} pages, {panels} panels.")
    if unreviewed:
        print(f"Not reviewed: {page_ranges(unreviewed)}")
    if missing:
        print(f"Left out (Gutter will detect these itself): {page_ranges(missing)}")


def cmd_verify(args):
    gut = json.loads(Path(args.gut).read_text(encoding="utf-8"))
    problems = []
    if gut.get("format") != PANEL_FILE_FORMAT:
        problems.append("format is not gutter-panels")
    if not isinstance(gut.get("version"), int) or gut["version"] > PANEL_FILE_VERSION:
        problems.append("version is missing or too new")
    book = gut.get("book", {})
    pages = gut.get("pages", {})
    if args.comic:
        comic = Path(args.comic)
        size = comic.stat().st_size
        digest = sha256_of(comic)
        count = len(Archive(comic.resolve(), Path(args.gut).resolve().parent).pages())
        if book.get("size") != size:
            problems.append(f"size {book.get('size')} != file size {size}")
        if str(book.get("sha256", "")).lower() != digest:
            problems.append("sha256 doesn't match the comic (Gutter will say it's for a different copy)")
        if book.get("pages") != count:
            problems.append(f"pages {book.get('pages')} != {count} pages in the comic")
    else:
        count = book.get("pages", 0)
    used = 0
    for key, rects in pages.items():
        if not key.isdigit() or not 1 <= int(key) <= count:
            problems.append(f"page key {key!r} is out of range (Gutter skips it)")
            continue
        for r in rects:
            if len(r) != 4 or r[2] <= 0 or r[3] <= 0 or min(r) < 0 or r[0] + r[2] > 1.0001 or r[1] + r[3] > 1.0001:
                problems.append(f"page {key}: odd rectangle {r}")
        used += 1
    if not used:
        problems.append("no usable pages (Gutter will refuse the file)")
    if problems:
        print("Problems:")
        for p in problems:
            print("  - " + p)
        sys.exit(1)
    print(f"OK: {Path(args.gut).name} fits {book.get('name')} ({used} of {count} pages, "
          f"{sum(len(v) for v in pages.values())} panels).")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)

    def work(p):
        p.add_argument("--work", default="gutter-work", help="work folder (default: gutter-work)")

    def direction(p):
        g = p.add_mutually_exclusive_group()
        g.add_argument("--rtl", dest="rtl", action="store_const", const=True, help="read right to left (manga)")
        g.add_argument("--ltr", dest="rtl", action="store_const", const=False, help="read left to right")
        p.set_defaults(rtl=None)

    p = sub.add_parser("inspect", help="read a comic and start a work folder")
    p.add_argument("comic")
    work(p)
    direction(p)
    p.set_defaults(func=cmd_inspect)

    p = sub.add_parser("detect", help="propose panels")
    work(p)
    direction(p)
    p.add_argument("--pages", help="pages to do, like 1-20,25 (default: all)")
    p.add_argument("--redo", action="store_true", help="redo pages already done, dropping edits")
    p.set_defaults(func=cmd_detect)

    p = sub.add_parser("render", help="draw panels over pages for review")
    work(p)
    p.add_argument("--pages")
    p.add_argument("--unreviewed", action="store_true", help="only pages not reviewed yet")
    p.add_argument("--sheet", action="store_true", help="several pages per image (for skimming)")
    p.add_argument("--per-sheet", type=int, default=6)
    p.add_argument("--columns", type=int, default=3)
    p.add_argument("--sheet-height", type=int, default=640)
    p.add_argument("--height", type=int, default=1100, help="page height in single-page images")
    p.set_defaults(func=cmd_render)

    p = sub.add_parser("zoom", help="close-up of part of a page with a fine grid")
    work(p)
    p.add_argument("page", type=int)
    p.add_argument("region", help="x,y,w,h in page fractions")
    p.add_argument("--step", type=float, default=0.01, help="grid spacing in page fractions")
    p.add_argument("--size", type=int, default=1100)
    p.set_defaults(func=cmd_zoom)

    p = sub.add_parser("set", help="replace a page's panels")
    work(p)
    p.add_argument("page", type=int)
    p.add_argument("rects", help='"x,y,w,h; x,y,w,h" in reading order, or "whole"')
    p.add_argument("--corners", action="store_true", help="rectangles are x0,y0,x1,y1 instead")
    p.add_argument("--snap", action="store_true", help="move edges onto the nearest gutters")
    p.add_argument("--auto-order", action="store_true", help="sort into reading order")
    p.set_defaults(func=cmd_set)

    p = sub.add_parser("order", help="change the reading order of a page's panels")
    work(p)
    p.add_argument("page", type=int)
    p.add_argument("order", help="current panel numbers in the new order, like 2,1,3")
    p.set_defaults(func=cmd_order)

    p = sub.add_parser("reviewed", help="mark pages as checked")
    work(p)
    p.add_argument("pages")
    p.add_argument("--undo", action="store_true")
    p.set_defaults(func=cmd_reviewed)

    p = sub.add_parser("status", help="what's done and what's left")
    work(p)
    p.set_defaults(func=cmd_status)

    p = sub.add_parser("write", help="write the .gut file")
    work(p)
    p.add_argument("-o", "--output")
    p.add_argument("--reviewed-only", action="store_true", help="leave out pages not reviewed")
    p.set_defaults(func=cmd_write)

    p = sub.add_parser("verify", help="check a .gut file (and that it fits a comic)")
    p.add_argument("gut")
    p.add_argument("comic", nargs="?")
    p.set_defaults(func=cmd_verify)

    args = parser.parse_args(argv)
    args.func(args)


if __name__ == "__main__":
    main()
