# km03 : vidéo vers Frigate sans l'appli d'origine

km03 (Ingenic T31Z, capteur **SmartSens sc3338**, 2304×1296, I2C 0-0030) publie son flux H.264 dans
go2rtc à chaque réveil, sans `ppsapp` ni cloud Meari. Frigate le reçoit comme celui de km01/km02.

## Ce qui tourne à chaque réveil

`/app/km/start` (partition app, v0.1.1) lance `/home/cfg/km/local.sh` (partition jffs2 `cfg`, écrite par
SSH, sans toucher à la flash). Ce script :

1. attend la route par défaut (Wi-Fi prêt, ~1 s) ;
2. arrête `ppsapp` (`kill -9`) avant qu'il prenne l'ISP ;
3. lance `kmhi -d -w` : battement `55 04` chaque seconde vers la puce Wi-Fi (sans lui, elle coupe
   l'alimentation en ~10 s), chien de garde, réponses aux requêtes de la puce ; au lancement, il demande
   les infos de démarrage (commande `24`) et les écrit dans `/tmp/km/bootinfo` ; il compte dans
   `/tmp/km/pir` les signaux PIR de la puce ;
   puis `kmhi -n` met l'horloge à l'heure par SNTP (passerelle 192.168.2.1, comme km01/km02 ; sans cela,
   la caméra se croit le 31/12/2015) ;
4. MQTT (si `mqtt.conf` est là) : découverte Home Assistant, commandes retenues (2 s d'écoute avant le
   flux, puis pendant tout le réveil), état (batterie lue par `kmbat`), caméra Frigate allumée ;
5. lance `kmimp -r rtsp://192.168.2.2:8554/km03 -t <durée> -s 3` (horodatage incrusté ; `-s 0` si le
   fichier `sans_osd` existe) ; tant que le PIR voit du mouvement, le flux repart pour 30 s (5 min au
   plus) ;
6. à la fin du flux : état publié, caméra Frigate éteinte ; en mode maintenance, attend qu'il soit
   coupé ; laisse finir une sirène en cours ; puis ordre de veille à la puce (`kill -USR1` sur `kmhi`, commande `03`) : la caméra s'éteint et
   redort. Sans cet ordre, la puce la rallume ~30 s plus tard, en boucle (`km03-keepalive.md`).

Fichiers dans `/home/cfg/km/` : `arret` (présent : `local.sh` ne fait rien, l'appli d'origine reste),
`duree` (secondes de flux, 60 par défaut), `sans_pir` (présent : détecteur PIR coupé), `sirene_duree` (30 s), `sirene_son` (`police`,
`pompiers`, `alerte`), `sirene_volume` (100), `sans_osd` (présent : pas d'horodatage), `url`, `maint` (présent : reste allumée après le flux),
`mqtt.conf` (`HOST`, `PORT`, `USER`, `PASS`, `TOPIC`, comme km01/km02 ; copié de
`firmware/secrets/km03`). Journal : `/tmp/km.log`. Installation : `make -C km03 installer` (caméra
éveillée), qui copie `bin/` et `app/cfg/local.sh`, relit et compare chaque fichier (un fichier déjà
identique n'est pas réécrit : la partition n'a plus la place de la copie provisoire de `kmpub`).

**Revenir à l'appli d'origine** : `ssh km03 'touch /home/cfg/km/arret'` pendant un réveil (la caméra
reste éveillée au moins 60 s, SSH disponible dès 2 s de démarrage).

## MQTT et Home Assistant

Compte EMQX `km03`, sujets `km03/…`, appareil HA `km03` (le même que celui des entités de kmcloud :
bouton Réveiller, liaison de veille, état). Busybox de km03 sans `sed` ni `grep` : `local.sh` n'utilise
que le shell, `kmpub -l` (une connexion pour plusieurs messages, retenus) et `kmpub -S`.

| Entité HA | Sujet | Source |
|---|---|---|
| Flux vidéo | `km03/flux` (ON/OFF) | `local.sh`, autour de `kmimp` |
| Batterie, Tension batterie | `km03/power` `{"volt":mV,"pct":%,…}` | `kmbat` |
| Durée du flux au réveil (10-600 s) | `km03/duree`, commande `km03/duree/set` | fichier `duree` |
| Mode maintenance | `km03/maint`, commande `km03/maint/set` | fichier `maint` |
| Horodatage incrusté | `km03/osd`, commande `km03/osd/set` (au flux suivant) | fichier `sans_osd` |
| Cause du réveil, Signal Wi-Fi, Batterie (selon la puce) | `km03/demarrage` (JSON de `/tmp/km/bootinfo`) | puce Wi-Fi, commande `24` |
| Mouvement (PIR) | `km03/mouvement` (ON/OFF) | puce Wi-Fi : cause du réveil `0x02`, puis requêtes `05` |
| Détection PIR | `km03/pir`, commande `km03/pir/set` | fichier `sans_pir`, commande `16` de la puce à chaque réveil |
| Sirène | `km03/sirene`, commande `km03/sirene/set` (ON/OFF) | `kmson` |
| Durée, Son, Volume de la sirène | `km03/sirene_duree`, `km03/sirene_son`, `km03/sirene_volume` (+ `/set`) | fichiers `sirene_*` |
| Caméra Frigate | `frigate/km03/enabled/set` ON pendant le flux, OFF après | comme km01/km02 |
| Photo, Prendre une photo | `km03/photo` (JPEG retenu), commande `km03/snap/set` | `kmimp -j` (2 s après le début du flux, et à la demande) |
| Infrarouge (auto, marche, arret), Vision nocturne | `km03/infrarouge/mode` (+ `km03/infrarouge/set`), `km03/vision_nocturne` | fichier `ir`, `/tmp/km/nuit`, `kmimp` |
| LED d'état | `km03/led`, commande `km03/led/set` | fichier `sans_led`, `kmhi -l` |
| Bouton (événement `appui`, `reset_court`, `reset_long`, `bouton1`, `bouton2`) | `km03/bouton` (non retenu) | requête `04` de la puce, boutons du T31 |
| Arrachement | `km03/arrachement` | cause du réveil `0x20`, requête `1c` de la puce |
| Réveils PIR | `km03/pir_cnt` | fichier `reveils_pir` |
| Serveur NTP | `km03/ntp`, commande `km03/ntp/set` (vide : la passerelle) | fichier `ntp` |
| Charge | `km03/alim` (0 non, 1 en charge, 2 chargée, 3 en charge) | puce Wi-Fi, réponse au maintien (`/tmp/km/puce`) |
| Mode économie | `km03/eco` | sous 3650 mV sans charge (comme km01) |
| Éveil continu au soleil, seuils, Éveil continu actif | `km03/soleil`, `km03/bat_eveil`, `km03/bat_veille`, `km03/soleil_eveil`, `km03/soleil_veille` (+ `/set`), `km03/continu` | fichiers du même nom |
| Copie des clips sur carte SD, Carte SD (Mo libres) | `km03/sd` (+ `/set`), `km03/sd_libre` | fichier `sans_sd`, `kmhi -f` |

Une commande laissée par HA (retenue) fait réveiller la caméra par kmcloud ; `local.sh` l'applique, puis
l'efface (message vide retenu). Vérifié le 16/12/2026 : durée 30 s puis 60 s, maintenance ON (reste
allumée après le flux) puis OFF (coupure 14 s plus tard).

**Batterie** (`km03/src/kmbat`) : jauge CW2015 en I2C 1-0062, sans pilote noyau, lue par `/dev/i2c-1`
(lecture seule) : `VCELL` 0x02-0x03 (14 bits, 305 µV), `SOC` 0x04-0x05, `MODE` 0x0A.

**Infos de démarrage** (commande `24` de la puce, 32 octets ; décodage relevé dans ppsapp,
`apps/pps_syslink_msg.c`) : octets 0-2 date de version, 3-5 version (2.6.0), 6 cause du réveil, 7 état
du réseau, 8 état de la batterie, 9 batterie en % (selon la puce), 12-15 signal Wi-Fi (dBm), 16-19 une
horloge de la puce (quelques milliers de secondes : pas une date), 20 fournisseur, 30-31 somme de
contrôle des octets 0-29. **Cause du réveil, en bits** (`FUN_0042df0c` de ppsapp, `pps_event_mng.c`) :
`0x02` PIR (événement 7), `0x01` bouton (événement 8, appel), `0x20` arrachement (événement 9),
`0x08` réveil à distance (kmcloud, vu à chaque essai), `0xc0` réveil qui garde la caméra 30 s (réseau).
HA affiche « code N » pour un autre code.

**PIR, caméra allumée** : la puce envoie une requête `55 01 SEQ 00 … | 55 xx 05 00 00 00 08 00`
(commande `05`, sans données) toutes les ~3 s tant que le détecteur voit du mouvement (vérifié le
16/12/2026 : 7 requêtes pendant qu'on passait la main devant). `kmhi` y répond comme à toute requête
et incrémente `/tmp/km/pir` ; `local.sh` publie `km03/mouvement` ON au premier signal, OFF après 15 s
sans signal (republié toutes les 20 s : sans message, EMQX coupe `kmpub -l` au bout de 45 s).
L'activation (commande `16`, `{u32 1|0}`) est envoyée à chaque réveil selon l'interrupteur « Détection
PIR » (`kmhi -p 1101 16 01000000` : autre identifiant netlink que le démon, pour recevoir la réponse).
La sensibilité (commande `15`, `{3, sens, impulsion}`) n'est pas touchée : réglée par l'appli d'origine,
la puce la garde.

**Réveil par le PIR, vérifié le 16/12/2026** : à 07:01 et 07:04, km03 s'est réveillée seule, cause
« mouvement (PIR) » ; le flux de 07:01 a été prolongé tant que le PIR voyait du mouvement (171 s au lieu
de 60). Aucun réveil intempestif le reste de la journée.

## Sirène et haut-parleur (`km03/src/kmimp/kmson.c`)

La sirène d'origine (`device/pps_device_alarm.c`) n'est qu'un son joué en boucle sur le haut-parleur :
`/app/sound/police_siren.g711u`, `fire_siren.g711u` ou `warning.wav` (G.711 µ-law, 8 kHz mono).
`kmson [-v VOLUME] [-d SECONDES] FICHIER` fait de même, comme `libppsmedia` : ampli allumé par
l'ioctl `0x40044701` de `/dev/strnio` sur la broche `AcShdn` (`{char nom[20]; int valeur}`, 1 = allumé,
`pps_media_set_amplifier_pwr`), puis sortie audio 0 de `libimp`, voie 0 (`IMP_AO_SetPubAttr` 8000 Hz,
16 bits, mono, 20 trames de 400 échantillons ; `SetVol` -30…120 ; `SendFrame` bloquant ;
`FlushChnBuf` puis attente de la file, qui sinon est perdue). `SendFrame` « bloquant » refuse en fait
une trame quand la file est pleine (20 trames) : la trame est renvoyée toutes les 20 ms, comme ppsapp.
La durée est comptée en échantillons (son coupé net). SIGTERM arrête. Vérifié le 16/12/2026 : entendu
sur place, volumes 40 et 90 distincts ; sirène commandée depuis HA caméra endormie : réveil en 4 s,
son joué, état « off » publié à la fin.

**Modèle** : le noyau affiche « Snap B38T » (carte `SNB26S_T1_V10`, `SNB38T_T1_V11_SC10`) : gamme Meari
à objectif fixe, sans moteurs (le pilote `strnio` ne crée pas de moteur, ppsapp a `device not support
ptz` pour ce cas). Ni lumière blanche connue.

## kmimp (`km03/src/kmimp`)

Programme C lié aux bibliothèques **de la caméra** (uClibc 0.9.33 et `libimp` 1.1.3 du SDK T31, dans
`dumps/km03-extrait`), pas à la uClibc-ng de notre chaîne : deux libc ne cohabitent pas dans un
processus. Le `Makefile` lie à la main `crt1.o` de notre chaîne avec les `.so` de la caméra
(`libimp`, `libalog`, `librt`, `libm`, `libpthread`, `libdl`, `libc`) et l'interpréteur
`/lib/ld-uClibc.so.0`. Lancement : `LD_LIBRARY_PATH=/app/lib`.

Chaîne : `IMP_ISP_Open` → `AddSensor` (sc3338, 0x30) → `EnableSensor` → `IMP_System_Init` →
`EnableTuning` → source d'images 0 (NV12 = 10, 15 i/s) → encodeur (groupe 0, canal 0,
`SetDefaultParam` : AVC Main = 77, CBR = 1, 1500 kb/s, GOP 2 s) → `Bind` → `StartRecvPic` →
`PollingStream`/`GetStream`.

