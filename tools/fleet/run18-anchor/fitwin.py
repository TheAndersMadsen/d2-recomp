#!/usr/bin/env python3
"""fitwin.py — windowed chamfer refit of the automap stamp offset (the
closed-loop steering locator, RUN18).

Same model as route-run12/fit_lines.py (townN1 wall-cell points projected
at the automap half-scale (8,4) px/cell; top-hat + 2:1-slope-chain line
pixels; 60%-trimmed-mean chamfer) but the offset search is a WINDOWED
coarse+refine around a PREDICTED offset, which (a) is fast enough in-loop
and (b) kills the fence-lattice alias minima run17 saw in full-plane
searches.

Predictor: the camera follows the hero, so a commanded hero move (dx,dy)
cells shifts the stamp plane by (-8*(dx-dy), -4*(dx+dy)) px.

Hero read: the settled-camera feet anchor (400,278) inverse-projected
through the fitted offset — the walkfix convention:
  cell_x = ((400-ox)/8 + (278-oy)/4)/2
  cell_y = ((278-oy)/4 - (400-ox)/8)/2
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(
    os.path.abspath(__file__)))))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "build", "impl-walkfix"))
sys.path.insert(0, os.path.join(ROOT, "build", "impl-walkfix", "route-run12"))
import mapview  # noqa: E402
from matcher import read_ppm  # noqa: E402

DS1 = os.path.join(ROOT, "build/assets/map/townN1.ds1")
FEET = (400, 278)


def stamp_wall_points():
    d = mapview.ds1_parse(mapview.read_bytes(DS1))
    W, H = d["w"], d["h"]
    walls = []
    for og, wg in zip(d["orients"], d["walls"]):
        for y in range(H):
            for x in range(W):
                ov = og[y * W + x] & 0xFF
                w32 = wg[y * W + x]
                if ov == 0 or (w32 & 0xFF) == 0 or ((w32 >> 31) & 1):
                    continue
                px, py = 8 * (x - y), 4 * (x + y)
                walls.append((px, py + 4))
                walls.append((px + 4, py + 2))
                walls.append((px - 4, py + 2))
                walls.append((px, py))
                walls.append((px, py + 8))
    return walls


def line_pixels(path):
    """(dist, w, h, npx) chamfer dist to thin bright 2:1-slope chains."""
    w, h, px = read_ppm(path)
    gray = [0] * (w * h)
    for i in range(w * h):
        gray[i] = (px[i * 3] + px[i * 3 + 1] + px[i * 3 + 2]) // 3
    W1 = w + 1
    ii = [0] * (W1 * (h + 1))
    for y in range(h):
        rs = 0
        for x in range(w):
            rs += gray[y * w + x]
            ii[(y + 1) * W1 + x + 1] = ii[y * W1 + x + 1] + rs
    R = 7
    mask = bytearray(w * h)
    for y in range(h):
        y0, y1 = max(0, y - R), min(h - 1, y + R)
        for x in range(w):
            x0, x1 = max(0, x - R), min(w - 1, x + R)
            cnt = (x1 - x0 + 1) * (y1 - y0 + 1)
            s = ii[(y1 + 1) * W1 + x1 + 1] - ii[y0 * W1 + x1 + 1] \
                - ii[(y1 + 1) * W1 + x0] + ii[y0 * W1 + x0]
            if gray[y * w + x] - s / cnt >= 32:
                mask[y * w + x] = 1
    lines = bytearray(w * h)

    def at(x, y):
        return 0 <= x < w and 0 <= y < h and mask[y * w + x]

    for y in range(h):
        for x in range(w):
            if not mask[y * w + x]:
                continue
            up = at(x - 2, y - 1) + at(x - 4, y - 2) + at(x + 2, y + 1) \
                + at(x + 4, y + 2)
            dn = at(x - 2, y + 1) + at(x - 4, y + 2) + at(x + 2, y - 1) \
                + at(x + 4, y - 2)
            if up >= 2 or dn >= 2:
                lines[y * w + x] = 1
    INF = 30
    dist = [INF] * (w * h)
    for i in range(w * h):
        if lines[i]:
            dist[i] = 0
    for y in range(h):
        for x in range(w):
            i = y * w + x
            d = dist[i]
            if x:
                d = min(d, dist[i - 1] + 3)
            if y:
                d = min(d, dist[i - w] + 3)
                if x:
                    d = min(d, dist[i - w - 1] + 4)
                if x < w - 1:
                    d = min(d, dist[i - w + 1] + 4)
            dist[i] = d
    for y in range(h - 1, -1, -1):
        for x in range(w - 1, -1, -1):
            i = y * w + x
            d = dist[i]
            if x < w - 1:
                d = min(d, dist[i + 1] + 3)
            if y < h - 1:
                d = min(d, dist[i + w] + 3)
                if x < w - 1:
                    d = min(d, dist[i + w + 1] + 4)
                if x:
                    d = min(d, dist[i + w - 1] + 4)
            dist[i] = d
    return dist, w, h, sum(lines)


def _sc(dist, w, h, pts, ox, oy, trim=0.6):
    ds = []
    for (px, py) in pts:
        sx = px + ox
        sy = py + oy
        if 0 <= sx < w and 0 <= sy < h:
            ds.append(dist[sy * w + sx])
    if len(ds) < 150:
        return 1e9
    ds.sort()
    k = max(10, int(len(ds) * trim))
    return sum(ds[:k]) / k


def fit_window(dist, w, h, walls, ox0, oy0, win_ox=80, win_oy=56):
    """coarse stride-4 window search + stride-1 refine around (ox0,oy0)."""
    ox0, oy0 = int(round(ox0)), int(round(oy0))
    sub = walls[::3]
    best = (1e9, ox0, oy0)
    lo_x, hi_x = ox0 - win_ox, ox0 + win_ox
    lo_y, hi_y = oy0 - win_oy, oy0 + win_oy
    for oy in range(lo_y, hi_y + 1, 4):
        for ox in range(lo_x, hi_x + 1, 4):
            m = _sc(dist, w, h, sub, ox, oy)
            if m < best[0]:
                best = (m, ox, oy)
    for oy in range(best[2] - 4, best[2] + 5):
        for ox in range(best[1] - 4, best[1] + 5):
            m = _sc(dist, w, h, walls, ox, oy)
            if m < best[0]:
                best = (m, ox, oy)
    return best  # (chamfer px/4, ox, oy)


def hero_cell(ox, oy):
    a = (FEET[0] - ox) / 8.0
    b = (FEET[1] - oy) / 4.0
    return ((a + b) / 2.0, (b - a) / 2.0)


def offset_delta(dx, dy):
    """stamp-plane shift for a hero move of (dx,dy) cells."""
    return (int(round(-8 * (dx - dy))), int(round(-4 * (dx + dy))))


if __name__ == "__main__":
    import time
    import json
    walls = stamp_wall_points()
    print("wall pts", len(walls))
    # run17 published fits: frame -> (offset, expected hero cell)
    table = [
        ("32-ext-7-deepen-map", 133, 28),
        ("33-ext-8-q1-map", 133, 30),
        ("34-ext-9-q2-notch-map", 157, -6),
        ("36-ext-11-q4-map", 157, -6),
        ("38-ext-13-q6-base-map", 157, -6),
        ("27-ext-1-map", None, None),
    ]
    for name, ox, oy in table:
        p = os.path.join(ROOT, "build/w82-run3/run17/shots", name + ".ppm")
        t = time.time()
        dist, w, h, npx = line_pixels(p)
        t1 = time.time() - t
        if ox is None:   # no published offset: full-plane-style wide window
            b = fit_window(dist, w, h, walls, -50, 10, win_ox=260, win_oy=200)
        else:
            b = fit_window(dist, w, h, walls, ox, oy)
        hc = hero_cell(b[1], b[2])
        print(f"{name}: line_px={npx} extract {t1:.1f}s  "
              f"fit ({b[1]},{b[2]}) chamfer {b[0]:.2f} ({b[0]/4:.2f}px)  "
              f"hero ({hc[0]:.1f},{hc[1]:.1f})  "
              f"[published off ({ox},{oy})]")
