#!/usr/bin/env python3
"""
MINI Engine Plus - generator of the package (pictures, page backgrounds, XML, manifest, texts, widget, layout.h and
the glyphs of the home tile drawn by the plugin).

Look: the grammar of Sport+ by SaxMachine (GRAPHICS.md of his hand-over, 11/12/2026): glass panels, 270-degree
gauges with zones and an amber peak tick, bars with ranges, MID = cyan accent, SPORT = MINI red accent. The page is
the RHMI page of the NBT EVO ID6: 1280x480 page units, safe area x 10-1140, y 6-420 (MINI Sport Plus, measured in
the emulator: the HMI shows it scaled 0.875 from screen x 176, y 56).

Fonts: the MINI fonts of the head unit when MSP_FONT_DIR has them (owner's private build: the pictures are then
private, kits only), else Inter (free).

Usage: python3 apps/EnginePlus/make.py
"""
import hashlib
import io
import math
import os
import struct
import sys
import zipfile
from multiprocessing import Pool

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

QUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(QUI, "..", "MiniSportPlus"))
import png_leggero  # noqa: E402  (256-colour backgrounds, the format of MINI Sport Plus and iDrive Plus pages)

NOME = "EnginePlus"
VERSIONE = dict(r.rstrip("\n").split("=", 1) for r in open(os.path.join(QUI, "package.txt"), encoding="utf-8")
                if "=" in r)["version"]
OUT = os.path.join(QUI, "..", "..", "usb", "nbt-evo-apps", "pacchetti", NOME)
HEADER = os.path.join(QUI, "layout.h")
GLIFI = os.path.join(QUI, "glifi.h")
ICONE = os.path.join(QUI, "icone")
WIDGET_MSP = os.environ.get("MSP_WIDGETS", os.path.join(QUI, "..", "..", "usb", "nbt-evo-apps", "pacchetti",
                                                         "MiniSportPlus", "MiniSportPlus_ALL_Widgets.zip"))
ANTEPRIMA = (os.path.join(QUI, "privato", "anteprime", "64432.png"),
             "8753fc8571531e48c18dc1eec1d22d87e8b4d1dca6093d388a30b3cf16a19de2")   # Engine Tile preview of 01/12

# ids: free on the stick (Velox make.py, 29/11: focus 32744-32750 and 32752-32767, connectors 210, 212-227, 231-234,
# pictures 55001-55002, 57001-66399, 67000-69050, 70000-70199 are taken)
FOCUS = 32743
CONNETTORE = 235
ID_ICONA = 71000
ID_PRIMO = 71001
ZIP_MAX_IMMAGINI = 400
ZIP_MAX_BYTE = 950000
IMMAGINE_MAX_BYTE = 6596
PAD_ID, PAD_MODELLO, PAD_MODELLO_NOME, PAD_MODELLO_ICONA = 500, 40, 41, 42
PAD_AZIONE = 25                     # raAction 25: the plugin opens MINI Connected as Meteo Tile (hmiAction to state 50: not executed, emulator 12/12)
PAD_UUID = "3e1f0c8a-6b9d-5f42-9a71-e0c6d2b4f8a1"
WIDGET = "LT_Table_EP_ID6L_CDr_Pad_EngineTile"

W, H = 1280, 480
S = 3
TEMI = ("mid", "sport")
COL = {
    "mid": dict(accent=(105, 211, 220), dim=(170, 205, 212), amber=(240, 200, 0), track=(200, 230, 235, 70),
                faint=(160, 210, 220, 90), inrange=(105, 211, 220), panel_a=(10, 13, 17), panel_b=(20, 25, 32), alpha=205),
    "sport": dict(accent=(216, 6, 18), dim=(170, 174, 178), amber=(255, 200, 0), track=(220, 225, 230, 60),
                  faint=(200, 205, 210, 90), inrange=(60, 200, 90), panel_a=(10, 13, 17), panel_b=(20, 25, 32), alpha=225),
}
WHITE = (255, 255, 255)
COLD = (90, 160, 255)
AMBER_STATE = (255, 184, 44)
GREEN = (60, 200, 90)
RED = (235, 30, 36)

# ---- engine data: full scales and zones (lo, hi, cold-below, red-from). NOT sourced by BMW: see the answer of 11/12
# (oil "ready" from 90 C, warming 70-89, red from 120; coolant ready from 80). The plugin uses the same numbers
# (layout.h) and /var/opt/hmi/data/rw/EnginePlus/soglie can change the four warm-up numbers.
LIM = dict(oil=(0, 150, 70, 120), water=(0, 130, 80, 115), exhaust=(0, 800, None, 750), volts=(100, 160, 120, 152),
           rail=(0, 2000, None, None), air=(0, 250, None, None), gas=(0, 100, None, None), dp=(0, 100, None, 80),
           ambient=(900, 1050, None, None), boost=(-50, 200, None, 180), intake=(-20, 80, None, 60),
           oilp=(0, 60, 10, None), lam=(700, 1300, None, None))
PRONTO_OLIO, PRONTO_ACQUA = 90, 80

# ---- geometry (page units) -----------------------------------------------------------------------------------------
PY, PH = 70, 342
PANELS = [(12, 260), (288, 574), (878, 260)]
GCX, GCY, GR, GSP = 575, 238, 150, 18     # gauge centre, radius, thickness
NSEG = 20                                  # segments of the gauge (270 degrees)
A0, A1 = 135.0, 405.0
ROWS = (148, 248, 348)                     # baselines of the three bar rows
BX, BW = 34, 216                           # bar x and width
B_STEPS = 12                               # frames of a bar: 0..12
SB_W, SB_STEPS = 200, 12                   # small bars of the right blocks


def F(sz, bold=False):
    d = os.environ.get("MSP_FONT_DIR", "")
    if d and os.path.isfile(os.path.join(d, "MINI_TA_RG.ttf")):
        return ImageFont.truetype(os.path.join(d, "MINI_TA_HD.ttf" if bold else "MINI_TA_RG.ttf"), int(round(sz * S)))
    return ImageFont.truetype("/usr/share/fonts/opentype/inter/" + ("Inter-SemiBold.otf" if bold else "Inter-Regular.otf"),
                              int(round(sz * S)))


def s(v):
    return int(round(v * S))


class Tela:
    """transparent canvas of w x h page units, drawn at S times the size; (ox, oy) = page position of its corner"""

    def __init__(self, w, h, ox=0, oy=0):
        self.w, self.h, self.ox, self.oy = int(w), int(h), ox, oy
        self.im = Image.new("RGBA", (self.w * S, self.h * S), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.im, "RGBA")

    def P(self, x, y):
        return s(x - self.ox), s(y - self.oy)

    def text(self, x, y, t, sz, col=WHITE, a=255, anc="ls", bold=False):
        self.d.text(self.P(x, y), t, font=F(sz, bold), fill=tuple(col[:3]) + (a,), anchor=anc)

    def tw(self, t, sz, bold=False):
        return self.d.textlength(t, font=F(sz, bold)) / S

    def rrect(self, x, y, w, h, r, fill):
        x0, y0 = self.P(x, y)
        self.d.rounded_rectangle([x0, y0, x0 + s(w), y0 + s(h)], radius=s(r), fill=fill)

    def disc(self, x, y, r, fill, outline=None, width=1.0):
        x0, y0 = self.P(x - r, y - r)
        self.d.ellipse([x0, y0, x0 + s(2 * r), y0 + s(2 * r)], fill=fill, outline=outline, width=s(width))

    def arc(self, cx, cy, r, w, a0, a1, col, round_ends=False):
        if a1 - a0 < 0.05:
            return
        x0, y0 = self.P(cx - r, cy - r)
        self.d.arc([x0, y0, x0 + s(2 * r), y0 + s(2 * r)], a0, a1, fill=col, width=s(w))
        if round_ends:
            for an in (a0, a1):
                self.disc(cx + (r - w / 2) * math.cos(math.radians(an)), cy + (r - w / 2) * math.sin(math.radians(an)), w / 2, col)

    def line(self, pts, col, w):
        self.d.line([self.P(x, y) for x, y in pts], fill=col, width=s(w))

    def icon(self, name, cx, cy, h, col, a=255):
        m = Image.open(os.path.join(ICONE, name)).convert("L")
        k = s(h) / m.height
        m = m.resize((max(1, int(m.width * k)), s(h)), Image.LANCZOS)
        lay = Image.new("RGBA", m.size, tuple(col[:3]) + (0,))
        lay.putalpha(m.point(lambda v: int(v * a / 255)))
        x, y = self.P(cx, cy)
        self.im.alpha_composite(lay, (int(x - m.width / 2), int(y - m.height / 2)))

    def done(self):
        return self.im.resize((self.w, self.h), Image.LANCZOS)


