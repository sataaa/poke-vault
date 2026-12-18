#!/usr/bin/env python3
"""Poke Vault's logo: a cartridge whose label holds a vault dial, and the name in rounded
monoline letters. One set of shapes gives the SVG files and the PNG pictures (drawn here, no
image library), and the app's icon (tools/host-build/gen_project.py imports this file).

    python3 tools/logo/logo.py OUT_DIR

writes logo-light.svg, logo-dark.svg, logo-light.png, logo-dark.png (the mark and the name),
mark.svg, icon-512.png and icon-dark-512.png (the mark on a rounded square) and favicon-32.png
and favicon-64.png.
"""
import math
import pathlib
import struct
import sys
import zlib

# Colours of the app's two themes (the light one is the default).
LIGHT = {
    "bg": (241, 236, 238), "body": (43, 31, 38), "ridge": (90, 74, 82), "label": (227, 16, 30),
    "dial": (255, 255, 255), "notch": (255, 255, 255), "wheel": (43, 31, 38), "ink": (58, 42, 49), "accent": (204, 15, 28),
}
DARK = {
    "bg": (18, 17, 20), "body": (58, 57, 64), "ridge": (90, 89, 98), "label": (245, 197, 24),
    "dial": (18, 17, 20), "notch": (18, 17, 20), "wheel": (245, 197, 24), "ink": (243, 241, 234), "accent": (245, 197, 24),
}


# --- Shapes ---------------------------------------------------------------------------------
# ("rrect", x0, y0, x1, y1, r, colour) | ("circle", cx, cy, r, colour) | ("line", [(x, y)...], width, colour)

def mark(c, ox=0.0, oy=0.0, k=1.0):
    """The cartridge with the vault dial, in a 100 x 100 box at (ox, oy), scaled by k."""
    def P(x, y):
        return ox + x * k, oy + y * k
    s = []
    x0, y0 = P(16, 4)
    x1, y1 = P(84, 96)
    s.append(("rrect", x0, y0, x1, y1, 11 * k, c["body"]))
    for y in (82, 89):  # the grip
        s.append(("line", [P(34, y), P(66, y)], 3.2 * k, c["ridge"]))
    x0, y0 = P(24, 14)
    x1, y1 = P(76, 72)
    s.append(("rrect", x0, y0, x1, y1, 8 * k, c["label"]))
    cx, cy = P(50, 43)
    s.append(("circle", cx, cy, 17 * k, c["dial"]))
    for i in range(12):  # the dial's marks around it
        a = math.radians(i * 30)
        s.append(("circle", cx + math.cos(a) * 22.0 * k, cy + math.sin(a) * 22.0 * k, 1.6 * k, c["notch"]))
    for deg in (-90, 30, 150):  # the vault wheel: three spokes and a hub
        a = math.radians(deg)
        end = (cx + math.cos(a) * 11.5 * k, cy + math.sin(a) * 11.5 * k)
        s.append(("line", [(cx, cy), end], 3.6 * k, c["wheel"]))
        s.append(("circle", end[0], end[1], 3.2 * k, c["wheel"]))
    s.append(("circle", cx, cy, 4.6 * k, c["wheel"]))
    return s


def _arc(cx, cy, r, a0, a1, n=12, ry=None):
    ry = r if ry is None else ry
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n)))
            for i in range(n + 1)]


# Letters on a 10-unit cap height: (advance, strokes).
LETTERS = {
    "P": (6.6, [[(0, 10), (0, 0), (3.4, 0)] + _arc(3.4, 2.75, 2.75, -90, 90)[1:] + [(0, 5.5)]]),
    "O": (7.6, [_arc(3.8, 3.8, 3.8, 180, 360, 12) + _arc(3.8, 6.2, 3.8, 0, 180, 12)[0:] + [(0, 3.8)]]),
    "K": (6.8, [[(0, 0), (0, 10)], [(6.4, 0), (0, 6.2)], [(2.2, 4.1), (6.6, 10)]]),
    "E": (6.0, [[(6.0, 0), (0, 0), (0, 10), (6.0, 10)], [(0, 5), (5.0, 5)]]),
    "V": (7.4, [[(0, 0), (3.7, 10), (7.4, 0)]]),
    "A": (7.4, [[(0, 10), (3.7, 0), (7.4, 10)], [(1.35, 6.6), (6.05, 6.6)]]),
    "U": (7.0, [[(0, 0)] + _arc(3.5, 6.5, 3.5, 180, 0, 12) + [(7.0, 0)]]),
    "L": (5.8, [[(0, 0), (0, 10), (5.8, 10)]]),
    "T": (7.0, [[(0, 0), (7.0, 0)], [(3.5, 0), (3.5, 10)]]),
}


def word(text, x, y, h, width, colour, gap=2.6):
    """The letters of `text` from (x, y), `h` high; returns (shapes, end x)."""
    k = h / 10.0
    s = []
    for ch in text:
        if ch == " ":
            x += 4.0 * k
            continue
        adv, strokes = LETTERS[ch]
        for st in strokes:
            s.append(("line", [(x + px * k, y + py * k) for px, py in st], width, colour))
        x += (adv + gap) * k
    return s, x - gap * k


def logo(c):
    """The mark and the name beside it: (shapes, width, height)."""
    s = mark(c, 0, 0, 1.2)
    h, w = 40.0, 6.6
    first, x = word("POKE", 140, 40, h, w, c["ink"])
    second, x = word("VAULT", x + 26, 40, h, w, c["accent"])
    return s + first + second, x + w / 2 + 4, 120


def icon(c, size=100.0, background=True):
    s = []
    if background:
        s.append(("rrect", 0, 0, size, size, size * 0.22, c["bg"]))
    k = size / 100.0 * (0.78 if background else 1.0)
    off = (size - 100 * k) / 2
    return s + mark(c, off, off, k)


