#!/usr/bin/env python3
"""Carte SD de secours pour km03 : l'U-Boot d'origine réécrit une zone de la flash depuis la carte.

Usage : carte_secours.py IMAGE_8Mo DOSSIER [--zone app|systeme|ADRESSE:LONGUEUR]

Avec le bouton reset enfoncé pendant le démarrage (GPIO PB30, lu 3 fois sur 4 en 30 ms), l'U-Boot
lance « mmcboot » : il lit ppsMmcTool.txt sur la carte FAT (1 Ko au plus), fait clignoter la LED
5 fois, puis avec style=mmc :
  fatload mmc 0 0x80600004 <fileName> ; contrôle de « password » (CRC ci-dessous) ;
  sf probe 0 ; sf erase <writeAddr> <writeLen> ; sf write 0x80600004 <writeAddr> <writeLen> ; reset.
Les champs sont séparés par « ,, » ; un fichier qui commence par « # » est ignoré.

Le CRC est celui de l'U-Boot tel quel (CRC-16 0x1021, départ 0xFFFF) : il porte sur 4 octets
12 56 34 12 suivis du fichier, mais ne prend que ((taille arrondie à 4 + 4) & 0xFFFF) bits.

La zone est copiée de l'image complète et alignée sur 64 Ko : les octets voisins réécrits sont ceux
de l'image, donc l'image doit être celle de la flash (même U-Boot, mêmes partitions).
"""
import argparse
import hashlib
import os
import sys

TAILLE = 8 * 1024 * 1024
ZONES = {
    "app": (0x4A8000, 2400 * 1024),     # squashfs /app (ppsapp, km/start)
    "systeme": (0x40000, 0x700000 - 0x40000),  # noyau, racine et app ; ni U-Boot ni cfg
}
BLOC = 0x10000
NOM = "km03.bin"


def crc_uboot(donnees):
    d = b"\x12\x56\x34\x12" + donnees
    n = ((len(donnees) + 3) // 4 * 4 + 4) & 0xFFFF
    crc, cur, i = 0xFFFF, 0, 0
    for bit in range(n):
        if bit % 8 == 0:
            cur = d[i] << 8
            i += 1
        haut = (cur ^ crc) & 0x8000
        crc = (crc << 1) & 0xFFFF
        cur = (cur << 1) & 0xFFFF
        if haut:
            crc ^= 0x1021
    return crc


def main():
    a = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    a.add_argument("image")
    a.add_argument("dossier")
    a.add_argument("--zone", default="app")
    o = a.parse_args()
    img = open(o.image, "rb").read()
    if len(img) != TAILLE:
        sys.exit(f"l'image doit faire 8 Mo ({len(img)} octets)")
    if o.zone in ZONES:
        debut, long = ZONES[o.zone]
    else:
        debut, long = (int(x, 0) for x in o.zone.split(":"))
    fin = -(-(debut + long) // BLOC) * BLOC
    debut = debut // BLOC * BLOC
    if debut < 0x40000 or fin > TAILLE:
        sys.exit("zone hors de 0x40000..0x800000 (U-Boot jamais réécrit)")
    zone = img[debut:fin]
    os.makedirs(o.dossier, exist_ok=True)
    open(os.path.join(o.dossier, NOM), "wb").write(zone)
    txt = (f"style=mmc,,fileName={NOM},,writeAddr=0x{debut:x},,writeLen=0x{fin - debut:x},,"
           f"password=0x{crc_uboot(zone):04x},,\n")
    open(os.path.join(o.dossier, "ppsMmcTool.txt"), "w").write(txt)
    print(txt, end="")
    print(f"{NOM} : 0x{debut:x}..0x{fin:x}, sha256 {hashlib.sha256(zone).hexdigest()[:16]}…")


if __name__ == "__main__":
    main()
