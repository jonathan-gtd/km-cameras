# km03 : caméra solaire Meari/CloudEdge (Ingenic T31Z + Hi3861L)

Modèle Meari « Snap B38T » (objectif fixe, sans moteurs), plateforme différente de km01/km02 : SoC **Ingenic T31Z** (MIPS, noyau 3.10), puce
Wi-Fi **Hi3861L** en SDIO (elle garde la liaison et réveille le SoC), NOR 8 Mo, capteur **SmartSens
sc3338** (2304×1296), jauge de batterie **CW2015**. Appli d'origine : `ppsapp` (Meari).

Le firmware d'origine reste en place ; on lui ajoute :

- dans la partition `app` (image `km03-v0.1.1.bin`, construite par `tools/build_app.sh` à partir de la
  copie de la flash) : `/app/km/start`, lancé à la fin de `initrun.sh` : SSH par clé (dropbear), tunnel
  inversé vers le serveur, puis `/home/cfg/km/local.sh` ;
- dans la partition `cfg` (jffs2, écrite par SSH, `make installer`) : `local.sh`, qui remplace `ppsapp`
  à chaque réveil par nos programmes.

| Chemin | Rôle |
|---|---|
| `app/km/start` | lanceur de la partition app (SSH, tunnel, `local.sh`) |
| `app/cfg/local.sh` | à chaque réveil : MQTT, PIR, sirène, flux vers go2rtc/Frigate (prolongé tant qu'il y a du mouvement), puis coupure |
| `src/kmhi.c` | dialogue netlink avec la puce Wi-Fi : battement (sans lui, coupure en ~10 s), chien de garde, ordre de veille, infos de démarrage (cause du réveil, signal Wi-Fi), requêtes de la puce (PIR, bouton, arrachement), boutons et LED de la carte (`/dev/strnio`, `-l`), hauteur du soleil (`-e`), heure par SNTP (`-n`) |
| `src/kmimp/` | capture sc3338 et encodage H.264 par `libimp` de la caméra, horodatage incrusté (OSD), vision nocturne (filtre IR, LED infrarouges, ISP noir et blanc), photo JPEG (`-j`), publication RTSP ; `kmson.c` : son sur le haut-parleur (sirène) |
| `src/kmbat/` | jauge CW2015 en I2C (lecture seule) |
| `src/kmtap/` | bibliothèque `LD_PRELOAD` qui journalise les appels `IMP_*` de `ppsapp` (étude) |
| `br2/km03_defconfig` | Buildroot : chaîne uClibc MIPS, busybox, dropbear, strace statiques |
| `tools/build_app.sh` | image flash complète : copie d'origine, partition app refaite |
| `tools/carte_secours.py` | carte SD de réparation lue par l'U-Boot d'origine |
| `tools/installer_cfg.sh` | installe `bin/` et `local.sh` sur la caméra éveillée |
| `scripts/` | scripts Ghidra (décompilation par noms, appelants, chaînes) |

Docs : `docs/km03-video.md` (flux, MQTT, Home Assistant), `docs/km03-keepalive.md` (liaison de la
puce avec le serveur, réveil), `docs/km03-carte-secours.md` (réparation par carte SD).

Le serveur qui remplace le cloud Meari (maintien de la puce, réveil) est `kmcloud`.

La copie de la flash, ses extractions et les images construites ne sont pas dans le dépôt : elles
contiennent les identifiants du cloud d'origine et les clés SSH de la caméra.