Structures relevées dans `libimp` (messages de débogage et décompilation, `decompile/km03-imp`) :
`IMPFSChnAttr` 0x50 octets, `IMPEncoderChnAttr` 0x70, paquet de flux 32 octets (`offset`, `length`,
horodatage 64 bits en µs…), tampon circulaire (un paquet peut repartir au début). Les journaux de
`libimp` partent vers `/dev/log_main` (logcat absent) : utiliser `strace` pour voir ce qui échoue.

Publication RTSP (`rtsp.c`) : ANNOUNCE (SDP avec SPS/PPS), SETUP en TCP entrelacé, RECORD, RTP
selon la RFC 6184 (STAP-A pour SPS/PPS, FU-A au-delà de 1400 octets). La session s'ouvre à la
première image I et se rouvre après une coupure (image I demandée).

**Horodatage** (OSD de `libimp`, comme ppsapp, structures relevées dans `libppsmedia.so`,
`decompile/km03-media/osd.c`) : `IMP_OSD_SetPoolSize(0x80000)` avant `IMP_System_Init`, groupe OSD 0
inséré entre la source et l'encodeur (`FS → OSD (4) → ENC`), région image (type 5) en 16 bits ARGB1555
(format `0x19` : bit 15 opaque ; 0 transparent, `0xffff` blanc, `0x8000` noir), redessinée chaque
seconde (`IMP_OSD_UpdateRgnAttrData`). Texte « 16/12/2026 01:51:17 », police 8×16 du noyau ×3, en haut
à gauche, blanc cerné de noir (même police et même format que kmvideo sur km01/km02). En cas d'échec
d'une étape OSD, la vidéo part sans horodatage. Vérifié le 16/12/2026 sur une image prise dans go2rtc.