def fmt(v, dec=0):
    return f"{v:.{dec}f}"          # decimal point, never a comma


def ang(key, v):
    lo, hi = LIM[key][0], LIM[key][1]
    return A0 + (A1 - A0) * (max(lo, min(hi, v)) - lo) / (hi - lo)


def seg_angles(k):
    step = (A1 - A0) / NSEG
    return A0 + k * step + 0.6, A0 + (k + 1) * step - 0.6


# ---- sets: pictures of the zip, same size within a set -----------------------------------------------------------------
SETS = {}            # name -> dict(box=(x, y, w, h), frames=[names], draw=f(theme, frame, tela), per_tema)
COMP = []            # (state, piece name, set name, x, y)


def nuovo_set(nome, box, frames, draw, per_tema=True):
    SETS[nome] = dict(box=tuple(int(v) for v in box), frames=list(frames), draw=draw, per_tema=per_tema)


def comp(stato, nome, set_nome, x=None, y=None):
    b = SETS[set_nome]["box"]
    COMP.append((stato, nome, set_nome, b[0] if x is None else int(x), b[1] if y is None else int(y)))


SEG_FRAMES = ("off", "cold", "ok", "out", "amber", "accent")


def seg_colour(tema, fr):
    c = COL[tema]
    return {"cold": COLD, "ok": c["inrange"], "out": RED, "amber": c["amber"], "accent": c["accent"]}[fr]


def seg_box(k):
    a0, a1 = seg_angles(k)
    pts = []
    for a in (a0, (a0 + a1) / 2, a1):
        for r in (GR - GSP - 2, GR + 2):
            pts.append((GCX + r * math.cos(math.radians(a)), GCY + r * math.sin(math.radians(a))))
    x0, y0 = math.floor(min(p[0] for p in pts)) - 1, math.floor(min(p[1] for p in pts)) - 1
    x1, y1 = math.ceil(max(p[0] for p in pts)) + 1, math.ceil(max(p[1] for p in pts)) + 1
    return x0, y0, x1 - x0, y1 - y0


def pk_box(k):
    a = math.radians((seg_angles(k)[0] + seg_angles(k)[1]) / 2)
    pts = [(GCX + r * math.cos(a), GCY + r * math.sin(a)) for r in (GR + 4, GR - GSP - 6)]
    x0, y0 = math.floor(min(p[0] for p in pts)) - 3, math.floor(min(p[1] for p in pts)) - 3
    x1, y1 = math.ceil(max(p[0] for p in pts)) + 3, math.ceil(max(p[1] for p in pts)) + 3
    return x0, y0, x1 - x0, y1 - y0


def pk_union_box():
    """0.1.7: one box for the whole peak marker (the 20 tick positions): one component instead of 20 (the HMI creates at
    most 60 components per state and drops the rest without a word: emulator 13/12, state 111 had 73)"""
    bs = [pk_box(k) for k in range(NSEG)]
    x0, y0 = min(b[0] for b in bs), min(b[1] for b in bs)
    x1, y1 = max(b[0] + b[2] for b in bs), max(b[1] + b[3] for b in bs)
    return x0, y0, x1 - x0, y1 - y0


def draw_pk_uno(tema, fr, t):
    if fr == "off":
        return
    draw_pk(int(fr[1:]))(tema, "on", t)


def draw_seg(k):
    def f(tema, fr, t):
        if fr == "off":
            return
        a0, a1 = seg_angles(k)
        t.arc(GCX, GCY, GR, GSP, a0, a1, seg_colour(tema, fr) + (255,))
    return f


def draw_pk(k):
    def f(tema, fr, t):
        if fr == "off":
            return
        a = math.radians((seg_angles(k)[0] + seg_angles(k)[1]) / 2)
        t.line([(GCX + (GR + 3) * math.cos(a), GCY + (GR + 3) * math.sin(a)),
                (GCX + (GR - GSP - 5) * math.cos(a), GCY + (GR - GSP - 5) * math.sin(a))], COL["mid"]["amber"] + (255,), 3.2)
    return f


DIGITS = "0123456789.-"
DIGIT_FRAMES = tuple(list(DIGITS) + ["empty"])
CELLS = {}           # set name -> cell width (page units)


PUNTO_STRETTO = ("d28", "d58", "d20")     # the sets used for numbers with decimals


def digit_set(nome, sz, bold, col_key=None):
    """one picture per character, all of the same box: the number is put together from fixed cells, right-aligned"""
    f = F(sz, bold)
    cw = max(f.getlength(ch) for ch in "0123456789") / S
    asc, desc = f.getmetrics()
    h = (asc + desc) / S
    CELLS[nome] = int(math.ceil(cw))

    def draw(tema, fr, t):
        if fr == "empty":
            return
        col = WHITE if col_key is None else COL["mid"][col_key] if col_key == "amber" else COL[tema][col_key]
        t.text(t.ox + CELLS[nome] / 2, t.oy + asc / S, fr, sz, col, anc="ms", bold=bold)
    nuovo_set(nome, (0, 0, CELLS[nome], math.ceil(h)), DIGIT_FRAMES, draw, per_tema=col_key not in (None, "amber"))
    if nome not in PUNTO_STRETTO:
        return CELLS[nome], asc / S
    # narrow cell for the decimal point (fields with fixed decimals: the point is always in the same cell)
    pw = int(math.ceil(f.getlength(".") / S)) + 2
    CELLS[nome + "p"] = pw

    def draw_p(tema, fr, t):
        if fr == "empty":
            return
        col = WHITE if col_key is None else COL["mid"][col_key] if col_key == "amber" else COL[tema][col_key]
        t.text(t.ox + pw / 2, t.oy + asc / S, ".", sz, col, anc="ms", bold=bold)
    nuovo_set(nome + "p", (0, 0, pw, math.ceil(h)), ("point", "empty"), draw_p, per_tema=col_key not in (None, "amber"))
    return CELLS[nome], asc / S


def number_comps(stato, prefix, set_nome, x_right, baseline, n, dec=0):
    """n cells ending at x_right; their baseline at `baseline` (page units); dec > 0: cell n-1-dec is the narrow
    decimal point cell (set <set_nome>p)"""
    asc = SETS[set_nome]["asc"]
    xs = []
    x = x_right
    for i in reversed(range(n)):
        w = CELLS[set_nome + "p"] if dec and i == n - 1 - dec else CELLS[set_nome]
        x -= w
        xs.append((i, x))
    for i, x in sorted(xs):
        sn = set_nome + "p" if dec and i == n - 1 - dec else set_nome
        comp(stato, f"{prefix}{i}", sn, x, baseline - asc)


