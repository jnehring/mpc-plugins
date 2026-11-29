#!/usr/bin/env python3
"""Generates Boom 808's hand-written MPC skin into ../skins/ (TUI.json, Q-Links.json, PNGs).

The design is spec/ui-mockup.html. Three pages on the function keys:

  BOOM  a large Type name (tap: a grid of the twelve Types), a picture of the Type's first
        150 ms, and two rows of four controls: SOUND (Drive, Tone, Punch, Click) and
        PLAY (Decay, Glide, Tune, Volume)
  MORE  SLIDE (Glide Mode, Glide Sync, Bend Range, Release) and VOICE (Octave, Velocity, Sub)
  DUCK  Source, Depth, Time and Note (Note only while Source = Note)

Each row is one Q-Link group (rows, top row first). The build (tools/build.py of the SDK) copies
skins/ verbatim.

    python3 tools/make_skin.py            (needs numpy; run from anywhere)

Everything is drawn here except the knob and fader film strips, which come from the SDK's UI
kit (tools/make_ui_kit.py, MIT) rendered with the Boom 808 amber.
"""

import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(HERE)
OUT = os.path.join(PROJECT, "skins")
SDK = os.environ.get("MPC_SDK", os.path.join(os.path.dirname(PROJECT), "mpc-plugin-builder-sdk"))

# Parameter indices (fixed forever, see src/Boom808.cpp).
(P_VOLUME, P_TYPE, P_DRIVE, P_TONE, P_PUNCH, P_CLICK, P_DECAY, P_GLIDE, P_TUNE, P_GLIDE_MODE, P_GLIDE_SYNC,
 P_BEND, P_RELEASE, P_OCTAVE, P_VELOCITY, P_SUB, P_DUCK_SOURCE, P_DUCK_DEPTH, P_DUCK_TIME, P_DUCK_NOTE) = range(20)

