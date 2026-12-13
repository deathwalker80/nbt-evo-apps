#!/usr/bin/env python3
"""
Draws the screens of the host test (test/host.sh) as the head unit shows them: the page (1280x480 page units: the
background picture sent by the plugin + the components of EnginePlus.xml with the picture ids set) is scaled 0.875
and put at screen (176,56) on the emulator capture 7053, as the RHMI does; the tile PNG is put 1:1 at (480,136) on the
home capture 7059. Every page is also checked against the RHMI area (page units x 10..1140, y 6..420).
Usage: python3 test/preview.py <folder> [private preview module dir]
"""
import glob, io, os, sys, zipfile
import xml.etree.ElementTree as ET
from PIL import Image

QUI = os.path.dirname(os.path.abspath(__file__))
PKG = os.path.join(QUI, "..", "..", "..", "usb", "nbt-evo-apps", "pacchetti", "EnginePlus")
sys.path.insert(0, sys.argv[2] if len(sys.argv) > 2 else "/home/claude/engineplus")
import anteprime as A                                       # emulator frames (capture 7053 / 7059), not in the repo

STATI = {0: 110, 1: 111, 2: 112}
SAFE = (10, 6, 1140, 420)


def componenti():
    root = ET.parse(os.path.join(PKG, "EnginePlus.xml")).getroot()
    out = {}
    for st in root.iter("hmiState"):
        lista = []
        comps = st.find("components")
        if comps is None:
            continue
        for c in comps:
            if c.tag != "image":
                continue
            pr = {int(p.get("id")): p.get("value") for p in c.find("properties")}
            lista.append((int(c.get("id")), int(c.get("model")), int(pr[20]), int(pr[21]), int(pr[9]), int(pr[10])))
        out[int(st.get("id"))] = lista
    return out


def main(cartella):
    comp = componenti()
    z = zipfile.ZipFile(os.path.join(PKG, "EnginePlus_ALL_Images.zip"))
    pezzi = {int(i.filename[:-4]): z.read(i) for i in z.infolist()}
    cache = {}
    frames = {}
    home = A.home_base()
    usciti, problemi = [], []
    for txt in sorted(glob.glob(os.path.join(cartella, "*.txt"))):
        pag, tema, tile = 0, 0, None
        img, ids = {}, {}
        for riga in open(txt):
            p = riga.split()
            if p[0] == "page": pag = int(p[1])
            elif p[0] == "theme": tema = int(p[1])
            elif p[0] == "img": img[int(p[1])] = p[2]
            elif p[0] == "id": ids[int(p[1])] = int(p[2])
            elif p[0] == "tile": tile = p[1]
        nome = os.path.basename(txt)[:-4]
        if nome.startswith("tile"):
            if not tile:
                continue
            t = home.copy()
            t.alpha_composite(Image.open(tile).convert("RGBA"), A.ORIG)
            t.convert("RGB").save(txt[:-4] + ".png")
            usciti.append(txt[:-4] + ".png")
            continue
        stato = STATI[pag]
        pagina = Image.new("RGBA", (1280, 480), (0, 0, 0, 0))
        fuori = 0
        for cid, mod, x, y, w, h in comp[stato]:
            if mod in img:
                pic = Image.open(img[mod]).convert("RGBA")
            elif mod in ids:
                if ids[mod] not in cache:
                    cache[ids[mod]] = Image.open(io.BytesIO(pezzi[ids[mod]])).convert("RGBA") if ids[mod] in pezzi else None
                pic = cache[ids[mod]]
                if pic is None:
                    problemi.append(f"{nome}: id {ids[mod]} not in the zip")
                    continue
            else:
                continue
            if pic.size != (w, h) and pic.getchannel("A").getbbox() is not None:
                problemi.append(f"{nome}: component {cid} is {w}x{h}, picture {pic.size}")
            bb = pic.getchannel("A").getbbox()
            if bb and not mod in img:
                x0, y0, x1, y1 = x + bb[0], y + bb[1], x + bb[2], y + bb[3]
                if x0 < SAFE[0] or y0 < SAFE[1] or x1 > SAFE[2] or y1 > SAFE[3]:
                    fuori += 1
                    problemi.append(f"{nome}: component {cid} ink {x0},{y0}..{x1},{y1} outside the RHMI area")
            pagina.alpha_composite(pic, (max(x, 0), max(y, 0)), (max(-x, 0), max(-y, 0)))
        if tema not in frames:
            frames[tema] = A.frame("sport" if tema else "mid")
        schermo = frames[tema].copy()
        sc = pagina.resize((round(1280 * 0.875), round(480 * 0.875)), Image.LANCZOS)
        sc = sc.crop((0, 0, 1280 - 176, 480 - 56))
        schermo.alpha_composite(sc, (176, 56))
        schermo.convert("RGB").save(txt[:-4] + ".png")
        usciti.append(txt[:-4] + ".png")
    for p in problemi:
        print(p)
    print(f"preview: {len(usciti)} screens, {len(problemi)} problems")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(QUI, "out"))