BAR_FRAMES_COL = ("cold", "ok", "out")


def bar_set():
    frames = [f"{c}{k}" for c in BAR_FRAMES_COL for k in range(B_STEPS + 1)]

    def draw(tema, fr, t):
        col = {"cold": COLD, "ok": COL[tema]["inrange"], "out": RED}[fr.rstrip("0123456789")]
        k = int(fr[len(fr.rstrip("0123456789")):])
        if k == 0:
            return
        w = max(14, BW * k / B_STEPS)
        t.rrect(t.ox, t.oy, w, 14, 7, col + (255,))
    nuovo_set("bar", (0, 0, BW, 14), frames, draw)


def small_bar_set():
    frames = [str(k) for k in range(SB_STEPS + 1)]

    def draw(tema, fr, t):
        k = int(fr)
        if k:
            t.rrect(t.ox, t.oy, max(8, SB_W * k / SB_STEPS), 8, 4, COL[tema]["accent"] + (255,))
    nuovo_set("sbar", (0, 0, SB_W, 8), frames, draw)


STATI_MOTORE = ("nodata", "cold", "warming", "ready", "hot")
STATE_COL = dict(nodata=(150, 150, 150), cold=COLD, warming=AMBER_STATE, ready=GREEN, hot=RED)
STATE_WORD = dict(nodata="- -", cold="Non ancora", warming="Quasi", ready="Sì", hot="Rallenta")


def ring_set():
    r = 72

    def draw(tema, fr, t):
        t.disc(GCX, GCY, r, None, outline=STATE_COL[fr] + (255,), width=3.5)
    nuovo_set("ring", (GCX - r - 3, GCY - r - 3, 2 * r + 6, 2 * r + 6), STATI_MOTORE, draw, per_tema=False)


def card_sets():
    x, w = PANELS[2]
    cx = x + w / 2

    def icon(tema, fr, t):
        t.icon("motore.png", cx, 196, 56, STATE_COL[fr])
    nuovo_set("cardicon", (cx - 50, 166, 100, 60), STATI_MOTORE, icon, per_tema=False)

    def word(tema, fr, t):
        t.text(cx, 276, STATE_WORD[fr], 34, STATE_COL[fr], anc="ms", bold=True)
    nuovo_set("cardword", (x + 6, 240, w - 12, 46), STATI_MOTORE, word, per_tema=False)

    def dot(tema, fr, t):
        t.disc(t.ox + 9, t.oy + 9, 8, (GREEN if fr == "ok" else COLD) + (255,))
    nuovo_set("dot", (0, 0, 18, 18), ("no", "ok"), dot, per_tema=False)

    def regen_icon(tema, fr, t):
        col = COL[tema]["amber"] if fr == "on" else COL[tema]["accent"] if fr == "off" else (150, 150, 150)
        t.disc(cx, 196, 42, (8, 10, 14, 235), outline=col + (255,), width=3)
        t.icon("fap.png", cx, 196, 26, col)
    nuovo_set("regicon", (cx - 48, 148, 96, 96), ("nodata", "off", "on"), regen_icon)

    def regen_word(tema, fr, t):
        col = COL[tema]["amber"] if fr == "on" else COL[tema]["accent"] if fr == "off" else (150, 150, 150)
        t.text(cx, 284, {"on": "IN CORSO", "off": "NO", "nodata": "- -"}[fr], 30, col, anc="ms", bold=True)
    nuovo_set("regword", (x + 6, 250, w - 12, 44), ("nodata", "off", "on"), regen_word)


# ---- page backgrounds (static: panels, labels, scales, units, zones) -----------------------------------------------
def panels(t, tema, which=(0, 1, 2)):
    c = COL[tema]
    for i in which:
        x, w = PANELS[i]
        top, bot = np.array(c["panel_b"], np.float32), np.array(c["panel_a"], np.float32)
        k = np.linspace(0, 1, s(PH), dtype=np.float32)[:, None]
        arr = np.zeros((s(PH), s(w), 4), np.uint8)
        arr[..., :3] = (top + (bot - top) * k)[:, None, :].repeat(s(w), 1).astype(np.uint8)
        g = Image.fromarray(arr, "RGBA")
        m = Image.new("L", g.size, 0)
        ImageDraw.Draw(m).rounded_rectangle([0, 0, g.width - 1, g.height - 1], radius=s(16), fill=c["alpha"])
        g.putalpha(m)
        t.im.alpha_composite(g, t.P(x, PY))
        x0, y0 = t.P(x, PY)
        t.d.rounded_rectangle([x0, y0, x0 + s(w), y0 + s(PH)], radius=s(16), outline=(255, 255, 255, 22), width=s(1))


def header(t, tema, titolo, motore):
    t.text(18, 44, titolo, 30, WHITE)
    t.text(PANELS[2][0] + PANELS[2][1], 44, motore, 20, COL[tema]["dim"], anc="rs")
    t.line([(18, 56), (1138, 56)], (255, 255, 255, 70), 1.2)


def bar_row_bg(t, tema, row, label, key, unit):
    lo, hi, cold, red = LIM[key]
    y = ROWS[row]
    # the label must end before the 4 value cells (long petrol labels): smaller type until it fits
    spazio = VAL_RIGHT - 4 * math.ceil(max(F(28).getlength(c) for c in "0123456789") / S) - BX - 8
    sz = 22
    while sz > 15 and t.tw(label, sz) > spazio:
        sz -= 0.5
    t.text(BX, y, label, sz, COL[tema]["dim"])
    by = y + 16
    t.rrect(BX, by, BW, 14, 7, COL[tema]["track"])
    if cold is not None:
        t.rrect(BX, by, BW * (cold - lo) / (hi - lo), 14, 7, COLD + (60,))
    if red is not None:
        hx = BX + BW * (red - lo) / (hi - lo)
        t.rrect(hx, by, BX + BW - hx, 14, 7, RED + (110,))
    for k in range(3):
        tx = BX + BW * k / 2
        t.line([(tx, by + 20), (tx, by + 26)], COL[tema]["faint"], 1.4)


def unit_after(t, tema, x_right, baseline, unit, sz=20):
    t.text(x_right + 5, baseline, unit, sz, WHITE, a=230)


def gauge_bg(t, tema, key, ticks, lab):
    c = COL[tema]
    lo, hi, cold, red = LIM[key]
    for k in range(NSEG):
        a0, a1 = seg_angles(k)
        t.arc(GCX, GCY, GR, GSP, a0, a1, c["track"])
    if cold is not None:
        t.arc(GCX, GCY, GR + 9, 3, A0, ang(key, cold), COLD + (200,))
    if red is not None:
        t.arc(GCX, GCY, GR + 9, 3, ang(key, red), A1, RED + (255,))
    for v in ticks:
        a = math.radians(ang(key, v))
        t.line([(GCX + (GR - GSP - 6) * math.cos(a), GCY + (GR - GSP - 6) * math.sin(a)),
                (GCX + (GR - GSP - 14) * math.cos(a), GCY + (GR - GSP - 14) * math.sin(a))], (255, 255, 255, 200), 2)
        t.text(GCX + (GR - GSP - 30) * math.cos(a), GCY + (GR - GSP - 30) * math.sin(a) + 7, lab(v), 18, c["dim"], anc="ms")


# value positions (shared by background units and digit components)
VAL_RIGHT = BX + BW - 44          # right edge of the row values (unit after it)
CEN_RIGHT, CEN_BASE = GCX + 40, GCY + 22
BLK_X, BLK_Y = PANELS[2][0] + 150, (196, 316)


