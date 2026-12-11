#!/usr/bin/env python3
"""
Builds MINI Sport Plus for the USB stick and the layout shared with the C++ plugin:
  usb/nbt-evo-apps/pacchetti/MiniSportPlus/  MiniSportPlus.xml, .manifest, _ALL_Texts.zip, _ALL_Images.zip (all the small
                               moving pictures, shown by id; the icon of the list is the LAST picture of the zip),
                               page backgrounds bg_<page>_<theme>.png and bg_menu_<theme>.png (sent as pictures, rarely)
  apps/MiniSportPlus/layout.h   ids of components, models and pictures, positions
What the car showed decides how things move:
  - moving a picture (setProperty x/y): works (SportTest t1, G-meter dot)   -> G dot, centring of numbers
  - switching a picture of the zip by id (ImageID): works (SportTest t1, 12-picture zip)
  - changing the width of a picture (setProperty 9): does NOT work -> bars are pictures in steps
  - zip of the pictures: ProvaZip A (100 pictures, 25 KB) and B (400 pictures, 94 KB, stored, RGBA PNG) loaded in the
    car on 13/11, C (50 pictures, 2.5 MB) and the 801-picture 5 MB zip of s1 did not. Pictures of 6.6 KB load (icons of
    iDrive Plus). So the zip of MINI Sport Plus is kept inside what the car showed: stored, RGBA PNG, at most 400 pictures,
    at most 94 KB in all, no picture over 6.6 KB. The build STOPS if one of these is passed.
    To stay inside: flat LEDs and segments (no glow), one set of moving pictures for MID and SPORT (the accent colour is
    in the backgrounds), 5 digit sizes, bars in 11 steps, engine dials made of segments shared by the 4 dials.
Usage: python3 apps/MiniSportPlus/make.py      (Pillow, numpy, pyoxipng, Inter font; ~3 minutes)
"""
import hashlib
import io
import math
import os
import struct
import sys
import zipfile
from multiprocessing import Pool

QUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, QUI)
import minisport_gfx as g                      # noqa: E402
import png_leggero                             # noqa: E402
import casella                                 # noqa: E402

NOME = "MiniSportPlus"
VERSIONE = dict(r.rstrip("\n").split("=", 1) for r in open(os.path.join(QUI, "package.txt"), encoding="utf-8")
                if "=" in r)["version"]                # the version is written only in package.txt
OUT = os.path.join(QUI, "..", "..", "usb", "nbt-evo-apps", "pacchetti", NOME)
HEADER = os.path.join(QUI, "layout.h")
TEMI = ("mid", "sport")
ID_ICONA = 64200
ID_PRIMO = 64201                               # 64201..: moving pictures of MiniSportPlus_ALL_Images.zip (ids of the plugin only)
# limits of the zip: what loaded in the car (ProvaZip B: 400 pictures, 93929 bytes; iDrive Plus icons up to 6596 bytes)
# 16/11: ProvaZip F (100 pictures, 719956 bytes) loaded too, ProvaZip G (1.5 MB) did not: the byte limit is F's
ZIP_MAX_IMMAGINI = 400
ZIP_MAX_BYTE = 950000                          # the HMI drops the WHOLE file over about 1 MB (emulator 1 Dec, S17: 999303 loaded, 1043045 not; seen in the car too). Rule of the owner: under 950000
IMMAGINE_MAX_BYTE = 6596
CASELLA_MAX_BYTE = 20000                      # palette frames of a tile: Plus Tile shows frames up to about 20 KB in the car
CASELLA_COLORI, CASELLA_ALFA = 64, 17         # 0.9.12 (owner, 10/12): the tile at 64 colours
FOCUS = 32760
# home tile "Sport Tile" (declared as the Plus Tile plugin does: <hmiViews><pad>, list model with the columns of the
# stock weather pad). The pad id is 400: 300-304 are the background pictures of the pages.
PAD_ID, PAD_AZIONE, PAD_MODELLO, PAD_MODELLO_NOME, PAD_MODELLO_ICONA = 400, 5, 30, 31, 32   # 0.9.1: the press on the tile is hmiAction 5 (the menu of the plugin), as F29 point 6
PAD_UUID = "dd5c5e39-f0dc-5e25-abae-8c6bfd6bbb6d"
ID_CASELLA = 0                                 # set in main(): the id after the last moving picture
# previews of the tiles in "Contenuti menu principale" (0.9.5): the picture at the right of the list. RULE: the
# iconModel of a pad is NEVER the icon of the menu entry and NEVER a frame of the tile. Every pad has an imageIdModel
# of its own pointing to a preview of its own: 540x477 RGBA, the stock round MINI display with a white symbol in its
# small screen. The files come ready from the Plus tile chat (2026-12-01_1135-tile-anteprime-caselle.zip) and go in
# the picture file AS THEY ARE, byte for byte (sha256 checked here). Private (stock MINI artwork): never in the
# repository; new ones are made with tools/make_pad_preview.py of that zip, symbol chosen by the owner.
ANTEPRIME_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "privato", "anteprime")
ANTEPRIME = [   # (file as delivered, tile, sha256); the ids are given in main(): the first free ones after the frames
    ("64431.png", "Sport Tile", "a67211c0932c26839fd807c107736a02721f680205b9ee59ef56a0a3797bd68a"),
    # 0.9.12: the preview of Tile Engine (64432.png, sha256 8753fc85...) is out: no pad uses it and with the tile at 64
    # colours the zip would be 1025667 bytes (limit 950000). It goes back when the Tile Engine pad exists.
]
ID_ANTEPRIMA_SPORT = 0                         # set in main(): iconModel of the pad of Sport Tile (the first preview)
CONNETTORE = 218

# ---- geometry (screen pixels of the 1280x480 page; safe area x 10-1140, y 6-420) ------------------------------
GC = (222, 244)                                # big round dial (revs, timer)
GR = 172
SEG = dict(r0=147, r1=166, a0=225, a1=-45, n=20, gap=4.6)
GIRI_MAX, GIRI_ROSSO = 7000, 6000
GIRI_MAX_DIESEL, GIRI_ROSSO_DIESEL = 6000, 4500      # dial of the diesel engines (engine.info fuelType 6)
SHIFT = dict(x0=452, x1=1122, y=104, n=10)       # 67 px per LED: whole pixels, so LEDs of the same colour are the same picture
VALORI_X, VALORI_Y, VALORI_W = (440, 794), (150, 290), 330
GM = dict(cx=222, cy=244, r=164)
GRAFICO = dict(x0=456, passo=22, w=12, base=410, hmax=80, n=30, livelli=8)
CR_RIGHE_Y0, CR_RIGA = 160, 64
MOT = dict(cx0=150, passo=283, cy=214, r=112, n=10)
BARRA_PASSI = 8                                # bars of the revs page: frames 0..8
MENU_X0, MENU_W = 15, 280
MENU_ALTO_PULSANTE = 196                       # 0.9: the button covers the icon only (82..278). The selection of the MINI
                                               # HMI is a white box behind the button: with 336 it was also behind the
                                               # two white lines of text, which could not be read (emulator T1/T4)

# ---- what goes in the zip and on the screen ------------------------------------------------------------------
# a SET is a list of frames (pictures of the same size); frames of a set are the same for every component that
# uses it. Per theme: ids[theme][frame]. A COMPONENT is an image of a state, with its own model.


class Set:
    def __init__(self, nome, box, frames, disegna, per_tema=True):
        self.nome, self.box, self.frames, self.disegna, self.per_tema = nome, box, list(frames), disegna, per_tema
        self.ids = None


SETS = {}
COMPONENTI = []                                # (state, cname, set name or None, x, y, w, h)


def acceso_spento(disegna):
    """frames "on" / "off": "off" is a transparent picture of the same size (the HMI gets the same size always)"""
    return lambda tema, fr, box: g.vuoto() if fr == "off" else disegna(tema, fr, box)


def nuovo_set(nome, box, frames, disegna, per_tema=True):
    """box = (x0, y0, x1, y1) where it is drawn (screen coordinates); the picture is that rectangle"""
    SETS[nome] = Set(nome, tuple(int(v) for v in box), frames, disegna, per_tema)
    return SETS[nome]


def componente(stato, cnome, set_nome, dx=0, dy=0):
    s = SETS[set_nome]
    x0, y0, x1, y1 = s.box
    COMPONENTI.append((stato, cnome, set_nome, x0 + dx, y0 + dy, x1 - x0, y1 - y0))


# ---- digits ------------------------------------------------------------------------------------------------------
CIFRE = list("0123456789") + ["vuoto"]


def cella(sz, peso="SemiBold"):
    f = g.F(sz, peso, True)
    return int(math.ceil(max(f.getlength(c) for c in "0123456789") / g.S)) + 2


