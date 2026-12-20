# Firmware libre pour les caméras solaires Anyka KM01 et KM02

Firmware de remplacement pour la caméra motorisée sur batterie et panneau solaire vendue sous la
référence KM01 (application « JUAN » / EseeCloud). Il remplace l'application d'origine et son cloud :
la caméra ne parle plus qu'à votre réseau, s'intègre à **Home Assistant** (MQTT, découverte automatique)
et envoie sa vidéo à **Frigate** (go2rtc), tout en gardant la veille qui fait tenir la batterie.

Le même boîtier existe sur **deux plateformes** (voir [Deux plateformes](#deux-plateformes)) : le
firmware est commun (une seule arborescence `/usr`, qui reconnaît le modèle au démarrage) ; seuls
l'installation et quelques réglages diffèrent.

Une troisième caméra du même genre, **KM03** (Meari/CloudEdge, SoC Ingenic T31Z et puce Wi-Fi
Hi3861L), a son propre firmware dans [km03/](km03/) : vidéo vers Frigate, MQTT et Home Assistant,
réparation par carte SD. Le serveur qui remplace le cloud des trois caméras (réveil à distance) est
[kmcloud](https://git.tichnou.fr/tichnou/kmcloud).

> **À vos risques.** Sur KM01, l'installation demande une pince sur la flash SPI la première fois.
> Sur KM02, la carte SD suffit pour démarrer (rien en flash) ; on peut ensuite mettre le firmware en
> flash par SSH (partition APP2). Gardez une copie complète de la flash d'origine : c'est votre seul
> retour arrière.

## Caméra PTZ Anyka AK3918EV300L

Le dossier [`anyka-ptz/`](anyka-ptz/) contient le déclouage d'une caméra Wi-Fi motorisée sur secteur
(Anyka AK3918EV300L, application InstaView) : RTSP H.265, ONVIF avec PTZ, SSH, mise à jour par le réseau,
sans cloud. Il se construit à partir de la copie de la flash de votre propre caméra.
[`anyka-ptz/travail/`](anyka-ptz/travail/) garde les essais, scripts et notes de la mise au point.
Le même projet existe seul, en anglais : [anyka-ak3918ev300l-decloud](https://github.com/jonathan-gtd/anyka-ak3918ev300l-decloud).

## Matériel

| Élément | Détail |
|---|---|
| SoC | Anyka AK3918AV100 (ARM926EJ-S), 64 Mo de RAM, Linux 4.4 d'origine |
| Wi-Fi + alimentation | AIC8800M40B : son microcontrôleur gère la veille, le réveil (PIR, minuterie, bouton, réseau) et la batterie |
| Flash | SPI NOR 16 Mo (XMC XM25QH128) |
| Image | capteur 4 Mpx, H.265 2560×1440, JPEG |
| Autres | deux moteurs pas à pas (pan/tilt), infrarouge, lumière blanche, micro, haut-parleur, carte microSD |

## Deux plateformes

Deux caméras identiques d'aspect peuvent cacher deux plateformes. `start` les distingue par la table
de partitions (`APP2` = KM02) et écrit le modèle dans `/var/run/km/modele`.

| | KM01 | KM02 |
|---|---|---|
| Logiciel d'origine | U-Boot et DTB propres (« anyka,km01a »), appli sur partition romfs | SDK générique AK3918AV100 (U-Boot « FAST », DTB générique), appli dans un ramfs LZ4 (`APP2`) |
| Installation | flash : `/usr` (APP) et partition système, à la pince la première fois, puis par SSH | carte SD d'abord (le mode `core_dump` d'origine lance `/mnt/tf/app.out_nostrip`, qui monte notre `/usr` en mémoire, [firmware/km02](firmware/km02/)), puis **flash** par SSH : racine `ramfs4` de APP2 avec notre `/usr` (`build_app2_km02.py`, `maj-app2-km02.sh`) |
| Retour arrière | carte de récupération (`app_sd.py`) ou pince | carte portant `km02/carte` (démarrage sur la carte) ; APP2 d'origine : console série ou pince |
| Réglages persistants | `/etc/jffs2` (mtdblock8) | `/etc/jffs2` (mtdblock9) |
| Messages du MCU (pilote aic) | à `+0x1C` | à `+0x18` (détecté par kmpower) |
| Moteurs | pilote `/dev/motor` | GPIO 2,3,11,6 et 7,8,4,5 pilotés par kmmotor (même course : 3100 × 1400 demi-pas) |
| Horodatage incrusté | oui (`/dev/pp-0-0-0`) | oui (par l'ISP, `/dev/isp-param-0`, relevé avec `kmtrace -i`) |
| Photo JPEG | oui | oui (création à 92 octets, tampon réduit) |
| Identité kp2p (réveil à distance) | `JA` + n° gravé (`/etc/jffs2/BurnSN`) | idem, modèle `B4-Q-A6` |

## Ce que fait le firmware

- **Veille** : le processeur est éteint la plupart du temps ; la puce Wi-Fi le rallume sur mouvement
  (PIR), sur minuterie, sur bouton ou, en option, à distance.
- **Home Assistant** (MQTT, découverte) : photo, mouvement, batterie (% calculé depuis la tension),
  charge, lumière blanche, infrarouge (auto selon le soleil, marche, arrêt), moteurs (flèches,
  curseurs, positions mémorisées, calibrage), sirène, réglages de détection et d'énergie.
- **Vidéo vers Frigate** : la caméra pousse elle-même son flux RTSP (H.265 + son G.711) vers go2rtc
  quand elle est éveillée, avec quelques secondes de pré-enregistrement sur détection, et allume ou
  éteint la caméra dans Frigate par MQTT.
- **Éveil continu au soleil** (option) : batterie pleine et panneau qui charge, la caméra reste
  éveillée et filme en continu ; seuils de batterie et de hauteur du soleil réglables dans HA.
- **Copie des clips sur la carte SD** (option) : image `.h265` et son `.wav` par détection.
- **Horodatage incrusté** dans l'image (vidéo, clips, photos), en heure locale (`FUSEAU`), par le
  post-traitement du noyau ; interrupteur dans HA et sur la page. Protocole OSD relevé : `firmware/kmosd`.
- **Page web de réglage** servie par la caméra (busybox httpd, port 80) : image, moteurs, positions,
  éclairage, détection, énergie, système, journal ; mêmes réglages que dans HA, synchronisés dans les
  deux sens. Une page ouverte garde la caméra éveillée. Mot de passe facultatif (`WEB_UTILISATEUR`,
  `WEB_MDP`) ; en mode réveil à distance, elle passe par le tunnel SSH (`TUNNEL_WEB`).
- **Réveil à distance** (option) : avec [kmcloud](https://github.com/jonathan-gtd/kmcloud), petit
  serveur local qui remplace le cloud pour la puce Wi-Fi.
- **Maintenance** : SSH (clé seulement), tunnel SSH inversé vers un serveur de votre choix (la puce
  refuse les connexions entrantes en mode réveil à distance), mise à jour par SSH, et **récupération
  par carte SD** sans démonter la caméra.

Restent binaires (sans alternative libre sur cette puce) : chargeur de démarrage, noyau 4.4,
modules ISP / encodeur / capteur, firmware interne de la puce Wi-Fi.

## Contenu du dépôt

| Chemin | Rôle |
|---|---|
| `firmware/kmpower/` | démon d'alimentation : protocole avec le microcontrôleur de la puce Wi-Fi, veille, réveil, Wi-Fi, réveil à distance |
| `firmware/kmvideo/` | encodeurs du noyau : photo JPEG, mémoire tampon, flux RTSP publié, clips sur carte SD, horodatage |
| `firmware/kmosd/` | outil d'essai de l'incrustation (OSD) : protocole ak_pp / ion relevé dans l'appli d'origine |
| `firmware/kmaudio/` | haut-parleur (sirène, bips, WAV) et micro |
| `firmware/kmmotor/` | moteurs pas à pas : positions, rattrapage du jeu, calibrage par butées |
| `firmware/kmpub/` | client MQTT statique (publication, abonnement) |
| `br2-km/` | br2-external Buildroot et scripts communs aux deux caméras (`board/km/overlay/usr/km/`) |
| `firmware/km02/` | démarrage de KM02 depuis la carte SD (lanceur, mode secours) |
| `firmware/rootfs/` | récupération par carte SD, ajoutée à la partition système d'origine |
| `firmware/tools/` | construction des images, réglages par caméra (`arbo_camera.sh`), mise à jour par SSH, cartes SD (récupération KM01, démarrage KM02) |
| `firmware/exemples/` | fichiers de configuration commentés |
| `docs/` | protocoles relevés : microcontrôleur, veille et réveil Wi-Fi, vidéo ; `docs/tutos/` : un tuto par caméra |

## Configuration

Les réglages propres à chaque caméra vont dans `firmware/secrets/<caméra>/` (hors dépôt :
`firmware/secrets/km01/`, `firmware/secrets/km02/`), copiés dans `/usr/km/` par
`firmware/tools/arbo_camera.sh <arborescence commune>/usr <caméra> <sortie>` (le `TOPIC` de
`mqtt.conf` doit être le nom de la caméra) ; modèles commentés dans `firmware/exemples/` :

| Fichier | Contenu |
|---|---|
| `wifi.conf` | réseau Wi-Fi |
| `mqtt.conf` | courtier MQTT, nom de l'appareil |
| `km.conf` | go2rtc (`RTSP_URL`), Frigate, batterie, éveil au soleil, NTP, tunnel SSH, page web, carte SD |
| `lieu.conf` | latitude et longitude (soleil) |
| `cloud.conf` | facultatif : réveil à distance par kmcloud |
| `authorized_keys`, `known_hosts`, `console.hash` | clés SSH, clé d'hôte du serveur du tunnel, mot de passe de la console série |

Les réglages courants (seuils, durée d'enregistrement, options) se changent ensuite dans Home
Assistant ; la caméra les garde dans sa partition de configuration.

Côté Frigate, déclarez le flux publié par chaque caméra et utilisez-le comme entrée (ici km01 ; km02
de même) :

```yaml
go2rtc:
  streams:
    km01: ""                                              # flux poussé par la caméra
    km01_h264: ffmpeg:km01#video=h264#audio=aac#hardware  # facultatif : navigateurs sans H.265
cameras:
  km01:
    ffmpeg:
      input_args: preset-rtsp-restream
      output_args:
        record: preset-record-generic-audio-aac
      inputs:
        - path: rtsp://127.0.0.1:8554/km01
          roles: [record, detect]
```

Avec kmcloud, une option `--appareil=<id>=<caméra>` par caméra, et une réécriture DNS de
`*.dvr163.com` vers kmcloud pour chacune.

## Construction et installation

**Pas à pas depuis une caméra neuve, selon sa plateforme : [docs/installation.md](docs/installation.md).**

**Au quotidien (Home Assistant, SSH, mise à jour, secours), un petit tuto par caméra :
[KM01](docs/tutos/km01.md), [KM02](docs/tutos/km02.md), [KM03](docs/tutos/km03.md).**
Résumé :

L'arborescence `/usr` est construite une fois par Buildroot, pour les deux caméras ; chaque caméra
reçoit ensuite ses réglages (`arbo_camera.sh`).

### KM01

1. **Copie de la flash d'origine** (pince sur la flash, CH341A, `flashrom -c XM25QH128C -r`) :
   gardez-la précieusement, elle sert aussi de base aux images.
2. **Binaires** : chaque programme se compile avec la chaîne Anyka (`firmware/kmpower/build.sh` en
   exemple) ou par Buildroot (`make BR2_EXTERNAL=…/br2-km km_defconfig && make`) ; uClibc-ng
   obligatoire (musl donne une horloge monotone fausse sur ce noyau).
3. **Image** : rassemblez le contenu de `/usr` (binaires, `overlay/usr/km/`, vos fichiers de
   configuration), puis :
   ```
   firmware/tools/build_rom.py   flash-origine.bin <dossier /usr> rom.bin --seul
   firmware/tools/build_rootfs.py flash-origine.bin rom.bin rom-final.bin
   ```
   `build_rom.py` refuse un `/usr` sans `bin/app.out` ni `km/start` (rien ne démarrerait).
4. **Première installation** : à la pince, zones APP (`0x5D0000`) et partition système (`0x350000`).
5. **Mises à jour** : par SSH, `firmware/tools/maj-app-ssh.sh rom.bin <ip> --ecrire` (relit et
   vérifie chaque bloc), ou par la carte SD.

#### Récupération par carte SD

Si la partition `/usr` est cassée, sans démonter la caméra :
`firmware/tools/app_sd.py rom.bin <carte FAT32>` puis carte dans la caméra et batterie débranchée
5 s. Au démarrage, la caméra réécrit `/usr` depuis la carte, vérifie, renomme le témoin
`km01/recovery` en `recovery.fait` et redémarre ; journal dans `km01/recovery.log` (lumière blanche
allumée pendant l'écriture, clignotante en cas d'échec).

### KM02

Rien n'est écrit en flash : `/etc/jffs2/core_dump` (posé une fois à la console série, root / `123456`) fait lancer
au firmware d'origine `/mnt/tf/app.out_nostrip`, s'il est sur la carte.

```
firmware/tools/arbo_camera.sh <arbo commune>/usr km02 <sortie>
firmware/tools/carte_km02.sh <sortie>/usr <racine de la carte FAT32>   # ou --ssh <ip> : caméra en marche
```

La carte reçoit `app.out_nostrip`, `run.sh`, `secours.sh`, `km02/usr.tar` (l'arborescence),
`km02/busybox` et `km02/secours/`. Au démarrage, `run.sh` extrait l'arborescence en mémoire, la monte
sur `/usr` avec les modules du noyau de KM02 et lance `/usr/km/start` : 13 s du réveil au SSH. Si
l'arborescence manque ou si `km02/secours/forcer` existe, `secours.sh` ne lance que le Wi-Fi et SSH.
Sans carte (et sans firmware en flash), la caméra redémarre sur son firmware d'origine. `km02diag/faire`
sur la carte : relevé de la plateforme dans `km02diag/<n>/` à chaque démarrage.

#### Firmware en flash (démarrage sans carte)

```
firmware/tools/build_app2_km02.py <flash d'origine km02> <sortie>/usr app2.bin
firmware/tools/maj-app2-km02.sh app2.bin <ip>              # simulation
firmware/tools/maj-app2-km02.sh app2.bin <ip> --ecrire     # KM_SSH_PORT=<port> pour un tunnel
```

APP2 commence par un en-tête texte (`S\n2048\n[nom]…`) ; le chargeur rapide du SPL décompresse
`ramfs4.cpio.lz4` (LZ4 « legacy », un bloc) comme racine (initrd, 8 Mo au plus). `build_app2_km02.py` ne
change que ce flux, à la même place et à la même longueur : `app.out` d'origine retiré (sinon plus de
8 Mo), notre arborescence dans `/kmusr/usr`, `rcS` qui lance `/etc/init.d/km` (même démarrage que
`run.sh`). Une carte portant `km02/carte` (avec `app.out_nostrip`) fait démarrer sur la carte : secours
sans pince, tant que APP2 démarre. `maj-app2-km02.sh` n'écrit que les blocs différents, morceau par
morceau (la caméra n'a qu'une dizaine de Mo libres), relit chacun puis la partition entière.

## Licence

GPL-2.0-or-later (voir `LICENSE`). Les binaires du firmware d'origine ne font pas partie du dépôt.
