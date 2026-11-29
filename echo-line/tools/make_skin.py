#!/usr/bin/env python3
"""Generates Echo Line's hand-written MPC skin into ../skins/ (TUI.json, Q-Links.json, PNGs).

The design is spec/ui-mockup.html: three pages on the function keys.

    ECHO  the machine as a headline (tap: six machine tiles), Insert/Send, Freeze, Throw,
          the time value, Tap, Grid, the Time line with the note marks for the current
          tempo (a grip you drag, and a red line that sits on the snapped time), and Feedback, Mix/Send and the four colours of the machine.
    TONE  three panels: Low Cut and Damping (the feedback), Return and Duck, Stereo and Spread.
    LOOP  the loop state, Capture, Freeze, Throw, the loop window (Length, Position),
          FX Pos, and Pitch, Speed, Voices, Voice Mix, Feedback, Level.

    python3 tools/make_skin.py            (needs numpy; run from anywhere)

The note marks move with the tempo: they are a film strip with one frame per 2 BPM from
60 to 200 BPM, following the display-only parameter Tempo (19) that the plugin sets.
Texts that depend on the machine or the loop state are fixed Labels shown only for their
value (IndexedEnabling). Everything is drawn here; knob_uni.png comes from the SDK's UI kit
(MIT). The on-screen texts are English and use only Latin-1 characters.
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

# ---- parameters (indices fixed forever, see README) ------------------------------------------
P_TIME, P_FEEDBACK, P_MIX, P_MACHINE = 0, 1, 2, 3
P_COLOR = [4, 5, 6, 7]
P_GRID, P_LOWCUT, P_DAMPING, P_RETURN, P_ROUTING, P_STEREO, P_SPREAD, P_DUCK = 8, 9, 10, 11, 12, 13, 14, 15
P_FREEZE, P_THROW, P_TAP, P_TEMPO, P_CAPTURE = 16, 17, 18, 19, 20
P_LENGTH, P_POSITION, P_PITCH, P_SPEED, P_VOICES, P_VOICEMIX, P_FXPOS, P_LOOPSTATE = 21, 22, 23, 24, 25, 26, 27, 28
P_TIMELINE = 29   # display only: where the red line sits (snapped with Grid = Sync)

MACHINES = [
    # name,     colour,                 colour names
    ("Digital", (0x38, 0xC6, 0xE0), ("Mod", "Diffuse", "Drive", "Fade")),
    ("Tape",    (0xFF, 0x9A, 0x3C), ("Wobble", "Saturation", "Age", "Motor")),
    ("BBD",     (0xB2, 0x7C, 0xFF), ("Chorus", "Drive", "Age", "Glide")),
    ("Lo-Fi",   (0x7D, 0xDC, 0x5A), ("Bits", "Rate", "Warble", "Glide")),
    ("Reverse", (0xFF, 0x6F, 0xAE), ("Mod", "Swell", "Forward", "Fade")),
    ("Shimmer", (0xF2, 0xDC, 0x6B), ("Interval", "Amount", "Diffuse", "Fade")),
]
PITCH_TEXT = ["Pitch stays", "Pitch follows time", "Pitch follows time", "Pitch follows time", "Pitch stays", "Pitch stays"]
NUM_MACHINES = len(MACHINES)
CHOICES = {
    P_MACHINE: [m[0] for m in MACHINES],
    P_GRID: ["Free", "Sync"],
    P_ROUTING: ["Insert", "Send"],
    P_STEREO: ["Mono", "Stereo", "Ping-Pong"],
    P_LENGTH: ["Full", "1/2", "1/4", "1/8", "1/16", "1/32"],
    P_VOICES: ["Off", "Oct", "5th", "Major", "Minor", "Sus", "Oct+5"],
    P_FXPOS: ["Out", "Loop"],
    P_LOOPSTATE: ["Empty", "Armed", "Rec", "Loop", "Overdub"],
}
STATES = [("EMPTY", (0x6F, 0x6C, 0x76)), ("ARMED", (0xFF, 0xC2, 0x4A)), ("REC", (0xFF, 0x2D, 0x5F)),
          ("LOOP", None), ("OVERDUB", (0xFF, 0x2D, 0x5F))]

# Colours (RGB) and their AARRGGBB form for labels.
RED, ICE = (0xD3, 0x11, 0x45), (0xCF, 0xE9, 0xFA)
def argb(rgb, a=255): return "%02x%02x%02x%02x" % (a, rgb[0], rgb[1], rgb[2])
WHITE, GREY, DIM, SUBTEXT = "fff2f0f5", "ff8d8a92", "ff6f6c76", "ffb7b4bd"

# ---- the Time line (tab coordinates, 1280 x 628) ----------------------------------------------
SEG_MS = [1.0, 10.0, 50.0, 4000.0, 10000.0]
SEG_POS = [0.0, 0.08, 0.20, 0.88, 1.0]
TL_X, TL_W = 48, 1184               # the track: position 0 .. 1
MARKS_Y, MARKS_H = 210, 84          # the film strip with the note marks
TRACK_Y, TRACK_H = 300, 12
TEMPO_MIN, TEMPO_MAX, TEMPO_STEP = 60, 200, 2
TEMPO_FRAMES = (TEMPO_MAX - TEMPO_MIN) // TEMPO_STEP + 1
THUMB_W, THUMB_H = 32, 140          # the red line, and the grip you drag

# ---- cards ---------------------------------------------------------------------------------
CARD_Y, CARD_H = 420, 186
CARD_W, CARD_GAP = 196, 11.2
def card_x(i): return 24 + i * (CARD_W + CARD_GAP)

MENU = "Local/2/machineMenu"         # UI-only: 0 = controls, 1 = machine tiles
OPEN, CLOSED = "IndexedEnabling/1/2/" + MENU, "IndexedEnabling/0/2/" + MENU
HEAD_X, HEAD_Y, HEAD_W, HEAD_H = 24, 14, 540, 100
CHEV_R = 28


def pos_of_ms(ms):
    ms = min(max(ms, 1.0), 10000.0)
    for i in range(4):
        if ms <= SEG_MS[i + 1]:
            return SEG_POS[i] + (SEG_POS[i + 1] - SEG_POS[i]) * math.log(ms / SEG_MS[i]) / math.log(SEG_MS[i + 1] / SEG_MS[i])
    return 1.0


def x_of(pos):
    return TL_X + pos * TL_W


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


def card(im, x, y, w, h, fill=(0x1F, 0x1E, 0x22), edge=(0x2D, 0x2B, 0x31), r=10):
    im.paint(cov(sd_rrect(im, x, y, w, h, r)), fill)
    im.paint(cov(np.abs(sd_rrect(im, x + 0.5, y + 0.5, w - 1, h - 1, r)) - 0.5), edge)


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


# ---- a small stroke font for the mark labels (they move with the tempo, so they live in the film strip)
GLYPHS = {
    "1": [[(0.12, 0.22), (0.36, 0.0), (0.36, 1.0)]],
    "2": [[(0.0, 0.12), (0.12, 0.0), (0.48, 0.0), (0.6, 0.12), (0.6, 0.38), (0.0, 1.0), (0.6, 1.0)]],
    "3": [[(0.0, 0.0), (0.6, 0.0), (0.25, 0.42), (0.48, 0.42), (0.6, 0.55), (0.6, 0.88), (0.48, 1.0), (0.0, 1.0)]],
    "4": [[(0.45, 1.0), (0.45, 0.0), (0.0, 0.68), (0.62, 0.68)]],
    "6": [[(0.55, 0.0), (0.15, 0.0), (0.0, 0.15), (0.0, 0.88), (0.12, 1.0), (0.48, 1.0), (0.6, 0.88), (0.6, 0.6),
           (0.48, 0.48), (0.0, 0.48)]],
    "8": [[(0.1, 0.0), (0.5, 0.0), (0.58, 0.1), (0.58, 0.38), (0.5, 0.47), (0.1, 0.47), (0.02, 0.38), (0.02, 0.1), (0.1, 0.0)],
          [(0.1, 0.47), (0.5, 0.47), (0.6, 0.57), (0.6, 0.9), (0.5, 1.0), (0.1, 1.0), (0.0, 0.9), (0.0, 0.57), (0.1, 0.47)]],
    "/": [[(0.0, 1.0), (0.42, 0.0)]],
    "D": [[(0.0, 0.0), (0.32, 0.0), (0.6, 0.25), (0.6, 0.75), (0.32, 1.0), (0.0, 1.0), (0.0, 0.0)]],
    "T": [[(0.0, 0.0), (0.62, 0.0)], [(0.31, 0.0), (0.31, 1.0)]],
}
ADVANCE = {"1": 0.6, "/": 0.62}


def text_width(s, size):
    return sum(ADVANCE.get(ch, 0.82) for ch in s) * size - 0.2 * size


def draw_text(im, s, cx, top, size, colour, width):
    x = cx - text_width(s, size) / 2
    d = np.full((im.h, im.w), 1e9)
    for ch in s:
        for line in GLYPHS[ch]:
            pts = [(x + px * size, top + py * size) for px, py in line]
            d = np.minimum(d, sd_polyline(im, pts))
        x += ADVANCE.get(ch, 0.82) * size
    im.paint(cov(d - width / 2), colour)


# ---- images --------------------------------------------------------------------------------
def background_echo():
    im = Img(1280, 628, (0x14, 0x13, 0x15, 255))
    r = np.hypot((im.x - 640) / 900, (im.y - 314) / 420)
    t = np.clip(r, 0, 1)[..., None]
    im.paint(np.ones((im.h, im.w)), np.array([0x22, 0x20, 0x25]) + (np.array([0x14, 0x13, 0x15]) - np.array([0x22, 0x20, 0x25])) * t)
    # headline box
    sd = sd_rrect(im, HEAD_X, HEAD_Y, HEAD_W, HEAD_H, 14)
    im.paint(cov(sd), (0x20, 0x1F, 0x24))
    im.paint(cov(np.abs(sd + 0.5) - 0.5), (0x33, 0x30, 0x38))
    # track and segment notches
    im.paint(cov(sd_rrect(im, TL_X, TRACK_Y, TL_W, TRACK_H, 6)), (0x2B, 0x29, 0x30))
    # decades and minor ticks
    for dec in range(5):
        px = x_of(pos_of_ms(10 ** dec))
        stroke(im, [(px, TRACK_Y + 16), (px, TRACK_Y + 36)], 2, (0x8D, 0x8A, 0x92))
        if dec < 4:
            for k in range(2, 10):
                mx = x_of(pos_of_ms(k * 10 ** dec))
                stroke(im, [(mx, TRACK_Y + 16), (mx, TRACK_Y + (28 if k == 5 else 24))], 1.5, (0x4A, 0x47, 0x4F))
    for i in range(6):
        card(im, card_x(i), CARD_Y, CARD_W, CARD_H)
    return im


def background_plain(cards):
    im = Img(1280, 628, (0x14, 0x13, 0x15, 255))
    r = np.hypot((im.x - 640) / 900, (im.y - 314) / 420)
    t = np.clip(r, 0, 1)[..., None]
    im.paint(np.ones((im.h, im.w)), np.array([0x22, 0x20, 0x25]) + (np.array([0x14, 0x13, 0x15]) - np.array([0x22, 0x20, 0x25])) * t)
    for x, y, w, h in cards:
        card(im, x, y, w, h)
    return im


def draw_marks():
    """One frame per 2 BPM: long labelled strokes for straight notes, short ones with D / T."""
    frames = []
    for f in range(TEMPO_FRAMES):
        bpm = TEMPO_MIN + f * TEMPO_STEP
        im = Img(TL_W + 48, MARKS_H)            # x 24 .. 1256 in the tab
        ox = TL_X - 24
        labels = []
        for bi, w in enumerate([1 / 64, 1 / 32, 1 / 16, 1 / 8, 1 / 4, 1 / 2, 1, 2, 4]):
            for kind, fac in (("S", 1.0), ("D", 1.5), ("T", 2 / 3)):
                ms = 4 * w * fac * 60000 / bpm
                if ms < 1 or ms > 10000:
                    continue
                x = ox + pos_of_ms(ms) * TL_W
                if kind == "S":
                    stroke(im, [(x, 34), (x, MARKS_H - 2)], 3, (0xD9, 0xD6, 0xDE))
                    labels.append(("%d/1" % w if w >= 1 else "1/%d" % round(1 / w), x))
                else:
                    col = (0x9B, 0x98, 0xA2) if kind == "D" else (0x6F, 0x6C, 0x76)
                    stroke(im, [(x, 58), (x, MARKS_H - 2)], 2.5, col)
                    draw_text(im, kind, x, 44, 10, col, 1.8)
        for text, x in labels:
            draw_text(im, text, x, 6, 20, (0xD9, 0xD6, 0xDE), 2.6)
        frames.append(im)
    return frames


def draw_line():
    """The red line: where the time you hear sits (snapped to the mark with Grid = Sync)."""
    im = Img(THUMB_W, THUMB_H)
    c = THUMB_W / 2
    for k in (5, 4, 3, 2):
        stroke(im, [(c, 4), (c, THUMB_H - 4)], 4 + 2 * k, (0xFF, 0x2D, 0x5F), 0.06)
    stroke(im, [(c, 4), (c, THUMB_H - 4)], 4, (0xFF, 0x2D, 0x5F))
    ty = TRACK_Y + TRACK_H / 2 - MARKS_Y
    im.paint(cov(sd_circle(im, c, ty, 7)), (0xFF, 0x2D, 0x5F))
    return im


def draw_grip():
    """The grip you drag (follows the finger and the Q-Link; the red line snaps)."""
    im = Img(THUMB_W, THUMB_H)
    c = THUMB_W / 2
    ty = TRACK_Y + TRACK_H / 2 - MARKS_Y
    im.paint(cov(sd_rrect(im, c - 15, ty - 17, 30, 34, 6)), (0x0D, 0x0C, 0x0E))
    im.paint(cov(sd_rrect(im, c - 14, ty - 16, 28, 32, 6)), (0xE7, 0xE5, 0xEA))
    for dx in (-5, 0, 5):
        stroke(im, [(c + dx, ty - 8), (c + dx, ty + 8)], 2, (0x8D, 0x8A, 0x92))
    return im


def draw_track_fill():
    im = Img(TL_W + THUMB_W, THUMB_H)
    g = np.clip((im.x - THUMB_W / 2) / TL_W, 0, 1)[..., None]
    col = np.array([0x5A, 0x0B, 0x20]) + (np.array([0xD3, 0x11, 0x45]) - np.array([0x5A, 0x0B, 0x20])) * g
    ty = TRACK_Y - MARKS_Y
    im.paint(cov(sd_rrect(im, THUMB_W / 2, ty, TL_W, TRACK_H, 6)), col)
    return im


def draw_button(w, h, kind):
    """kind: off, on (MPC red), ice (Freeze), amber (Capture armed)."""
    g = 8
    im = Img(w + 2 * g, h + 2 * g)
    sd = sd_rrect(im, g, g, w, h, 8)
    if kind == "off":
        im.paint(cov(sd), (0x26, 0x24, 0x2A))
        im.paint(cov(np.abs(sd + 0.5) - 0.5), (0x33, 0x30, 0x38))
        return im
    top, bottom, edge = {"on": ((0xE0, 0x17, 0x4F), (0xB1, 0x0E, 0x3A), (0xFF, 0x4A, 0x76)),
                         "ice": ((0xE9, 0xF6, 0xFF), (0x9C, 0xCB, 0xE6), (0xFF, 0xFF, 0xFF)),
                         "amber": ((0xFF, 0xC2, 0x4A), (0xD9, 0x8A, 0x00), (0xFF, 0xD2, 0x7A))}[kind]
    for k in range(g, 0, -1):
        im.paint(cov(sd - k), edge, 0.05)
    t = np.clip((im.y - g) / h, 0, 1)[..., None]
    im.paint(cov(sd), np.array(top) + (np.array(bottom) - np.array(top)) * t)
    im.paint(cov(np.abs(sd + 0.5) - 0.5), edge)
    return im


def draw_chevron(colour, up=False):
    box = 2 * CHEV_R + 16
    im = Img(box, box)
    c = box / 2
    for k in range(6, 0, -1):
        im.paint(cov(sd_circle(im, c, c, CHEV_R + k)), colour, 0.05)
    im.paint(cov(sd_circle(im, c, c, CHEV_R)), colour)
    d = -1 if up else 1
    stroke(im, [(c - 10, c - 5 * d), (c, c + 6 * d), (c + 10, c - 5 * d)], 5, (0x14, 0x13, 0x15))
    return im


def draw_tile(kind, colour=None):
    w, h, g = TILE_W, TILE_H, 8
    im = Img(w + 2 * g, h + 2 * g)
    sd = sd_rrect(im, g, g, w, h, 12)
    if kind == "on":
        for k in range(g, 0, -1):
            im.paint(cov(sd - k), colour, 0.07)
    im.paint(cov(sd), (0x1F, 0x1E, 0x22))
    if kind == "on":
        im.paint(cov(np.abs(sd + 1) - 1.5), colour)
    else:
        im.paint(cov(np.abs(sd + 0.5) - 1), (0x2D, 0x2B, 0x31))
    return im


def draw_machine_icon(i, colour):
    im = Img(150, 150)
    stroke(im, [(4, 140), (146, 140)], 2, (0x3A, 0x37, 0x3F))
    bar = lambda x, y, w, h, a=1.0: im.paint(cov(sd_rrect(im, x, y, w, h, 3)), colour, a)
    if i == 0:
        for k in range(6):
            hh = 110 * 0.75 ** k
            bar(8 + k * 23, 140 - hh, 10, hh)
    elif i == 1:
        for cx in (42, 108):
            im.paint(cov(np.abs(sd_circle(im, cx, 62, 28)) - 2.5), colour)
            im.paint(cov(sd_circle(im, cx, 62, 8)), colour)
        stroke(im, [(14 + t * 1.22, 62 + 56 * math.sin(math.pi * t / 100)) for t in range(0, 101, 4)], 4, colour)
    elif i == 2:
        for k in range(7):
            bar(6 + k * 20, 56, 14, 14, 0.85 ** k)
        stroke(im, [(6 + t * 1.38, 104 + 6 * math.sin(t / 16)) for t in range(0, 101, 4)], 3, colour)
    elif i == 3:
        pts = [(6, 75)]
        for k in range(8):
            x0, y = 6 + k * 17.5, 75 - 50 * math.sin(k / 7 * math.pi * 2)
            pts += [(x0, y), (x0 + 17.5, y)]
        stroke(im, pts, 4, colour)
    elif i == 4:
        for k in range(3):
            x = 8 + k * 47
            pts = [(x + 38 * (t / 20), 136 - 106 * (t / 20) ** 2.2) for t in range(21)] + [(x + 38, 136)]
            stroke(im, pts, 4, colour)
    else:
        for k in range(5):
            hh = 24 + k * 22
            bar(8 + k * 28, 140 - hh, 16, hh, 0.45 + k * 0.13)
        stroke(im, [(128, 14), (128, 34)], 3, colour)
        stroke(im, [(118, 24), (138, 24)], 3, colour)
    return im


def draw_window(frac):
    """The loop window for one Length: a white outline, frac of the bar wide."""
    w = max(int(round(LOOPBAR_W * frac)), 24)
    im = Img(w, LOOPBAR_H)
    sd = sd_rrect(im, 1.5, 1.5, w - 3, LOOPBAR_H - 3, 10)
    im.paint(cov(sd), (0xFF, 0xFF, 0xFF), 0.10)
    im.paint(cov(np.abs(sd) - 1.5), (0xFF, 0xFF, 0xFF))
    return im


def loop_background():
    im = background_plain([(card_x(i), LOOP_CARD_Y, CARD_W, LOOP_CARD_H) for i in range(6)])
    sd = sd_rrect(im, LOOPBAR_X, LOOPBAR_Y, LOOPBAR_W, LOOPBAR_H, 10)
    im.paint(cov(sd), (0x1C, 0x1B, 0x1F))
    im.paint(cov(np.abs(sd + 0.5) - 0.5), (0x2D, 0x2B, 0x31))
    for q in (1, 2, 3):
        x = LOOPBAR_X + q / 4 * LOOPBAR_W
        stroke(im, [(x, LOOPBAR_Y + 2), (x, LOOPBAR_Y + LOOPBAR_H - 2)], 2, (0x2D, 0x2B, 0x31))
    # a stylised piece of audio, so the window has something to sit on
    rng = np.random.default_rng(3)
    n = 120
    bw = (LOOPBAR_W - 16) / n
    for k in range(n):
        t = k / n
        env = min(1, t * 14) * (0.75 + 0.25 * math.sin(t * 9))
        hh = (0.15 + 0.85 * env * (0.55 + 0.45 * rng.random())) * (LOOPBAR_H - 30)
        x = LOOPBAR_X + 8 + k * bw
        im.paint(cov(sd_rrect(im, x + 1, LOOPBAR_Y + LOOPBAR_H / 2 - hh / 2, bw - 2, hh, 1.5)), (0x4A, 0x47, 0x4F))
    return im


# =============================================================================================
# TUI.json (written as text: overlay widgets need two consecutive "version" keys)
# =============================================================================================
class O(list):
    """An ordered JSON object that may repeat keys."""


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


def text(name, r, s, height, colour=GREY, just="left verticallyCentred", style="SemiBold", case="Upper Case", only=None, handle="Parameter 0"):
    return label(name, r, "Text", handle, text_style(height, colour, just, style, case), s, only)


def value(name, r, param, height, colour=WHITE, just="left verticallyCentred", style="Bold", only=None, handle=None):
    return label(name, r, "Value", handle or "Parameter %d" % param, text_style(height, colour, just, style), only=only)


def image(name, r, file, handle=None, frames=None, only=None):
    if frames:
        data = O([("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", file),
                  ("numFrames", frames), ("handleName", handle)])
        return entry(name, "Image", data, r, focus="No", show="Hide", only=only)
    data = O([("version", 2), ("imageType", "Regular"), ("colour", "0"), ("image", file)])
    return entry(name, "Image", data, r, focus="No", show="Hide" if only else "Show", only=only)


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


def film_knob(file, frames, x, y, w, h):
    data = O([("version", 3), ("knobType", "FilmStrip"), ("filmStrip", file), ("numFrames", frames),
              ("invert", False), ("dragOrientation", "Vertical"), ("handleName", "Data")])
    return entry("knob", "Knob", data, rect(x, y, w, h), focus="No", show="Show")


def overlay_actions():
    return [O([("version", 1), ("onAction", "Focus Lost"), ("handler", "Focus Lost"),
               ("handleName", "Focus Lost"), ("additionalData", "")])]


def knob_overlay(polarity):
    data = O([("version", 2), ("version", 1), ("actions", overlay_actions()), ("overlayType", "Knob With Header"),
              ("scaleType", "Linear"), ("polarityType", polarity), ("showMinusSign", True), ("handleName", "Data")])
    child = entry("overlay", "KnobOverlay", data, rect(0, 0, 1280, 800), focus="No", show="Show")
    return component([], [child], "ff1e1d1e", ignore=True)


def opens(overlay):
    return [action("Mouse Down", "Q-Link"), action("Double Click", "Show Overlay", overlay),
            action("Enter Pressed", "Show Overlay", overlay)]


def definitions():
    knob_card = component(opens("knob overlay"), [
        focus_ring(CARD_W, CARD_H),
        film_knob("knob_uni.png", 127, (CARD_W - 90) / 2, 14, 90, 90),
        label("value", rect(8, 134, CARD_W - 16, 40), "Value", "Data",
              text_style(26, WHITE, "horizontallyCentred verticallyCentred", "Bold"))])
    knob_card_bi = component(opens("knob overlay bipolar"), [
        focus_ring(CARD_W, CARD_H),
        film_knob("knob_bi.png", 127, (CARD_W - 90) / 2, 14, 90, 90),
        label("value", rect(8, 134, CARD_W - 16, 40), "Value", "Data",
              text_style(26, WHITE, "horizontallyCentred verticallyCentred", "Bold"))])
    header = component([action("Mouse Down", "Toggle Switch", handle=MENU), action("Enter Pressed", "Toggle Switch", handle=MENU)], [
        focus_ring(HEAD_W, HEAD_H)])
    timeline = component([action("Mouse Down", "Q-Link"), action("Double Click", "Show Overlay", "knob overlay"),
                          action("Enter Pressed", "Show Overlay", "knob overlay")], [
        focus_ring(TL_W + THUMB_W, THUMB_H),
        entry("slider", "Slider", O([("version", 3), ("sliderType", "TrackAndThumb"), ("direction", "Horizontal"),
                                     ("thumbImage", "time_grip.png"), ("thumbTrackVisible", False),
                                     ("revealedImage", ""), ("handleName", "Data")]),
              rect(0, 0, TL_W + THUMB_W, THUMB_H), focus="No", show="Show")])
    timeline_line = component([], [
        entry("slider", "Slider", O([("version", 4), ("sliderType", "TrackAndThumb"), ("direction", "Horizontal"),
                                     ("thumbImage", "time_line.png"), ("thumbTrackVisible", False),
                                     ("revealedImage", "time_fill.png"), ("revealType", "Normal"), ("handleName", "Data")]),
              rect(0, 0, TL_W + THUMB_W, THUMB_H), focus="No", show="Show")], ignore=True)
    defs = [("header", header), ("knobCard", knob_card), ("knobCardBi", knob_card_bi), ("timeline", timeline), ("timelineLine", timeline_line),
            ("knob overlay", knob_overlay("Unipolar")), ("knob overlay bipolar", knob_overlay("Bipolar"))]
    for i, frac in enumerate(WINDOW_FRACS):
        w = max(int(round(LOOPBAR_W * frac)), 24)
        defs.append(("window%d" % i, component([action("Mouse Down", "Q-Link")], [
            entry("slider", "Slider", O([("version", 3), ("sliderType", "TrackAndThumb"), ("direction", "Horizontal"),
                                         ("thumbImage", "window_%d.png" % i), ("thumbTrackVisible", False),
                                         ("revealedImage", ""), ("handleName", "Data")]),
                  rect(0, 0, LOOPBAR_W, LOOPBAR_H), focus="No", show="Show")])))
        del w
    return O([("version", 2), ("importFiles", []), ("localComponentDefinitions",
                                                    [O([("key", k), ("value", v)]) for k, v in defs])])


def when(param, i, n):
    return ["IndexedEnabling/%d/%d/Parameter %d" % (i, n, param)]


def instance(name, typ, param, r, only=None, handle=None):
    data = O([("version", 1), ("handleName", "Data")])
    return entry(name, typ, data, r, remap=[("Data", handle or "Parameter %d" % param)], focus="Yes", show="Hide", only=only)


# A key is four layers, bottom to top: its "off" image, its "on" image (shown while the
# parameter is at this key's step), the caption, and an invisible Button the size of the key.
# The Button must be on top: on the MPC a Label over a Button takes the touch, so a caption
# covering the whole key left only its edge to press.
CLEAR_SIZES = set()


def clear_image(w, h):
    CLEAR_SIZES.add((w, h))
    return "clear_%dx%d.png" % (w, h)


def key(name, x, y, w, h, img_off, img_on, lit, caption, size, handle, button_id=1, group=1, gesture="Instant",
        only=None, colour=WHITE, glow=8):
    only = list(only or [])
    r = rect(x - glow, y - glow, w + 2 * glow, h + 2 * glow)
    out = [image(name + " off", r, img_off, only=only or None)]
    if img_on:
        out.append(image(name + " on", r, img_on, only=only + lit))
    if caption:
        out.append(text(name + " text", rect(x, y, w, h), caption, size, colour, "horizontallyCentred verticallyCentred",
                        "Bold", "Upper Case", only=only or None, handle=handle.replace("ResetOnGestureEnd/", "")))
    clear = clear_image(w + 2 * glow, h + 2 * glow)
    data = O([("version", 2), ("onImage", clear), ("offImage", clear), ("buttonId", button_id),
              ("numButtonsInGroup", group), ("handleName", handle), ("gestureBehaviour", gesture)])
    out.append(entry(name, "Button", data, r, focus="No", show="Show", only=only or None))
    return out


def btn_images(w, h):
    return "btn_%dx%d_on.png" % (w, h), "btn_%dx%d_off.png" % (w, h)


BUTTON_SIZES = set()


def radio(name, param, x, y, w, h, labels, size=19, only=None):
    """A row of keys for a choice parameter."""
    BUTTON_SIZES.add((w, h))
    on, off = btn_images(w, h)
    n = len(labels)
    out = []
    for i, s in enumerate(labels):
        out += key("%s %d" % (name, i), x + i * w, y, w, h, off, on, when(param, i, max(n, 2)), s, size,
                   "Parameter %d" % param, i, n, only=only)
    return out


ICE_SIZES = set()


def toggle(name, param, x, y, w, h, caption, img_on=None, momentary=False, only=None, ice=False):
    BUTTON_SIZES.add((w, h))
    on, off = btn_images(w, h)
    if ice:
        ICE_SIZES.add((w, h))
        img_on = "btn_%dx%d_ice.png" % (w, h)
    handle = ("ResetOnGestureEnd/Parameter %d" % param) if momentary else "Parameter %d" % param
    # A momentary key (Throw) is an Instant button whose handle snaps back to the default when
    # the finger lifts. "Hold" did not work on an MPC Live II; Akai's own skins only use Instant.
    return key(name, x, y, w, h, off, img_on or on, when(param, 1, 2), caption, 19, handle, 1, 1,
               gesture="Instant", only=only)


def knob_cards(names, params, y, colour_names=None, bipolar=()):
    out = []
    for i, (nm, p) in enumerate(zip(names, params)):
        x = card_x(i)
        out.append(instance(nm, "knobCardBi" if p in bipolar else "knobCard", p, rect(x, y, CARD_W, CARD_H)))
        if nm:
            out.append(text(nm + " name", rect(x + 8, y + 104, CARD_W - 16, 30), nm, 16, GREY, "horizontallyCentred verticallyCentred"))
    return out


# ---- ECHO ------------------------------------------------------------------------------------
TILE_W, TILE_H = 392, 238
TILE_X0, TILE_Y0, TILE_GAP = 24, 130, 28 / 2


def tab_echo():
    C = [image("background", rect(0, 0, 1280, 628), "bg_echo.png")]
    # headline: machine name in its colour, chevron, tap to open the tiles
    cx, cy = HEAD_X + HEAD_W - 20 - CHEV_R, HEAD_Y + HEAD_H / 2
    box = 2 * CHEV_R + 16
    C.append(image("chevron", rect(cx - box / 2, cy - box / 2, box, box), "chevrons.png", "Parameter %d" % P_MACHINE, NUM_MACHINES))
    for i, (name, colour, _) in enumerate(MACHINES):
        C.append(text("machine %d" % i, rect(HEAD_X + 28, HEAD_Y, HEAD_W - 120, HEAD_H), name, 66, argb(colour),
                      "left verticallyCentred", "Black", "Upper Case", only=when(P_MACHINE, i, NUM_MACHINES), handle="Parameter %d" % P_MACHINE))
    C.append(instance("Machine", "header", P_MACHINE, rect(HEAD_X, HEAD_Y, HEAD_W, HEAD_H)))
    first = len(C)
    C += radio("routing", P_ROUTING, 584, 18, 150, 92, ["Insert", "Send"], 21)
    C += toggle("freeze", P_FREEZE, 896, 18, 170, 92, "Freeze", ice=True)
    C += toggle("throw", P_THROW, 1078, 18, 178, 92, "Throw")   # latch until the TEST page shows what works
    # time value, Tap, Grid
    C.append(value("time value", rect(24, 120, 720, 82), P_TIME, 52))
    C += toggle("tap", P_TAP, 760, 120, 150, 80, "Tap")
    C.append(text("grid caption", rect(914, 120, 66, 80), "Grid", 15, GREY, "right verticallyCentred"))
    C += radio("grid", P_GRID, 988, 120, 134, 80, ["Free", "Sync"], 19)
    # the Time line: marks for the tempo, decade labels, ranges, the cursor
    C.append(image("marks", rect(24, MARKS_Y, TL_W + 48, MARKS_H), "marks.png", "Parameter %d" % P_TEMPO, TEMPO_FRAMES))
    for dec, s in enumerate(["1 ms", "10 ms", "100 ms", "1 s", "10 s"]):
        px = x_of(pos_of_ms(10 ** dec))
        just = "left" if dec == 0 else ("right" if dec == 4 else "horizontallyCentred")
        x0 = px - (0 if dec == 0 else (120 if dec == 4 else 60))
        C.append(text("decade %d" % dec, rect(x0, TRACK_Y + 38, 120, 28), s, 18, SUBTEXT, just + " verticallyCentred", "SemiBold", "Original"))
    tl = rect(TL_X - THUMB_W / 2, MARKS_Y, TL_W + THUMB_W, THUMB_H)
    C.append(entry("Time Line", "timelineLine", O([("version", 1), ("handleName", "Data")]), tl,
                   remap=[("Data", "Parameter %d" % P_TIMELINE)], focus="No", show="Hide"))
    C.append(instance("Time", "timeline", P_TIME, tl))
    # Feedback, Mix / Send, Color 1..4 (named and coloured per machine)
    C += knob_cards(["Feedback", "", "", "", "", ""], [P_FEEDBACK, P_MIX] + P_COLOR, CARD_Y)
    for r, s in ((0, "Mix"), (1, "Send")):
        C.append(text("mix name %d" % r, rect(card_x(1) + 8, CARD_Y + 104, CARD_W - 16, 30), s, 16, GREY,
                      "horizontallyCentred verticallyCentred", only=when(P_ROUTING, r, 2), handle="Parameter %d" % P_ROUTING))
    for i, (name, colour, cn) in enumerate(MACHINES):
        for k in range(4):
            C.append(text("colour %d %d" % (i, k), rect(card_x(2 + k) + 8, CARD_Y + 104, CARD_W - 16, 30), cn[k], 16, argb(colour),
                          "horizontallyCentred verticallyCentred", only=when(P_MACHINE, i, NUM_MACHINES), handle="Parameter %d" % P_MACHINE))
    for e in C[first:]:
        add_condition(e, CLOSED)
    return C + machine_picker()


def machine_picker():
    P = [image("picker background", rect(0, 0, 1280, 628), "bg_plain.png", only=[OPEN])]
    P.append(text("picker caption", rect(24, 24, 600, 64), "Select machine", 18, GREY, only=[OPEN]))
    BUTTON_SIZES.add((170, 56))
    on, off = btn_images(170, 56)
    P += key("close picker", 1062, 24, 170, 56, off, None, [], "Close", 19, MENU, only=[OPEN])
    for i, (name, colour, _) in enumerate(MACHINES):
        x = TILE_X0 + (i % 3) * (TILE_W + 28)
        y = TILE_Y0 + (i // 3) * (TILE_H + 22)
        r = rect(x - 8, y - 8, TILE_W + 16, TILE_H + 16)
        P.append(image("pick %d off" % i, r, "tile_off.png", only=[OPEN]))
        P.append(image("pick %d on" % i, r, "tile_on_%d.png" % i, only=[OPEN] + when(P_MACHINE, i, NUM_MACHINES)))
        P.append(image("pick %d icon" % i, rect(x + TILE_W - 170, y + 44, 150, 150), "icon_%d.png" % i, only=[OPEN]))
        P.append(text("pick %d number" % i, rect(x + 22, y + 16, 80, 28), str(i + 1), 18, DIM, only=[OPEN], handle="Parameter %d" % P_MACHINE))
        P.append(text("pick %d name" % i, rect(x + 20, y + 80, TILE_W - 190, 70), name, 46, argb(colour), "left verticallyCentred",
                      "Black", "Upper Case", only=[OPEN], handle="Parameter %d" % P_MACHINE))
        P.append(text("pick %d pitch" % i, rect(x + 22, y + TILE_H - 50, TILE_W - 190, 30), PITCH_TEXT[i], 14, GREY,
                      only=[OPEN], handle="Parameter %d" % P_MACHINE))
        clear = clear_image(TILE_W + 16, TILE_H + 16)
        data = O([("version", 2), ("onImage", clear), ("offImage", clear), ("buttonId", i),
                  ("numButtonsInGroup", NUM_MACHINES), ("handleName", "Parameter %d" % P_MACHINE), ("gestureBehaviour", "Instant")])
        P.append(entry("pick %d" % i, "Button", data, r, focus="No", show="Show", only=[OPEN]))
    return P


def add_condition(e, handle):
    b = dict(e[3][1])
    only = list(b.get("additionalInvalidatingHandles", [])) + [handle]
    e[3] = ("bounds", bounds(b["bounds"], b["acceptsHWFocus"], b["showWhenDataModelInvalid"], b["whenVisible"], only))


# ---- TONE ------------------------------------------------------------------------------------
# Three panels: the filters in the feedback, the echoes' level, stereo.
PANEL_Y, PANEL_H = 96, 380
PANELS = [(24, 404), (440, 404), (856, 400)]   # x, width


def tone_panels():
    return [(x, PANEL_Y, w, PANEL_H) for x, w in PANELS]


def tab_tone():
    C = [image("background", rect(0, 0, 1280, 628), "bg_tone.png")]
    groups = [("Filter in the feedback", [("Low Cut", P_LOWCUT), ("Damping", P_DAMPING)]),
              ("Echoes", [("Return", P_RETURN), ("Duck", P_DUCK)])]
    for (title, knobs), (x, w) in zip(groups, PANELS):
        C.append(text(title, rect(x + 24, PANEL_Y + 18, w - 48, 32), title, 16, GREY))
        for k, (nm, p) in enumerate(knobs):
            cx = x + 6 + k * (w - 12) / 2 + ((w - 12) / 2 - CARD_W) / 2
            C.append(instance(nm, "knobCard", p, rect(cx, PANEL_Y + 110, CARD_W, CARD_H)))
            C.append(text(nm + " name", rect(cx + 8, PANEL_Y + 214, CARD_W - 16, 30), nm, 16, GREY, "horizontallyCentred verticallyCentred"))
    x, w = PANELS[2]
    C.append(text("stereo caption", rect(x + 24, PANEL_Y + 18, w - 48, 32), "Stereo", 16, GREY))
    C += radio("stereo", P_STEREO, x + 20, PANEL_Y + 66, 120, 84, ["Mono", "Stereo", "Ping-Pong"], 17)
    cx = x + (w - CARD_W) / 2
    C.append(instance("Spread", "knobCard", P_SPREAD, rect(cx, PANEL_Y + 168, CARD_W, CARD_H)))
    C.append(text("spread name", rect(cx + 8, PANEL_Y + 272, CARD_W - 16, 30), "Spread", 16, GREY, "horizontallyCentred verticallyCentred"))
    return C


# ---- LOOP ------------------------------------------------------------------------------------
LOOPBAR_X, LOOPBAR_Y, LOOPBAR_W, LOOPBAR_H = 24, 128, 1232, 170
WINDOW_FRACS = [1, 1 / 2, 1 / 4, 1 / 8, 1 / 16, 1 / 32]
LOOP_CARD_Y, LOOP_CARD_H = 412, CARD_H
CAP_X, CAP_Y, CAP_W, CAP_H = 652, 18, 240, 92


def tab_loop():
    C = [image("background", rect(0, 0, 1280, 628), "bg_loop.png")]
    for i, (s, colour) in enumerate(STATES):
        if colour is None:
            for m, (_, mc, _) in enumerate(MACHINES):
                C.append(text("state %d %d" % (i, m), rect(24, 14, 640, 76), s, 64, argb(mc), "left verticallyCentred", "Black",
                              only=when(P_LOOPSTATE, i, 5) + when(P_MACHINE, m, NUM_MACHINES), handle="Parameter %d" % P_LOOPSTATE))
        else:
            C.append(text("state %d" % i, rect(24, 14, 640, 76), s, 64, argb(colour), "left verticallyCentred", "Black",
                          only=when(P_LOOPSTATE, i, 5), handle="Parameter %d" % P_LOOPSTATE))
    C.append(value("loop length", rect(24, 86, 640, 32), P_TIME, 20, SUBTEXT, style="SemiBold",
                   handle="WithPrefix[LOOP ]/Parameter %d" % P_TIME))
    # Capture glows amber while armed (a film strip on Loop State), then the three keys
    C.append(image("armed glow", rect(CAP_X - 8, CAP_Y - 8, CAP_W + 16, CAP_H + 16), "capture_glow.png", "Parameter %d" % P_LOOPSTATE, 5))
    C += toggle("capture", P_CAPTURE, CAP_X, CAP_Y, CAP_W, CAP_H, "Capture")
    C += toggle("freeze", P_FREEZE, 904, 18, 170, 92, "Freeze", ice=True)
    C += toggle("throw", P_THROW, 1086, 18, 170, 92, "Throw")   # latch until the TEST page shows what works
    # the loop window: one slider per Length, each with a thumb of that width
    for i, _ in enumerate(WINDOW_FRACS):
        C.append(instance("Position %d" % i, "window%d" % i, P_POSITION, rect(LOOPBAR_X, LOOPBAR_Y, LOOPBAR_W, LOOPBAR_H),
                          only=when(P_LENGTH, i, len(WINDOW_FRACS))))
    C.append(text("start", rect(LOOPBAR_X + 10, LOOPBAR_Y + 4, 100, 20), "Start", 13, DIM))
    C.append(text("end", rect(LOOPBAR_X + LOOPBAR_W - 110, LOOPBAR_Y + 4, 100, 20), "End", 13, DIM, "right verticallyCentred"))
    # Length, Position value, FX Pos
    C.append(text("length caption", rect(24, 308, 80, 80), "Length", 15, GREY))
    C += radio("length", P_LENGTH, 108, 308, 96, 80, ["Full", "1/2", "1/4", "1/8", "1/16", "1/32"], 19)
    C.append(value("position", rect(700, 308, 170, 80), P_POSITION, 22, handle="WithPrefix[POS ]/Parameter %d" % P_POSITION))
    C.append(text("fx caption", rect(870, 308, 90, 80), "FX Pos", 15, GREY, "right verticallyCentred"))
    C += radio("fxpos", P_FXPOS, 968, 308, 144, 80, ["Out", "Loop"], 19)
    # Pitch, Speed, Voices, Voice Mix, Feedback, Level
    names = ["Pitch", "Speed", "Voices", "Voice Mix", "Feedback", "Level"]
    C += knob_cards(names, [P_PITCH, P_SPEED, P_VOICES, P_VOICEMIX, P_FEEDBACK, P_RETURN], LOOP_CARD_Y, bipolar=(P_PITCH, P_SPEED))
    return C


# ---- TEST (temporary): which control works as a momentary Throw on the MPC? ----------------
def tab_test():
    C = [image("background", rect(0, 0, 1280, 628), "bg_plain.png")]
    C.append(value("throw state", rect(24, 20, 640, 80), P_THROW, 64, handle="WithPrefix[THROW ]/Parameter %d" % P_THROW))
    C.append(value("send state", rect(700, 20, 556, 80), P_MIX, 40, SUBTEXT, handle="WithPrefix[SEND ]/Parameter %d" % P_MIX))
    C.append(text("test hint", rect(24, 100, 1232, 40), "Hold each control, then let go: does Throw go On, and back to Off?", 18, GREY, case="Original"))
    reset = "ResetOnGestureEnd/Parameter %d" % P_THROW
    W, Y, H = 232, 170, 330
    captions = ["1 Key (latch)", "2 Key Hold", "3 Fader", "4 Knob touch", "5 Knob drag"]
    for k, cap in enumerate(captions):
        x = 24 + k * (W + 18)
        C.append(text("test cap %d" % k, rect(x, Y + H + 10, W, 40), cap, 18, WHITE, "horizontallyCentred verticallyCentred", "Bold", "Original"))
    BUTTON_SIZES.add((200, 200))
    on, off = btn_images(200, 200)
    x = 24 + 16
    C += key("test key latch", x, Y + 60, 200, 200, off, on, when(P_THROW, 1, 2), "Throw", 22, "Parameter %d" % P_THROW)
    x = 24 + (W + 18) + 16
    C += key("test key hold", x, Y + 60, 200, 200, off, on, when(P_THROW, 1, 2), "Throw", 22, "Parameter %d" % P_THROW, gesture="Hold")
    x = 24 + 2 * (W + 18) + 56
    C.append(entry("test fader", "Slider", O([("version", 2), ("sliderType", "ColourBar"), ("direction", "Vertical"),
                                              ("backgroundColour", "ff2a2a2a"), ("outlineColour", "ff6a6a6c"), ("valueColour", argb(RED)),
                                              ("isBipolar", False), ("handleName", reset)]),
                   rect(x, Y, 120, H), focus="No", show="Show"))
    for k, orient in ((3, "AbsoluteRotaryKnob"), (4, "Vertical")):
        x = 24 + k * (W + 18) + (W - 200) / 2
        C.append(entry("test knob %d" % k, "Knob", O([("version", 4), ("knobType", "GenericLegacy"), ("dragOrientation", orient),
                                                        ("handleName", reset)]),
                       rect(x, Y + 60, 200, 200), focus="No", show="Show"))
    return C


INTERACTIVE = {"Button", "Slider", "Knob", "header", "knobCard", "knobCardBi", "timeline", "timelineLine"} | {"window%d" % i for i in range(6)}


def touchables_on_top(comps):
    """Everything you touch goes last (on top), in its original order: images and captions stay
    below, so no Label can take a touch meant for a key, a knob or a slider."""
    kind = lambda e: dict(dict(e)["componentData"])["type"]
    return [e for e in comps if kind(e) not in INTERACTIVE] + [e for e in comps if kind(e) in INTERACTIVE]


def tui():
    tabs = []
    for i, (name, comps) in enumerate((("ECHO", tab_echo()), ("TONE", tab_tone()), ("LOOP", tab_loop()), ("TEST", tab_test()))):
        comps = touchables_on_top(comps)
        tabs.append(O([("version", 1), ("tabName", name), ("fnKeyIndex", i), ("fnKeySubIndex", 0),
                       ("componentDefinition", component([], comps, "ff141315")), ("qlinkBoundsData", [])]))
    page = O([("version", 1), ("componentDefinitions", definitions()),
              ("replacementStrings", [O([("key", "Parameter %d" % p), ("value", v)]) for p, v in sorted(CHOICES.items())]),
              ("info", O([("version", 1), ("type", "CompleteDescription")])),
              ("tabs", tabs)])
    return dump(O([("pageData", page)])) + "\n"


def qlinks():
    # Rows from the top: Q-Links 13-16, 9-12, 5-8, 1-4.
    def rows(r1, r2=(), r3=(), r4=()):
        m = {"Q-Link %d" % q: -1 for q in range(1, 17)}
        for base, row in ((13, r1), (9, r2), (5, r3), (1, r4)):
            for k, p in enumerate(row):
                m["Q-Link %d" % (base + k)] = p
        return m
    echo = rows((P_TIME, P_FEEDBACK, P_MIX, P_MACHINE), tuple(P_COLOR), (P_GRID, P_LOWCUT, P_DAMPING, P_RETURN),
                (P_ROUTING, P_STEREO, P_SPREAD, P_DUCK))
    tone = rows((P_LOWCUT, P_DAMPING, P_RETURN, P_DUCK), (P_STEREO, P_SPREAD))
    loop = rows((P_PITCH, P_SPEED, P_LENGTH, P_POSITION), (P_VOICES, P_VOICEMIX, P_FEEDBACK, P_RETURN))
    to_o = lambda d: O([(k, d[k]) for k in sorted(d, key=lambda s: int(s.split()[1]))])
    maps = [O([("Tab", t), ("SubTab", 1), ("Bank Direction", "RowTopDown"), ("Q-Links", to_o(m))])
            for t, m in ((1, echo), (2, tone), (3, loop), (4, rows(())))]
    doc = O([("version", 4), ("info", O([("version", 1), ("type", "CompleteDescription")])),
             ("Screen Mode Q-Links", O([("version", 4), ("map", maps)])),
             ("Program Mode Q-Links", to_o(echo))])
    return dump(doc) + "\n"


def main():
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    os.makedirs(OUT)
    tui_text = tui()   # collects the button sizes
    qlinks_text = qlinks()
    write_png(os.path.join(OUT, "bg_echo.png"), background_echo())
    write_png(os.path.join(OUT, "bg_plain.png"), background_plain([]))
    write_png(os.path.join(OUT, "bg_tone.png"), background_plain(tone_panels()))
    write_png(os.path.join(OUT, "bg_loop.png"), loop_background())
    write_png(os.path.join(OUT, "marks.png"), strip(draw_marks()))
    write_png(os.path.join(OUT, "time_line.png"), draw_line())
    write_png(os.path.join(OUT, "time_grip.png"), draw_grip())
    write_png(os.path.join(OUT, "time_fill.png"), draw_track_fill())
    write_png(os.path.join(OUT, "chevrons.png"), strip([draw_chevron(m[1]) for m in MACHINES]))
    for w, h in sorted(BUTTON_SIZES):
        on, off = btn_images(w, h)
        write_png(os.path.join(OUT, on), draw_button(w, h, "on"))
        write_png(os.path.join(OUT, off), draw_button(w, h, "off"))
    for w, h in sorted(CLEAR_SIZES):
        write_png(os.path.join(OUT, "clear_%dx%d.png" % (w, h)), Img(w, h))
    for w, h in sorted(ICE_SIZES):
        write_png(os.path.join(OUT, "btn_%dx%d_ice.png" % (w, h)), draw_button(w, h, "ice"))
    glow = []
    for state in range(5):
        im = Img(CAP_W + 16, CAP_H + 16)
        if state == 1:
            sd = sd_rrect(im, 8, 8, CAP_W, CAP_H, 8)
            for k in range(8, 0, -1):
                im.paint(cov(sd - k), (0xFF, 0xC2, 0x4A), 0.10)
            im.paint(cov(sd), (0xFF, 0xC2, 0x4A))
        glow.append(im)
    write_png(os.path.join(OUT, "capture_glow.png"), strip(glow))
    write_png(os.path.join(OUT, "tile_off.png"), draw_tile("off"))
    for i, m in enumerate(MACHINES):
        write_png(os.path.join(OUT, "tile_on_%d.png" % i), draw_tile("on", m[1]))
        write_png(os.path.join(OUT, "icon_%d.png" % i), draw_machine_icon(i, m[1]))
    for i, frac in enumerate(WINDOW_FRACS):
        write_png(os.path.join(OUT, "window_%d.png" % i), draw_window(frac))
    for f in ("knob_uni.png", "knob_bi.png"):
        shutil.copyfile(os.path.join(KIT, f), os.path.join(OUT, f))
    with open(os.path.join(OUT, "TUI.json"), "w", encoding="utf-8") as f:
        f.write(tui_text)
    with open(os.path.join(OUT, "Q-Links.json"), "w", encoding="utf-8") as f:
        f.write(qlinks_text)
    total = 0
    for n in sorted(os.listdir(OUT)):
        size = os.path.getsize(os.path.join(OUT, n))
        total += size
        print("  %-22s %8.1f KB" % (n, size / 1024))
    print("  %-22s %8.1f KB" % ("total", total / 1024))


if __name__ == "__main__":
    sys.exit(main())
