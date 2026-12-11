#!/usr/bin/env python3
"""
The pictures of the home tile "Sport Tile" (MINI style: white on the page, as the stock tiles): 0.9.13: 320x222,
drawn 1:1 for the MINI home and centred on the centre of its ring (see ORIGINE). 0.9.1: ready-made frames chosen by number (the plugin never
draws): LIVELLI boost levels of 0.1 bar from -0.5 to 1.5, plus "no data", for each of the STATI_CAMBIO shift states. Font: the MINI font of the head unit in the
owner's private build (MSP_FONT_DIR), else Inter (free).
"""
import math
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

S = 3
TW, TH = 320, 222          # 0.9.13: the size the home shows the picture at (it was 360x250, shrunk by the home)
FD = "/usr/share/fonts/opentype/inter/"
BIANCO = (255, 255, 255)
AMBRA = (255, 184, 44)
ROSSO = (255, 60, 50)
VERDE = (110, 226, 130)
AZZ = (120, 196, 255)
BMW_BLU = (56, 160, 255)
STATI = dict(freddo=AZZ, tiepido=(255, 206, 80), pronto=VERDE, caldo=ROSSO)


# 0.9.13: the MINI fonts of the head unit (MINI_TA_RG / MINI_TA_HD, /opt/hmi/data/ro/mini/font/) when the folder in
# the environment variable MSP_FONT_DIR has them: owner's private build only, the fonts are BMW's and never go in this
# repository. Without them: Inter, as before.
import os
_FM = os.environ.get("MSP_FONT_DIR", "")


def F(sz, peso="Medium", disp=True):
    if _FM and os.path.isfile(os.path.join(_FM, "MINI_TA_RG.ttf")):
        f = "MINI_TA_HD.ttf" if peso in ("SemiBold", "Bold") else "MINI_TA_RG.ttf"
        return ImageFont.truetype(os.path.join(_FM, f), int(round(sz * S)))
    return ImageFont.truetype(f"{FD}{'InterDisplay' if disp else 'Inter'}-{peso}.otf", int(round(sz * S)))


def s(v):
    return int(round(v * S))


class Tela:
    """a transparent picture drawn at S times the size"""

    def __init__(self, w=TW, h=TH):
        self.w, self.h = w, h
        self.im = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.im, "RGBA")

    def testo(self, x, y, t, sz, col=BIANCO, peso="Medium", anc="mm", disp=True, a=255):
        self.d.text((s(x), s(y)), t, font=F(sz, peso, disp), fill=col + (a,), anchor=anc)

    def centrato(self, x, y, pezzi, col=BIANCO):
        """pieces [(text, size, weight, alpha, gap after)] on one baseline, the INK of the whole line centred on
        (x, y) on both axes (0.9.13: not the advance or the font box: what is drawn)"""
        f = [F(sz, peso, False) for _, sz, peso, _, _ in pezzi]
        larghi = [self.d.textlength(tx, font=fn) for (tx, *_), fn in zip(pezzi, f)]
        x0, i0, i1, top, bot = 0.0, None, None, None, None
        pos = []
        for (tx, sz, peso, a, gap), fn, w in zip(pezzi, f, larghi):
            l, tp, r, bt = fn.getbbox(tx, anchor="ls")
            i0 = x0 + l if i0 is None else min(i0, x0 + l)
            i1 = x0 + r if i1 is None else max(i1, x0 + r)
            top = tp if top is None else min(top, tp)
            bot = bt if bot is None else max(bot, bt)
            pos.append(x0)
            x0 += w + s(gap)
        dx = s(x) - (i0 + i1) / 2
        dy = s(y) - (top + bot) / 2
        for (tx, sz, peso, a, gap), fn, px in zip(pezzi, f, pos):
            self.d.text((px + dx, dy), tx, font=fn, fill=col + (a,), anchor="ls")

    def larg(self, t, sz, peso="Medium", disp=True):
        return self.d.textlength(t, font=F(sz, peso, disp)) / S

    def arco(self, cx, cy, r, sp, a0, a1, col, a=255, tondo=True):
        if a1 <= a0:
            return
        self.d.arc([s(cx - r), s(cy - r), s(cx + r), s(cy + r)], a0, a1, fill=col + (a,), width=s(sp))
        if tondo:
            for an in (a0, a1):
                x = cx + (r - sp / 2) * math.cos(math.radians(an))
                y = cy + (r - sp / 2) * math.sin(math.radians(an))
                self.d.ellipse([s(x - sp / 2), s(y - sp / 2), s(x + sp / 2), s(y + sp / 2)], fill=col + (a,))

    def cerchio(self, cx, cy, r, fill=None, outline=None, width=1.0):
        self.d.ellipse([s(cx - r), s(cy - r), s(cx + r), s(cy + r)], fill=fill, outline=outline, width=s(width))

    def linea(self, pts, col, sp, a=255):
        self.d.line([(s(x), s(y)) for x, y in pts], fill=col + (a,), width=s(sp), joint="curve")

    def fine(self, ombra=True, scala=1.0):
        im = self.im.resize((int(round(self.w * scala)), int(round(self.h * scala))), Image.LANCZOS)
        if not ombra:
            return im
        # the light neutral shadow the stock tiles have: it keeps white readable on the pale blue page
        al = im.split()[3].filter(ImageFilter.GaussianBlur(2.2 * scala))
        om = Image.new("RGBA", im.size, (10, 14, 18, 0))
        om.putalpha(al.point(lambda v: int(v * 0.45)))
        base = Image.new("RGBA", im.size, (0, 0, 0, 0))
        base.alpha_composite(om, (0, 1))
        base.alpha_composite(im)
        return base