Options : `-o FICHIER` (H.264 brut), `-r URL`, `-t SECONDES`, `-l/-h` (taille), `-f` (i/s), `-b` (kb/s),
`-s ÉCHELLE` (horodatage, 3 par défaut, 0 : sans).

## Frigate (tichnou)

`/srv/data/frigate/config/config.yaml` : caméra `km03` (entrée `rtsp://127.0.0.1:8554/km03`, détection
1280×720 à 5 i/s, enregistrement sans son) et flux go2rtc `km03: ''`. La source vide est
indispensable : go2rtc essaie les sources dans l'ordre, et une source injoignable fait échouer les
clients (404) même quand la caméra publie.

## Vision nocturne, LED et boutons (`/dev/strnio`, relevé dans ppsapp et libppsmedia)

Le pilote `strnio` de la carte se commande par ioctl (structure `{int n; int valeur}`) :

| ioctl | Rôle |
|---|---|
| `0x80045202` `{0, 1\|0}` | filtre infrarouge retiré (nuit) ou en place (jour) |
| `0x80044602` `{0, 1\|0}` | LED infrarouges |
| `0x80044c02` `{n, 1\|0}` / `0x40044c01` | LED `n` : 0 bleue, 1 rouge (lecture) ; la LED 3 (projecteur sur d'autres modèles) n'éclaire rien ici |
| `0x40044202` `{masque}` | boutons câblés au T31 : bit 0 « reset », 1 « axp228 », 2 « doorbell » (noms de ppsapp) |
| `0x40044701` `{"AcShdn", 1\|0}` | ampli du haut-parleur (voir Sirène) |

- **Vision nocturne** (vérifiée le 16/12/2026 : image noire, moyenne 4/255, puis noir et blanc net, 101/255) :
  `kmimp` lit `/tmp/km/nuit` chaque seconde et applique filtre IR, LED infrarouges et
  `IMP_ISP_Tuning_SetISPRunningMode` (1 = nuit, noir et blanc), comme `pps_media_ircut` ; tout repasse en
  jour à la fin du flux. `local.sh` écrit `/tmp/km/nuit` au réveil puis chaque minute : en `auto`, nuit
  quand le soleil est sous `SEUIL` degrés (-2 par défaut, `kmhi -e LAT LON`, même calcul que kmpower de
  km01, `lieu.conf` pris dans `firmware/secrets/km03`). L'appli d'origine décide d'après l'exposition de
  l'ISP, avec des seuils par capteur qu'on n'a pas relevés.
- **LED** : bleue allumée quand le réseau est là, rouge sinon (comme ppsapp avec `led_enable`), rouge
  pendant la sirène, clignotements pour accuser un appui ; éteintes avec « LED d'état » coupée et en veille.
- **Boutons** : la puce Wi-Fi envoie la requête `04` à chaque appui sur le bouton (et réveille avec la
  cause `0x01`) → événement `appui`. Le bouton reset du T31 (bit 0) est suivi par `kmhi -d` : appui court
  → mode maintenance marche/arrêt (2 clignotements bleus : marche, rouges : arrêt) ; 3 s ou plus (comme
  l'appli d'origine) ou requête `01` de la puce → réglages d'usine de ce firmware (fichiers de réglage
  effacés, `mqtt.conf` et `lieu.conf` gardés, 5 clignotements rouges). Marche/arrêt : géré par la puce
  Wi-Fi elle-même, Linux ne reçoit rien à notre connaissance. **Appuis réels pas encore vérifiés sur
  place** (simulés en écrivant les compteurs de `/tmp/km`).
