# km03 : vidéo vers Frigate sans l'appli d'origine

km03 (Ingenic T31Z, capteur **SmartSens sc3338**, 2304×1296, I2C 0-0030) publie son flux H.264 dans
go2rtc à chaque réveil, sans `ppsapp` ni cloud Meari. Frigate le reçoit comme celui de km01/km02.

## Ce qui tourne à chaque réveil

`/app/km/start` (partition app, v0.1.1) lance `/home/cfg/km/local.sh` (partition jffs2 `cfg`, écrite par
SSH, sans toucher à la flash). Ce script :

1. attend la route par défaut (Wi-Fi prêt, ~1 s) ;
2. arrête `ppsapp` (`kill -9`) avant qu'il prenne l'ISP ;
3. lance `kmhi -d -w` : battement `55 04` chaque seconde vers la puce Wi-Fi (sans lui, elle coupe
   l'alimentation en ~10 s), chien de garde, réponses aux requêtes de la puce ;
4. MQTT (si `mqtt.conf` est là) : découverte Home Assistant, commandes retenues (2 s d'écoute avant le
   flux, puis pendant tout le réveil), état (batterie lue par `kmbat`), caméra Frigate allumée ;
5. lance `kmimp -r rtsp://192.168.2.2:8554/km03 -t <durée>` ;
6. à la fin du flux : état publié, caméra Frigate éteinte ; en mode maintenance, attend qu'il soit
   coupé ; puis ordre de veille à la puce (`kill -USR1` sur `kmhi`, commande `03`) : la caméra s'éteint et
   redort. Sans cet ordre, la puce la rallume ~30 s plus tard, en boucle (`km03-keepalive.md`).

Fichiers dans `/home/cfg/km/` : `arret` (présent : `local.sh` ne fait rien, l'appli d'origine reste),
`duree` (secondes de flux, 60 par défaut), `url`, `maint` (présent : reste allumée après le flux),
`mqtt.conf` (`HOST`, `PORT`, `USER`, `PASS`, `TOPIC`, comme km01/km02 ; copié de
`firmware/secrets/km03`). Journal : `/tmp/km.log`. Installation : `make -C km03 installer` (caméra
éveillée), qui copie `bin/` et `app/cfg/local.sh`, relit et compare chaque fichier.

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
| Caméra Frigate | `frigate/km03/enabled/set` ON pendant le flux, OFF après | comme km01/km02 |

Une commande laissée par HA (retenue) fait réveiller la caméra par kmcloud ; `local.sh` l'applique, puis
l'efface (message vide retenu). Vérifié le 16/12/2026 : durée 30 s puis 60 s, maintenance ON (reste
allumée après le flux) puis OFF (coupure 14 s plus tard).

**Batterie** (`km03/src/kmbat`) : jauge CW2015 en I2C 1-0062, sans pilote noyau, lue par `/dev/i2c-1`
(lecture seule) : `VCELL` 0x02-0x03 (14 bits, 305 µV), `SOC` 0x04-0x05, `MODE` 0x0A.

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

Options : `-o FICHIER` (H.264 brut), `-r URL`, `-t SECONDES`, `-l/-h` (taille), `-f` (i/s), `-b` (kb/s).

## Frigate (tichnou)

`/srv/data/frigate/config/config.yaml` : caméra `km03` (entrée `rtsp://127.0.0.1:8554/km03`, détection
1280×720 à 5 i/s, enregistrement sans son) et flux go2rtc `km03: ''`. La source vide est
indispensable : go2rtc essaie les sources dans l'ordre, et une source injoignable fait échouer les
clients (404) même quand la caméra publie.

## Reste à faire

- Savoir pourquoi la caméra s'est réveillée (PIR, bouton, kmcloud) : commande `24` (infos de
  démarrage) de la puce. Sans elle, pas de capteur « Mouvement » ni de photo au réveil.
- Signal Wi-Fi : `/proc/net/wireless` reste à zéro (la liaison est tenue par la puce).
- Mettre `local.sh` et les programmes dans la partition app (image v0.2) une fois stabilisés.
