#!/usr/bin/env python3
"""Generates DJ Effects' hand-written MPC skin into ../skins/ (TUI.json, Q-Links.json, PNGs).

The design is spec/ui-mockup.html: a headline with the mode's name that opens the list of modes, a large Macro knob between
two panels that say what each direction does in the current mode, and Character, Beat and
Volume in a column on the right. The build (tools/build.py of the SDK) copies skins/ verbatim.

    python3 tools/make_skin.py            (needs numpy; run from anywhere)

Per-mode texts are fixed Labels shown only for their mode (IndexedEnabling on Mode); the icons
and the LED ladders are film strips that follow Mode and Macro. Everything is drawn here;
knob_uni.png and fader_h_uni.png come from the SDK's UI kit (MIT).
"""

import math
import os
import shutil
import struct
import sys
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
OUT = os.path.join(PROJECT, "skins")
SDK = os.environ.get("MPC_SDK", os.path.join(os.path.dirname(PROJECT), "mpc-plugin-builder-sdk"))
KIT = os.path.join(SDK, "ui-kit", "mpc-red")

# Parameter indices (fixed forever, see README).
P_VOLUME, P_MACRO, P_MODE, P_CHARACTER, P_BEAT = 0, 1, 2, 3, 4

MODES = [
    # button,     left name,     left text,                       right name,    right text,                       character,        beat,        icons
    ("DJ Filter", "Lowpass",     "21 kHz bis 80 Hz, 24 dB",         "Highpass",    "20 Hz bis 8 kHz, 24 dB",           "Resonance",      None,        ("lp", "hp")),
    ("Space",     "Dark Room",   "Hall + Lowpass",                "Bright Room", "Hall + Highpass",                "Room Size",      None,        ("verbL", "verbR")),
    ("Dub Echo",  "Dark Echo",   "Echo, Lowpass im Feedback",     "Thin Echo",   "Echo, Highpass im Feedback",     "Feedback",       "Echo Time", ("echoL", "echoR")),
    ("Noise",     "Sink",        "Rauschen + Lowpass",            "Riser",       "Rauschen + Highpass",            "Noise Level",    None,        ("noiseL", "noiseR")),
    ("Crush",     "Rate",        "22 kHz bis 1 kHz",                "Bits",        "10 bis 2 Bit",                     "Drive",          None,        ("rate", "bits")),
    ("Gate",      "Tremolo",     "Weich pulsieren",               "Chop",        "Hart zerhacken",                 "Pulse Width",    "Pulse",     ("trem", "chop")),
    ("Roll",      "Dark Roll",   "Loop 2×Beat bis Beat/4",          "Bright Roll", "Loop 2×Beat bis Beat/4",           "Original",       "Loop",      ("roll", "roll")),
    ("Jet",       "Hollow",      "Flanger, hohl",                 "Jet",         "Flanger, Düsenjet",              "Rate",           None,        ("flangeL", "flangeR")),
    ("Barber",    "Falling",     "Endlos fallend",                "Rising",      "Endlos steigend",                "Depth",          None,        ("fall", "rise")),
    ("Wash Out",  "Dark Wash",   "Trocken weg, Hall bleibt",      "Bright Wash", "Am Ende: Freeze",                "Damping",        None,        ("washL", "washR")),
    ("Tape Stop", "Tape Stop",   "Band bremst bis Stillstand",    "Wow",         "Leiern einer Kassette",          "Brake / Wobble", None,        ("stop", "wow")),
]
NUM_MODES = len(MODES)
DIVISIONS = ["1/64", "1/32T", "1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D",
             "1/4", "1/2T", "1/4D", "1/2", "1/2D", "1/1", "2/1"]

# Colours (RGB) and their AARRGGBB form for labels.
CYAN, ORANGE, RED = (0x38, 0xC6, 0xE0), (0xFF, 0x9A, 0x3C), (0xD3, 0x11, 0x45)
def argb(rgb, a=255): return "%02x%02x%02x%02x" % (a, rgb[0], rgb[1], rgb[2])
WHITE, GREY, DIM, SUBTEXT = "fff2f0f5", "ff8d8a92", "ff6f6c76", "ffb7b4bd"

# ---- layout (tab coordinates, 1280 x 628) -------------------------------------------------
HEAD_X, HEAD_Y, HEAD_W, HEAD_H = 24, 16, 1232, 104   # mode headline, tap opens the mode list
CHEV_R = 30
MENU = "Local/2/modeMenu"            # UI-only switch: 0 = controls shown, 1 = mode picker shown
OPEN, CLOSED = "IndexedEnabling/1/2/" + MENU, "IndexedEnabling/0/2/" + MENU
PICKER_TOP = 128
TILE_X0, TILE_Y0, TILE_W, TILE_H, TILE_GAP = 24, 136, 299, 150, 12
SIDE_Y, SIDE_W = 150, 300
LEFT_X, RIGHT_X = 24, 664
MACRO_SIZE, MACRO_FRAMES = 264, 81
MACRO_CX = 494                       # centre between the two panels
MACRO_Y = 186
COL_X, COL_W, CARD_H = 984, 272, 112
CARD_Y = [150, 282, 414]             # Character, Beat, Volume
ICON_W, ICON_H = 230, 92
LADDER_CELLS, CELL_W, CELL_H, CELL_GAP = 10, 20, 14, 5
LADDER_W = LADDER_CELLS * CELL_W + (LADDER_CELLS - 1) * CELL_GAP
LADDER_FRAMES = 81