LIVELLI = 41              # relative boost -0.5 .. 1.5 bar in steps of 0.05: one segment of the scale at a time (0.9.8)
PALLINI = 8               # 0.9.13 (owner, 10/12): the rev row is 8 round dots (it was 8 slanted cells)
PASSI_GIRI = 2 * PALLINI  # each dot lights in two steps (half, full): it fades in, it never fills from one side
STATI_CAMBIO = PASSI_GIRI + 2  # 0 = all off, 1..16 = dots lit, 17 = shift up now (all red; the plugin blinks it with 0)
# full scales of the dial (bar, step of one level): the plugin picks the smallest one that holds the highest boost it
# has measured. 1.5 bar is not enough: a stock 2.0 diesel is logged at 1.55-1.65 bar, tuned stock turbos reach 1.8,
# a pushed S63 about 2.1 (web data of 1 Dec 2026, forums and tuners: an order of magnitude, not BMW figures)
SCALE = [(1.5, 0.05), (2.0, 0.0625), (2.5, 0.0625), (3.0, 0.0625)]
LIVELLI_SCALA = [int(round((hi + 0.5) / passo)) + 1 for hi, passo in SCALE]     # 41, 41, 49, 57
PRIMO_SCALA = [sum(n + 1 for n in LIVELLI_SCALA[:i]) for i in range(len(SCALE))]  # first dial picture of each scale
PER_STATO = sum(n + 1 for n in LIVELLI_SCALA)   # dial pictures: for each scale, 0 = no data from the reader, 1 + level

# ---- where the picture lies on the screen (measured in the emulator: jobs 7029 of 09/12 and 7051 of 10/12) ----------
# The MINI home draws the focused pad picture with its top left corner at x = 478.22 + 0.88854 * wx and
# y = 211.541 - 0.88854 * wy (wx, wy: units of the widget; the y of the widget grows UPWARDS). Checked on three points:
# 7029 focused wy 63 -> 155.56 (measured 156), 7051 focused wy 40.4934 -> 175.561 (GL recording), 7051 side wy 104.25
# with height 187.5 -> 174.444 (GL recording 174.44). 0.9.12 used y = 100.02 + 0.88854 * wy (wrong sign): the dial
# came out 39.2 px too low (7051, K2). Ring of the home, inner edge: centre (640.225, 239.186) (7051, K2).
# The widget puts the focused 360x250 picture at wx 2.0033, wy 85.0170: its top left corner lands on the whole pixel
# (480, 136) and the 320x222 picture is drawn 1:1, texel on pixel (GL_LINEAR, no blur from half pixels).
# So the centre of the ring is the texel (160.22, 103.08): the dial is drawn around that point, on both axes.
ORIGINE = (480, 136)
CENTRO_ANELLO = (640.22, 239.08)
WIDGET_POS = ((ORIGINE[0] - 478.22) / 0.88854, (211.541 - ORIGINE[1]) / 0.88854)


def misc(a, b, k):
    k = max(0.0, min(1.0, k))
    return tuple(int(round(a[i] + (b[i] - a[i]) * k)) for i in range(3))