- **Arrachement** : requête `1c` (octet 8 = état) et cause du réveil `0x20`.
- Compteurs de `kmhi -d` dans `/tmp/km` : `rCMD` (« nombre octet » par requête de la puce : `r05` PIR,
  `r04` bouton, `r01` reset, `r1c` arrachement) et `boutonN` (« nombre durée_ms »).

## Photo

`kmimp -j FICHIER` ajoute un canal JPEG à l'encodeur (profil `4 << 24`, QP fixe 25, comme les exemples
Ingenic) : une photo 2 s après le début de chaque flux, puis à chaque `/tmp/km/photo_demande`. La
surveillance de `local.sh` l'envoie retenue sur `km03/photo` (entité caméra « Photo », comme km01). Sans
flux en cours, « Prendre une photo » lance `kmimp` 5 s. Vérifié le 16/12/2026 (2304x1296, ~90 Ko, avec
l'horodatage).

## Éveil continu au soleil, charge, mode économie (comme km01)

- La puce Wi-Fi répond au maintien (toutes les 9 s) par réseau, ?, **état d'alimentation**, batterie %,
  signal (`apps/pps_syslink_msg.c`) ; `kmhi -d` l'écrit dans `/tmp/km/puce`. ppsapp traduit l'état
  0 → batterie, 1 → en charge, 2 → chargée (en charge à 100 %), 3 → compté aussi comme charge ; la
  signification exacte de 3 (panneau solaire ?) n'est pas vérifiée.
- **Mode économie** : batterie (kmbat) sous 3650 mV sans charge → plus de sirène (sauf maintenance), de
  flux prolongé par le PIR ni d'éveil continu.
- **Éveil continu au soleil** (seuils et valeurs par défaut de km01 : 90 %, 75 %, 10°, 5°) : après le
  flux du réveil, si l'option est active, la batterie ≥ « Batterie pour s'éveiller » et le soleil
  ≥ « Soleil pour s'éveiller » (sans condition de charge depuis le 17/12), la caméra reste éveillée et filme sans fin
  (tranches de 10 min, une photo toutes les 10 min) ; contrôle chaque minute, sortie sous « Batterie
  pour se rendormir » ou « Soleil pour se rendormir », en mode économie ou option coupée. Logique testée
  hors caméra sur tous les cas ; pas encore vu en vrai (la nuit et à l'intérieur, la puce dit « batterie »).
  Seuil du soleil selon son sens (0.14.6, 17/12) : « Soleil pour s'éveiller » avant midi solaire (il
  monte), « Soleil pour se rendormir » après (il descend) ; midi solaire ≈ 12 h UTC - 4 min par degré de
  longitude est. Jonathan : -10° (10° avant le lever) et -5° (5° après le coucher). Sans ça, -10° / -5°
  faisait entrer puis sortir aussitôt le matin (vu le 17/12 sur km01 avec -10° / 5°). L'automatisation
  `km03_eveil_soleil` suit la même règle avec l'attribut `rising` de `sun.sun`.

## Nouvelles régulières (17/12)

- Éveillée, la caméra publie toutes les 5 min `km03/power` (kmbat), `km03/rssi` (4e champ de
  `/tmp/km/puce`) et `km03/vu` (heure Unix) ; charge et mode économie chaque minute. Entités « Signal
  Wi-Fi » (sur `km03/rssi`, plus sur `demarrage`) et « Dernier contact » (horodatage).
- Endormie, elle ne peut rien dire : l'automatisation HA `km03_releve` (toutes les heures à h15, si
  « Dernier contact » a plus de 45 min) laisse la commande retenue `km03/releve/set` puis la réveille
  par kmcloud. `local.sh` voit `releve` dans les 2 s après le départ : si le réveil est « à distance »
  seul (bits 0x08 sans 0x01/0x02) et sans mouvement, pas de flux (5 s, état publié, veille) ; sinon
  flux normal. L'éveil continu reste possible après un relevé (la caméra Frigate est alors allumée).
