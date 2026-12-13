#!/usr/bin/env python3
"""
Package files of EnginePlusData (usb/nbt-evo-apps/pacchetti/EnginePlusData/): manifest, XML, texts zip and images zip.
They are the files of PlusTileData 0.7 (Meteo Tile 0.7, in the car 26/11-07/12/2026; copies in privato/) with the
names, the text and the connector number of EnginePlusData; nothing else changes:
  - manifest: name, library, connector 236 (free: Velox make.py 29/11 lists 210, 212-227, 231-234 as taken, Engine
    Plus has 235), asyncCallbacks yes as PlusTileData;
  - XML: insertStateID 50, entry button hidden (property 3 = false) and disabled (property 1 = false), entry text 2
    empty (no voice command), one page 100 that nothing opens: the same as PlusTileData (emulator F19-F22);
  - texts: "Plus tile data" -> "Engine Plus data" (text 1, the page title nobody sees); text 2 stays empty;
  - images: the same 1x1 picture, id 71999 (free: Engine Plus uses 71000-71400).
Usage: python3 apps/EnginePlusData/make.py   (then build/build.sh and tools/pacchetti.py)
"""
import hashlib
import io
import os
import sys
import zipfile

QUI = os.path.dirname(os.path.abspath(__file__))
PRIV = os.path.join(QUI, "privato")
OUT = os.path.join(QUI, "..", "..", "usb", "nbt-evo-apps", "pacchetti", "EnginePlusData")
NOME = "EnginePlusData"
CONNETTORE = 236
ID_IMMAGINE = 71999
ORIGINALI = {   # sha256 of the PlusTileData 0.7 files (kit plustile-0.7, SHA256SUMS)
    "PlusTileData.manifest": "82721ef1f114dc4e48f3ffe3175dc9e39741c046527831ffae958907e71ae31b",
    "PlusTileData.xml": "d24edf5595a9556d70037ea57cd78eb80a2409c94b6fc1444d50a391136a5c2a",
    "PlusTileData_ALL_Texts.zip": "23dcbe10ca91d749bb184ffdd63d4d7f48378a5c8779d7867202532fe2ccea93",
    "PlusTileData_ALL_Images.zip": "281de85de4a5a74f192e7182ed11a3b7d7d0e011161cd68d8ef040509b0ff4bc",
}


def leggi(nome):
    with open(os.path.join(PRIV, nome), "rb") as f:
        dati = f.read()
    if hashlib.sha256(dati).hexdigest() != ORIGINALI[nome]:
        sys.exit("ERROR: privato/%s is not the PlusTileData 0.7 file" % nome)
    return dati


def sostituisci(testo, vecchio, nuovo, volte):
    if testo.count(vecchio) != volte:
        sys.exit("ERROR: '%s' found %d times, expected %d" % (vecchio, testo.count(vecchio), volte))
    return testo.replace(vecchio, nuovo)


def main():
    os.makedirs(OUT, exist_ok=True)

    m = leggi("PlusTileData.manifest").decode("utf-8")
    m = sostituisci(m, "PlusTileData", NOME, 5)
    m = sostituisci(m, "<id>232</id>", "<id>%d</id>" % CONNETTORE, 1)
    with open(os.path.join(OUT, NOME + ".manifest"), "wb") as f:
        f.write(m.encode("utf-8"))

    x = leggi("PlusTileData.xml").decode("utf-8")
    inizio = x.index("<comment>") + len("<comment>")
    fine = x.index("</comment>")
    x = x[:inizio] + ("MINI Engine Plus - EnginePlusData 0.1.10, the car values for Engine Plus 0.1.10. Same description "
                      "as PlusTileData 0.7 (Meteo Tile, in the car 26/11-07/12/2026): insertStateID 50, entry button "
                      "hidden (property 3 = false) and disabled (property 1 = false), entry text 2 empty (no voice "
                      "command), one page (state 100) that nothing opens. With asyncCallbacks yes it registers the CDS "
                      "properties of Engine Plus and writes their values to /dev/shmem/EnginePlus.cds; Engine Plus "
                      "(asyncCallbacks no, the press on the Engine Tile opens MINI Connected) reads that file.") + x[fine:]
    x = sostituisci(x, 'text="Plus tile data"', 'text="Engine Plus data"', 2)
    with open(os.path.join(OUT, NOME + ".xml"), "wb") as f:
        f.write(x.encode("utf-8"))

    # texts: same entries, order, dates and compression; only "Plus tile data" -> "Engine Plus data"
    zin = zipfile.ZipFile(io.BytesIO(leggi("PlusTileData_ALL_Texts.zip")))
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as zout:
        for info in zin.infolist():
            t = zin.read(info).decode("utf-8")
            t = sostituisci(t, "1=Plus tile data\n", "1=Engine Plus data\n", 1)
            nuovo = zipfile.ZipInfo(info.filename, info.date_time)
            nuovo.compress_type = zipfile.ZIP_DEFLATED
            nuovo.external_attr = info.external_attr
            nuovo.create_system = info.create_system
            zout.writestr(nuovo, t.encode("utf-8"))
    with open(os.path.join(OUT, NOME + "_ALL_Texts.zip"), "wb") as f:
        f.write(buf.getvalue())

    zin = zipfile.ZipFile(io.BytesIO(leggi("PlusTileData_ALL_Images.zip")))
    (info,) = zin.infolist()
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w") as zout:
        nuovo = zipfile.ZipInfo("%d.png" % ID_IMMAGINE, info.date_time)
        nuovo.compress_type = zipfile.ZIP_DEFLATED
        nuovo.external_attr = info.external_attr
        nuovo.create_system = info.create_system
        zout.writestr(nuovo, zin.read(info))
    with open(os.path.join(OUT, NOME + "_ALL_Images.zip"), "wb") as f:
        f.write(buf.getvalue())
    print("OK: %s (connector %d, picture %d)" % (OUT, CONNETTORE, ID_IMMAGINE))


if __name__ == "__main__":
    main()
