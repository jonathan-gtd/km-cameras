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

## Reste à faire

- Vérifier sur place le réveil par le bouton (cause `0x01`).
- Photo au réveil (comme km01/km02).
- Place : la partition `cfg` (448 Ko) est presque pleine ; `kmpub` (111 Ko, statique) est le plus gros.
- Mettre `local.sh` et les programmes dans la partition app (image v0.2) une fois stabilisés.