SOGLIA_AMBRA, SOGLIA_PIENA, SOGLIA_ROSSO = 0.60, 0.83, 0.93   # shares of the full scale (NOT sourced: the owner decides)


def colore_boost(bar, hi=1.5):
    """white up to 60% of the full scale, then amber, red from 93%; pale blue below the ambient pressure"""
    if bar < 0:
        return AZZ
    q = bar / hi
    if q <= SOGLIA_AMBRA:
        return BIANCO
    if q <= SOGLIA_PIENA:
        return misc(BIANCO, AMBRA, (q - SOGLIA_AMBRA) / (SOGLIA_PIENA - SOGLIA_AMBRA))
    return misc(AMBRA, ROSSO, (q - SOGLIA_PIENA) / (SOGLIA_ROSSO - SOGLIA_PIENA))


def punto(cx, cy, r, an):
    a = math.radians(an)
    return cx + r * math.cos(a), cy + r * math.sin(a)


# 0.9.6 (1 Dec, 21:00): the HMI drops the WHOLE picture file over about 1 MB (emulator, S17: 999303 loaded, 1043045
# not). To keep the four scales under 950000 bytes the dial is a continuous arc (no gap between the segments), with
# no glow and no shadow, 16 colours and 5 alpha levels: about 2.7 KB a picture in place of 7.7.
SPAZIO, ALONE = -0.3, False    # gap between the segments of the scale (degrees, < 0 = they join); glow under the lit ones
COLORI_QUADRANTE, ALFA_QUADRANTE = 16, 5