# =============================================================================================
# Drawing (numpy, straight RGBA float; coverage from signed distances, 1 px anti-aliasing)
# =============================================================================================
class Img:
    def __init__(self, w, h, rgba=(0, 0, 0, 0)):
        self.w, self.h = w, h
        self.a = np.zeros((h, w, 4), np.float64)
        self.a[:] = [rgba[0] / 255, rgba[1] / 255, rgba[2] / 255, rgba[3] / 255]
        ys, xs = np.mgrid[0:h, 0:w]
        self.x, self.y = xs + 0.5, ys + 0.5

    def copy(self):
        c = Img.__new__(Img)
        c.w, c.h, c.a, c.x, c.y = self.w, self.h, self.a.copy(), self.x, self.y
        return c

    def paint(self, cov, colour, alpha=1.0):
        """Source-over with coverage array cov (0..1). colour: RGB tuple or (h, w, 3) array."""
        col = np.asarray(colour, np.float64) / 255.0
        sa = np.clip(cov, 0, 1) * alpha
        da = self.a[..., 3]
        oa = sa + da * (1 - sa)
        k = da * (1 - sa)
        safe = np.where(oa > 0, oa, 1)
        for i in range(3):
            ci = col[..., i] if col.ndim == 3 else col[i]
            self.a[..., i] = (ci * sa + self.a[..., i] * k) / safe
        self.a[..., 3] = oa

    def rows(self):
        b = (np.clip(self.a, 0, 1) * 255 + 0.5).astype(np.uint8)
        return [bytes(r) for r in b.reshape(self.h, self.w * 4)]


def cov(sd):
    return np.clip(0.5 - sd, 0, 1)


def sd_circle(im, cx, cy, r):
    return np.hypot(im.x - cx, im.y - cy) - r


def sd_rrect(im, x, y, w, h, r):
    cx, cy = x + w / 2, y + h / 2
    qx, qy = np.abs(im.x - cx) - (w / 2 - r), np.abs(im.y - cy) - (h / 2 - r)
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


def sd_triangle(im, a, b, c):
    """Signed distance to a filled triangle (negative inside)."""
    d = np.minimum(np.minimum(sd_segment(im, *a, *b), sd_segment(im, *b, *c)), sd_segment(im, *c, *a))
    def side(p, q):
        return (q[0] - p[0]) * (im.y - p[1]) - (q[1] - p[1]) * (im.x - p[0])
    s1, s2, s3 = side(a, b), side(b, c), side(c, a)
    inside = ((s1 >= 0) & (s2 >= 0) & (s3 >= 0)) | ((s1 <= 0) & (s2 <= 0) & (s3 <= 0))
    return np.where(inside, -d, d)


def sd_segment(im, x0, y0, x1, y1):
    vx, vy = x1 - x0, y1 - y0
    ll = vx * vx + vy * vy or 1.0
    t = np.clip(((im.x - x0) * vx + (im.y - y0) * vy) / ll, 0, 1)
    return np.hypot(im.x - (x0 + vx * t), im.y - (y0 + vy * t))


def sd_polyline(im, pts):
    d = np.full((im.h, im.w), 1e9)
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        d = np.minimum(d, sd_segment(im, x0, y0, x1, y1))
    return d


def stroke(im, pts, width, colour, alpha=1.0):
    im.paint(cov(sd_polyline(im, pts) - width / 2), colour, alpha)


def sd_arc(im, cx, cy, r_in, r_out, a0, a1):
    """Annular arc, angles in degrees, 0 = 12 o'clock, clockwise; round caps."""
    if a1 < a0:
        a0, a1 = a1, a0
    dx, dy = im.x - cx, im.y - cy
    d = np.hypot(dx, dy)
    ang = np.degrees(np.arctan2(dx, -dy))
    ring = np.maximum(d - r_out, r_in - d)
    inside = (ang >= a0) & (ang <= a1)
    rm, cr = (r_in + r_out) / 2, (r_out - r_in) / 2
    caps = np.full(d.shape, 1e9)
    for a in (a0, a1):
        ex, ey = cx + rm * math.sin(math.radians(a)), cy - rm * math.cos(math.radians(a))
        caps = np.minimum(caps, np.hypot(im.x - ex, im.y - ey) - cr)
    return np.where(inside, ring, caps)


def write_png(path, im):
    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)
    rows = im if isinstance(im, list) else im.rows()
    width = len(rows[0]) // 4
    raw = b"".join(b"\0" + r for r in rows)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, len(rows), 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def strip(frames):
    rows = []
    for f in frames:
        rows.extend(f.rows())
    return rows