# --- SVG ------------------------------------------------------------------------------------

def _hex(c):
    return "#%02X%02X%02X" % c


def svg(shapes, w, h, title):
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w:g} {h:g}" width="{w:g}" height="{h:g}" role="img" aria-label="{title}">',
           f"<title>{title}</title>"]
    for sh in shapes:
        if sh[0] == "rrect":
            _, x0, y0, x1, y1, r, c = sh
            out.append(f'<rect x="{x0:.2f}" y="{y0:.2f}" width="{x1 - x0:.2f}" height="{y1 - y0:.2f}" rx="{r:.2f}" fill="{_hex(c)}"/>')
        elif sh[0] == "circle":
            _, cx, cy, r, c = sh
            out.append(f'<circle cx="{cx:.2f}" cy="{cy:.2f}" r="{r:.2f}" fill="{_hex(c)}"/>')
        else:
            _, pts, width, c = sh
            d = "M" + " L".join(f"{x:.2f} {y:.2f}" for x, y in pts)
            out.append(f'<path d="{d}" fill="none" stroke="{_hex(c)}" stroke-width="{width:.2f}" stroke-linecap="round" stroke-linejoin="round"/>')
    out.append("</svg>")
    return "\n".join(out) + "\n"


# --- Pixels ---------------------------------------------------------------------------------

def _seg_dist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    L = dx * dx + dy * dy
    t = 0.0 if L == 0 else max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / L))
    return math.hypot(px - ax - t * dx, py - ay - t * dy)


def raster(shapes, w, h, scale):
    """RGBA rows of `shapes` drawn at `scale` pixels a unit, w x h units; edges smoothed."""
    W, H = max(1, round(w * scale)), max(1, round(h * scale))
    buf = [[0.0, 0.0, 0.0, 0.0] for _ in range(W * H)]  # premultiplied

    def paint(x0, y0, x1, y1, dist, c):
        xs, xe = max(0, int(x0 * scale) - 1), min(W, int(x1 * scale) + 2)
        ys, ye = max(0, int(y0 * scale) - 1), min(H, int(y1 * scale) + 2)
        for py in range(ys, ye):
            for px in range(xs, xe):
                d = dist((px + 0.5) / scale, (py + 0.5) / scale) * scale
                a = 0.5 - d
                if a <= 0:
                    continue
                a = min(1.0, a)
                p = buf[py * W + px]
                for i in range(3):
                    p[i] = c[i] / 255.0 * a + p[i] * (1 - a)
                p[3] = a + p[3] * (1 - a)

    for sh in shapes:
        if sh[0] == "rrect":
            _, x0, y0, x1, y1, r, c = sh
            cx, cy, hx, hy = (x0 + x1) / 2, (y0 + y1) / 2, (x1 - x0) / 2 - r, (y1 - y0) / 2 - r

            def d_rr(x, y, cx=cx, cy=cy, hx=hx, hy=hy, r=r):
                qx, qy = abs(x - cx) - hx, abs(y - cy) - hy
                return math.hypot(max(qx, 0), max(qy, 0)) + min(max(qx, qy), 0) - r
            paint(x0, y0, x1, y1, d_rr, c)
        elif sh[0] == "circle":
            _, cx, cy, r, c = sh
            paint(cx - r, cy - r, cx + r, cy + r, lambda x, y, cx=cx, cy=cy, r=r: math.hypot(x - cx, y - cy) - r, c)
        else:
            _, pts, width, c = sh
            hw = width / 2
            segs = list(zip(pts, pts[1:])) or [(pts[0], pts[0])]
            xs = [p[0] for p in pts]
            ys = [p[1] for p in pts]

            def d_line(x, y, segs=segs, hw=hw):
                return min(_seg_dist(x, y, a[0], a[1], b[0], b[1]) for a, b in segs) - hw
            paint(min(xs) - hw, min(ys) - hw, max(xs) + hw, max(ys) + hw, d_line, c)
    rows = []
    for y in range(H):
        row = []
        for x in range(W):
            r, g, b, a = buf[y * W + x]
            row.append((0, 0, 0, 0) if a <= 0 else (round(r / a * 255), round(g / a * 255), round(b / a * 255), round(a * 255)))
        rows.append(row)
    return rows


def png(rows):
    h, w = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + bytes(v for px in row for v in px) for row in rows)

    def chunk(t, data):
        return struct.pack(">I", len(data)) + t + data + struct.pack(">I", zlib.crc32(t + data) & 0xFFFFFFFF)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")


def icon_rows(size):
    """The app's icon: the mark alone on a transparent ground, size x size pixels."""
    return raster(icon(LIGHT, 100.0, background=False), 100, 100, size / 100.0)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    out = pathlib.Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    for name, c in (("light", LIGHT), ("dark", DARK)):
        shapes, w, h = logo(c)
        (out / f"logo-{name}.svg").write_text(svg(shapes, w, h, "Poke Vault"), encoding="utf-8")
        (out / f"logo-{name}.png").write_bytes(png(raster(shapes, w, h, 2.0)))
    (out / "mark.svg").write_text(svg(icon(LIGHT), 100, 100, "Poke Vault"), encoding="utf-8")
    (out / "icon-512.png").write_bytes(png(raster(icon(LIGHT), 100, 100, 5.12)))
    (out / "icon-dark-512.png").write_bytes(png(raster(icon(DARK), 100, 100, 5.12)))
    for s in (32, 64):
        (out / f"favicon-{s}.png").write_bytes(png(raster(icon(LIGHT), 100, 100, s / 100.0)))


if __name__ == "__main__":
    main()