def c110_right():
    """oil value of the engine page: 3 cells of d42 + unit, centred in the ring"""
    cw = math.ceil(max(F(42).getlength(c) for c in "0123456789") / S)
    uw = F(20).getlength("°C") / S
    return int(round(GCX - (3 * cw + 5 + uw) / 2 + 3 * cw))


C110_BASE = 258


def bg_motore(tema, chip):
    t = Tela(W, H)
    header(t, tema, "Motore", chip)
    panels(t, tema)
    for i, (lab, key, unit) in enumerate((("Acqua", "water", "°C"), ("Scarico", "exhaust", "°C"), ("Batteria", "volts", "V"))):
        bar_row_bg(t, tema, i, lab, key, unit)
        t.text(BX + BW, ROWS[i], unit, 20, WHITE, a=230, anc="rs")
    gauge_bg(t, tema, "oil", (0, 30, 60, 90, 120, 150), lambda v: str(int(v)))
    t.disc(GCX, GCY, 70, (8, 10, 14, 235))
    t.icon("olio.png", GCX, GCY - 40, 20, COL[tema]["dim"])
    unit_after(t, tema, c110_right(), C110_BASE, "°C", 20)
    t.text(GCX, 396, "Olio motore", 22, COL[tema]["dim"], anc="ms")
    x, w = PANELS[2]
    t.text(x + w / 2, 120, "Si può spingere?", 22, COL[tema]["dim"], anc="ms")
    t.text(x + 46, 330, "olio in temperatura", 19, WHITE, a=235)
    t.text(x + 46, 366, "acqua in temperatura", 19, WHITE, a=235)
    return t


def bg_turbo(tema, chip):
    t = Tela(W, H)
    header(t, tema, "Turbo", chip)
    panels(t, tema)
    for i, (lab, key, unit) in enumerate((("Rail", "rail", "bar"), ("Aria", "air", "g/s"), ("Gas", "gas", "%"))):
        bar_row_bg(t, tema, i, lab, key, unit)
        t.text(BX + BW, ROWS[i], unit, 20, WHITE, a=230, anc="rs")
    gauge_bg(t, tema, "boost", (-50, 0, 50, 100, 150, 200), lambda v: "0" if v == 0 else f"{v / 100:.1f}")
    t.icon("turbo.png", GCX, GCY - 58, 40, WHITE, 230)
    unit_after(t, tema, CEN_RIGHT, CEN_BASE, "bar", 24)
    t.text(GCX, GCY + 56, "Turbo", 22, COL[tema]["dim"], anc="ms")
    t.text(GCX - 70, 396, "max", 20, COL[tema]["amber"], anc="ls")
    unit_after(t, tema, GCX + 52, 396, "bar", 20)
    x = PANELS[2][0] + 26
    for y, unit, lab in ((BLK_Y[0], "Nm", "Coppia"), (BLK_Y[1], "kW", "Potenza")):
        unit_after(t, tema, BLK_X, y, unit, 22)
        t.text(x, y + 30, lab, 21, COL[tema]["dim"])
        t.rrect(x, y + 44, SB_W, 8, 4, COL[tema]["track"])
    return t


def bg_fap(tema, chip):
    t = Tela(W, H)
    header(t, tema, "Filtro antiparticolato", chip)
    panels(t, tema)
    for i, (lab, key, unit) in enumerate((("Scarico", "exhaust", "°C"), ("Aria", "air", "g/s"), ("Ambiente", "ambient", "hPa"))):
        bar_row_bg(t, tema, i, lab, key, unit)
        t.text(BX + BW, ROWS[i], unit, 20, WHITE, a=230, anc="rs")
    gauge_bg(t, tema, "dp", (0, 20, 40, 60, 80, 100), lambda v: str(int(v)))
    unit_after(t, tema, CEN_RIGHT, CEN_BASE, "hPa", 24)
    t.text(GCX, GCY + 56, "Pressione differenziale", 20, COL[tema]["dim"], anc="ms")
    x, w = PANELS[2]
    t.text(x + w / 2, 120, "Rigenerazione", 22, COL[tema]["dim"], anc="ms")
    t.text(x + 30, 340, "scarico", 19, COL[tema]["dim"])
    unit_after(t, tema, x + w - 40, 340, "°C", 19)
    t.text(x + 30, 372, "max", 19, COL[tema]["amber"])
    unit_after(t, tema, x + w - 40, 372, "°C", 19)
    return t


def bg_benzina(tema, chip):
    t = Tela(W, H)
    header(t, tema, "Benzina", chip)
    panels(t, tema)
    for i, (lab, key, unit) in enumerate((("Aria aspirata", "intake", "°C"), ("Pressione olio", "oilp", "bar"), ("Batteria", "volts", "V"))):
        bar_row_bg(t, tema, i, lab, key, unit)
        t.text(BX + BW, ROWS[i], unit, 20, WHITE, a=230, anc="rs")
    gauge_bg(t, tema, "lam", (700, 850, 1000, 1150, 1300), lambda v: f"{v / 1000:.2f}")
    t.text(GCX, GCY + 56, "Lambda", 22, COL[tema]["dim"], anc="ms")
    x = PANELS[2][0] + 26
    for y, unit, lab in ((BLK_Y[0], "°", "Anticipo"), (BLK_Y[1], "%", "Carico")):
        unit_after(t, tema, BLK_X, y, unit, 22)
        t.text(x, y + 30, lab, 21, COL[tema]["dim"])
    t.rrect(x, BLK_Y[1] + 44, SB_W, 8, 4, COL[tema]["track"])
    return t


# backgrounds by engine: _d diesel (also when the fuel is not known yet), _b petrol; page 3 is the particulate filter
# on a diesel and the petrol page on a petrol engine
CHIP = dict(d="motore diesel", b="motore a benzina")
SFONDI = dict(motore_d=(bg_motore, "d"), motore_b=(bg_motore, "b"), turbo_d=(bg_turbo, "d"), turbo_b=(bg_turbo, "b"),
              fap_d=(bg_fap, "d"), benzina_b=(bg_benzina, "b"))


# ---- the pieces of each page ---------------------------------------------------------------------------------------
STATI = [(110, "Motore"), (111, "Turbo"), (112, "Filtro antiparticolato")]


