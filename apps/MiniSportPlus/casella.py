#!/usr/bin/env python3
"""
The picture of the home tile "Sport Tile" (MINI style: white on the page, as the stock tiles): ONE picture of
360x250, the picture area of the stock weather pad. 0.9.1: ready-made frames chosen by number (the plugin never
draws): LIVELLI boost levels of 0.1 bar from -0.5 to 1.5, plus "no data", for each of the STATI_CAMBIO shift states. Font: Inter (free); nothing is taken from the head unit.
"""
import math
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

S = 3
TW, TH = 360, 250
FD = "/usr/share/fonts/opentype/inter/"
BIANCO = (255, 255, 255)
AMBRA = (255, 184, 44)
ROSSO = (255, 60, 50)
VERDE = (110, 226, 130)
AZZ = (120, 196, 255)
BMW_BLU = (56, 160, 255)
STATI = dict(freddo=AZZ, tiepido=(255, 206, 80), pronto=VERDE, caldo=ROSSO)


def F(sz, peso="Medium", disp=True):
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


def g_freccia_su(t, x, y, r=15, col=AMBRA):
    t.cerchio(x, y, r, fill=col + (255,))
    t.linea([(x - 6, y + 2), (x, y - 5), (x + 6, y + 2)], (30, 22, 6), 3.4)
    t.linea([(x, y - 4), (x, y + 7)], (30, 22, 6), 3.4)


