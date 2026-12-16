# km03 : réparation par carte SD

L'U-Boot d'origine de km03 sait réécrire une zone de la flash depuis la carte SD. Aucune pince,
aucun UART : il suffit de la carte et du bouton reset. Validé le 15/12/2026 (v0.1 → v0.1.1, zone app).

## Procédure

1. Préparer les fichiers (sur Orion) à partir d'une image complète de 8 Mo qui garde le SSH :

   ```
   python3 -I km-firmware/km03/tools/carte_secours.py km-firmware/km03/km03-vX.bin <dossier>
   ```

   Par défaut, seule la zone app est réécrite (`--zone app`, 0x4A0000–0x700000 après alignement sur
   64 Ko). `--zone systeme` prend aussi le noyau et la racine (0x40000–0x700000). U-Boot, `cfg`
   (réglages, Wi-Fi) et `sysflg` ne sont jamais touchés.
2. Copier `km03.bin` et `ppsMmcTool.txt` à la racine d'une carte FAT32. Si la caméra marche encore :
   carte dans km03, puis `ssh root@<ip> 'cat > /mnt/mmc01/km03.bin' < km03.bin` (idem pour le .txt),
   relire, puis `umount /mnt/mmc01`.
3. Batterie débranchée, **tenir reset enfoncé**, rebrancher la batterie, lâcher après 3 s.
4. La LED clignote 5 fois (fichier lu), la caméra écrit (environ une minute) puis redémarre seule.

Sans bouton enfoncé, la carte est ignorée : on peut la laisser dans la caméra.

## Fonctionnement (relevé dans `boot.bin`, Ghidra : `km-firmware/decompile/km03-uboot/`)

- Avant l'autoboot, U-Boot lit le GPIO PB30 (62) trois fois en 30 ms ; s'il est bas (reset
  enfoncé), il lance la commande `mmcboot`.
- `mmcboot` lit `ppsMmcTool.txt` (1 Ko au plus, ignoré s'il commence par `#`). Champs séparés par
  `,,` : `style=`, `fileName=`, `writeAddr=`, `writeLen=`, `password=` (hexadécimal).
- `style=mmc` : `fatload mmc 0 0x80600004 <fileName>`, contrôle de `password`, puis
  `sf probe 0`, `sf erase <writeAddr> <writeLen>`, `sf write 0x80600004 <writeAddr> <writeLen>`,
  reset. `style=tftp` fait de même par TFTP ; `style=upgrade` lit un paquet `upgrade.bin`
  (magie `NRTS` ou `02KH`, entrées nommées `u-boot.bin`, `tag.bin`, `encrypt.bin`, `uImage`,
  `rootfs.img`, `app.img`, `mcu.bin`).
- `password` est un CRC-16 (polynôme 0x1021, départ 0xFFFF) calculé sur `12 56 34 12` suivi du
  fichier, mais seulement sur `((taille arrondie à 4 + 4) & 0xFFFF)` bits : `carte_secours.py`
  reproduit ce calcul tel quel.
- Un fichier `console` sur la carte peut changer la console série (non essayé).

## Carte de la flash (8 Mo)

| Zone | Début | Taille |
|---|---|---|
| boot (U-Boot) | 0x000000 | 0x40000 |
| tag | 0x040000 | 0x58000 |
| enc | 0x098000 | 0x10000 |
| noyau | 0x0A8000 | 0x280000 |
| rootfs | 0x328000 | 0x180000 |
| app | 0x4A8000 | 0x258000 |
| mcu (présumé, taille max. vue dans U-Boot) | 0x700000 | 0x80000 |
| cfg | 0x780000 | 0x70000 |
| sysflg | 0x7F0000 | 0x10000 |