def set_cifre(nome, sz, col=g.BIANCO, peso="SemiBold", scuro=False, per_tema=False, extra=(), senza=""):
    """digits 0-9 + empty (+ extra characters) in a cell: the box is placed at (0,0) and the components move it"""
    cw = max(cella(sz, peso), int(math.ceil(max([g.F(sz, peso, True).getlength(c) / g.S for c in extra] or [0]))) + 2)
    pad = 1
    h = int(sz * 1.25) + pad * 2
    w = cw + pad * 2

    def disegna(tema, fr, box):
        lay = g.vuoto()
        if fr == "vuoto" or fr in senza:                # never shown: the empty picture (one id after deduplication)
            return lay
        c = col(tema) if callable(col) else col
        cifra_piatta(lay, (box[0] + w / 2, box[1] + h / 2), fr, sz, c, peso, scuro)
        return lay
    nuovo_set(nome, (0, 0, w, h), CIFRE + list(extra), disegna, per_tema)
    return w, h, pad, cw


def cifra_piatta(dst, xy, s, sz, col, peso, scuro):
    """a digit of the zip: one flat colour, no shading, no shadow (small PNG), as the white text of the native pages"""
    f = g.F(sz, peso, True)
    m = g.maschera(lambda d: d.text(g.P(*xy), s, font=f, fill=255, anchor="mm"))
    g.sopra(dst, g.colore(col, m))


def posa(stato, cnome, set_nome, x_cella, y_centro):
    """a digit component whose cell starts at x_cella, centred vertically on y_centro"""
    s = SETS[set_nome]
    w, h = s.box[2], s.box[3]
    pad = (w - cella_di(set_nome)) // 2
    componente(stato, cnome, set_nome, int(round(x_cella - pad)), int(round(y_centro - h / 2)))


def cifre_in_fila(stato, prefisso, set_nome, x_sinistra, y_centro, n):
    """n digit components side by side, the first one's cell starting at x_sinistra"""
    for k in range(n):
        posa(stato, f"{prefisso}{k}", set_nome, x_sinistra + k * cella_di(set_nome), y_centro)


CELLE = {}


def cella_di(set_nome):
    return CELLE[set_nome]


def registra_cifre(nome, sz, **kw):
    w, h, pad, cw = set_cifre(nome, sz, **kw)
    CELLE[nome] = cw
    return cw


# ---- pages -----------------------------------------------------------------------------------------------------
# colours of the moving pictures: the same in MID/GREEN and SPORT (one set of pictures for both themes)
NEUTRO = dict(chiaro=(232, 240, 244), ambra=(255, 200, 70), caldo=(255, 160, 35), rosso=(255, 52, 46))


def colori_giri(tema, k, massimo=GIRI_MAX, rosso=GIRI_ROSSO):
    n = SEG["n"]
    # the first segment that is red: the one that lights up at the red zone or just after it (segment k lights up at
    # (k + 1) * massimo / n rpm). Petrol: 17, lit at 6300; diesel: 14, lit at 4500
    rosso_da = math.ceil(rosso * n / massimo) - 1
    if k >= rosso_da:
        return NEUTRO["rosso"]
    if k >= rosso_da - 4:
        return NEUTRO["caldo"]
    if k >= rosso_da - 12:
        return NEUTRO["ambra"]
    return NEUTRO["chiaro"]


SEGMENTI = g.segmenti_arco(GC[0], GC[1], SEG["r0"], SEG["r1"], SEG["a0"], SEG["a1"], SEG["n"], SEG["gap"])


def shift_forme():
    n = SHIFT["n"]
    w = (SHIFT["x1"] - SHIFT["x0"]) / n
    y = SHIFT["y"]
    out = []
    for i in range(n):
        xa = SHIFT["x0"] + i * w + 6
        xb = xa + w - 12
        out.append([(xa + 5, y - 12), (xb + 5, y - 12), (xb - 5, y + 12), (xa - 5, y + 12)])
    return out


SHIFT_FORME = shift_forme()


def colore_shift(tema, i):
    return g.VERDE if i < 4 else (NEUTRO["caldo"] if i < 7 else NEUTRO["rosso"])