def definisci():
    for k in range(NSEG):
        nuovo_set(f"seg{k}", seg_box(k), SEG_FRAMES, draw_seg(k))
    nuovo_set("pk", pk_union_box(), ("off",) + tuple(f"k{k}" for k in range(NSEG)), draw_pk_uno, per_tema=False)
    for nome, sz, bold, ck in (("d28", 28, False, None), ("d58", 60, False, None), ("d42", 42, False, None),
                               ("d20", 20, False, "amber"), ("d20w", 20, False, None)):
        cw, asc = digit_set(nome, sz, bold, ck)
        SETS[nome]["asc"] = asc
        if nome in PUNTO_STRETTO:
            SETS[nome + "p"]["asc"] = asc
    bar_set()
    small_bar_set()
    ring_set()
    card_sets()
    x2, w2 = PANELS[2]
    for stato in (110, 111, 112):
        for i in range(3):
            number_comps(stato, f"r{stato}_{i}_", "d28", VAL_RIGHT, ROWS[i], 4, 1 if (stato, i) == (110, 2) else 0)
            comp(stato, f"bar{stato}_{i}", "bar", BX, ROWS[i] + 16)
        for k in range(NSEG):
            comp(stato, f"seg{stato}_{k}", f"seg{k}")
        if stato == 110:
            number_comps(stato, f"c{stato}_", "d42", c110_right(), C110_BASE, 3)
        else:
            number_comps(stato, f"c{stato}_", "d58", CEN_RIGHT, CEN_BASE, 5, 2 if stato == 111 else 0)
    comp(110, "ring", "ring")
    comp(110, "cardicon", "cardicon")
    comp(110, "cardword", "cardword")
    comp(110, "dot0", "dot", x2 + 22, 316)
    comp(110, "dot1", "dot", x2 + 22, 352)
    comp(111, "pk", "pk")
    number_comps(111, "max_", "d20", GCX + 52, 396, 4, 2)
    for j in range(2):
        number_comps(111, f"blk{j}_", "d42", BLK_X, BLK_Y[j], 3)
        comp(111, f"sbar{j}", "sbar", x2 + 26, BLK_Y[j] + 44)
    comp(112, "regicon", "regicon")
    comp(112, "regword", "regword")
    number_comps(112, "egt_", "d20w", x2 + w2 - 40, 340, 3)
    number_comps(112, "egtmax_", "d20", x2 + w2 - 40, 372, 3)
    # petrol page = state 112 with the petrol background: the right column shows two blocks instead of the card
    for j in range(2):
        number_comps(112, f"pblk{j}_", "d42", BLK_X, BLK_Y[j], 3)
    comp(112, "psbar", "sbar", x2 + 26, BLK_Y[1] + 44)


# ---- rendering ---------------------------------------------------------------------------------------------------------
def leggero(im):
    a = np.asarray(im, np.uint8).copy()
    al = a[..., 3].astype(np.int32)
    q = (al * 15 + 127) // 255 * 255 // 15
    a[..., 3] = q.astype(np.uint8)
    a[q == 0] = 0
    return Image.fromarray(a, "RGBA")


def compatta(png):
    import oxipng
    out = oxipng.optimize_from_memory(png, level=6, deflate=oxipng.Deflaters.libdeflater(12), strip=oxipng.StripChunks.safe(),
                                      color_type_reduction=False, bit_depth_reduction=False, palette_reduction=False,
                                      grayscale_reduction=False)
    return out if len(out) < len(png) else png


def _png(im):
    b = io.BytesIO()
    im.save(b, "PNG", optimize=True)
    return b.getvalue()


_FATTO = False


def definisci_una_volta():
    global _FATTO
    if not _FATTO:
        definisci()
        _FATTO = True


def lavoro_set(arg):
    nome, tema = arg
    definisci_una_volta()
    st = SETS[nome]
    x, y, w, h = st["box"]
    out = []
    for fr in st["frames"]:
        t = Tela(w, h, x, y)
        st["draw"](tema, fr, t)
        out.append(compatta(_png(leggero(t.done()))))
    return nome, tema, out


def lavoro_sfondo(arg):
    tipo, tema = arg
    fn, fuel = SFONDI[tipo]
    t = fn(tema, CHIP[fuel])
    t.text(1136, 418, "© DeathWalkeR", 12, WHITE, a=36, anc="rs")
    return f"bg_{tipo}_{tema}.png", png_leggero.codifica(t.done(), soglia=128)