# The Types (src/boom/types.h): name, curve, h2, wave2, mix2, detune, punch scale, click Hz,
# and the preset (drive %, tone Hz, punch %, click %, decay s, glide ms, sub %).
TYPES = [
    ("Clean",   "soft",  0.00, "tri",    0.00,  0.0, 0.6, 1800, (0, 2000, 25, 5, 12, 80, 60)),
    ("Deep",    "tape",  0.00, "tri",    0.18,  0.0, 0.7, 1500, (15, 1500, 30, 10, 12, 120, 70)),
    ("Reese",   "tape",  0.00, "saw",    0.45, 14.0, 0.7, 1500, (25, 2500, 20, 10, 12, 120, 60)),
    ("Punch",   "tube",  0.00, "tri",    0.05,  0.0, 1.5, 2500, (30, 4000, 70, 30, 0.8, 60, 50)),
    ("Knock",   "tubeA", 0.12, "tri",    0.10,  0.0, 1.1, 3500, (45, 5000, 55, 60, 0.5, 40, 40)),
    ("Pluck",   "tape",  0.15, "tri",    0.10,  0.0, 1.3, 3000, (20, 5000, 60, 40, 0.25, 30, 40)),
    ("Dirty",   "tape",  0.25, "tri",    0.00,  0.0, 1.0, 2200, (35, 4000, 40, 20, 12, 80, 50)),
    ("Square",  "tube",  0.00, "square", 0.45,  0.0, 1.0, 2000, (30, 3000, 35, 15, 12, 80, 50)),
    ("Drill",   "hard",  0.15, "tri",    0.00,  0.0, 1.2, 4500, (55, 8000, 50, 45, 12, 150, 45)),
    ("Fuzz",    "fuzz",  0.20, "tri",    0.10,  0.0, 1.0, 2200, (70, 6000, 40, 20, 12, 80, 55)),
    ("Growl",   "fold",  0.10, "tri",    0.12,  0.0, 0.9, 2000, (60, 3000, 35, 15, 12, 90, 50)),
    ("Crushed", "crush", 0.20, "tri",    0.00,  0.0, 1.0, 2500, (50, 7000, 40, 25, 12, 70, 50)),
]
NUM_TYPES = len(TYPES)
GLIDE_MODES = ["Legato", "Always", "Off"]
SYNCS = ["Off", "1/64", "1/32T", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4T", "1/4"]
SOURCES = ["Off", "Beat", "Note"]

# Colours
AMBER, AMBER_DARK, AMBER_LIGHT = (0xFF, 0xAE, 0x2B), (0xE8, 0x90, 0x1A), (0xFF, 0xD2, 0x7F)
def argb(rgb, a=255): return "%02x%02x%02x%02x" % (a, rgb[0], rgb[1], rgb[2])
WHITE, GREY, DIM, DARKTEXT = "ffefebe5", "ff9b958b", "ff6f6a62", "ff1a1205"

# ---- layout (tab coordinates, 1280 x 628) -------------------------------------------------
HEAD_X, HEAD_Y, HEAD_W, HEAD_H = 24, 16, 760, 180     # Type name; a tap opens the Type grid
WAVE_X, WAVE_Y, WAVE_W, WAVE_H = 800, 16, 456, 180
ROW_X, ROW_W, ROW_H, ROW_LABEL_W = 24, 1232, 192, 72
CELL_W = (ROW_W - ROW_LABEL_W) // 4                     # 290
BOOM_ROWS = [212, 420]
MORE_ROWS = [36, 248]
DUCK_ROWS = [36]
KNOB = 90
SEG_W, SEG_H, SEG_GAP = 80, 56, 6
MENU = "Local/2/typeMenu"           # UI-only switch: 0 = controls, 1 = Type grid
OPEN, CLOSED = "IndexedEnabling/1/2/" + MENU, "IndexedEnabling/0/2/" + MENU
GRID_Y, GRID_GAP = 212, 12
TILE_W = (ROW_W - 3 * GRID_GAP) // 4                    # 299
TILE_H = (628 - 16 - GRID_Y - 2 * GRID_GAP) // 3        # 125
CHEV = 76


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


def sd_rrect(im, x, y, w, h, r):
    cx, cy = x + w / 2, y + h / 2
    qx, qy = np.abs(im.x - cx) - (w / 2 - r), np.abs(im.y - cy) - (h / 2 - r)
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


def sd_segment(im, x0, y0, x1, y1):
    vx, vy = x1 - x0, y1 - y0
    ll = vx * vx + vy * vy or 1.0
    t = np.clip(((im.x - x0) * vx + (im.y - y0) * vy) / ll, 0, 1)
    return np.hypot(im.x - (x0 + vx * t), im.y - (y0 + vy * t))


def stroke(im, pts, width, colour, alpha=1.0):
    """Polyline; segments are evaluated in a bounding box each, so long waveforms stay fast."""
    d = np.full((im.h, im.w), 1e9)
    pad = width + 2
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        xa, xb = int(max(0, min(x0, x1) - pad)), int(min(im.w, max(x0, x1) + pad + 1))
        ya, yb = int(max(0, min(y0, y1) - pad)), int(min(im.h, max(y0, y1) + pad + 1))
        if xa >= xb or ya >= yb:
            continue
        sx, sy = im.x[ya:yb, xa:xb], im.y[ya:yb, xa:xb]
        vx, vy = x1 - x0, y1 - y0
        ll = vx * vx + vy * vy or 1.0
        t = np.clip(((sx - x0) * vx + (sy - y0) * vy) / ll, 0, 1)
        d[ya:yb, xa:xb] = np.minimum(d[ya:yb, xa:xb], np.hypot(sx - (x0 + vx * t), sy - (y0 + vy * t)))
    im.paint(cov(d - width / 2), colour, alpha)


def border(im, x, y, w, h, r, colour, alpha=1.0):
    im.paint(cov(np.abs(sd_rrect(im, x + 0.5, y + 0.5, w - 1, h - 1, r)) - 0.5), colour, alpha)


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


# ---- the Type pictures: the first 150 ms of a note, the same sketch as the mockup ------------------
def curve_fn(name):
    t = np.tanh
    return {
        "soft":  lambda x: t(0.5 * x) / t(0.5),
        "tape":  lambda x: t(x),
        "tube":  lambda x: t(x + 0.25) - t(0.25),
        "tubeA": lambda x: np.where(x >= 0, t(1.3 * x), t(0.6 * x) / 0.9),
        "fuzz":  lambda x: np.sign(t(3 * (x + 0.35))) * np.sqrt(np.abs(t(3 * (x + 0.35)))) - math.sqrt(math.tanh(1.05)),
        "hard":  lambda x: np.clip(x, -0.55, 0.55) / 0.55,
        "fold":  lambda x: np.sin(1.6 * x),
        "crush": lambda x: np.round(t(x) * 5) / 5,
    }[name]


def type_wave(ty, n):
    name, curve, h2, w2, mix2, det, pscale, click, pre = ty
    drive, _, punch, clk, decay, _, sub = pre
    sr = 6000.0
    tt = np.arange(int(sr * 0.15)) / sr
    f0 = 49.0
    pp = punch / 100.0
    octs = 2 * pp * pscale
    tau = (0.012 + 0.05 * pp) / max(0.6, pscale) / 2.3
    f = f0 * 2 ** (octs * np.exp(-tt / tau))
    ph = np.cumsum(2 * np.pi * f / sr)
    p2 = (ph * 2 ** (det / 1200) / (2 * np.pi)) % 1.0
    osc2 = {"tri": 4 * np.abs(p2 - 0.5) - 1, "square": np.where(p2 < 0.5, 1.0, -1.0), "saw": 2 * p2 - 1}[w2]
    x = np.sin(ph) + h2 * np.sin(2 * ph) + mix2 * osc2
    k = 1 + 14 * max(drive / 100.0, 0.05)
    fn = curve_fn(curve)
    m = max(abs(float(fn(np.array([k]))[0])), abs(float(fn(np.array([-k]))[0])), 1e-3)
    if curve == "fold":
        m = 1.0 if 1.6 * k >= math.pi / 2 else math.sin(1.6 * k)
    y = 0.6 * fn(x * k * 0.9) / m + 0.4 * (sub / 100.0) * np.sin(ph)
    env = np.minimum(1, tt / 0.001) * (np.exp(-tt / (decay / 4)) if decay < 10 else 1.0)
    cl = np.where(tt < 0.004, np.sin(2 * np.pi * click * tt) * (1 - tt / 0.004) * clk / 100.0, 0)
    y = np.clip((y * env + cl) * 0.85, -1, 1)
    idx = np.linspace(0, len(y) - 1, n).astype(int)
    return y[idx]


def draw_wave_frame(ty, w, h, line=2.2, pad=14, axis=True):
    im = Img(w, h)
    if axis:
        im.paint(cov(np.abs(im.y - h / 2) - 0.5), (0x2E, 0x2B, 0x27))
    ys = type_wave(ty, w - 2 * pad)
    pts = [(pad + i, h / 2 - v * (h / 2 - pad) * 0.95) for i, v in enumerate(ys)]
    stroke(im, pts, line, AMBER)
    return im


# ---- backgrounds ------------------------------------------------------------------------------
def base_background():
    im = Img(1280, 628, (0x14, 0x13, 0x12, 255))
    r = np.hypot((im.x - 0.3 * 1280) / 900, (im.y - 0.1 * 628) / 460)
    t = np.clip(r, 0, 1)
    c0, c1, c2 = np.array([0x2A, 0x24, 0x1C]), np.array([0x1A, 0x18, 0x16]), np.array([0x14, 0x13, 0x12])
    t1 = np.clip(t / 0.55, 0, 1)[..., None]
    t2 = np.clip((t - 0.55) / 0.45, 0, 1)[..., None]
    col = np.where(t[..., None] < 0.55, c0 + (c1 - c0) * t1, c1 + (c2 - c1) * t2)
    im.paint(np.ones((im.h, im.w)), col)
    return im


def draw_row(im, y):
    sd = sd_rrect(im, ROW_X, y, ROW_W, ROW_H, 14)
    im.paint(cov(sd), (0x1C, 0x1A, 0x18), 0.85)
    border(im, ROW_X, y, ROW_W, ROW_H, 14, (0x2D, 0x2A, 0x26))
    for c in range(4):
        x = ROW_X + ROW_LABEL_W + c * CELL_W
        im.paint(cov(np.abs(im.x - x) - 0.5) * ((im.y > y + 14) & (im.y < y + ROW_H - 14)), (0x2A, 0x27, 0x24))


def draw_background(page, menu=False):
    im = base_background()
    if page == "boom":
        border(im, WAVE_X, WAVE_Y, WAVE_W, WAVE_H, 12, (0x2D, 0x2A, 0x26))
        im.paint(cov(sd_rrect(im, WAVE_X + 1, WAVE_Y + 1, WAVE_W - 2, WAVE_H - 2, 11)), (0x10, 0x0F, 0x0E))
        if not menu:
            for y in BOOM_ROWS:
                draw_row(im, y)
    for y in {"more": MORE_ROWS, "duck": DUCK_ROWS}.get(page, []):
        draw_row(im, y)
    return im


def draw_chevron(up):
    im = Img(CHEV, CHEV)
    c = CHEV / 2
    d = -1 if up else 1
    stroke(im, [(c - 16, c - 8 * d), (c, c + 9 * d), (c + 16, c - 8 * d)], 7, AMBER)
    return im


def draw_tile(on):
    G = 8
    im = Img(TILE_W + 2 * G, TILE_H + 2 * G)
    sd = sd_rrect(im, G, G, TILE_W, TILE_H, 12)
    if on:
        for k in range(G, 0, -1):
            im.paint(cov(sd - k), AMBER, 0.04)
        g = np.clip((im.y - G) / TILE_H, 0, 1)[..., None]
        im.paint(cov(sd), np.array([0x3B, 0x2A, 0x12]) + (np.array([0x2A, 0x20, 0x10]) - np.array([0x3B, 0x2A, 0x12])) * g)
        im.paint(cov(np.abs(sd + 0.5) - 0.5), AMBER)
    else:
        im.paint(cov(sd), (0x21, 0x1F, 0x1C))
        im.paint(cov(np.abs(sd + 0.5) - 0.5), (0x36, 0x32, 0x2D))
    return im


def draw_grid_waves():
    """One transparent layer with the twelve small waves, laid over the tiles."""
    im = Img(ROW_W, 628 - GRID_Y)
    for i, ty in enumerate(TYPES):
        x, y = (i % 4) * (TILE_W + GRID_GAP), (i // 4) * (TILE_H + GRID_GAP)
        wv = draw_wave_frame(ty, TILE_W - 24, 56, line=1.6, pad=2, axis=False)
        im.a[y + TILE_H - 64:y + TILE_H - 8, x + 12:x + TILE_W - 12] = wv.a
    return im


def draw_seg(on):
    im = Img(SEG_W, SEG_H)
    sd = sd_rrect(im, 0, 0, SEG_W, SEG_H, 9)
    if on:
        g = np.clip(im.y / SEG_H, 0, 1)[..., None]
        im.paint(cov(sd), np.array([0xFF, 0xBE, 0x4D]) + (np.array(AMBER_DARK) - np.array([0xFF, 0xBE, 0x4D])) * g)
        im.paint(cov(np.abs(sd + 0.5) - 0.5), AMBER_LIGHT)
    else:
        im.paint(cov(sd), (0x2A, 0x27, 0x24))
        im.paint(cov(np.abs(sd + 0.5) - 0.5), (0x3A, 0x36, 0x31))
    return im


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


def text(name, r, s, ts, only=None):
    return label(name, r, "Text", "Parameter %d" % P_TYPE, ts, s, only)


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
    data = O([("version", 1), ("backgroundColour", "19ffffff"), ("outlineColour", argb(AMBER)),
              ("backgroundInset", 4.0), ("outlineThickness", 1.0)])
    return entry("focus", "Focus", data, rect(0, 0, w, h), focus="No", show="Show", visible="WhenFocussed")


def film_knob(file, frames, x, y, w, h, horizontal=False):
    data = O([("version", 3), ("knobType", "FilmStrip"), ("filmStrip", file), ("numFrames", frames),
              ("invert", False), ("dragOrientation", "Horizontal" if horizontal else "Vertical"), ("handleName", "Data")])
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


def value_label(r, height=27):
    return label("value", r, "Value", "Data", text_style(height, WHITE, "horizontallyCentred verticallyCentred", "Bold"))


def definitions():
    cw, ch = CELL_W, ROW_H
    def knob_cell(film, overlay):
        return component(opens(overlay), [
            focus_ring(cw, ch),
            film_knob(film, 127, (cw - KNOB) / 2, 50, KNOB, KNOB),
            value_label(rect(8, 146, cw - 16, 36))])
    fader = component(opens("knob overlay"), [
        focus_ring(cw, ch),
        film_knob("fader_h_uni.png", 127, (cw - 248) / 2, 84, 248, 36, horizontal=True),
        value_label(rect(8, 132, cw - 16, 40))])
    header = component([action("Mouse Down", "Toggle Switch", handle=MENU), action("Enter Pressed", "Toggle Switch", handle=MENU)], [
        focus_ring(HEAD_W, HEAD_H),
        label("value", rect(16, 0, HEAD_W - 16 - CHEV - 24, HEAD_H), "Value", "Data",
              text_style(118, "ffffffff", "left verticallyCentred", "Black", "Upper Case"))])
    seg = component([action("Mouse Down", "Q-Link")], [focus_ring(cw, ch)])
    return O([("version", 2), ("importFiles", []), ("localComponentDefinitions", [
        O([("key", "typeHeader"), ("value", header)]),
        O([("key", "cellKnob"), ("value", knob_cell("knob_uni.png", "knob overlay"))]),
        O([("key", "cellKnobBi"), ("value", knob_cell("knob_bi.png", "knob overlay bipolar"))]),
        O([("key", "cellFader"), ("value", fader)]),
        O([("key", "cellSegments"), ("value", seg)]),
        O([("key", "knob overlay"), ("value", knob_overlay("Unipolar"))]),
        O([("key", "knob overlay bipolar"), ("value", knob_overlay("Bipolar"))]),
    ])])


def instance(name, typ, param, r, only=None):
    data = O([("version", 1), ("handleName", "Data")])
    return entry(name, typ, data, r, remap=[("Data", "Parameter %d" % param)], focus="Yes", show="Hide", only=only)


def add_condition(e, handle):
    b = dict(e[3][1])
    only = list(b.get("additionalInvalidatingHandles", [])) + [handle]
    e[3] = ("bounds", bounds(b["bounds"], b["acceptsHWFocus"], b["showWhenDataModelInvalid"], b["whenVisible"], only))


def cell_x(c):
    return ROW_X + ROW_LABEL_W + c * CELL_W


def row(title, y, cells):
    """cells: up to four (caption, kind, param[, only]) with kind knob / bi / fader / seg:<choices>."""
    C = [text("row %s" % title, rect(ROW_X, y, ROW_LABEL_W, ROW_H), title,
              text_style(15, DIM, "horizontallyCentred verticallyCentred", "Bold", "Upper Case"))]
    for c, cell in enumerate(cells):
        if cell is None:
            continue
        caption, kind, param = cell[:3]
        only = cell[3] if len(cell) > 3 else None
        x = cell_x(c)
        C.append(text("%s caption" % caption, rect(x, y + 12, CELL_W, 30), caption,
                      text_style(16, GREY, "horizontallyCentred verticallyCentred", "SemiBold", "Upper Case"), only))
        r = rect(x, y, CELL_W, ROW_H)
        if kind == "knob":
            C.append(instance(caption, "cellKnob", param, r, only))
        elif kind == "bi":
            C.append(instance(caption, "cellKnobBi", param, r, only))
        elif kind == "fader":
            C.append(instance(caption, "cellFader", param, r, only))
        elif kind.startswith("seg:"):
            choices = kind[4:].split("|")
            C.append(instance(caption, "cellSegments", param, r, only))
            total = len(choices) * SEG_W + (len(choices) - 1) * SEG_GAP
            sx, sy = x + (CELL_W - total) / 2, y + 74
            for i, ch in enumerate(choices):
                data = O([("version", 2), ("onImage", "seg_on.png"), ("offImage", "seg_off.png"), ("buttonId", i),
                          ("numButtonsInGroup", len(choices)), ("handleName", "Parameter %d" % param),
                          ("gestureBehaviour", "Instant")])
                C.append(entry("%s %s" % (caption, ch), "Button", data, rect(sx + i * (SEG_W + SEG_GAP), sy, SEG_W, SEG_H),
                               focus="No", show="Show", only=only))
            # Each caption twice: dark on the lit segment, light while another one is selected.
            n = len(choices)
            for i, ch in enumerate(choices):
                r_seg = rect(sx + i * (SEG_W + SEG_GAP), sy, SEG_W, SEG_H)
                lit = ["IndexedEnabling/%d/%d/Parameter %d" % (i, n, param)]
                C.append(text("%s %s on" % (caption, ch), r_seg, ch,
                              text_style(17, DARKTEXT, "horizontallyCentred verticallyCentred", "Bold"), lit + (only or [])))
                for a, b in ((0, i - 1), (i + 1, n - 1)):
                    if a <= b:
                        unlit = ["RangedEnabling/%d/%d/%d/Parameter %d" % (a, b, n, param)]
                        C.append(text("%s %s off %d" % (caption, ch, a), r_seg, ch,
                                      text_style(17, "ffb5afa5", "horizontallyCentred verticallyCentred", "Bold"), unlit + (only or [])))
    return C


def boom_tab():
    C = [image("background", rect(0, 0, 1280, 628), "bg_boom.png", only=[CLOSED]),
         image("background grid", rect(0, 0, 1280, 628), "bg_boom_grid.png", only=[OPEN])]
    C.append(image("wave", rect(WAVE_X, WAVE_Y, WAVE_W, WAVE_H), "waves.png", "Parameter %d" % P_TYPE, NUM_TYPES))
    cx, cy = HEAD_X + HEAD_W - CHEV / 2 - 16, HEAD_Y + HEAD_H / 2
    for state, cond in (("down", CLOSED), ("up", OPEN)):
        C.append(image("chevron %s" % state, rect(cx - CHEV / 2, cy - CHEV / 2, CHEV, CHEV), "chevron_%s.png" % state, only=[cond]))
    C.append(instance("Type", "typeHeader", P_TYPE, rect(HEAD_X, HEAD_Y, HEAD_W, HEAD_H)))
    first = len(C)
    C += row("Sound", BOOM_ROWS[0], [("Drive", "knob", P_DRIVE), ("Tone", "knob", P_TONE),
                                     ("Punch", "knob", P_PUNCH), ("Click", "knob", P_CLICK)])
    C += row("Play", BOOM_ROWS[1], [("Decay", "knob", P_DECAY), ("Glide", "knob", P_GLIDE),
                                    ("Tune", "bi", P_TUNE), ("Volume", "fader", P_VOLUME)])
    for e in C[first:]:
        add_condition(e, CLOSED)
    # the Type grid: twelve tiles bound to Type; it stays open for auditioning, the headline closes it
    for i, ty in enumerate(TYPES):
        x, y = ROW_X + (i % 4) * (TILE_W + GRID_GAP), GRID_Y + (i // 4) * (TILE_H + GRID_GAP)
        data = O([("version", 2), ("onImage", "tile_on.png"), ("offImage", "tile_off.png"), ("buttonId", i),
                  ("numButtonsInGroup", NUM_TYPES), ("handleName", "Parameter %d" % P_TYPE), ("gestureBehaviour", "Instant")])
        C.append(entry("pick %s" % ty[0], "Button", data, rect(x - 8, y - 8, TILE_W + 16, TILE_H + 16), focus="No", show="Hide", only=[OPEN]))
    C.append(image("grid waves", rect(ROW_X, GRID_Y, ROW_W, 628 - GRID_Y), "grid_waves.png", only=[OPEN]))
    for i, ty in enumerate(TYPES):
        x, y = ROW_X + (i % 4) * (TILE_W + GRID_GAP), GRID_Y + (i // 4) * (TILE_H + GRID_GAP)
        C.append(text("pick %s name" % ty[0], rect(x + 18, y + 8, TILE_W - 36, 46), ty[0],
                      text_style(32, WHITE, "left verticallyCentred", "Black", "Upper Case"), [OPEN]))
    return C


def more_tab():
    C = [image("background", rect(0, 0, 1280, 628), "bg_more.png")]
    C += row("Slide", MORE_ROWS[0], [("Glide Mode", "seg:" + "|".join(GLIDE_MODES), P_GLIDE_MODE),
                                     ("Glide Sync", "knob", P_GLIDE_SYNC), ("Bend Range", "knob", P_BEND),
                                     ("Release", "knob", P_RELEASE)])
    C += row("Voice", MORE_ROWS[1], [("Octave", "bi", P_OCTAVE), ("Velocity", "knob", P_VELOCITY), ("Sub", "knob", P_SUB), None])
    return C


def duck_tab():
    C = [image("background", rect(0, 0, 1280, 628), "bg_duck.png")]
    C += row("Duck", DUCK_ROWS[0], [("Source", "seg:" + "|".join(SOURCES), P_DUCK_SOURCE),
                                    ("Depth", "knob", P_DUCK_DEPTH), ("Time", "knob", P_DUCK_TIME),
                                    ("Note", "knob", P_DUCK_NOTE, ["IndexedEnabling/2/3/Parameter %d" % P_DUCK_SOURCE])])
    return C


def row_bounds(ys, cells=None):
    """One Q-Link rectangle per row, around its row label and the cells it uses."""
    cells = cells or [4] * len(ys)
    return [rect(ROW_X - 4, y - 4, ROW_LABEL_W + n * CELL_W + 8, ROW_H + 8) for y, n in zip(ys, cells)]


def tui():
    tabs = []
    pages = (("BOOM", boom_tab(), BOOM_ROWS, None), ("MORE", more_tab(), MORE_ROWS, [4, 3]), ("DUCK", duck_tab(), DUCK_ROWS, None))
    for i, (name, comps, ys, cells) in enumerate(pages):
        tabs.append(O([("version", 1), ("tabName", name), ("fnKeyIndex", i), ("fnKeySubIndex", 0),
                       ("componentDefinition", component([], comps, "ff141312")),
                       ("qlinkBoundsData", row_bounds(ys, cells))]))
    page = O([("version", 1), ("componentDefinitions", definitions()),
              ("replacementStrings", [O([("key", "Parameter %d" % P_TYPE), ("value", [t[0] for t in TYPES])]),
                                      O([("key", "Parameter %d" % P_GLIDE_MODE), ("value", GLIDE_MODES)]),
                                      O([("key", "Parameter %d" % P_GLIDE_SYNC), ("value", SYNCS)]),
                                      O([("key", "Parameter %d" % P_DUCK_SOURCE), ("value", SOURCES)])]),
              ("info", O([("version", 1), ("type", "CompleteDescription")])),
              ("tabs", tabs)])
    return dump(O([("pageData", page)])) + "\n"


def qlinks():
    # Rows, top row first: the top row of knobs (Q-Links 13-16) drives the first row on screen,
    # the next row (9-12) the second. Q-Link 5 holds Type on the BOOM page.
    def page(top, second=(-1, -1, -1, -1), extra=None):
        m = {"Q-Link %d" % q: -1 for q in range(1, 17)}
        for i, p in enumerate(top):
            m["Q-Link %d" % (13 + i)] = p
        for i, p in enumerate(second):
            m["Q-Link %d" % (9 + i)] = p
        m.update(extra or {})
        return m
    to_o = lambda d: O([(k, d[k]) for k in sorted(d, key=lambda s: int(s.split()[1]))])
    pages = [page((P_DRIVE, P_TONE, P_PUNCH, P_CLICK), (P_DECAY, P_GLIDE, P_TUNE, P_VOLUME), {"Q-Link 5": P_TYPE}),
             page((P_GLIDE_MODE, P_GLIDE_SYNC, P_BEND, P_RELEASE), (P_OCTAVE, P_VELOCITY, P_SUB, -1)),
             page((P_DUCK_SOURCE, P_DUCK_DEPTH, P_DUCK_TIME, P_DUCK_NOTE))]
    program_order = [P_TYPE, P_DRIVE, P_TONE, P_PUNCH, P_CLICK, P_DECAY, P_GLIDE, P_TUNE,
                     P_VOLUME, P_SUB, P_GLIDE_MODE, P_RELEASE, P_OCTAVE, P_VELOCITY, P_DUCK_SOURCE, P_DUCK_DEPTH]
    program = {"Q-Link %d" % (i + 1): p for i, p in enumerate(program_order)}
    doc = O([("version", 4), ("info", O([("version", 1), ("type", "CompleteDescription")])),
             ("Screen Mode Q-Links", O([("version", 4), ("map", [
                 O([("Tab", i + 1), ("SubTab", 1), ("Bank Direction", "RowTopDown"), ("Q-Links", to_o(p))])
                 for i, p in enumerate(pages)])])),
             ("Program Mode Q-Links", to_o(program))])
    return dump(doc) + "\n"


def render_kit(dest):
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([sys.executable, os.path.join(SDK, "tools", "make_ui_kit.py"), "--out", tmp,
                        "--accent", argb(AMBER), "--only", "knob_uni,knob_bi,fader_h_uni", "--quiet"], check=True)
        for f in ("knob_uni.png", "knob_bi.png", "fader_h_uni.png"):
            shutil.copyfile(os.path.join(tmp, f), os.path.join(dest, f))


def main():
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    os.makedirs(OUT)
    write_png(os.path.join(OUT, "bg_boom.png"), draw_background("boom"))
    write_png(os.path.join(OUT, "bg_boom_grid.png"), draw_background("boom", menu=True))
    write_png(os.path.join(OUT, "bg_more.png"), draw_background("more"))
    write_png(os.path.join(OUT, "bg_duck.png"), draw_background("duck"))
    write_png(os.path.join(OUT, "waves.png"), strip([draw_wave_frame(t, WAVE_W, WAVE_H) for t in TYPES]))
    write_png(os.path.join(OUT, "grid_waves.png"), draw_grid_waves())
    write_png(os.path.join(OUT, "chevron_down.png"), draw_chevron(False))
    write_png(os.path.join(OUT, "chevron_up.png"), draw_chevron(True))
    write_png(os.path.join(OUT, "tile_on.png"), draw_tile(True))
    write_png(os.path.join(OUT, "tile_off.png"), draw_tile(False))
    write_png(os.path.join(OUT, "seg_on.png"), draw_seg(True))
    write_png(os.path.join(OUT, "seg_off.png"), draw_seg(False))
    render_kit(OUT)
    with open(os.path.join(OUT, "TUI.json"), "w", encoding="utf-8") as f:
        f.write(tui())
    with open(os.path.join(OUT, "Q-Links.json"), "w", encoding="utf-8") as f:
        f.write(qlinks())
    for n in sorted(os.listdir(OUT)):
        print("  %-18s %7.1f KB" % (n, os.path.getsize(os.path.join(OUT, n)) / 1024))


if __name__ == "__main__":
    sys.exit(main())