def sfondo_giri(tema, diesel=False):
    T = g.TEMI[tema]
    dst = g.vuoto()
    massimo, rosso = (GIRI_MAX_DIESEL, GIRI_ROSSO_DIESEL) if diesel else (GIRI_MAX, GIRI_ROSSO)
    migliaia = massimo // 1000
    g.testata(dst, "Giri e cambiata", tema)     # 0.9.7: no fixed shift number, the threshold comes from the engine profile
    cx, cy = GC
    g.lente_nativa(dst, cx, cy, GR, interno=0.78)
    for f in SEGMENTI:
        g.led_spento(dst, f)
    ri = GR * 0.78
    for k in range(migliaia + 1):
        a = math.radians(225 - k * 270 / migliaia)
        colr = T["rosso"] if k * 1000 >= rosso else g.BIANCO
        g.linea(dst, (cx + (ri - 4) * math.cos(a), cy - (ri - 4) * math.sin(a)),
                (cx + (ri - 16) * math.cos(a), cy - (ri - 16) * math.sin(a)), 3, colr, 0.85)
        g.testo(dst, (cx + (ri - 32) * math.cos(a), cy - (ri - 32) * math.sin(a)), str(k), 18, colr, 0.88, "Medium", "mm", disp=True)
    g.testo(dst, (cx, cy + 20), "giri/min", 17, g.BIANCO, 0.80, "Regular", "mm")
    g.disco_chiaro(dst, cx, cy + 80, 30, tema)
    # shift light: groove fading at the ends, switched-off LEDs
    x0, x1, y = SHIFT["x0"], SHIFT["x1"], SHIFT["y"]
    t = g.np.clip(1 - g.np.abs((g.XX - (x0 + x1) / 2) / ((x1 - x0) / 2 + 30)) ** 6, 0, 1)
    g.sopra(dst, g.colore((0, 0, 0), g.liscio(g.np.abs(g.YY - y) - 22) * t * 0.40))
    g.separatore(dst, x0 - 20, x1 + 20, y - 23, 0.30)
    g.separatore(dst, x0 - 20, x1 + 20, y + 23, 0.18)
    for f in SHIFT_FORME:
        g.led_spento(dst, f)
    for i, (ic, nome, unita) in enumerate(VALORI_GIRI):
        x, yv = VALORI_X[i % 2], VALORI_Y[i // 2]
        g.disco_icona(dst, x + 24, yv + 30, ic)
        g.etichetta(dst, x + 62, yv + 10, nome)
        g.testo(dst, (x + 62 + 3 * cella_di("c40") + 8, yv + 60), unita, 20, g.BIANCO, 0.82, "Regular", "lm")
        g.binario(dst, x + 62, yv + 92, x + VALORI_W - 8, 6)
    g.separatore(dst, 440, 1132, 272)
    g.separatore_v(dst, 786, 160, 400)
    return dst


VALORI_GIRI = [("goccia", "Olio", "°C"), ("termo", "Acqua", "°C"), ("pedale", "Gas", "%"), ("coppia", "Coppia", "Nm")]
BARRE_GIRI = ["verde", "verde", "acc", "acc"]   # temperatures green, throttle and torque white


def colore_barra(tema, tipo):
    return {"verde": g.VERDE, "acc": NEUTRO["chiaro"], "caldo": NEUTRO["caldo"]}[tipo]


def sfondo_gmeter(tema):
    T = g.TEMI[tema]
    dst = g.vuoto()
    g.testata(dst, "G-meter", tema, "accelerazioni")
    cx, cy, R = GM["cx"], GM["cy"], GM["r"]
    g.lente_nativa(dst, cx, cy, R + 10, anello=T["acc"], interno=0.0, ombra_lunga=False)
    g.lente_nativa(dst, cx, cy, R * 0.52, interno=0.0, ombra_lunga=False)
    rr = g.np.hypot(g.XX - cx, g.YY - cy)
    for ang in (0, 90):
        a = math.radians(ang)
        m = g.maschera(lambda d: d.line([g.P(cx - R * math.cos(a), cy - R * math.sin(a)), g.P(cx + R * math.cos(a), cy + R * math.sin(a))],
                                        fill=255, width=2 * g.S))
        g.sopra(dst, g.colore(g.BIANCO, m * 0.25 * g.liscio(rr - R + 4)))
    g.testo(dst, (cx + R * 0.52 + 6, cy + 14), "0,5", 17, g.BIANCO, 0.75, "Regular", "lm")
    g.testo(dst, (cx + R - 6, cy + 14), "1 g", 17, g.BIANCO, 0.75, "Regular", "rm")
    g.etichetta(dst, 452, 84, "Adesso")
    xs = posizioni_g_adesso()
    g.numero(dst, (xs["virgola"], 150), ",", 76, anchor="mm")
    g.testo(dst, (xs["fine"] + 10, 168), "g", 26, g.BIANCO, 0.82, "Regular", "lm")
    for i, n in enumerate(["Sinistra", "Destra", "Spinta", "Frenata"]):
        x, y = 800 + (i % 2) * 170, 84 + (i // 2) * 76
        g.etichetta(dst, x, y, n)
        p = posizioni_g_max(x)
        g.numero(dst, (p["virgola"], y + 42), ",", 30, anchor="mm")
        g.testo(dst, (p["fine"] + 6, y + 48), "g", 18, g.BIANCO, 0.78, "Regular", "lm")
    g.separatore(dst, 800, 1132, 154, 0.35)
    g.separatore_v(dst, 786, 84, 226)
    g.separatore(dst, 440, 1132, 244)
    g.etichetta(dst, 452, 258, "Ultimo minuto")
    g.separatore(dst, 450, 1126, GRAFICO["base"] + 3, 0.30)
    return dst


def posizioni_g_adesso():
    c = cella_di("c76")
    v = g.larghezza(",", 76, "SemiBold", True)
    x = 452
    return {"d0": x, "virgola": x + c + v / 2, "d1": x + c + v, "d2": x + 2 * c + v, "fine": x + 3 * c + v}


def posizioni_g_max(x):
    c = cella_di("c30")
    v = g.larghezza(",", 30, "SemiBold", True)
    return {"d0": x, "virgola": x + c + v / 2, "d1": x + c + v, "d2": x + 2 * c + v, "fine": x + 3 * c + v}


TEST_CRONO = [("0-100 km/h", "s"), ("0-50 km/h", "s"), ("80-120 km/h", "s"), ("Frenata 100-0", "m")]


def posizioni_riga(i):
    """digits of row i, right-aligned before the unit: dd,dd s  or  ddd,d m"""
    y = CR_RIGHE_Y0 + i * CR_RIGA + 31
    unita = TEST_CRONO[i][1]
    xu = 1110 - g.larghezza(unita, 20, "Regular")
    c = cella_di("c30")
    v = g.larghezza(",", 30, "SemiBold", True)
    fine = xu - 6
    if unita == "s":     # d d , d d
        return y, xu, [fine - 4 * c - v, fine - 3 * c - v, fine - 2 * c, fine - c], fine - 2 * c - v / 2
    return y, xu, [fine - 4 * c - v, fine - 3 * c - v, fine - 2 * c - v, fine - c], fine - c - v / 2


def sfondo_crono(tema):
    T = g.TEMI[tema]
    dst = g.vuoto()
    g.testata(dst, "Cronometri", tema, "parti da fermo")
    cx, cy = GC
    g.lente_nativa(dst, cx, cy, GR, interno=0.78)
    for f in SEGMENTI:
        g.led_spento(dst, f)
    g.testo(dst, (cx - 122, cy + 146), "0", 18, g.BIANCO, 0.82, "Medium", "mm", disp=True)
    g.testo(dst, (cx + 122, cy + 146), "100", 18, g.BIANCO, 0.82, "Medium", "mm", disp=True)
    g.testo(dst, (cx, cy + 40), "secondi", 18, g.BIANCO, 0.82, "Regular", "mm")
    g.testo(dst, (cx + 6, cy + 82), "km/h", 20, T["acc2"], 1.0, "Medium", "lm")
    for i in range(3):
        g.lente_nativa(dst, 760 + i * 52, 94, 18, interno=0.0, ombra_lunga=False)
    g.testo(dst, (452, 126), "parti quando vuoi: il tempo scatta da solo", 18, g.BIANCO, 0.78, "Regular", "lm")
    for i, (nome, unita) in enumerate(TEST_CRONO):
        y, xu, _, xv = posizioni_riga(i)
        g.testo(dst, (474, y), nome, 24, g.BIANCO, 1.0, "Medium", "lm")
        g.testo(dst, (850, y), "migliore", 18, g.BIANCO, 0.75, "Regular", "lm")
        g.testo(dst, (1110, y + 4), unita, 20, g.BIANCO, 0.82, "Regular", "rm")
        g.numero(dst, (xv, y), ",", 30, anchor="mm")
        if i < len(TEST_CRONO) - 1:
            g.separatore(dst, 452, 1120, y + 31, 0.40)
    return dst


DATI_MOTORE = [("goccia", "Olio", "°C", 50, 150), ("termo", "Acqua", "°C", 40, 130), ("pedale", "Gas", "%", 0, 100),
               ("coppia", "Coppia", "Nm", 0, 300)]


# colours of the engine dial segments: "t" = temperatures (cold, right, too hot), "g" = throttle and torque
ZONE_MOTORE = {"t": [(0, g.FREDDO), (.35, g.VERDE), (.85, NEUTRO["rosso"])], "g": [(0, NEUTRO["chiaro"]), (.8, NEUTRO["caldo"])]}
SCHEMA_MOTORE = ["t", "t", "g", "g"]          # oil, water, throttle, torque


def segmenti_motore(i):
    cx = MOT["cx0"] + i * MOT["passo"]
    return g.segmenti_arco(cx, MOT["cy"], MOT["r"] - 18, MOT["r"] - 4, 220, -40, MOT["n"], 4.0)


def sfondo_motore(tema):
    dst = g.vuoto()
    g.testata(dst, "Strumenti motore", tema, "dal motore, in tempo reale")
    for i, (ic, nome, unita, _, _) in enumerate(DATI_MOTORE):
        cx, cy, r = MOT["cx0"] + i * MOT["passo"], MOT["cy"], MOT["r"]
        g.lente_nativa(dst, cx, cy, r + 10, interno=0.64)
        for f in segmenti_motore(i):
            g.led_spento(dst, f)
        g.glifo(dst, cx, cy - 46, ic, g.BIANCO, 0.75)
        g.testo(dst, (cx, cy + 36), unita, 18, g.BIANCO, 0.82, "Regular", "mm")
        g.etichetta(dst, cx, cy + r + 26, nome, "mm", 0.88)
    g.separatore(dst, 18, 1132, 374)
    g.etichetta(dst, 30, 398, "Batteria", "lm")
    g.testo(dst, (POS_BATT + 3 * cella_di("c30") + 6, 401), "%", 18, g.BIANCO, 0.78, "Regular", "lm")
    g.etichetta(dst, 380, 398, "Sterzo", "lm")
    g.testo(dst, (POS_STERZO + 4 * cella_di("c30") + 4, 398), "°", 22, g.BIANCO, 0.78, "Regular", "lm")
    g.etichetta(dst, 760, 398, "Frizione", "lm")
    g.lente_nativa(dst, 900, 398, 12, interno=0.0, ombra_lunga=False)
    return dst


POS_BATT, POS_STERZO = 160, 480


# icons: apps/MiniSportPlus/icone_mie/ (the owner's own icons with the MINI badge, never in the repository).
# 0.9.10: no silent fallback any more (0.9.9 went to the car with the free icons because icone_mie was missing):
# without icone_mie the build stops; the free icons of apps/MiniSportPlus/icone/ only with MSP_ICONE_LIBERE=1.
if os.path.isdir(os.path.join(QUI, "icone_mie")):
    ICONE = os.path.join(QUI, "icone_mie")
elif os.environ.get("MSP_ICONE_LIBERE") == "1":
    ICONE = os.path.join(QUI, "icone")
else:
    sys.exit("ERROR: apps/MiniSportPlus/icone_mie/ is missing (the owner's icons). Put them there, or set "
             "MSP_ICONE_LIBERE=1 to build with the free icons of the repository on purpose.")
ICONE_MENU = {"giri": "giri", "g": "gmeter", "crono": "crono", "motore": "motore"}   # <icons folder>/<name>.png
LATO_ICONA_MENU = 160
VOCI_MENU = [("giri", "Giri e cambiata", "shift light"), ("g", "G-meter", "accelerazioni"),
             ("crono", "Cronometri", "0-100 e frenata"), ("motore", "Motore", "temperature e coppia")]


def sfondo_menu(tema):
    """the menu page; no highlight of its own: the selection is the native one of the HMI (the drawn one did not
    follow the knob in the car, 13/11)"""
    T = g.TEMI[tema]
    dst = g.vuoto()
    g.testata(dst, "MINI Sport Plus", tema)
    for i, (ic, nome, sotto) in enumerate(VOCI_MENU):
        x = MENU_X0 + i * MENU_W
        cx, cy = x + MENU_W / 2, 180
        g.immagine(dst, os.path.join(ICONE, f"{ICONE_MENU[ic]}.png"), cx, cy, LATO_ICONA_MENU,
                   tinta=T["acc"] if tema == "mid" else None)          # icons drawn red: blue in MID/GREEN
        g.testo(dst, (cx, 300), nome.upper(), 19, g.BIANCO, 1.0, "Medium", "mm", track=0.8)
        g.testo(dst, (cx, 334), sotto, 19, g.BIANCO, 0.80, "Regular", "mm")
        g.sopra(dst, g.colore(g.BIANCO, g.liscio(g.d_rrect(cx - 22, 367, cx + 22, 369, 1)) * 0.85))
    return dst


def sfondo_giri_diesel(tema):
    return sfondo_giri(tema, True)


SFONDI = {"giri": sfondo_giri, "gmeter": sfondo_gmeter, "crono": sfondo_crono, "motore": sfondo_motore,
          "giri_diesel": sfondo_giri_diesel}


# ---- sets and components -----------------------------------------------------------------------------------------
def pad_box(pts, pad):
    return g.bbox(pts, pad)


def box_uguali(forme, pad):
    """boxes of the same size for a group of shapes (each centred on its own shape): the "off" pictures of the group
    are then the same bytes and become ONE picture of the zip"""
    boxes = [g.bbox(f, pad) for f in forme]
    w = max(b[2] - b[0] for b in boxes)
    h = max(b[3] - b[1] for b in boxes)
    out = []
    for b in boxes:
        x0 = (b[0] + b[2] - w) // 2
        y0 = (b[1] + b[3] - h) // 2
        out.append((x0, y0, x0 + w, y0 + h))
    return out


def definisci():
    # digit sets (cells) - must exist before the backgrounds use cella_di. 5 sizes, white, the same for both themes
    registra_cifre("c56", 56, extra=["."])                     # revs (with the thousands dot)
    registra_cifre("c40", 40)                                   # values of the revs page, engine dials
    registra_cifre("c76", 76, extra=[","])                     # G now, timer (comma moves with the digits)
    registra_cifre("c30", 30, extra=["-"])                     # G max, timer records and speed, battery, steering
    registra_cifre("marcia", 40, col=g.SCURO, scuro=True, extra=["N", "R", "-"], senza="0789")   # manual, 6 gears

    # --- revs page (state 110) ---
    for k, (f, b) in enumerate(zip(SEGMENTI, box_uguali(SEGMENTI, 2))):
        nuovo_set(f"seg{k}", b, ["on", "off"], acceso_spento(lambda tema, fr, box, k=k, f=f: _led(f, colori_giri(tema, k))),
                  per_tema=False)
        componente(110, f"giri_seg{k}", f"seg{k}")
    for i, f in enumerate(SHIFT_FORME):
        b = pad_box(f, 2)
        nuovo_set(f"shift{i}", b, ["on", "off"], acceso_spento(lambda tema, fr, box, i=i, f=f: _led(f, colore_shift(tema, i))),
                  per_tema=False)
        componente(110, f"giri_shift{i}", f"shift{i}")
    # revs digits: d0 . d1 d2 d3, centred by the plugin around GC[0]
    for k in range(4):                                      # placed by the plugin (centred)
        posa(110, f"giri_cifra{k}", "c56", GC[0] - 2 * cella_di("c56") + k * cella_di("c56"), GC[1] - 18)
    posa(110, "giri_punto", "c56", GC[0], GC[1] - 18)
    componente(110, "giri_marcia", "marcia", int(GC[0] - SETS["marcia"].box[2] / 2), int(GC[1] + 81 - SETS["marcia"].box[3] / 2))
    for i in range(4):
        x, y = VALORI_X[i % 2], VALORI_Y[i // 2]
        cifre_in_fila(110, f"giri_val{i}_", "c40", x + 62, y + 52, 3)
        bx0, by, bx1 = x + 62, y + 92, x + VALORI_W - 8
        tipo = BARRE_GIRI[i]
        if f"barra_{tipo}" not in SETS:                     # the box is relative: the same pictures for every bar
            nuovo_set(f"barra_{tipo}", (0, 0, bx1 - bx0 + 4, 10), [str(s) for s in range(BARRA_PASSI + 1)],
                      lambda tema, fr, box, tipo=tipo: _barra(tipo, box, int(fr) / BARRA_PASSI), per_tema=False)
        componente(110, f"giri_barra{i}", f"barra_{tipo}", bx0 - 2, by - 5)

    # --- G-meter page (state 111) ---
    for nome, r, al in (("punto", 13, 1.0), ("scia0", 7, 0.45), ("scia1", 6, 0.30), ("scia2", 5, 0.18)):
        lato = 2 * (r + 2)
        nuovo_set(f"g_{nome}", (0, 0, lato, lato), ["on"], lambda tema, fr, box, r=r, al=al, nome=nome: _punto(box, r, al, nome == "punto"),
                  per_tema=False)
        componente(111, f"g_{nome}", f"g_{nome}", -1000, -1000)
    xs = posizioni_g_adesso()
    for k in range(3):
        posa(111, f"g_adesso{k}", "c76", xs[f"d{k}"], 150)
    for k in range(4):
        q = posizioni_g_max(800 + (k % 2) * 170)
        for j in range(3):
            posa(111, f"g_max{k}_{j}", "c30", q[f"d{j}"], 84 + (k // 2) * 76 + 42)
    nuovo_set("g_testo", (446, 196, 790, 228), ["dritto", "curva a destra", "curva a sinistra", "accelera", "frena"],
              lambda tema, fr, box: _scritta(box, fr), per_tema=False)
    componente(111, "g_testo", "g_testo")
    gr = GRAFICO
    nuovo_set("g_barra", (0, 0, gr["w"] + 2, gr["hmax"] + 2), [str(s) for s in range(gr["livelli"] + 1)],
              lambda tema, fr, box: _barretta(box, int(fr)), per_tema=False)
    for k in range(gr["n"]):
        componente(111, f"g_graf{k}", "g_barra", gr["x0"] + k * gr["passo"] - 1, gr["base"] - gr["hmax"] - 1)

    # --- timers page (state 112): the ring uses the pictures of the revs ring ---
    for k in range(SEG["n"]):
        componente(112, f"cr_seg{k}", f"seg{k}")
    nuovo_set("cr_nome", (GC[0] - 120, GC[1] - 92, GC[0] + 120, GC[1] - 64), [t[0] for t in TEST_CRONO],
              lambda tema, fr, box: _etichetta_c(box, fr), per_tema=False)
    componente(112, "cr_nome", "cr_nome")
    c76 = cella_di("c76")
    for k in range(5):                                      # d0 d1 , d2 d3 centred by the plugin
        posa(112, f"cr_tempo{k}", "c76", GC[0] - 2.5 * c76 + k * c76, GC[1] - 8)
    for k in range(3):                                      # speed: right-aligned before "km/h"
        posa(112, f"cr_vel{k}", "c30", GC[0] - 2 - (3 - k) * cella_di("c30"), GC[1] + 82)
    nuovo_set("cr_stato", (446, 72, 700, 98), ["pronto", "via", "fermati", "fatto", "fermo"],
              lambda tema, fr, box: _stato(box, fr), per_tema=False)
    componente(112, "cr_stato", "cr_stato")
    nuovo_set("cr_luci", (736, 70, 888, 118), ["spente", "rosso", "verde", "corsa"], lambda tema, fr, box: _luci(fr), per_tema=False)
    componente(112, "cr_luci", "cr_luci")
    nuovo_set("cr_segno", (0, 0, 14, 14), ["on", "off"], acceso_spento(lambda tema, fr, box: _segno(box)), per_tema=False)
    for i in range(4):
        yr, _, xs4, _ = posizioni_riga(i)
        for j in range(4):
            posa(112, f"cr_riga{i}_{j}", "c30", xs4[j], yr)
        y = CR_RIGHE_Y0 + i * CR_RIGA + 31
        componente(112, f"cr_segno{i}", "cr_segno", 453, int(y - 7))

    # --- engine page (state 113): every dial is MOT n segments; segment k has the same shape in the 4 dials, so the
    # pictures of dial 0 are used by all four (moved by MOT passo). Frames: "t" lit with the colours of the
    # temperatures, "g" lit with those of throttle and torque, "off" ---
    segs0 = segmenti_motore(0)
    for k, (f, b) in enumerate(zip(segs0, box_uguali(segs0, 2))):
        nuovo_set(f"mseg{k}", b, ["t", "g", "off"],
                  lambda tema, fr, box, k=k, f=f: g.vuoto() if fr == "off" else _led(f, colore_motore(fr, k)), per_tema=False)
    for i in range(4):
        for k in range(MOT["n"]):
            componente(113, f"mot_seg{i}_{k}", f"mseg{k}", dx=i * MOT["passo"])
    for i in range(4):
        cx = MOT["cx0"] + i * MOT["passo"]
        for j in range(3):                                  # centred by the plugin
            posa(113, f"mot_val{i}_{j}", "c40", cx - 1.5 * cella_di("c40") + j * cella_di("c40"), MOT["cy"] + 4)
    cifre_in_fila(113, "mot_batt", "c30", POS_BATT, 398, 3)
    cifre_in_fila(113, "mot_sterzo", "c30", POS_STERZO, 398, 4)
    nuovo_set("frizione", (890, 388, 910, 408), ["on", "off"], acceso_spento(lambda tema, fr, box: _frizione()), per_tema=False)
    componente(113, "mot_frizione", "frizione")

    # --- diesel dial of the revs page: the same segments with the red zone of the diesel engines. No component of
    # their own (the plugin shows them in the pieces giri_seg*), and LAST: the ids of everything above do not change
    for k, (f, b) in enumerate(zip(SEGMENTI, box_uguali(SEGMENTI, 2))):
        nuovo_set(f"segd{k}", b, ["on", "off"],
                  acceso_spento(lambda tema, fr, box, k=k, f=f: _led(f, colori_giri(tema, k, GIRI_MAX_DIESEL, GIRI_ROSSO_DIESEL))),
                  per_tema=False)


def colore_motore(schema, k):
    col = NEUTRO["chiaro"]
    for soglia, c in ZONE_MOTORE[schema]:
        if k / MOT["n"] >= soglia:
            col = c
    return col


# drawing helpers of the sprites (run in the sprite window): flat colours, no glow (small PNG)
def _led(forma, col):
    lay = g.vuoto()
    g.sopra(lay, g.poligono(forma, col))
    return lay


def _barra(tipo, box, frac):
    lay = g.vuoto()
    if frac <= 0:
        return lay
    h = 6
    x0, x1, y = box[0] + 2, box[2] - 2, (box[1] + box[3]) / 2
    xe = x0 + max(h, (x1 - x0) * frac)
    g.sopra(lay, g.colore(colore_barra(None, tipo), g.liscio(g.d_rrect(x0, y - h / 2, xe, y + h / 2, h / 2))))
    return lay


def _punto(box, r, al, pieno):
    """the G dot (orange with a white rim) and its fading trail"""
    lay = g.vuoto()
    cx, cy = (box[0] + box[2]) / 2, (box[1] + box[3]) / 2
    g.sopra(lay, g.colore(NEUTRO["caldo"], g.liscio(g.d_cerchio(cx, cy, r)) * (1.0 if pieno else al)))
    if pieno:
        g.sopra(lay, g.colore(g.BIANCO, g.liscio(g.np.abs(g.d_cerchio(cx, cy, r)) - 1.0)))
    return lay


def _scritta(box, fr):
    lay = g.vuoto()
    if fr != "dritto":
        g.testo(lay, (box[0] + 6, (box[1] + box[3]) / 2), fr, 20, g.BIANCO, 1.0, "Regular", "lm", ombra_t=False)
    return lay


def _barretta(box, livello):
    lay = g.vuoto()
    if livello == 0:
        return lay
    h = GRAFICO["hmax"] * livello / GRAFICO["livelli"]
    x0 = box[0] + 1
    yb = box[3] - 1
    g.sopra(lay, g.colore(NEUTRO["chiaro"], g.liscio(g.d_rrect(x0, yb - h, x0 + GRAFICO["w"], yb, GRAFICO["w"] / 2 - 2))))
    return lay


def _etichetta_c(box, fr):
    lay = g.vuoto()
    g.testo(lay, ((box[0] + box[2]) / 2, (box[1] + box[3]) / 2), fr.upper(), 17, g.BIANCO, 1.0, "Medium", "mm",
            track=1.0, ombra_t=False)
    return lay


def _stato(box, fr):
    lay = g.vuoto()
    testo = {"pronto": "Pronto", "via": "Via!", "fermati": "Fermati per partire", "fatto": "Fatto", "fermo": "In attesa"}[fr]
    g.testo(lay, (box[0] + 6, (box[1] + box[3]) / 2), testo.upper(), 17, g.BIANCO, 1.0, "Medium", "lm", track=1.0,
            ombra_t=False)
    return lay


def _luci(fr):
    lay = g.vuoto()
    for i in range(3):
        sx, sy = 760 + i * 52, 94
        col = None
        if fr == "rosso" and i == 0:
            col = NEUTRO["rosso"]
        if fr == "verde" and i == 2:
            col = g.VERDE
        if fr == "corsa":
            col = NEUTRO["chiaro"]
        if col:
            g.sopra(lay, g.colore(col, g.liscio(g.d_cerchio(sx, sy, 13))))
    return lay


def _segno(box):
    lay = g.vuoto()
    cx, cy = (box[0] + box[2]) / 2, (box[1] + box[3]) / 2
    g.sopra(lay, g.colore(NEUTRO["chiaro"], g.liscio(g.d_cerchio(cx, cy, 5))))
    return lay


def _frizione():
    lay = g.vuoto()
    g.sopra(lay, g.colore(NEUTRO["caldo"], g.liscio(g.d_cerchio(900, 398, 8))))
    return lay


# ---- rendering (parallel) ----------------------------------------------------------------------------------------
def png_casella(im, colori=48):
    """a tile picture as an 8-bit palette PNG with transparency (the pad pictures of Plus Tile are made this way)"""
    q = im.quantize(colors=colori, method=g.Image.Quantize.FASTOCTREE, dither=g.Image.Dither.NONE)
    b = io.BytesIO()
    q.save(b, "PNG", optimize=True, bits=8)     # always 8 bits a pixel, also with 16 colours or fewer
    return b.getvalue()


def alfa_a_livelli(im, livelli):
    """the alpha of a picture brought to that many levels (fewer palette entries, longer runs)"""
    r, v, b, a = im.split()
    passo = 255.0 / (livelli - 1)
    return g.Image.merge("RGBA", (r, v, b, a.point(lambda x: int(round(round(x / passo) * passo)))))


def compatta_tutto(png):
    """lossless recompression of a palette picture (oxipng, zopfli)"""
    import oxipng
    out = oxipng.optimize_from_memory(png, level=6, deflate=oxipng.Deflaters.zopfli(15), strip=oxipng.StripChunks.safe(),
                                      color_type_reduction=False, bit_depth_reduction=False)   # stays 8-bit palette
    return out if len(out) < len(png) else png


def _png(im):
    b = io.BytesIO()
    im.save(b, "PNG", optimize=True)
    return b.getvalue()


def lavoro_set(arg):
    nome, tema = arg
    definisci_una_volta()
    s = SETS[nome]
    x0, y0, x1, y1 = s.box
    g.finestra(x0, y0, x1, y1)
    out = []
    for fr in s.frames:
        lay = s.disegna(tema, fr, s.box)
        out.append(compatta(_png(leggero(g.a_pil(lay)))))    # RGBA (the format of ProvaZip B), fewer alpha levels
    return nome, tema, out


def compatta(png):
    """lossless recompression (oxipng, zopfli); colour type, bit depth and palette are NOT changed: 8-bit RGBA as the
    pictures of ProvaZip B"""
    import oxipng
    out = oxipng.optimize_from_memory(png, level=6, deflate=oxipng.Deflaters.zopfli(15), strip=oxipng.StripChunks.safe(),
                                      color_type_reduction=False, bit_depth_reduction=False, palette_reduction=False,
                                      grayscale_reduction=False)
    return out if len(out) < len(png) else png


LIVELLI_ALFA = 16


def leggero(im):
    """moving pictures of the zip: still 8-bit RGBA, but the edges use 16 transparency levels and the colour of an
    almost transparent pixel is dropped: far smaller PNG, the same to the eye at this size"""
    a = g.np.asarray(im, g.np.uint8).copy()
    al = a[..., 3].astype(g.np.int32)
    q = (al * (LIVELLI_ALFA - 1) + 127) // 255 * 255 // (LIVELLI_ALFA - 1)
    a[..., 3] = q.astype(g.np.uint8)
    a[q == 0] = 0
    return g.Image.fromarray(a, "RGBA")


def lavoro_sfondo(arg):
    tipo, tema, scelta = arg
    definisci_una_volta()
    g.pagina()
    lay = sfondo_menu(tema) if tipo == "menu" else SFONDI[tipo](tema)
    # copyright, almost invisible: bottom right, under everything of every screen (the menu highlight ends at y 430);
    # the car photos show the page visible down to about y 470
    g.testo(lay, (1136, 456), "© DeathWalkeR", 12, alfa=0.14, peso="Medium", anchor="rb", disp=False, ombra_t=False)
    nome = f"bg_menu_{tema}.png" if tipo == "menu" else f"bg_{tipo}_{tema}.png"
    # 256 colours, the iDrive Plus algorithm (format of its pages, working in the car): the pages with the error
    # diffusion extended to the translucent dial faces, the menu also on the transparency (fade of the highlight column)
    if tipo == "menu":
        return nome, png_leggero.codifica(g.a_pil(lay), soglia=8, alfa=True)
    return nome, png_leggero.codifica(g.a_pil(lay), soglia=128)


_FATTO = False


def definisci_una_volta():
    global _FATTO
    if not _FATTO:
        definisci()
        _FATTO = True


def icona():
    """entry of the MINI Connected list: 63 x 54 like the iDrive Plus icons, from app.png of the icons folder"""
    g.finestra(0, 0, 63, 54)
    lay = g.vuoto()
    g.immagine(lay, os.path.join(ICONE, "app.png"), 31.5, 27, 54, tinta=g.TEMI["sport"]["acc"], da="ciano")   # details red
    return compatta(_png(leggero(g.a_pil(lay))))


# ---- XML, manifest, texts, header --------------------------------------------------------------------------------
STATI = [(110, "Giri e cambiata"), (111, "G-meter"), (112, "Cronometri"), (113, "Strumenti motore")]


def numera():
    """component and model ids in the order of COMPONENTI: components 1001.., models 2001..
    Every id of the XML (actions, models, states, components) is used ONCE: in s1 the models 101.. took the ids of
    the states 110-113 and of the menu buttons 200-203 (13/11)"""
    out = []
    for i, (stato, cnome, set_nome, x, y, w, h) in enumerate(COMPONENTI):
        out.append(dict(stato=stato, nome=cnome, set=set_nome, x=x, y=y, w=w, h=h, modello=2001 + i, comp=1001 + i))
    return out


MOD_SFONDO = {100: 71, 110: 72, 111: 73, 112: 74, 113: 75}
COMP_SFONDO = {100: 300, 110: 301, 111: 302, 112: 303, 113: 304}


def immagine(p, ind, cid, modello, x, y, w, h):
    p(f'{ind}<image id="{cid}" model="{modello}">')
    p(f"{ind}  <properties>")
    for k, v in [(2, "false"), (3, "true"), (9, w), (10, h), (20, x), (21, y)]:
        p(f'{ind}    <property id="{k}" value="{v}"/>')
    p(f"{ind}  </properties>")
    p(f"{ind}</image>")


def xml(comp):
    a = []
    p = a.append
    p('<?xml version="1.0" encoding="UTF-8"?>')
    p("<pluginApps>")
    p(f'  <pluginApp applicationType="Custom" applicationWeight="200" entryButtonFocusID="{FOCUS}" insertStateID="50" text="MINI Sport Plus">')
    p(f"    <comment>MINI Sport Plus {VERSIONE} (nbt-evo-apps): shift light and revs, G-meter, timers, engine gauges - car data from the head unit only</comment>")
    p('    <entryButton action="5" id="1" model="3" imageModel="4">')
    p("      <properties/>")
    p("    </entryButton>")
    p("    <actions>")
    p('      <hmiAction id="5" target="100"/>')
    for i in range(4):
        p(f'      <hmiAction id="{6 + i}" target="{110 + i}"/>')
    for i in range(4):
        p(f'      <raAction id="{20 + i}"/>')
    p("    </actions>")
    p("    <models>")
    p('      <textIdModel id="3" textId="1">')
    p("        <synonyms/>")
    p("      </textIdModel>")
    p(f'      <imageIdModel id="4" imageId="{ID_ICONA}"/>')
    # the home tile "Sport Tile": the list model of the stock weather pad, its name and its icon in the stock list
    p(f'      <raListModel id="{PAD_MODELLO}" modelType="CustomMapping">')
    p("        <columns>")
    p('          <column key="MSPDial_Graphic" targetType="Asset"/>')
    p('          <column key="MSPRevs_Graphic" targetType="Asset"/>')
    p('          <column key="MSPLine1_Text" targetType="String" defaultValue="255"/>')
    p('          <column key="MSPLine2_Text" targetType="String" defaultValue="255"/>')
    p("        </columns>")
    p("      </raListModel>")
    p(f'      <textIdModel id="{PAD_MODELLO_NOME}" textId="2">')
    p("        <synonyms/>")
    p("      </textIdModel>")
    p(f'      <imageIdModel id="{PAD_MODELLO_ICONA}" imageId="{ID_ANTEPRIMA_SPORT}"/>')
    for i in range(4):
        p(f'      <raDataModel id="{41 + i}"/>')
        p(f'      <raImageModel id="{61 + i}"/>')
    for m in MOD_SFONDO.values():
        p(f'      <raImageModel id="{m}"/>')
    for c in comp:
        p(f'      <raImageModel id="{c["modello"]}"/>')
    p("    </models>")
    p("    <events/>")
    p("    <hmiStates>")
    i_ = "          "
    p('      <hmiState id="100" text="MINI Sport Plus" textModel="3">')
    p("        <properties>")
    p('          <property id="24" value="3"/>')
    p("        </properties>")
    p("        <components>")
    immagine(p, i_, COMP_SFONDO[100], MOD_SFONDO[100], 0, 0, g.W, g.H)
    for i, (_, nome, _) in enumerate(VOCI_MENU):
        x = MENU_X0 + i * MENU_W
        p(f'{i_}<button action="{6 + i}" selectAction="{20 + i}" id="{200 + i}" model="{41 + i}" imageModel="{61 + i}" text="{nome}">')
        p(f"{i_}  <properties>")
        for k, v in [(9, MENU_W), (10, MENU_ALTO_PULSANTE), (20, x), (21, 82)]:
            p(f'{i_}    <property id="{k}" value="{v}"/>')
        p(f"{i_}  </properties>")
        p(f"{i_}</button>")
    p("        </components>")
    p("      </hmiState>")
    for stato, titolo in STATI:
        p(f'      <hmiState id="{stato}" parentId="100" text="{titolo}" textModel="3">')
        p("        <properties>")
        p('          <property id="24" value="3"/>')
        p("        </properties>")
        p("        <components>")
        immagine(p, i_, COMP_SFONDO[stato], MOD_SFONDO[stato], 0, 0, g.W, g.H)
        for c in comp:
            if c["stato"] == stato:
                immagine(p, i_, c["comp"], c["modello"], c["x"], c["y"], c["w"], c["h"])
        p("        </components>")
        p("      </hmiState>")
    p("    </hmiStates>")
    p("    <hmiViews>")
    p(f'      <pad id="{PAD_ID}" action="{PAD_AZIONE}" model="{PAD_MODELLO}" textModel="{PAD_MODELLO_NOME}" iconModel="{PAD_MODELLO_ICONA}" '
      f'widgetName="LT_Table_MSP_ID6L_CDr_Pad_SportTile" applicationType="OnlineServices">')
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
\t\t\t\t<asyncCallbacks>yes</asyncCallbacks>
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
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_STORED) as z:
        for lingua, nome_lingua in nomi.items():
            z.writestr(f"{lingua}.txt", f"100000={nome_lingua}\n1=MINI Sport Plus\n2=Sport Tile\n".encode("utf-8"))
    return b.getvalue()


def cname(s):
    return "".join(ch if ch.isalnum() else "_" for ch in s).upper()


def header(comp):
    h = []
    p = h.append
    p("// GENERATED by tools/make_minisport.py - do not edit: change the generator and run it again.")
    p("#ifndef MINISPORT_LAYOUT_H")
    p("#define MINISPORT_LAYOUT_H")
    p(f'#define MS_VERSIONE "{VERSIONE}"')
    p("")
    p("struct Pezzo { u32 modello; u32 comp; int x; int y; int w; int h; };")
    p("")
    p("// models of the page backgrounds (pictures sent from the files bg_*.png)")
    for st, m in MOD_SFONDO.items():
        p(f"const u32 kModSfondo{st} = {m};")
    p("")
    p(f"const u32 kNumPezzi = {len(comp)};")
    p("const Pezzo kPezzi[] = {")
    for c in comp:
        p(f'    {{{c["modello"]}, {c["comp"]}, {c["x"]}, {c["y"]}, {c["w"]}, {c["h"]}}},   // {c["nome"]} (state {c["stato"]}, {c["set"]})')
    p("};")
    p("enum {")
    for i, c in enumerate(comp):
        p(f'    P_{cname(c["nome"])} = {i},')
    p("};")
    p("")
    p("// picture ids (MiniSportPlus_ALL_Images.zip): ID_<SET>[theme 0 = MID/GREEN, 1 = SPORT][frame]")
    for nome, s in SETS.items():
        p(f"const u32 ID_{cname(nome)}[2][{len(s.frames)}] = {{   // {', '.join(s.frames)}")
        for t in range(2):
            p("    {" + ", ".join(str(v) for v in s.ids[t]) + "},")
        p("};")
    p("")
    p("// the same ids grouped: IDG_<GROUP>[n][theme][frame] for the sets <group>0..<group>n-1")
    import re
    gruppi = {}
    for nome in SETS:
        m = re.match(r"^(.*?)(\d+)$", nome)
        if m and nome not in CELLE:
            gruppi.setdefault(m.group(1), []).append((int(m.group(2)), nome))
    for gn, el in gruppi.items():
        el.sort()
        nf = len(SETS[el[0][1]].frames)
        p(f"const u32 IDG_{cname(gn)}[{len(el)}][2][{nf}] = {{")
        for _, nome in el:
            ids = SETS[nome].ids
            p("    {{" + ", ".join(map(str, ids[0])) + "}, {" + ", ".join(map(str, ids[1])) + "}},")
        p("};")
    p("")
    p("// advance of the separators (pixels)")
    p(f"const int kAvanzoPunto56 = {int(round(g.larghezza('.', 56, 'SemiBold', True)))}, kAvanzoVirgola76 = {int(round(g.larghezza(',', 76, 'SemiBold', True)))};")
    p("")
    p("// cells of the digit sets (width of one digit, pixels) and size of the pictures")
    for nome, cw in CELLE.items():
        s = SETS[nome]
        p(f"const int kCella_{cname(nome)} = {cw}, kLarg_{cname(nome)} = {s.box[2]}, kAlt_{cname(nome)} = {s.box[3]};")
    p("")
    p("// geometry used by the plugin")
    p(f"const int kGiriCx = {GC[0]}, kGiriCy = {GC[1]}, kGiriMax = {GIRI_MAX}, kGiriRosso = {GIRI_ROSSO};")
    p(f"const int kGiriMaxDiesel = {GIRI_MAX_DIESEL}, kGiriRossoDiesel = {GIRI_ROSSO_DIESEL};")
    p(f"const int kSegN = {SEG['n']};")
    p(f"const int kGmCx = {GM['cx']}, kGmCy = {GM['cy']}, kGmR = {GM['r']};")
    p(f"const int kGrafN = {GRAFICO['n']}, kGrafX0 = {GRAFICO['x0']}, kGrafPasso = {GRAFICO['passo']}, kGrafBase = {GRAFICO['base']}, "
      f"kGrafLivelli = {GRAFICO['livelli']}, kGrafAltezzaBox = {SETS['g_barra'].box[3]};")
    xs = posizioni_g_adesso()
    p(f"const int kGAdessoX[3] = {{{int(xs['d0'])}, {int(xs['d1'])}, {int(xs['d2'])}}}; const int kGAdessoY = 150;")
    maxx = []
    for k in range(4):
        q = posizioni_g_max(800 + (k % 2) * 170)
        maxx.append(f"{{{int(q['d0'])}, {int(q['d1'])}, {int(q['d2'])}, {84 + (k // 2) * 76 + 42}}}")
    p(f"const int kGMax[4][4] = {{{', '.join(maxx)}}};   // x of the 3 digits, y centre")
    righe = []
    for i in range(4):
        y, _, xs4, _ = posizioni_riga(i)
        righe.append("{" + ", ".join(str(int(v)) for v in xs4) + f", {int(y)}}}")
    p(f"const int kCrRighe[4][5] = {{{', '.join(righe)}}};   // x of the 4 digits, y centre")
    p(f"const int kCrTempoCx = {GC[0]}, kCrTempoCy = {GC[1] - 8}, kCrVelFine = {GC[0] - 2}, kCrVelCy = {GC[1] + 82};")
    p(f"const int kMotCx0 = {MOT['cx0']}, kMotPasso = {MOT['passo']}, kMotCy = {MOT['cy'] + 4}, kMotN = {MOT['n']};")
    mins = ", ".join(str(d[3]) for d in DATI_MOTORE)
    maxs = ", ".join(str(d[4]) for d in DATI_MOTORE)
    p(f"const int kMotMin[4] = {{{mins}}}, kMotMax[4] = {{{maxs}}};")
    ks = ", ".join(str(int(MOT["n"] * 65536 / (d[4] - d[3]))) for d in DATI_MOTORE)
    p(f"const int kMotK[4] = {{{ks}}};   // lit segments = (value - min) * K >> 16")
    p(f"const int kGiriCifreCy = {GC[1] - 18};")
    p(f"const int kBarraPassi = {BARRA_PASSI};   // bars of the revs page: frames 0..kBarraPassi")
    p(f"const u32 kIdIcona = {ID_ICONA};")
    p(f"const u32 kIdCasella = {ID_CASELLA};   // home tile Sport Tile: 0.9.6: TWO pictures on the tile. Dial: kIdCasella + (0 no data, 1 + boost level). Pair number = rev state * kCasellaPerStato + dial")
    p(f"const u32 kCasellaLivelli = {casella.LIVELLI}, kCasellaStati = {casella.STATI_CAMBIO}, kCasellaPerStato = {casella.PER_STATO}, kCasellaQuante = {casella.STATI_CAMBIO * casella.PER_STATO};   // pairs (rev state, dial): numbers of the plugin, not pictures")
    p(f"const u32 kScale = {len(casella.SCALE)};   // full scales of the dial")
    p(f"const int kScalaFondo[] = {{{', '.join(str(int(round(hi * 100))) for hi, _ in casella.SCALE)}}};   // bar x100")
    p(f"const int kScalaPasso[] = {{{', '.join(str(int(round(ps * 10000))) for _, ps in casella.SCALE)}}};   // one level, bar x10000")
    p(f"const u32 kScalaLivelli[] = {{{', '.join(str(n) for n in casella.LIVELLI_SCALA)}}}, kScalaPrimo[] = {{{', '.join(str(n) for n in casella.PRIMO_SCALA)}}};   // levels of each scale; its first dial picture (0 = no data, 1 + level)")
    p(f"const u32 kIdCasellaGiri = {ID_CASELLA + casella.PER_STATO};   // first picture of the rev row (column 1 of the pad); the dial pictures start at kIdCasella (column 0)")
    p(f"const u32 kPadModello = {PAD_MODELLO};")
    ultimo = max(max(max(t) for t in st.ids) for st in SETS.values())
    p(f"const u32 kIdPrimo = {ID_PRIMO}, kIdUltimo = {ultimo};   // moving pictures of the zip")
    p("")
    p("#endif")
    return "\n".join(h) + "\n"


def fotogramma_casella(args):
    """one frame of the tile (0.9.12): drawn by casella.py at 320x222, 64 colours, lossless oxipng"""
    import oxipng
    im = casella.fotogramma(*args)
    png = png_casella(alfa_a_livelli(im, CASELLA_ALFA) if args[4] == "turbo" else im, CASELLA_COLORI)
    out = oxipng.optimize_from_memory(png, level=6, deflate=oxipng.Deflaters.libdeflater(12), strip=oxipng.StripChunks.safe(),
                                      color_type_reduction=False, bit_depth_reduction=False)
    return out if len(out) < len(png) else png


WIDGET_ZIP = os.path.join(OUT, f"{NOME}_ALL_Widgets.zip")     # private (from the Plus tile chat, kits only)


def widget_casella():
    """0.9.12: the focused picture of the widget at casella.WIDGET_POS (it was x -9, y 63): its top left corner on the
    whole pixel casella.ORIGINE, so the 320x222 frames are drawn 1:1 and the dial centred on the ring of the home.
    Only those 4 numbers change; the widget is rewritten only when it still has the old ones."""
    z = zipfile.ZipFile(WIDGET_ZIP)
    nomi = z.namelist()
    if nomi != ["LT_Table_MSP_ID6L_CDr_Pad_SportTile.ptw"]:
        sys.exit(f"{WIDGET_ZIP}: unexpected content {nomi}")
    t = z.read(nomi[0]).decode("utf-8")
    wx, wy = casella.WIDGET_POS
    nx, ny = f"Float: {wx:.4f}\n", f"Float: {wy:.4f}\n"
    if t.count(nx) == 2 and t.count(ny) == 2:
        print(f"widget: focused picture already at {wx:.4f} / {wy:.4f}")
        return
    if t.count("Float: -9\n") != 2 or t.count("Float: 63\n") != 2:
        sys.exit("widget: neither the old position (-9 / 63, twice each) nor the new one: not changed")
    info = z.getinfo(nomi[0])
    t = t.replace("Float: -9\n", nx).replace("Float: 63\n", ny)
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_DEFLATED) as zo:
        zi = zipfile.ZipInfo(nomi[0], date_time=info.date_time)
        zi.external_attr, zi.compress_type, zi.create_system = info.external_attr, zipfile.ZIP_DEFLATED, info.create_system
        zo.writestr(zi, t.encode("utf-8"))
    z.close()
    with open(WIDGET_ZIP, "wb") as f:
        f.write(b.getvalue())
    print(f"widget: focused picture moved from -9 / 63 to {wx:.4f} / {wy:.4f}")


def main():
    definisci_una_volta()
    os.makedirs(OUT, exist_ok=True)
    os.makedirs(os.path.dirname(HEADER), exist_ok=True)
    lavori = []
    for nome, s in SETS.items():
        for tema in (TEMI if s.per_tema else ("mid",)):
            lavori.append((nome, tema))
    sfondi = [(t, tema, 0) for t in SFONDI for tema in TEMI] + [("menu", tema, 0) for tema in TEMI]
    with Pool() as pool:
        ris_set = pool.map(lavoro_set, lavori)
        ris_sf = pool.map(lavoro_sfondo, sfondi)
    png = {}
    for nome, tema, frames in ris_set:
        png[(nome, tema)] = frames
    prossimo = ID_PRIMO
    pezzi = []                                 # PNG of the ids ID_PRIMO, ID_PRIMO + 1, ... (zip)
    gia = {}                                   # PNG bytes -> id
    for nome, s in SETS.items():
        s.ids = [[0] * len(s.frames), [0] * len(s.frames)]
        for t, tema in enumerate(TEMI):
            if not s.per_tema and t == 1:
                s.ids[1] = list(s.ids[0])
                continue
            for f, dati in enumerate(png[(nome, tema)]):
                if dati in gia:                     # the same picture (e.g. an empty frame of the same size): one id
                    s.ids[t][f] = gia[dati]
                    continue
                gia[dati] = prossimo
                s.ids[t][f] = prossimo
                pezzi.append(dati)
                prossimo += 1
    if prossimo > 65500:
        raise SystemExit(f"too many pictures: last id {prossimo}")
    # the frames of the home tile (0.9.1: chosen by number, never drawn by the plugin), right after the moving
    # pictures. 8-bit PALETTE PNG with transparency. 0.9.12: 320x222, drawn 1:1 by the MINI home (casella.ORIGINE),
    # 64 colours (dial: 17 alpha levels), recompressed without loss by oxipng
    global ID_CASELLA
    ID_CASELLA = prossimo
    import multiprocessing
    lavori = [(None if k == 0 else k - 1, 0, 1.0, False, "turbo", f) for f in range(len(casella.SCALE)) for k in range(casella.LIVELLI_SCALA[f] + 1)] + \
             [(None, st, 1.0, False, "giri", 0) for st in range(casella.STATI_CAMBIO)]
    with multiprocessing.Pool() as pool:
        caselle_png = pool.map(fotogramma_casella, lavori)
    widget_casella()
    # the previews of the tiles, as they are
    anteprime_png = []
    global ID_ANTEPRIMA_SPORT
    ID_ANTEPRIMA_SPORT = ID_CASELLA + len(caselle_png)
    for k, (file, nome, somma) in enumerate(ANTEPRIME):
        percorso = os.path.join(ANTEPRIME_DIR, file)
        if not os.path.isfile(percorso):
            sys.exit(f"private file missing: {percorso} (preview of {nome}; the package cannot be built without it)")
        dati = open(percorso, "rb").read()
        if hashlib.sha256(dati).hexdigest() != somma:
            sys.exit(f"{percorso}: not the file delivered by the Plus tile chat (sha256 differs)")
        anteprime_png.append((ID_ANTEPRIMA_SPORT + k, dati))
    if anteprime_png[-1][0] >= ID_PRIMO + 400:
        sys.exit(f"the previews end at {anteprime_png[-1][0]}, outside the range of the plugin")
    # the zip of the HMI: the moving pictures by id, then the icon of the list as the LAST picture (it shows only if
    # the HMI loaded the whole zip, as in the ProvaZip tests); stored, as ProvaZip B
    zip_b = io.BytesIO()
    icona_png = icona()
    with zipfile.ZipFile(zip_b, "w", zipfile.ZIP_STORED) as z:
        for k, dati in enumerate(pezzi):
            z.writestr(f"{ID_PRIMO + k}.png", dati)
        for k, dati in enumerate(caselle_png):
            z.writestr(f"{ID_CASELLA + k}.png", dati)
        for num, dati in anteprime_png:
            z.writestr(f"{num}.png", dati)
        z.writestr(f"{ID_ICONA}.png", icona_png)
    tutte = pezzi + caselle_png + [d for _, d in anteprime_png] + [icona_png]
    zip_len = len(zip_b.getvalue())
    pixel = sum(struct.unpack(">II", d[16:24])[0] * struct.unpack(">II", d[16:24])[1] for d in tutte)
    grande = max(len(d) for d in pezzi + [icona_png])
    grande_casella = max(len(d) for d in caselle_png)
    errori = []
    if len(tutte) > ZIP_MAX_IMMAGINI:
        errori.append(f"{len(tutte)} pictures (at most {ZIP_MAX_IMMAGINI} loaded in the car)")
    if zip_len > ZIP_MAX_BYTE:
        errori.append(f"zip of {zip_len} bytes (at most {ZIP_MAX_BYTE} loaded in the car)")
    if grande > IMMAGINE_MAX_BYTE:
        errori.append(f"a picture of {grande} bytes (at most {IMMAGINE_MAX_BYTE} loaded in the car)")
    for num, dati in anteprime_png:
        if dati[24] != 8 or dati[25] != 6 or struct.unpack(">II", dati[16:24]) != (540, 477):
            errori.append(f"preview {num} is not a 540x477 8-bit RGBA PNG")
    if any(d[24] != 8 or d[25] != 6 for d in pezzi + [icona_png]):
        errori.append("a picture is not an 8-bit RGBA PNG (the format of ProvaZip B)")
    if grande_casella > CASELLA_MAX_BYTE:
        errori.append(f"a tile frame of {grande_casella} bytes (at most {CASELLA_MAX_BYTE})")
    if any(d[24] != 8 or d[25] != 3 or struct.unpack(">II", d[16:24]) != (casella.TW, casella.TH) for d in caselle_png):
        errori.append(f"a tile frame is not a {casella.TW}x{casella.TH} 8-bit palette PNG")
    print(f"zip: {len(tutte)} pictures, {zip_len} bytes, largest picture {grande} bytes, {len(caselle_png)} tile frames ids "
          f"{ID_CASELLA}..{ID_CASELLA + len(caselle_png) - 1} largest {grande_casella} bytes, {len(anteprime_png)} tile previews ids {anteprime_png[0][0]}..{anteprime_png[-1][0]} ({sum(len(d) for _, d in anteprime_png)} bytes), {pixel * 4 // 1024} KB decoded "
          f"(ProvaZip B: 400 pictures, {ZIP_MAX_BYTE} bytes, 2500 KB decoded)")
    if errori:
        raise SystemExit("NOT BUILT, outside what the car showed: " + "; ".join(errori))
    with open(os.path.join(OUT, f"{NOME}_ALL_Images.zip"), "wb") as f:
        f.write(zip_b.getvalue())
    vecchio_bin = os.path.join(OUT, f"{NOME}_pezzi.bin")          # pictures file of build "13/11 b": not used now
    if os.path.exists(vecchio_bin):
        os.remove(vecchio_bin)
    for vecchio in os.listdir(OUT):            # menu backgrounds of s1 (one per highlighted entry): not used now
        if vecchio.startswith("bg_menu") and vecchio[7:8].isdigit():
            os.remove(os.path.join(OUT, vecchio))
    with open(os.path.join(OUT, f"{NOME}_ALL_Texts.zip"), "wb") as f:
        f.write(testi_zip())
    for nome, dati in ris_sf:
        with open(os.path.join(OUT, nome), "wb") as f:
            f.write(dati)
    comp = numera()
    with open(os.path.join(OUT, f"{NOME}.xml"), "w", encoding="utf-8") as f:
        f.write(xml(comp))
    with open(os.path.join(OUT, f"{NOME}.manifest"), "w", encoding="utf-8") as f:
        f.write(manifest())
    with open(HEADER, "w", encoding="utf-8") as f:
        f.write(header(comp))
    grandi = max(len(d) for _, d in ris_sf)
    print(f"ok: {len(comp)} components, zip {zip_len} bytes ({len(pezzi)} pictures ids {ID_PRIMO}..{prossimo - 1}, icon "
          f"{ID_ICONA} last), largest background {grandi // 1024} KB")


if __name__ == "__main__":
    main()