def fotogramma(livello, stato, scala=1.0, ombra=True, parte="tutto", fondo=0):
    """one frame, 320x222, drawn 1:1 for the home (0.9.13): livello None = no data, else 0..LIVELLI_SCALA[fondo]-1;
    stato 0..STATI_CAMBIO-1. parte: "turbo" = the dial only, "giri" = the rev dots only (two pictures laid one over the
    other on the tile, each chosen on its own), "tutto" = both"""
    U = 0.84                               # size of the dial: its outer edge 100 px from the centre of the ring
    cx, cy = CENTRO_ANELLO[0] - ORIGINE[0], CENTRO_ANELLO[1] - ORIGINE[1]     # 160.22, 103.08: the centre of the ring
    R = 112 * U
    A0, A1 = 140, 400                      # 260 degrees, open at the bottom
    LO, (HI, PASSO) = -0.5, SCALE[fondo]
    N = LIVELLI_SCALA[fondo] - 1           # segments of the scale: one per level

    def ang(bar):
        return A0 + (A1 - A0) * (max(LO, min(HI, bar)) - LO) / (HI - LO)

    def segmento(d, i, fill, w=13 * U):
        a0 = A0 + (A1 - A0) * i / N + SPAZIO
        a1 = A0 + (A1 - A0) * (i + 1) / N - SPAZIO
        d.arc([s(cx - R), s(cy - R), s(cx + R), s(cy + R)], a0, a1, fill=fill, width=s(w))

    b = None if livello is None else round(LO + livello * PASSO, 4)
    t = Tela(TW, TH)
    if parte in ("tutto", "turbo"):
        accesi = []
        if b is not None:
            z, k = int(round(-LO / PASSO)), livello          # segments below 0 bar
            accesi = list(range(z, k)) if k > z else list(range(k, z))
        for i in range(N):
            if i in accesi:
                bar = LO + (i + 0.5) * (HI - LO) / N
                segmento(t.d, i, colore_boost(bar if b >= 0 else -1, HI) + (255,))
            else:
                segmento(t.d, i, BIANCO + (58,))
        # thin inner ring and the scale: long ticks with numbers every 0.5 bar, short ones every 0.1
        ri = R - 19 * U
        t.d.arc([s(cx - ri), s(cy - ri), s(cx + ri), s(cy + ri)], A0, A1, fill=BIANCO + (110,), width=s(2.0))
        for k in range(int(round((HI - LO) * 10)) + 1):
            bar = LO + k * 0.1
            lungo = k % 5 == 0
            r0, r1 = ri, R - (30 if lungo else 24) * U
            t.linea([punto(cx, cy, r0, ang(bar)), punto(cx, cy, r1, ang(bar))], BIANCO, 2.6 if lungo else 2.0, a=245 if lungo else 170)
            if lungo:
                x, y = punto(cx, cy, R - 43 * U, ang(bar))
                et = "0" if abs(bar) < 0.01 else f"{bar:.1f}".replace("0.", ".")
                t.testo(x, y, et, 15, peso="Medium", a=240, disp=False)
        # red zone outside the scale, pointer at the value
        rr = R + 5 * U
        t.d.arc([s(cx - rr), s(cy - rr), s(cx + rr), s(cy + rr)], ang(SOGLIA_ROSSO * HI), A1, fill=ROSSO + (255,), width=s(2.8))
        if b is not None:
            x, y = punto(cx, cy, R - 6.5 * U, ang(b))
            t.cerchio(x, y, 8.0, fill=(255, 255, 255, 255))
            t.cerchio(x, y, 4.4, fill=colore_boost(b, HI) + (255,) if b > SOGLIA_AMBRA * HI or b < 0 else (40, 60, 70, 255))
        # value with the point (never a comma); "- -" without data. The ink of the number is centred on the centre
        # of the ring, both axes; TURBO and BAR at the same distance above and below it
        if b is None:
            t.centrato(cx, cy, [("– –", 46, "SemiBold", 235, 0)])
        else:
            pezzi = ([("–", 34, "Medium", 255, 3)] if b < 0 else []) + [(f"{abs(b):.2f}", 46, "SemiBold", 255, 0)]
            t.centrato(cx, cy, pezzi)
        t.centrato(cx, cy + 34, [("BAR", 15, "SemiBold", 245, 0)])
        t.centrato(cx, cy - 34, [("TURBO", 15, "SemiBold", 245, 0)])
    # rev dots in the opening of the dial (0.9.13, owner 10/12): 8 round LEDs, green, amber, red as the shift light of
    # the revs page; each one fades in (half, then full), never filled from one side. Shift up now: all red (the
    # plugin blinks this frame with the empty one, 5 changes a second)
    if parte in ("tutto", "giri"):
        y = cy + 84
        passo, r = 16.5, 5.2
        cambia = stato == PASSI_GIRI + 1
        luce = Image.new("RGBA", t.im.size, (0, 0, 0, 0))
        dl = ImageDraw.Draw(luce, "RGBA")
        for i in range(PALLINI):
            x = cx + (i - (PALLINI - 1) / 2) * passo
            col = ROSSO if cambia else VERDE if i < 4 else AMBRA if i < 6 else ROSSO
            quanto = 1.0 if cambia else max(0.0, min(1.0, (stato - 2 * i) / 2.0))
            t.cerchio(x, y, r, fill=BIANCO + (46,))
            if quanto > 0:
                a = int(round(255 * (0.45 if quanto < 1 else 1.0)))
                dl.ellipse([s(x - r - 3.2), s(y - r - 3.2), s(x + r + 3.2), s(y + r + 3.2)], fill=col + (int(a * 0.55),))
                t.cerchio(x, y, r, fill=col + (a,))
        if luce.getbbox():
            alone = luce.filter(ImageFilter.GaussianBlur(s(2.6)))
            sotto = Image.new("RGBA", t.im.size, (0, 0, 0, 0))
            sotto.alpha_composite(alone)
            sotto.alpha_composite(t.im)
            t.im = sotto
            t.d = ImageDraw.Draw(t.im, "RGBA")
    return t.fine(ombra=ombra, scala=scala)


# 0.9.13: the frames are drawn at 320x222. Emulator 09/12 (job 7029): the MINI home draws the 360x250 picture of the
# pad at 320x222 in the centre (8/9) and 240x167 on the sides (2/3), bilinear, no mipmaps: every 1-pixel detail came out
# broken. A 320x222 picture stretched by the widget to 360x250 and shrunk 8/9 by the home is 1:1 in the centre (TO BE
# VERIFIED in the emulator).
SCALA_FOTOGRAMMI = 1.0         # 0.9.13: drawn directly at 320x222, centred on the ring (see ORIGINE)


def tutti():
    """the pictures in the order of their numbers: PER_STATO of the dial (0 = no data, 1 + level), then STATI_CAMBIO
    of the rev row"""
    lavori = [(None if k == 0 else k - 1, 0, SCALA_FOTOGRAMMI, False, "turbo", f) for f in range(len(SCALE)) for k in range(LIVELLI_SCALA[f] + 1)] + \
             [(None, st, SCALA_FOTOGRAMMI, False, "giri", 0) for st in range(STATI_CAMBIO)]
    import multiprocessing
    with multiprocessing.Pool() as pool:
        return pool.starmap(fotogramma, lavori)