LIVELLI = 41              # relative boost -0.5 .. 1.5 bar in steps of 0.05: one segment of the scale at a time (0.9.8)
CELLE = 8                 # cells of the rev row
PASSI_GIRI = 32           # the rev row fills in 32 steps (a quarter of a cell at a time)
STATI_CAMBIO = PASSI_GIRI + 2  # 0 = empty, 1..32 = that much of the row lit, 33 = shift up now
# full scales of the dial (bar, step of one level): the plugin picks the smallest one that holds the highest boost it
# has measured. 1.5 bar is not enough: a stock 2.0 diesel is logged at 1.55-1.65 bar, tuned stock turbos reach 1.8,
# a pushed S63 about 2.1 (web data of 1 Dec 2026, forums and tuners: an order of magnitude, not BMW figures)
SCALE = [(1.5, 0.05), (2.0, 0.0625), (2.5, 0.0625), (3.0, 0.0625)]
LIVELLI_SCALA = [int(round((hi + 0.5) / passo)) + 1 for hi, passo in SCALE]     # 41, 41, 49, 57
PRIMO_SCALA = [sum(n + 1 for n in LIVELLI_SCALA[:i]) for i in range(len(SCALE))]  # first dial picture of each scale
PER_STATO = sum(n + 1 for n in LIVELLI_SCALA)   # dial pictures: for each scale, 0 = no data from the reader, 1 + level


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
    """one frame: livello None = no data, else 0..LIVELLI-1 (bar = -0.5 + livello / 10); stato 0..STATI_CAMBIO-1.
    scala, ombra: only for the preview of the tile (another size, no shadow: it lies on a dark display).
    parte (0.9.8): "turbo" = the dial only, "giri" = the rev row only (two pictures laid one over the other on the
    tile, each chosen on its own), "tutto" = both"""
    cx, cy, R = 180, 128, 112
    A0, A1 = 140, 400                      # 260 degrees, open at the bottom
    LO, (HI, PASSO) = -0.5, SCALE[fondo]
    N = LIVELLI_SCALA[fondo] - 1           # segments of the scale: one per level

    def ang(bar):
        return A0 + (A1 - A0) * (max(LO, min(HI, bar)) - LO) / (HI - LO)

    def segmento(d, i, fill, w=13):
        a0 = A0 + (A1 - A0) * i / N + SPAZIO
        a1 = A0 + (A1 - A0) * (i + 1) / N - SPAZIO
        d.arc([s(cx - R), s(cy - R), s(cx + R), s(cy + R)], a0, a1, fill=fill, width=s(w))

    b = None if livello is None else round(LO + livello * PASSO, 4)
    t = Tela()
    if parte in ("tutto", "turbo"):
        # lit segments: from 0 bar to the value (10 segments = -0.5 .. 0)
        accesi = []
        if b is not None:
            z, k = int(round(-LO / PASSO)), livello          # segments below 0 bar
            accesi = list(range(z, k)) if k > z else list(range(k, z))
        if accesi and ALONE:
            luce = Image.new("RGBA", t.im.size, (0, 0, 0, 0))
            dl = ImageDraw.Draw(luce, "RGBA")
            for i in accesi:
                bar = LO + (i + 0.5) * (HI - LO) / N
                segmento(dl, i, colore_boost(bar if b >= 0 else -1, HI) + (255,))
            alone = luce.filter(ImageFilter.GaussianBlur(s(7)))
            alone.putalpha(alone.split()[3].point(lambda x: int(x * 0.55)))
            t.im.alpha_composite(alone)
            t.d = ImageDraw.Draw(t.im, "RGBA")
        for i in range(N):
            if i in accesi:
                bar = LO + (i + 0.5) * (HI - LO) / N
                segmento(t.d, i, colore_boost(bar if b >= 0 else -1, HI) + (255,))
            else:
                segmento(t.d, i, BIANCO + (58,))
        # thin inner ring and the scale: long ticks with numbers every 0.5 bar, short ones every 0.1
        t.d.arc([s(cx - R + 19), s(cy - R + 19), s(cx + R - 19), s(cy + R - 19)], A0, A1, fill=BIANCO + (90,), width=s(1.2))
        for k in range(int(round((HI - LO) * 10)) + 1):
            bar = LO + k * 0.1
            lungo = k % 5 == 0
            r0, r1 = R - 19, R - (30 if lungo else 24)
            t.linea([punto(cx, cy, r0, ang(bar)), punto(cx, cy, r1, ang(bar))], BIANCO, 2.0 if lungo else 1.2, a=235 if lungo else 130)
            if lungo:
                x, y = punto(cx, cy, R - 43, ang(bar))
                et = "0" if abs(bar) < 0.01 else f"{bar:.1f}".replace("0.", ".")
                t.testo(x, y, et, 13, peso="Medium", a=200, disp=False)
        # red zone outside the scale, pointer at the value
        t.d.arc([s(cx - R - 5), s(cy - R - 5), s(cx + R + 5), s(cy + R + 5)], ang(SOGLIA_ROSSO * HI), A1, fill=ROSSO + (255,), width=s(2.4))
        if b is not None:
            x, y = punto(cx, cy, R - 6.5, ang(b))
            t.cerchio(x, y, 9.5, fill=(255, 255, 255, 255))
            t.cerchio(x, y, 5.2, fill=colore_boost(b, HI) + (255,) if b > SOGLIA_AMBRA * HI or b < 0 else (40, 60, 70, 255))
        # value: one decimal (one frame per 0.1 bar); "- -" without data
        if b is None:
            t.testo(cx, cy - 4, "– –", 56, peso="SemiBold", a=235)
        else:
            intero, dec = f"{abs(b):.2f}".split(".")
            wi, wd = t.larg(intero + ",", 54, "SemiBold"), t.larg(dec, 54, "SemiBold")
            wm = t.larg("–", 40) + 4 if b < 0 else 0
            x0 = cx - (wi + wd + wm) / 2 + wm
            if b < 0:
                t.testo(x0 - 4, cy - 4, "–", 40, anc="rm")
            t.testo(x0, cy + 15, intero + "," + dec, 54, peso="SemiBold", anc="ls")
        t.testo(cx, cy + 40, "BAR", 14, peso="SemiBold", a=190, disp=False)
        t.testo(cx, cy - 38, "TURBO", 12, peso="SemiBold", a=170, disp=False)
    # rev row in the opening of the dial: eight slanted cells filled from the left in PASSI_GIRI steps; all red and an
    # arrow when it is time to shift up
    if parte in ("tutto", "giri"):
        y = 224
        cambia = stato == PASSI_GIRI + 1
        x0 = cx - 74 - (18 if cambia else 0)
        larg = 7 * 18.5 + 16
        acceso = Image.new("RGBA", t.im.size, (0, 0, 0, 0))
        da = ImageDraw.Draw(acceso, "RGBA")
        for i in range(CELLE):
            x = x0 + i * 18.5
            col = ROSSO if cambia else VERDE if i < 4 else AMBRA if i < 6 else ROSSO
            pts = [(s(x + 4), s(y - 11)), (s(x + 16), s(y - 11)), (s(x + 12), s(y + 11)), (s(x), s(y + 11))]
            t.d.polygon(pts, fill=BIANCO + (48,))
            da.polygon(pts, fill=col + (255,))
        quanto = 1.0 if cambia else stato / float(PASSI_GIRI)
        if quanto > 0:
            taglio = Image.new("L", t.im.size, 0)
            ImageDraw.Draw(taglio).rectangle([0, 0, int(round(s(x0 + larg * quanto))), t.im.size[1]], fill=255)
            acceso.putalpha(ImageChops.multiply(acceso.getchannel("A"), taglio))
            t.im.alpha_composite(acceso)
            t.d = ImageDraw.Draw(t.im, "RGBA")
        if cambia:
            g_freccia_su(t, x0 + 8 * 18.5 + 22, y, r=15, col=ROSSO)
    return t.fine(ombra=ombra, scala=scala)


def tutti():
    """the pictures in the order of their numbers: PER_STATO of the dial (0 = no data, 1 + level), then STATI_CAMBIO
    of the rev row"""
    lavori = [(None if k == 0 else k - 1, 0, 1.0, False, "turbo", f) for f in range(len(SCALE)) for k in range(LIVELLI_SCALA[f] + 1)] + \
             [(None, st, 1.0, True, "giri", 0) for st in range(STATI_CAMBIO)]
    import multiprocessing
    with multiprocessing.Pool() as pool:
        return pool.starmap(fotogramma, lavori)