def mix(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


# ---- background -----------------------------------------------------------------------------
def draw_background(menu=False):
    im = Img(1280, 628, (0x14, 0x13, 0x15, 255))
    # radial glow behind the knob
    r = np.hypot((im.x - 640) / 900, (im.y - 0.62 * 628) / 420)
    t = np.clip(r / 1.0, 0, 1)
    c0, c1, c2 = np.array([0x22, 0x20, 0x25]), np.array([0x18, 0x17, 0x1A]), np.array([0x14, 0x13, 0x15])
    t1 = np.clip(t / 0.6, 0, 1)[..., None]
    t2 = np.clip((t - 0.6) / 0.4, 0, 1)[..., None]
    col = np.where(t[..., None] < 0.6, c0 + (c1 - c0) * t1, c1 + (c2 - c1) * t2)
    im.paint(np.ones((im.h, im.w)), col)
    # cards of the right column
    for y in ([] if menu else CARD_Y):
        im.paint(cov(sd_rrect(im, COL_X, y, COL_W, CARD_H, 10)), (0x1F, 0x1E, 0x22))
        edge = np.abs(sd_rrect(im, COL_X + 0.5, y + 0.5, COL_W - 1, CARD_H - 1, 10)) - 0.5
        im.paint(cov(edge), (0x2D, 0x2B, 0x31))
    # mode headline: a box with a red round button holding a down chevron
    sd = sd_rrect(im, HEAD_X, HEAD_Y, HEAD_W, HEAD_H, 14)
    im.paint(cov(sd), (0x20, 0x1F, 0x24))
    im.paint(cov(np.abs(sd + 0.5) - 0.5), (0x33, 0x30, 0x38))
    if menu:
        return im
    # direction arrows before LINKS / after RECHTS (the MPC's fonts may lack arrow glyphs)
    cy = SIDE_Y + 13
    for tip, back in ((LEFT_X, LEFT_X + 11), (RIGHT_X + SIDE_W, RIGHT_X + SIDE_W - 11)):
        im.paint(cov(sd_triangle(im, (tip, cy), (back, cy - 7), (back, cy + 7))), (0x6F, 0x6C, 0x76))
    return im


# ---- headline button: red circle with a chevron (down = closed, up = open) -----------------------
CHEV_BOX = 2 * CHEV_R + 16
def draw_chevron(up):
    im = Img(CHEV_BOX, CHEV_BOX)
    c = CHEV_BOX / 2
    for k in range(6, 0, -1):
        im.paint(cov(sd_circle(im, c, c, CHEV_R + k)), RED, 0.05)
    im.paint(cov(sd_circle(im, c, c, CHEV_R)), RED)
    d = -1 if up else 1
    stroke(im, [(c - 11, c - 5 * d), (c, c + 7 * d), (c + 11, c - 5 * d)], 5, (0xFF, 0xFF, 0xFF))
    return im


# ---- mode picker tiles -------------------------------------------------------------------------
TGLOW = 8
def draw_tile(kind):
    im = Img(TILE_W + 2 * TGLOW, TILE_H + 2 * TGLOW)
    sd = sd_rrect(im, TGLOW, TGLOW, TILE_W, TILE_H, 12)
    if kind == "on":
        for k in range(TGLOW, 0, -1):
            im.paint(cov(sd - k), RED, 0.05)
        g = np.clip((im.y - TGLOW) / TILE_H, 0, 1)[..., None]
        im.paint(cov(sd), np.array([0xE0, 0x17, 0x4F]) + (np.array([0xB1, 0x0E, 0x3A]) - np.array([0xE0, 0x17, 0x4F])) * g)
        im.paint(cov(np.abs(sd + 0.5) - 0.5), (0xFF, 0x4A, 0x76))
    else:
        im.paint(cov(sd), (0x26, 0x24, 0x2A) if kind == "off" else (0x1B, 0x1A, 0x1E))
        im.paint(cov(np.abs(sd + 0.5) - 0.5), (0x38, 0x35, 0x3D))
    if kind == "close":
        cx, cy = TGLOW + TILE_W / 2, TGLOW + 52
        stroke(im, [(cx - 16, cy - 16), (cx + 16, cy + 16)], 5, (0xB7, 0xB4, 0xBD))
        stroke(im, [(cx - 16, cy + 16), (cx + 16, cy - 16)], 5, (0xB7, 0xB4, 0xBD))
    return im


# ---- icons ----------------------------------------------------------------------------------
def sine(y, a, f, ph=0.0, x0=10, x1=220, step=3):
    return [(x, y + a * math.sin((x - x0) / (x1 - x0) * math.pi * 2 * f + ph)) for x in range(x0, x1 + 1, step)]


def draw_icon(kind, col):
    im = Img(ICON_W, ICON_H)
    stroke(im, [(6, 84), (224, 84)], 2, (0x3A, 0x37, 0x3F))
    bar = lambda x, y, w, h, a=1.0: im.paint(cov(sd_rrect(im, x, y, w, h, 3)), col, a)
    if kind == "lp":
        pts = [(10, 36), (120, 36)] + [(120 + i * 2.5, 36 - 6 * math.sin(i / 8 * math.pi) + max(0, i - 8) * 1.6) for i in range(1, 41)]
        stroke(im, pts, 4, col)
    elif kind == "hp":
        pts = [(220 - x, y) for x, y in reversed([(10, 36), (120, 36)] + [(120 + i * 2.5, 36 - 6 * math.sin(i / 8 * math.pi) + max(0, i - 8) * 1.6) for i in range(1, 41)])]
        stroke(im, pts, 4, col)
    elif kind in ("verbL", "verbR"):
        c = 0.7 if kind == "verbL" else 1.0
        for i in range(9):
            h = 64 * math.exp(-i / 3.2) * c + 6
            bar(18 + i * 23, 84 - h, 12, h, 1 - i * 0.08)
    elif kind in ("echoL", "echoR"):
        for i in range(6):
            h = 66 * 0.72 ** i
            bar(20 + i * 38, 84 - h, 10, h)
    elif kind in ("noiseL", "noiseR"):
        seed, pts = (3 if kind == "noiseL" else 11), []
        for x in range(10, 221, 4):
            seed = (seed * 9301 + 49297) % 233280
            env = 1 - (x - 10) / 260 if kind == "noiseL" else 0.2 + (x - 10) / 260
            pts.append((x, 48 + (seed / 233280 - 0.5) * 70 * env))
        stroke(im, pts, 2.5, col)
    elif kind == "rate":
        pts = [(10, 48)]
        for i in range(9):
            x0, y = 10 + i * 23.3, 48 - 34 * math.sin(i / 8 * math.pi * 2)
            pts += [(x0, y), (x0 + 23.3, y)]
        stroke(im, pts, 3.5, col)
    elif kind == "bits":
        pts = [(x, 48 - round(math.sin((x - 10) / 210 * math.pi * 2) * 2) / 2 * 34) for x in range(10, 221, 1)]
        stroke(im, pts, 3.5, col)
    elif kind == "trem":
        stroke(im, sine(48, 26, 4, -math.pi / 2), 4, col)
    elif kind == "chop":
        pts = [(10, 76)]
        for i in range(5):
            x = 10 + i * 42
            pts += [(x, 76), (x, 18), (x + 22, 18), (x + 22, 76), (x + 42, 76)]
        stroke(im, pts, 3.5, col)
    elif kind == "roll":
        for i in range(4):
            w, x = 100 / 2 ** i, 10.0
            for _ in range(2 ** i):
                if x >= 220:
                    break
                bar(x, 20 + i * 15, max(w - 4, 4), 11, 1 - i * 0.18)
                x += w
    elif kind == "flangeL":
        stroke(im, sine(48, 24, 2.5), 3, col); stroke(im, sine(48, 12, 5, 1), 2, col)
    elif kind == "flangeR":
        stroke(im, sine(48, 30, 1.2), 4, col); stroke(im, sine(48, 16, 6), 2, col)
    elif kind in ("fall", "rise"):
        for i in range(5):
            x = 14 + i * 44
            stroke(im, [(x, 78), (x + 34, 20)] if kind == "rise" else [(x, 20), (x + 34, 78)], 4, col)
    elif kind in ("washL", "washR"):
        a, b = [], []
        for x in range(10, 221, 3):
            t = (x - 10) / 210
            a.append((x, 48 - 30 * (1 - t) * math.sin(t * 40)))
            b.append((x, 60 - 30 * min(1, t * 1.6)))
        stroke(im, a, 2, col); stroke(im, b, 5, col)
    elif kind == "stop":
        pts = []
        for x in range(10, 221, 2):
            t = (x - 10) / 210
            pts.append((x, 48 - 30 * (1 - t * 0.9) * math.sin(30 * (t - t * t / 2))))
        stroke(im, pts, 3.5, col)
    elif kind == "wow":
        pts = [(x, 48 - 28 * math.sin((x - 10) / 210 * 28 + 2.2 * math.sin((x - 10) / 210 * 6))) for x in range(10, 221, 2)]
        stroke(im, pts, 3.5, col)
    return im


# ---- LED ladders (follow Macro) ---------------------------------------------------------------
def lit_cells(v):
    t = abs(v)
    return 0 if t <= 3 else math.ceil((t - 3) / 97 * LADDER_CELLS)


def draw_ladder(side):
    frames = []
    for f in range(LADDER_FRAMES):
        v = -100 + 200 * f / (LADDER_FRAMES - 1)
        n = lit_cells(v) if (v < 0) == (side == "left") else 0
        im = Img(LADDER_W, CELL_H + 8)
        col = CYAN if side == "left" else ORANGE
        for i in range(LADDER_CELLS):
            idx = i if side == "left" else LADDER_CELLS - 1 - i   # both grow from the outer edge
            x = i * (CELL_W + CELL_GAP)
            sd = sd_rrect(im, x, 4, CELL_W, CELL_H, 3)
            if idx < n:
                for k in (4, 3, 2, 1):
                    im.paint(cov(sd - k), col, 0.08)
                im.paint(cov(sd), col)
            else:
                im.paint(cov(sd), (0x2B, 0x29, 0x30))
        frames.append(im)
    return frames


# ---- Macro knob ------------------------------------------------------------------------------
def draw_macro():
    S = MACRO_SIZE
    c = S / 2
    base = Img(S, S)
    # tick ring
    for i in range(41):
        a = math.radians(-135 + i * 270 / 40)
        r0, r1 = c - 4, (c - 15 if i % 5 == 0 else c - 11)
        col = (0xBD, 0xBA, 0xC3) if i == 20 else (0x3C, 0x3A, 0x41)
        stroke(base, [(c + r0 * math.sin(a), c - r0 * math.cos(a)), (c + r1 * math.sin(a), c - r1 * math.cos(a))],
               3 if i == 20 else 2, col)
    R_OUT, R_IN = c - 20, c - 33
    base.paint(cov(sd_arc(base, c, c, R_IN, R_OUT, -135, 135)), (0x2C, 0x2A, 0x30))
    dz = 0.03 * 135
    base.paint(cov(np.maximum(sd_arc(base, c, c, R_IN, R_OUT, -dz, dz), -1e9)), (0x4D, 0x4A, 0x53))
    body_r = R_IN - 10
    frames = []
    for f in range(MACRO_FRAMES):
        v = -1 + 2 * f / (MACRO_FRAMES - 1)
        deg = v * 135
        live = abs(v) > 0.03 + 1e-9
        col = CYAN if v < 0 else ORANGE
        im = base.copy()
        if live:
            sd = sd_arc(im, c, c, R_IN, R_OUT, min(0, deg), max(0, deg))
            for k in range(10, 0, -2):                        # glow
                im.paint(cov(sd - k), col, 0.06)
            im.paint(cov(sd), col)
        # body: drop shadow, radial gradient face, inner ring
        im.paint(cov(sd_circle(im, c, c + 2, body_r + 2)), (0x0D, 0x0C, 0x0E))
        g = np.clip(np.hypot(im.x - (c - 0.2 * body_r), im.y - (c - 0.36 * body_r)) / (1.5 * body_r), 0, 1)[..., None]
        k0, k1, k2 = np.array([0x4A, 0x47, 0x4F]), np.array([0x2A, 0x28, 0x2D]), np.array([0x18, 0x17, 0x1A])
        face = np.where(g < 0.55, k0 + (k1 - k0) * (g / 0.55), k1 + (k2 - k1) * ((g - 0.55) / 0.45))
        im.paint(cov(sd_circle(im, c, c, body_r)), face)
        im.paint(cov(np.abs(sd_circle(im, c, c, body_r - 12)) - 0.75), (0x3B, 0x39, 0x40))
        a = math.radians(deg)
        p0, p1 = 0.36 * body_r, body_r - 14
        pts = [(c + p0 * math.sin(a), c - p0 * math.cos(a)), (c + p1 * math.sin(a), c - p1 * math.cos(a))]
        stroke(im, pts, 10, (0x0D, 0x0C, 0x0E), 0.5)
        stroke(im, pts, 8, col if live else (0xE7, 0xE5, 0xEA))
        frames.append(im)
    return frames


# =============================================================================================
# TUI.json (written as text: overlay widgets need two consecutive "version" keys)
# =============================================================================================
class O(list):
    """An ordered JSON object that may repeat keys: O(("version", 2), ("version", 1), ...)."""


def dump(x, ind=0):
    pad, pad1 = "  " * ind, "  " * (ind + 1)
    if isinstance(x, O):
        if not x:
            return "{}"
        return "{\n" + ",\n".join(pad1 + dump(k) + ": " + dump(v, ind + 1) for k, v in x) + "\n" + pad + "}"
    if isinstance(x, list):
        if not x:
            return "[]"
        if all(isinstance(e, (str, int, float)) for e in x):
            return "[" + ", ".join(dump(e) for e in x) + "]"
        return "[\n" + ",\n".join(pad1 + dump(e, ind + 1) for e in x) + "\n" + pad + "]"
    if isinstance(x, bool):
        return "true" if x else "false"
    if isinstance(x, float):
        return repr(x)
    if isinstance(x, int):
        return str(x)
    s = str(x).replace("\\", "\\\\").replace('"', '\\"')
    return '"' + s + '"'


def rect(x, y, w, h):
    return "%g %g %g %g" % (round(x), round(y), round(w), round(h))


def bounds(r, focus="No", show="Hide", visible="Always", only=None):
    if only:
        return O([("version", 2), ("acceptsHWFocus", focus), ("showWhenDataModelInvalid", show),
                  ("whenVisible", visible), ("boundsType", "Absolute"), ("bounds", r),
                  ("additionalInvalidatingHandles", list(only))])
    return O([("version", 1), ("acceptsHWFocus", focus), ("showWhenDataModelInvalid", show),
              ("whenVisible", visible), ("boundsType", "Absolute"), ("bounds", r)])


def entry(name, typ, data, r, remap=None, **kw):
    return O([("version", 2),
              ("componentData", O([("version", 1), ("name", name), ("type", typ), ("data", data)])),
              ("handle remapping", O([("version", 1), ("map", [O([("key", k), ("value", v)]) for k, v in (remap or [])])])),
              ("bounds", bounds(r, **kw))])


def text_style(height, colour, just="left verticallyCentred", style="Regular", case="Original"):
    return O([("version", 1),
              ("font", O([("version", 1), ("name", "Titillium Web"), ("style", style), ("height", float(height))])),
              ("colour", colour), ("justification", just), ("case", case)])


def label(name, r, kind, handle, ts, text=None, only=None):
    data = [("version", 1), ("textStyle", ts), ("type", kind), ("handleName", handle)]
    if kind == "Text":
        data.append(("text", text))
    return entry(name, "Label", O(data), r, focus="No", show="Hide", only=only)


def image(name, r, file, handle=None, frames=None, only=None):
    if frames:
        data = O([("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", file),
                  ("numFrames", frames), ("handleName", handle)])
        return entry(name, "Image", data, r, focus="No", show="Hide", only=only)
    data = O([("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", file)])
    return entry(name, "Image", data, r, focus="No", show="Show", only=only)


def bg(colour="00000000"):
    img = O([("version", 1), ("colour", colour), ("image", "")])
    return O([("version", 1), ("focussed", img), ("unfocussed", img)])


def action(on, handler, data="", handle="Data"):
    return O([("version", 1), ("onAction", on), ("handler", handler), ("handleName", handle), ("additionalData", data)])


def component(actions, children, background="00000000", ignore=False):
    return O([("version", 2), ("actions", actions), ("backgroundData", bg(background)),
              ("ignoreMousePresses", ignore), ("disableCoarseDataWheel", False), ("componentsData", children)])


def focus_ring(w, h):
    data = O([("version", 1), ("backgroundColour", "19ffffff"), ("outlineColour", argb(RED)),
              ("backgroundInset", 4.0), ("outlineThickness", 1.0)])
    return entry("focus", "Focus", data, rect(0, 0, w, h), focus="No", show="Show", visible="WhenFocussed")


def film_knob(file, frames, x, y, size_w, size_h, horizontal=False):
    data = O([("version", 3), ("knobType", "FilmStrip"), ("filmStrip", file), ("numFrames", frames),
              ("invert", False), ("dragOrientation", "Horizontal" if horizontal else "Vertical"), ("handleName", "Data")])
    return entry("knob", "Knob", data, rect(x, y, size_w, size_h), focus="No", show="Show")


def overlay_actions():
    return [O([("version", 1), ("onAction", "Focus Lost"), ("handler", "Focus Lost"),
               ("handleName", "Focus Lost"), ("additionalData", "")])]


def knob_overlay(polarity):
    data = O([("version", 2), ("version", 1), ("actions", overlay_actions()), ("overlayType", "Knob With Header"),
              ("scaleType", "Linear"), ("polarityType", polarity), ("showMinusSign", True), ("handleName", "Data")])
    child = entry("overlay", "KnobOverlay", data, rect(0, 0, 1280, 800), focus="No", show="Show")
    return component([], [child], "ff1e1d1e", ignore=True)


def menu_overlay(numbers=False):
    data = O([("version", 1), ("version", 1), ("actions", overlay_actions()), ("withNumbers", numbers), ("handleName", "Data")])
    child = entry("overlay", "MenuOverlay", data, rect(0, 0, 1280, 800), focus="No", show="Show")
    return component([], [child], "ff1e1d1e", ignore=True)


def opens(overlay):
    return [action("Mouse Down", "Q-Link"), action("Double Click", "Show Overlay", overlay),
            action("Enter Pressed", "Show Overlay", overlay)]


def value_label(r, height, colour, just):
    return label("value", r, "Value", "Data", text_style(height, colour, just, "SemiBold"))


def definitions():
    macro = component(opens("knob overlay bipolar"), [
        focus_ring(MACRO_SIZE + 24, MACRO_SIZE + 24),
        film_knob("macro.png", MACRO_FRAMES, 12, 12, MACRO_SIZE, MACRO_SIZE)])
    card = lambda overlay: component(opens(overlay), [
        focus_ring(COL_W, CARD_H),
        film_knob("knob_uni.png", 127, 12, 11, 90, 90),
        value_label(rect(114, 50, COL_W - 126, 44), 30, WHITE, "left verticallyCentred")])
    fader = component(opens("knob overlay"), [
        focus_ring(COL_W, CARD_H),
        label("name", rect(14, 12, 120, 34), "Name", "Data", text_style(17, GREY, "left verticallyCentred", "SemiBold", "Upper Case")),
        value_label(rect(134, 10, COL_W - 148, 38), 26, WHITE, "right verticallyCentred"),
        film_knob("fader_h_uni.png", 127, 12, 60, 248, 36, horizontal=True)])
    # The headline: one tap (or Enter) shows or hides the mode picker. (The MPC's own list
    # overlay, MenuOverlay, came up empty on an MPC Live II with MPC OS 3.10.1.)
    header = component([action("Mouse Down", "Toggle Switch", handle=MENU), action("Enter Pressed", "Toggle Switch", handle=MENU)], [
        focus_ring(HEAD_W, HEAD_H),
        label("caption", rect(30, 12, 600, 24), "Text", "Data",
              text_style(16, GREY, "left verticallyCentred", "SemiBold", "Upper Case"), "DJ Effects  ·  Modus"),
        label("value", rect(28, 34, HEAD_W - 360, 64), "Value", "Data",
              text_style(60, WHITE, "left verticallyCentred", "Black", "Upper Case")),
        label("hint closed", rect(HEAD_W - 360, 0, 256, HEAD_H), "Text", "Data",
              text_style(17, GREY, "right verticallyCentred"), "Tippen zum Wechseln", only=[CLOSED]),
        label("hint open", rect(HEAD_W - 360, 0, 256, HEAD_H), "Text", "Data",
              text_style(17, GREY, "right verticallyCentred"), "Tippen zum Schließen", only=[OPEN])])
    return O([("version", 2), ("importFiles", []), ("localComponentDefinitions", [
        O([("key", "modeHeader"), ("value", header)]),
        O([("key", "macroKnob"), ("value", macro)]),
        O([("key", "cardKnob"), ("value", card("knob overlay"))]),
        O([("key", "cardFader"), ("value", fader)]),
        O([("key", "knob overlay"), ("value", knob_overlay("Unipolar"))]),
        O([("key", "knob overlay bipolar"), ("value", knob_overlay("Bipolar"))]),
    ])])


def when_mode(i):
    return ["IndexedEnabling/%d/%d/Parameter %d" % (i, NUM_MODES, P_MODE)]


def instance(name, typ, param, r, only=None):
    data = O([("version", 1), ("handleName", "Data")])
    return entry(name, typ, data, r, remap=[("Data", "Parameter %d" % param)], focus="Yes", show="Hide", only=only)


def tab_components():
    C = [image("background", rect(0, 0, 1280, 628), "background.png")]

    cx, cy = HEAD_X + HEAD_W - 24 - CHEV_R, HEAD_Y + HEAD_H / 2
    for state, cond in (("down", CLOSED), ("up", OPEN)):
        C.append(image("chevron %s" % state, rect(cx - CHEV_BOX / 2, cy - CHEV_BOX / 2, CHEV_BOX, CHEV_BOX),
                       "chevron_%s.png" % state, only=[cond]))
    C.append(instance("Mode", "modeHeader", P_MODE, rect(HEAD_X, HEAD_Y, HEAD_W, HEAD_H)))
    first_control = len(C)

    # the two side panels
    for side, x, just, colour in (("left", LEFT_X, "left", CYAN), ("right", RIGHT_X, "right", ORANGE)):
        C.append(label("%s direction" % side, rect(x + (20 if side == "left" else 0), SIDE_Y, SIDE_W - 20, 26), "Text", "Parameter %d" % P_MODE,
                       text_style(16, DIM, just + " verticallyCentred", "SemiBold"), "LINKS" if side == "left" else "RECHTS"))
        for i, m in enumerate(MODES):
            name, text = (m[1], m[2]) if side == "left" else (m[3], m[4])
            C.append(label("%s name %d" % (side, i + 1), rect(x, SIDE_Y + 30, SIDE_W, 56), "Text", "Parameter %d" % P_MODE,
                           text_style(42, argb(colour), just + " verticallyCentred", "Black", "Upper Case"), name, when_mode(i)))
            C.append(label("%s text %d" % (side, i + 1), rect(x, SIDE_Y + 90, SIDE_W, 32), "Text", "Parameter %d" % P_MODE,
                           text_style(21, SUBTEXT, just + " verticallyCentred"), text, when_mode(i)))
        ix = x if side == "left" else x + SIDE_W - ICON_W
        C.append(image("%s icon" % side, rect(ix, SIDE_Y + 140, ICON_W, ICON_H), "icons_%s.png" % side,
                       "Parameter %d" % P_MODE, NUM_MODES))
        lx = x if side == "left" else x + SIDE_W - LADDER_W
        C.append(image("%s ladder" % side, rect(lx, SIDE_Y + 280, LADDER_W, CELL_H + 8), "ladder_%s.png" % side,
                       "Parameter %d" % P_MACRO, LADDER_FRAMES))

    # Macro: caption, knob, value coloured by side, hint
    mx = MACRO_CX - MACRO_SIZE / 2 - 12
    C.append(label("macro caption", rect(MACRO_CX - 150, SIDE_Y, 300, 26), "Text", "Parameter %d" % P_MACRO,
                   text_style(18, GREY, "horizontallyCentred verticallyCentred", "SemiBold"), "M A C R O"))
    C.append(instance("Macro", "macroKnob", P_MACRO, rect(mx, MACRO_Y - 12, MACRO_SIZE + 24, MACRO_SIZE + 24)))
    vy = MACRO_Y + MACRO_SIZE + 12
    steps = "%d/Parameter %d" % (201, P_MACRO)
    for rng, colour in (((0, 96), argb(CYAN)), ((97, 103), WHITE), ((104, 200), argb(ORANGE))):
        C.append(label("macro value %d" % rng[0], rect(MACRO_CX - 150, vy, 300, 64), "Value", "Parameter %d" % P_MACRO,
                       text_style(56, colour, "horizontallyCentred verticallyCentred", "Bold"),
                       only=["RangedEnabling/%d/%d/%s" % (rng[0], rng[1], steps)]))
    C.append(label("macro hint", rect(MACRO_CX - 150, vy + 66, 300, 26), "Text", "Parameter %d" % P_MACRO,
                   text_style(16, DIM, "horizontallyCentred verticallyCentred"), "Mitte = aus  ·  ±3 % Totzone"))

    # right column: Character (name per mode), Beat (only where tempo matters), Volume
    C.append(instance("Character", "cardKnob", P_CHARACTER, rect(COL_X, CARD_Y[0], COL_W, CARD_H)))
    for i, m in enumerate(MODES):
        C.append(label("character name %d" % (i + 1), rect(COL_X + 114, CARD_Y[0] + 16, COL_W - 126, 30), "Text",
                       "Parameter %d" % P_MODE, text_style(16, GREY, "left verticallyCentred", "SemiBold", "Upper Case"),
                       m[5], when_mode(i)))
    beat_modes = [i for i, m in enumerate(MODES) if m[6]]
    for i in beat_modes:
        C.append(instance("Beat", "cardKnob", P_BEAT, rect(COL_X, CARD_Y[1], COL_W, CARD_H), only=when_mode(i)))
        C.append(label("beat name %d" % (i + 1), rect(COL_X + 114, CARD_Y[1] + 16, COL_W - 126, 30), "Text",
                       "Parameter %d" % P_MODE, text_style(16, GREY, "left verticallyCentred", "SemiBold", "Upper Case"),
                       MODES[i][6], when_mode(i)))
    # "not used" note for every other mode, as ranges between the beat modes
    gaps, start = [], 0
    for i in beat_modes + [NUM_MODES]:
        if i > start:
            gaps.append((start, i - 1))
        start = i + 1
    for a, b in gaps:
        C.append(label("beat unused %d" % (a + 1), rect(COL_X + 18, CARD_Y[1], COL_W - 36, CARD_H), "Text",
                       "Parameter %d" % P_MODE, text_style(17, "ff5d5a62", "left verticallyCentred"),
                       "Kein Beat in diesem Modus",
                       ["RangedEnabling/%d/%d/%d/Parameter %d" % (a, b, NUM_MODES, P_MODE)]))
    C.append(instance("Volume", "cardFader", P_VOLUME, rect(COL_X, CARD_Y[2], COL_W, CARD_H)))
    for e in C[first_control:]:
        add_condition(e, CLOSED)
    return C + mode_picker()


def add_condition(e, handle):
    """Adds a visibility condition to an entry's bounds (upgrading them to version 2)."""
    b = dict(e[3][1])
    only = list(b.get("additionalInvalidatingHandles", [])) + [handle]
    e[3] = ("bounds", bounds(b["bounds"], b["acceptsHWFocus"], b["showWhenDataModelInvalid"], b["whenVisible"], only))


def mode_picker():
    """A grid of eleven large mode buttons and a close button, shown instead of the controls."""
    P = [image("picker background", rect(0, PICKER_TOP, 1280, 628 - PICKER_TOP), "background_menu.png", only=[OPEN])]
    slots = [(TILE_X0 + (i % 4) * (TILE_W + TILE_GAP), TILE_Y0 + (i // 4) * (TILE_H + TILE_GAP)) for i in range(12)]
    for i, m in enumerate(MODES):
        x, y = slots[i]
        data = O([("version", 2), ("onImage", "tile_on.png"), ("offImage", "tile_off.png"), ("buttonId", i),
                  ("numButtonsInGroup", NUM_MODES), ("handleName", "Parameter %d" % P_MODE), ("gestureBehaviour", "Instant")])
        P.append(entry("pick %d" % (i + 1), "Button", data, rect(x - TGLOW, y - TGLOW, TILE_W + 2 * TGLOW, TILE_H + 2 * TGLOW),
                       focus="No", show="Hide", only=[OPEN]))
    for i, m in enumerate(MODES):
        x, y = slots[i]
        P.append(label("pick %d number" % (i + 1), rect(x + 22, y + 14, 80, 28), "Text", "Parameter %d" % P_MODE,
                       text_style(20, "ffb7b4bd", "left verticallyCentred", "SemiBold"), str(i + 1), only=[OPEN]))
        P.append(label("pick %d name" % (i + 1), rect(x + 20, y + 44, TILE_W - 40, 56), "Text", "Parameter %d" % P_MODE,
                       text_style(40, WHITE, "left verticallyCentred", "Black", "Upper Case"), m[0], only=[OPEN]))
        P.append(label("pick %d sides" % (i + 1), rect(x + 22, y + 104, TILE_W - 44, 30), "Text", "Parameter %d" % P_MODE,
                       text_style(18, "ffcfccd5", "left verticallyCentred"), "%s  ·  %s" % (m[1], m[3]), only=[OPEN]))
    x, y = slots[11]
    data = O([("version", 2), ("onImage", "tile_close.png"), ("offImage", "tile_close.png"), ("buttonId", 1),
              ("numButtonsInGroup", 1), ("handleName", MENU), ("gestureBehaviour", "Instant")])
    P.append(entry("close picker", "Button", data, rect(x - TGLOW, y - TGLOW, TILE_W + 2 * TGLOW, TILE_H + 2 * TGLOW),
                   focus="No", show="Show", only=[OPEN]))
    P.append(label("close picker text", rect(x, y + 84, TILE_W, 40), "Text", "Parameter %d" % P_MODE,
                   text_style(24, "ffb7b4bd", "horizontallyCentred verticallyCentred", "SemiBold", "Upper Case"), "Schließen", only=[OPEN]))
    return P


def tui():
    tab = O([("version", 1), ("tabName", "DJ FX"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
             ("componentDefinition", component([], tab_components(), "ff141315")),
             ("qlinkBoundsData", [])])
    page = O([("version", 1), ("componentDefinitions", definitions()),
              ("replacementStrings", [O([("key", "Parameter %d" % P_MODE), ("value", [m[0] for m in MODES])]),
                                      O([("key", "Parameter %d" % P_BEAT), ("value", DIVISIONS)])]),
              ("info", O([("version", 1), ("type", "CompleteDescription")])),
              ("tabs", [tab])])
    return dump(O([("pageData", page)])) + "\n"


def qlinks():
    # Top row of knobs (Q-Links 13-16): Macro, Mode, Character, Beat; Q-Link 9: Volume.
    screen = {"Q-Link %d" % q: -1 for q in range(1, 17)}
    screen.update({"Q-Link 13": P_MACRO, "Q-Link 14": P_MODE, "Q-Link 15": P_CHARACTER, "Q-Link 16": P_BEAT, "Q-Link 9": P_VOLUME})
    program = {"Q-Link %d" % q: (q - 1 if q <= 5 else -1) for q in range(1, 17)}
    to_o = lambda d: O([(k, d[k]) for k in sorted(d, key=lambda s: int(s.split()[1]))])
    doc = O([("version", 4), ("info", O([("version", 1), ("type", "CompleteDescription")])),
             ("Screen Mode Q-Links", O([("version", 4), ("map", [O([("Tab", 1), ("SubTab", 1), ("Bank Direction", "RowTopDown"),
                                                                    ("Q-Links", to_o(screen))])])])),
             ("Program Mode Q-Links", to_o(program))])
    return dump(doc) + "\n"


def main():
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    os.makedirs(OUT)
    write_png(os.path.join(OUT, "background.png"), draw_background())
    write_png(os.path.join(OUT, "background_menu.png"), draw_background(menu=True).rows()[PICKER_TOP:])   # below the headline
    write_png(os.path.join(OUT, "chevron_down.png"), draw_chevron(False))
    write_png(os.path.join(OUT, "chevron_up.png"), draw_chevron(True))
    for kind in ("on", "off", "close"):
        write_png(os.path.join(OUT, "tile_%s.png" % kind), draw_tile(kind))
    for side, k, col in (("left", 0, CYAN), ("right", 1, ORANGE)):
        write_png(os.path.join(OUT, "icons_%s.png" % side), strip([draw_icon(m[7][k], col) for m in MODES]))
        write_png(os.path.join(OUT, "ladder_%s.png" % side), strip(draw_ladder(side)))
    write_png(os.path.join(OUT, "macro.png"), strip(draw_macro()))
    for f in ("knob_uni.png", "fader_h_uni.png"):
        shutil.copyfile(os.path.join(KIT, f), os.path.join(OUT, f))
    with open(os.path.join(OUT, "TUI.json"), "w", encoding="utf-8") as f:
        f.write(tui())
    with open(os.path.join(OUT, "Q-Links.json"), "w", encoding="utf-8") as f:
        f.write(qlinks())
    for n in sorted(os.listdir(OUT)):
        print("  %-18s %7.1f KB" % (n, os.path.getsize(os.path.join(OUT, n)) / 1024))


if __name__ == "__main__":
    sys.exit(main())