def icona():
    """entry of the MINI Connected list, 63 x 54, from the MINI Sport Plus engine icon (with the MINI logo)"""
    src = Image.open(os.path.join(QUI, "..", "MiniSportPlus", "icone", "motore.png")).convert("RGBA")
    src.thumbnail((63 * 4, 54 * 4), Image.LANCZOS)
    big = Image.new("RGBA", (63 * 4, 54 * 4), (0, 0, 0, 0))
    big.alpha_composite(src, ((big.width - src.width) // 2, (big.height - src.height) // 2))
    return compatta(_png(leggero(big.resize((63, 54), Image.LANCZOS))))


# ---- the home tile: glyphs drawn by the plugin (alpha masks, RLE) --------------------------------------------------
TILE_W, TILE_H = 320, 222
TILE_CENTRE = (640.22 - 480, 239.08 - 136)       # centre of the ring of the MINI home inside the 320x222 picture
GLIFI_TESTI = ["0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ".", "-"]
GLIFI_UNITA = ["°C", "V", "hPa", "bar", "g/s", "%"]
# icons of the tile (set of 11/12/2026, strokes made even): file in icone_tile/; box 44 x 26 px
ICONE_TILE = os.path.join(QUI, "icone_tile")
GLIFI_ICONE = ["olio", "acqua", "scarico", "batteria", "fap", "rail", "aria", "gas"]
# approved 11/12/2026 (preview "C" + arc "A"): digits MINI regular 34 px (27 when the value does not fit in 86 px),
# units regular 22 px (17 with the small digits), segmented arc of the warm-up on top (15 segments).
# 12/12: the whole drawing 17 px lower than 0.1.2 (measured on the emulator: drawing centred at screen y 222.5, ring
# centre at 239.5); arc centre 103 -> 120
TILE_CIFRE, TILE_CIFRE_P, TILE_UNITA, TILE_UNITA_P = 34, 27, 22, 17     # units 22 px (19 in 0.1.2: too small at the side), 12/12
ARCO = dict(cx=160, cy=120, r=88, a0=212, a1=328, n=15, w=6, gap=1.6)


def maschera_testo(t, sz, bold, avanzamento=False):
    """mask of a text, 1 px of margin all round; avanzamento: the box is the advance of the text (digits: the
    numbers are put together at the font's own spacing, side bearings kept), else the ink box"""
    f = F(sz, bold)
    l, tp, r, b = f.getbbox(t, anchor="ls")
    if avanzamento:
        l, r = 0, int(math.ceil(f.getlength(t)))
    im = Image.new("L", (r - l + 2 * S, b - tp + 2 * S), 0)
    ImageDraw.Draw(im).text((-l + S, -tp + S), t, font=f, fill=255, anchor="ls")
    small = im.resize((max(1, round(im.width / S)), max(1, round(im.height / S))), Image.LANCZOS)
    return small, round(-tp / S) - 1          # mask, pixels from its top to the baseline


def maschera_icona(file, h):
    m = Image.open(os.path.join(ICONE, file)).convert("L")
    k = h / m.height
    return m.resize((max(1, round(m.width * k)), h), Image.LANCZOS)


def maschera_icona_tile(nome, bw=44, bh=26):
    """icon of the tile: inside a box bw x bh, aspect kept"""
    m = Image.open(os.path.join(ICONE_TILE, nome + ".png")).convert("L")
    k = min(bh / m.height, bw / m.width)
    return m.resize((max(1, round(m.width * k)), max(1, round(m.height * k))), Image.LANCZOS)


def maschere_arco():
    """the 15 segments of the warm-up arc, each with its top left corner in the tile"""
    A = ARCO
    out = []
    passo = (A["a1"] - A["a0"]) / A["n"]
    for k in range(A["n"]):
        im = Image.new("L", (TILE_W * S, TILE_H * S), 0)
        box = ((A["cx"] - A["r"]) * S, (A["cy"] - A["r"]) * S, (A["cx"] + A["r"]) * S, (A["cy"] + A["r"]) * S)
        ImageDraw.Draw(im).arc(box, A["a0"] + k * passo + A["gap"], A["a0"] + (k + 1) * passo - A["gap"], fill=255,
                               width=A["w"] * S)
        small = im.resize((TILE_W, TILE_H), Image.LANCZOS)
        x0, y0, x1, y1 = small.getbbox()
        out.append((small.crop((x0, y0, x1, y1)), x0, y0))
    return out


def maschera_dpf():
    """'DPF' badge: rounded box with the letters cut out (the tile background shows through)"""
    f = F(11, True)
    w = f.getlength("DPF") / S + 8
    im = Image.new("L", (int(math.ceil(w)) * S, 14 * S), 0)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((0, 0, im.width - 1, im.height - 1), radius=3 * S, fill=255)
    d.text((im.width / 2, 11 * S), "DPF", font=f, fill=0, anchor="ms")
    return im.resize((int(math.ceil(w)), 14), Image.LANCZOS)


def rle(a):
    """alpha 0..255 -> 4-bit levels, runs: byte = (count-1) << 4 | level, count 1..16"""
    lv = (a.astype(np.int32) * 15 + 127) // 255
    out, prev, n = [], None, 0
    for v in lv.flatten():
        if v == prev and n < 16:
            n += 1
        else:
            if prev is not None:
                out.append(((n - 1) << 4) | prev)
            prev, n = int(v), 1
    out.append(((n - 1) << 4) | prev)
    return out


def glifi_h():
    voci = []
    for sz, nome in ((TILE_CIFRE, "char"), (TILE_CIFRE_P, "char small")):
        for t in GLIFI_TESTI:
            msk, base = maschera_testo(t, sz, False, avanzamento=True)
            voci.append((f"{nome} {t}", msk, base))
    for sz, nome in ((TILE_UNITA, "unit"), (TILE_UNITA_P, "unit small")):
        for t in GLIFI_UNITA:
            msk, base = maschera_testo(t, sz, False)
            voci.append((f"{nome} {t}", msk, base))
    for nome in GLIFI_ICONE:
        msk = maschera_icona_tile(nome)
        voci.append((f"icon {nome}", msk, msk.height // 2))
    dpf = maschera_dpf()
    voci.append(("badge DPF", dpf, 7))
    arco = maschere_arco()
    for k, (msk, x, y) in enumerate(arco):
        voci.append((f"arc segment {k}", msk, 0))
    righe = ["// GENERATED by make.py - glyphs of the Engine Tile drawn by the plugin (alpha, 4-bit levels, runs).",
             "// Font: " + ("MINI (private build)" if os.environ.get("MSP_FONT_DIR") else "Inter (free)") + ".",
             "#ifndef EP_GLIFI_H", "#define EP_GLIFI_H",
             "struct Glifo { unsigned short w, h; short base; unsigned off; };"]
    dati, tab = [], []
    for nome, msk, base in voci:
        arr = np.asarray(msk, np.uint8)
        tab.append(f"    {{{msk.width}, {msk.height}, {base}, {len(dati)}}},   // {nome}")
        dati += rle(arr)
    nt, nu, ni = len(GLIFI_TESTI), len(GLIFI_UNITA), len(GLIFI_ICONE)
    righe.append(f"const unsigned kNumGlifi = {len(voci)};")
    righe.append("const Glifo kGlifi[] = {")
    righe += tab
    righe.append("};")
    righe.append(f"const unsigned char kGlifiDati[{len(dati)}] = {{")
    for i in range(0, len(dati), 24):
        righe.append("    " + ", ".join(str(v) for v in dati[i:i + 24]) + ",")
    righe.append("};")
    righe.append(f"enum {{ G_CHAR0 = 0, G_CHARP0 = {nt}, G_PUNTO = 10, G_MENO = 11, G_UNITA0 = {2 * nt}, "
                 f"G_UNITAP0 = {2 * nt + nu}, G_ICONA0 = {2 * nt + 2 * nu}, G_DPF = {2 * nt + 2 * nu + ni}, "
                 f"G_ARCO0 = {2 * nt + 2 * nu + ni + 1} }};")
    righe.append(f"const int kArcoN = {len(arco)};")
    righe.append("const short kArcoX[] = {" + ", ".join(str(x) for _, x, _ in arco) + "};")
    righe.append("const short kArcoY[] = {" + ", ".join(str(y) for _, _, y in arco) + "};")
    righe.append("#endif")
    return "\n".join(righe) + "\n", len(dati)


# ---- XML, manifest, texts, widget, header ----------------------------------------------------------------------------
VOCI_MENU = ["Motore", "Turbo", "Filtro antiparticolato", "Engine Tile: cosa mostrare"]
SPUNTE = ["Olio", "Acqua", "Scarico", "Batteria", None, "Filtro antiparticolato", "Rail", "Aria", "Gas"]   # 4 (engine state): removed 11/12, the arc shows it
MOD_SFONDO = {110: 71, 111: 72, 112: 73}
COMP_SFONDO = {110: 301, 111: 302, 112: 303}


MAX_COMP_STATO = 60    # the HMI creates at most 60 components per state (background included) and drops the rest silently


def numera():
    for stato in COMP_SFONDO:
        n = 1 + sum(1 for c in COMP if c[0] == stato)
        if n > MAX_COMP_STATO:
            sys.exit(f"state {stato}: {n} components, the HMI shows only the first {MAX_COMP_STATO}")
    return [dict(stato=st, nome=n, set=sn, x=x, y=y, w=SETS[sn]["box"][2], h=SETS[sn]["box"][3],
                 modello=2001 + i, comp=1001 + i) for i, (st, n, sn, x, y) in enumerate(COMP)]


def immagine(p, ind, cid, modello, x, y, w, h):
    p(f'{ind}<image id="{cid}" model="{modello}">')
    p(f"{ind}  <properties>")
    for k, v in [(2, "false"), (3, "true"), (9, w), (10, h), (20, x), (21, y)]:
        p(f'{ind}    <property id="{k}" value="{v}"/>')
    p(f"{ind}  </properties>")
    p(f"{ind}</image>")


def xml(comp_):
    a = []
    p = a.append
    p('<?xml version="1.0" encoding="UTF-8"?>')
    p("<pluginApps>")
    p(f'  <pluginApp applicationType="Custom" applicationWeight="200" entryButtonFocusID="{FOCUS}" insertStateID="50" text="MINI Engine Plus">')
    p(f"    <comment>MINI Engine Plus {VERSIONE} (nbt-evo-apps): engine values from the head unit (CDS) and from the dme-most reader file - read only, no request to the engine computer from this plugin</comment>")
    p('    <entryButton action="5" id="1" model="3" imageModel="4">')
    p("      <properties/>")
    p("    </entryButton>")
    p("    <actions>")
    p('      <hmiAction id="5" target="100"/>')
    for i in range(4):
        p(f'      <hmiAction id="{6 + i}" target="{110 + i}"/>')
    for i in range(4):
        p(f'      <raAction id="{20 + i}"/>')
    p(f'      <raAction id="{PAD_AZIONE}"/>')
    for i in range(len(SPUNTE)):
        if SPUNTE[i] is None:
            continue
        p(f'      <raAction id="{30 + i}"/>')
    p("    </actions>")
    p("    <models>")
    p('      <textIdModel id="3" textId="1">')
    p("        <synonyms/>")
    p("      </textIdModel>")
    p(f'      <imageIdModel id="4" imageId="{ID_ICONA}"/>')
    for i in range(4):
        p(f'      <raDataModel id="{11 + i}"/>')
    p(f'      <raListModel id="{PAD_MODELLO}" modelType="CustomMapping">')
    p("        <columns>")
    p('          <column key="EPTile_Graphic" targetType="Asset"/>')
    p('          <column key="EPTile2_Graphic" targetType="Asset"/>')
    p('          <column key="EPLine1_Text" targetType="String" defaultValue="255"/>')
    p('          <column key="EPLine2_Text" targetType="String" defaultValue="255"/>')
    p("        </columns>")
    p("      </raListModel>")
    p(f'      <textIdModel id="{PAD_MODELLO_NOME}" textId="2">')
    p("        <synonyms/>")
    p("      </textIdModel>")
    p(f'      <imageIdModel id="{PAD_MODELLO_ICONA}" imageId="{ID_ANTEPRIMA}"/>')
    p('      <textIdModel id="15" textId="3">')
    p("        <synonyms/>")
    p("      </textIdModel>")
    for i in range(len(SPUNTE)):
        if SPUNTE[i] is None:
            continue
        p(f'      <raBoolModel id="{51 + i}"/>')
        p(f'      <textIdModel id="{61 + i}" textId="{10 + i}">')
        p("        <synonyms/>")
        p("      </textIdModel>")
    for m in MOD_SFONDO.values():
        p(f'      <raImageModel id="{m}"/>')
    for c in comp_:
        p(f'      <raImageModel id="{c["modello"]}"/>')
    p("    </models>")
    p("    <events/>")
    p("    <hmiStates>")
    i_ = "          "
    p('      <hmiState id="100" text="MINI Engine Plus" textModel="3">')
    p("        <components>")
    for i in range(4):
        p(f'          <button action="{6 + i}" selectAction="{20 + i}" id="{200 + i}" model="{11 + i}" text=""/>')
    p("        </components>")
    p("      </hmiState>")
    for stato, titolo in STATI:
        p(f'      <hmiState id="{stato}" parentId="100" text="{titolo}" textModel="3">')
        p("        <properties>")
        p('          <property id="24" value="3"/>')
        p("        </properties>")
        p("        <components>")
        immagine(p, i_, COMP_SFONDO[stato], MOD_SFONDO[stato], 0, 0, W, H)
        for c in comp_:
            if c["stato"] == stato:
                immagine(p, i_, c["comp"], c["modello"], c["x"], c["y"], c["w"], c["h"])
        p("        </components>")
        p("      </hmiState>")
    p('      <hmiState id="113" parentId="100" text="Engine Tile" textModel="15">')
    p("        <components>")
    for i in range(len(SPUNTE)):
        if SPUNTE[i] is None:
            continue
        p(f'          <checkbox action="{30 + i}" id="{230 + i}" model="{51 + i}" text="" textModel="{61 + i}"/>')
    p("        </components>")
    p("      </hmiState>")
    p("    </hmiStates>")
    p("    <hmiViews>")
    p(f'      <pad id="{PAD_ID}" action="{PAD_AZIONE}" model="{PAD_MODELLO}" textModel="{PAD_MODELLO_NOME}" iconModel="{PAD_MODELLO_ICONA}" '
      f'widgetName="{WIDGET}" applicationType="OnlineServices">')
    p("        <properties>")
    p(f'          <property id="55" value="{PAD_UUID}"/>')
    p("        </properties>")
    p("      </pad>")
    p("    </hmiViews>")
    p("  </pluginApp>")
    p("</pluginApps>")
    return "\n".join(a) + "\n"


def manifest():
    return f"""<?xml version="1.0" encoding="utf-8"?>
<plugin>
\t<name>{NOME}</name>
\t<type>App</type>
\t<file>{{pluginDir}}/{NOME}</file>
\t<config>
\t\t<autoStart>yes</autoStart>
\t\t<dependencies>
\t\t\t<pluginAppConnector>
\t\t\t\t<type>Etch</type>
\t\t\t\t<id>{CONNETTORE}</id>
\t\t\t\t<asyncCallbacks>no</asyncCallbacks>
\t\t\t</pluginAppConnector>
\t\t</dependencies>
\t\t<parameters>
\t\t\t<DescFile>{{pluginDir}}/{NOME}.xml</DescFile>
\t\t\t<TextDBFile>{{pluginDir}}/{NOME}_ALL_Texts.zip</TextDBFile>
\t\t\t<ImageDBFile>{{pluginDir}}/{NOME}_ALL_Images.zip</ImageDBFile>
\t\t\t<WidgetDBFile>{{pluginDir}}/{NOME}_ALL_Widgets.zip</WidgetDBFile>
\t\t</parameters>
\t</config>
</plugin>
"""


def testi_zip():
    nomi = {"de": "Deutsch", "en-UK": "English (UK)", "en-US": "English (US)", "es-ES": "Español", "es-US": "Español (US)",
            "fr-CA": "Français (CA)", "fr-FR": "Français", "it": "Italiano", "pt": "Português", "ru": "Русский"}
    righe = "1=MINI Engine Plus\n2=Engine Tile\n3=Engine Tile: fino a 4 valori\n" + \
            "".join(f"{10 + i}={t}\n" for i, t in enumerate(SPUNTE) if t is not None)
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_STORED) as z:
        for lingua, nome_lingua in nomi.items():
            z.writestr(f"{lingua}.txt", (f"100000={nome_lingua}\n" + righe).encode("utf-8"))
    return b.getvalue()


def widget_zip():
    """the widget of Sport Tile (MINI Sport Plus 0.9.13, picture 1:1 on the ring) with names of its own: one picture
    column drawn by the plugin (EPTile_Graphic), the second one left empty"""
    z = zipfile.ZipFile(WIDGET_MSP)
    nomi = z.namelist()
    if nomi != ["LT_Table_MSP_ID6L_CDr_Pad_SportTile.ptw"]:
        sys.exit(f"{WIDGET_MSP}: unexpected content {nomi}")
    t = z.read(nomi[0]).decode("utf-8")
    for vecchio, nuovo in (("LT_Table_MSP_ID6L_CDr_Pad_SportTile", WIDGET), ("MSPDial_Graphic", "EPTile_Graphic"),
                           ("MSPRevs_Graphic", "EPTile2_Graphic"), ("MSPLine1_Text", "EPLine1_Text"),
                           ("MSPLine2_Text", "EPLine2_Text")):
        if vecchio not in t:
            sys.exit(f"widget: {vecchio} not found")
        t = t.replace(vecchio, nuovo)
    if "MSP" in t:
        sys.exit("widget: a name of MINI Sport Plus is still in it")
    # side position of the picture (pad not focused, scaled 0.75). The stock pad (Weather widget of Meteo Tile) has
    # x -9 focused and -1 at the side; the Sport Tile widget moved the focused x to 2.0033 (+11.0033) and kept -1 at the
    # side, so at the side the picture is 11.0033 x 0.889 = 9.8 px left of where the stock relation puts it (emulator
    # 0.1.3, 12/12: the drawing 9.5-10.5 px left of MINI CONNECTED on both sides, centred at the centre). Side x =
    # -1 + 11.0033 x 0.75 = 7.2525. The vertical position is left as it is.
    i = t.index("staticLayout")
    testa, coda = t[:i], t[i:]
    if coda.count("Float: -1\n") != 2:
        sys.exit("widget: side x position not found as expected")
    t = testa + coda.replace("Float: -1\n", "Float: 7.2525\n")
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_DEFLATED) as zo:
        zi = zipfile.ZipInfo(f"{WIDGET}.ptw", date_time=(2026, 12, 11, 18, 0, 0))
        zi.compress_type = zipfile.ZIP_DEFLATED
        zo.writestr(zi, t.encode("utf-8"))
    return b.getvalue()


def cname(x):
    return "".join(ch if ch.isalnum() else "_" for ch in x).upper()


def header_h(comp_):
    h = []
    p = h.append
    p("// GENERATED by make.py - do not edit: change the generator and run it again.")
    p("#ifndef ENGINEPLUS_LAYOUT_H")
    p("#define ENGINEPLUS_LAYOUT_H")
    p(f'#define EP_VERSIONE "{VERSIONE}"')
    p("struct Pezzo { u32 modello; u32 comp; int x; int y; int w; int h; };")
    for st, m in MOD_SFONDO.items():
        p(f"const u32 kModSfondo{st} = {m};")
    p(f"const u32 kNumPezzi = {len(comp_)};")
    p("const Pezzo kPezzi[] = {")
    for c in comp_:
        p(f'    {{{c["modello"]}, {c["comp"]}, {c["x"]}, {c["y"]}, {c["w"]}, {c["h"]}}},   // {c["nome"]} (state {c["stato"]}, {c["set"]})')
    p("};")
    p("enum {")
    for i, c in enumerate(comp_):
        p(f'    P_{cname(c["nome"])} = {i},')
    p("};")
    p("// picture ids: ID_<SET>[theme 0 = MID, 1 = SPORT][frame]")
    for nome, st in SETS.items():
        p(f"const u32 ID_{cname(nome)}[2][{len(st['frames'])}] = {{   // {', '.join(st['frames'])}")
        for t in range(2):
            p("    {" + ", ".join(str(v) for v in st["ids"][t]) + "},")
        p("};")
    p("const u32 ID_SEG[%d][2][%d] = {" % (NSEG, len(SEG_FRAMES)))
    for k in range(NSEG):
        ids = SETS[f"seg{k}"]["ids"]
        p("    {{" + ", ".join(map(str, ids[0])) + "}, {" + ", ".join(map(str, ids[1])) + "}},")
    p("};")
    p("enum { SEG_OFF = 0, SEG_COLD, SEG_OK, SEG_OUT, SEG_AMBER, SEG_ACCENT };")
    p(f"const int kNSeg = {NSEG}, kBarPassi = {B_STEPS}, kSBarPassi = {SB_STEPS};")
    p("// scales and zones (NOT sourced by BMW; see make.py): lo, hi, cold-below (-9999 none), red-from (-9999 none)")
    for key, (lo, hi, cold, red) in LIM.items():
        p(f"const int kLim_{key}[4] = {{{lo}, {hi}, {-9999 if cold is None else cold}, {-9999 if red is None else red}}};")
    p(f"const int kProntoOlio = {PRONTO_OLIO}, kProntoAcqua = {PRONTO_ACQUA};")
    p(f"const u32 kIdIcona = {ID_ICONA}, kIdPrimo = {ID_PRIMO}, kIdUltimo = {ID_ULTIMO}, kIdVuoto = {ID_VUOTO};")
    p(f"const u32 kPadModello = {PAD_MODELLO};")
    p(f"const int kTileW = {TILE_W}, kTileH = {TILE_H};")
    p(f"const int kTileCx = {int(round(TILE_CENTRE[0]))}, kTileCy = {int(round(TILE_CENTRE[1]))};")
    p("#endif")
    return "\n".join(h) + "\n"


ID_ANTEPRIMA = ID_ULTIMO = ID_VUOTO = 0


def main():
    global ID_ANTEPRIMA, ID_ULTIMO, ID_VUOTO
    definisci_una_volta()
    os.makedirs(OUT, exist_ok=True)
    lavori = [(n, t) for n, st in SETS.items() for t in (TEMI if st["per_tema"] else ("mid",))]
    with Pool() as pool:
        ris = pool.map(lavoro_set, lavori)
        sfondi = pool.map(lavoro_sfondo, [(k, t) for k in SFONDI for t in TEMI])
    png = {(n, t): fr for n, t, fr in ris}
    prossimo, pezzi, gia = ID_PRIMO, [], {}
    for nome, st in SETS.items():
        st["ids"] = [[0] * len(st["frames"]), [0] * len(st["frames"])]
        for ti, tema in enumerate(TEMI):
            if not st["per_tema"] and ti == 1:
                st["ids"][1] = list(st["ids"][0])
                continue
            for f, dati in enumerate(png[(nome, tema)]):
                if dati in gia:
                    st["ids"][ti][f] = gia[dati]
                    continue
                gia[dati] = prossimo
                st["ids"][ti][f] = prossimo
                pezzi.append(dati)
                prossimo += 1
    ID_ULTIMO = prossimo - 1
    vuoto = _png(Image.new("RGBA", (4, 4), (0, 0, 0, 0)))
    ID_VUOTO = prossimo
    ID_ANTEPRIMA = prossimo + 1
    ant = open(ANTEPRIMA[0], "rb").read()
    if hashlib.sha256(ant).hexdigest() != ANTEPRIMA[1]:
        sys.exit(f"{ANTEPRIMA[0]}: not the Engine Tile preview delivered on 01/12 (sha256 differs)")
    ic = icona()
    tutte = pezzi + [vuoto, ant, ic]
    zb = io.BytesIO()
    with zipfile.ZipFile(zb, "w", zipfile.ZIP_STORED) as z:
        for k, d in enumerate(pezzi):
            z.writestr(f"{ID_PRIMO + k}.png", d)
        z.writestr(f"{ID_VUOTO}.png", vuoto)
        z.writestr(f"{ID_ANTEPRIMA}.png", ant)
        z.writestr(f"{ID_ICONA}.png", ic)               # last: it shows only when the HMI loaded the whole zip
    zlen = len(zb.getvalue())
    grande = max(len(d) for d in pezzi + [ic])
    err = []
    if len(tutte) > ZIP_MAX_IMMAGINI:
        err.append(f"{len(tutte)} pictures (at most {ZIP_MAX_IMMAGINI})")
    if zlen > ZIP_MAX_BYTE:
        err.append(f"zip of {zlen} bytes (at most {ZIP_MAX_BYTE})")
    if grande > IMMAGINE_MAX_BYTE:
        err.append(f"a picture of {grande} bytes (at most {IMMAGINE_MAX_BYTE})")
    if any(d[24] != 8 or d[25] != 6 for d in pezzi + [ic, vuoto]):
        err.append("a picture is not an 8-bit RGBA PNG")
    if ID_ICONA >= ID_PRIMO + 999 or ID_ANTEPRIMA >= ID_ICONA + 999:
        err.append("ids outside 71000-71999")
    print(f"zip: {len(tutte)} pictures, {zlen} bytes, largest {grande} bytes; ids {ID_PRIMO}..{ID_ULTIMO}, empty {ID_VUOTO}, "
          f"preview {ID_ANTEPRIMA}, icon {ID_ICONA}")
    if err:
        sys.exit("NOT BUILT: " + "; ".join(err))
    with open(os.path.join(OUT, f"{NOME}_ALL_Images.zip"), "wb") as f:
        f.write(zb.getvalue())
    with open(os.path.join(OUT, f"{NOME}_ALL_Texts.zip"), "wb") as f:
        f.write(testi_zip())
    with open(os.path.join(OUT, f"{NOME}_ALL_Widgets.zip"), "wb") as f:
        f.write(widget_zip())
    for nome, dati in sfondi:
        with open(os.path.join(OUT, nome), "wb") as f:
            f.write(dati)
    c = numera()
    with open(os.path.join(OUT, f"{NOME}.xml"), "w", encoding="utf-8") as f:
        f.write(xml(c))
    with open(os.path.join(OUT, f"{NOME}.manifest"), "w", encoding="utf-8") as f:
        f.write(manifest())
    with open(HEADER, "w", encoding="utf-8") as f:
        f.write(header_h(c))
    gh, nb = glifi_h()
    with open(GLIFI, "w", encoding="utf-8") as f:
        f.write(gh)
    print(f"ok: {len(c)} components, backgrounds {', '.join(n for n, _ in sfondi)} (largest {max(len(d) for _, d in sfondi) // 1024} KB), "
          f"tile glyphs {nb} bytes")


if __name__ == "__main__":
    main()