- L'automatisation `km03_eveil_soleil` tient l'éveil continu pour fini si « Dernier contact » a plus de
  15 min (un « Éveil continu actif » resté vrai après une panne la bloquait le 17/12).

## Carte SD

Le lecteur existe (`jzmmc_v1.2.0`, `vfat` dans le noyau) mais aucune carte n'était insérée le 16/12.
`local.sh` monte `mmcblk0p1` (ou `mmcblk0`) sur `/tmp/sd` en créant le nœud d'après `/proc/partitions`, et
`kmimp -o` écrit un clip H.264 brut par flux dans `km03/AAAAMMJJ-HHMMSS.h264` (lisible par VLC ou
ffmpeg), en effaçant les plus anciens sous 200 Mo libres. **Pas testé avec une carte.**

## Place dans la partition cfg

`kmhi`, `kmbat` et `kmpub` sont liés à la uClibc 0.9.33 de la caméra (comme `kmimp`) au lieu d'être
statiques : 85 + 42 + 111 Ko → 29 + 3 + 8 Ko. Symboles vérifiés contre `libc.so.0` et `librt.so.0` de la
copie de flash, essais à chaud depuis `/tmp` (netlink, I2C, MQTT) avant l'installation.

## Reste à faire

- Vérifier sur place les boutons (appui, reset court et long, marche/arrêt) et les couleurs des LED.
- Sensibilité PIR (commande `15` {03, sens, impulsion}) : la table niveau → valeurs dépend du modèle
  dans ppsapp, pas encore identifiée pour le Snap B38T ; faux réveils PIR.
- Comme km01 encore absent : page web (pas de serveur HTTP dans la busybox de la caméra), son des
  clips (micro non exploité). Moteurs : aucun (Snap B38T fixe : ni pilote, ni module, ni périphérique).
- Tester la carte SD et l'éveil continu au soleil en vrai.
- Mettre `local.sh` et les programmes dans la partition app (image v0.2) une fois stabilisés.
