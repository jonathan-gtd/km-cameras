# Installer le firmware sur une caméra neuve

Pas à pas, de la caméra dans son carton à la caméra dans Home Assistant et Frigate. Le même boîtier
existe sur deux plateformes qui ne s'installent pas de la même façon : commencez par
[reconnaître la vôtre](#2-reconnaitre-la-plateforme).

| | KM01 | KM02 |
|---|---|---|
| Accès à la carte | une fois, à la pince sur la flash (CH341A) | une fois, à la console série (3 fils) |
| Ce qui est écrit | partitions `/usr` et système de la flash | rien en flash : le firmware tourne depuis la carte microSD |
| Retour au firmware d'origine | réécrire la copie de la flash | retirer la carte |
| Mises à jour ensuite | par SSH (`maj-app-ssh.sh`) | en réécrivant la carte, par SSH (`carte_km02.sh --ssh`) |

> **Testé :** sur une KM01 et une KM02. Pour KM02, l'étape 5.1 (premier passage par la console)
> n'a pas été rejouée sur une caméra neuve : la nôtre avait déjà le fichier `core_dump`. Le mot de
> passe `123456` a été vérifié sur l'empreinte du firmware d'origine (`/etc/config/shadow`).

## 1. Matériel et logiciels

- Un PC Linux (Debian ou Ubuntu), ~15 Go libres pour Buildroot.
- Une carte microSD (FAT32 ; 1 Go suffit pour KM02, plus si vous gardez les clips).
- **KM02** : un adaptateur USB-série **3,3 V** (CP210x, FT232, CH340…), trois fils, un fer à souder
  ou des pinces de test.
- **KM01** : un programmateur CH341A **modifié en 3,3 V** (la version noire d'origine met 5 V sur
  les signaux) et une pince SOIC-8, `flashrom`.
- Côté serveur : un courtier MQTT (Home Assistant) et Frigate (go2rtc) ; en option, un serveur SSH
  pour le tunnel de maintenance et [kmcloud](https://github.com/jonathan-gtd/kmcloud) pour réveiller la
  caméra depuis Home Assistant.

## 2. Reconnaître la plateforme

Ouvrez la caméra, repérez les trois pastilles TX, RX et GND de la console série sur la carte principale
(emplacement : photo à ajouter), reliez-les à l'adaptateur (TX caméra → RX adaptateur, RX → TX, GND → GND ; **pas** le 3,3 V), puis
ouvrez la console à **115200 bauds, 8N1** (`picocom -b 115200 /dev/ttyUSB0`) et alimentez la caméra.
La ligne `Kernel command line` du démarrage tranche :

- `mtdparts=spi0.0:…(APP2)…` et une bannière `FAST V1.0.07` : **KM02** → [section 5](#5-installer-sur-km02) ;
- sinon (partitions `APP` à `0x5D0000` et `ROOTFS` à `0x350000`) : **KM01** → [section 6](#6-installer-sur-km01).

KM01 se reconnaît aussi sans console, à la lecture de la flash (section 6.1) : `firmware/tools/extract_flash.py`
la décode ; sur une KM02 il échoue (autre table de partitions, `firmware/tools/extract_km02.py`).

## 3. Préparer le serveur

1. **MQTT** : un compte par caméra, nommé comme elle (`km01`, `km02`…).
2. **Frigate** : déclarer le flux que la caméra poussera et la caméra (voir README, « Configuration ») ;
   redémarrer Frigate.
3. **Réseau** : une adresse fixe pour la caméra (bail DHCP) ; conseillé : lui couper Internet sur le
   routeur (le firmware n'en a pas besoin ; NTP : la passerelle, ou `NTP_SERVEUR`).
4. **Tunnel SSH** (facultatif, indispensable avec le réveil à distance : la puce Wi-Fi refuse alors
   toute connexion entrante) : un compte sans shell sur le serveur SSH, dont la clé n'autorise que
   l'écoute sur `localhost:<port SSH>` et `<adresse>:<port web>` (voir `TUNNEL` dans
   `firmware/exemples/km.conf`). La clé de la caméra est créée à son premier démarrage
   (`/etc/jffs2/tunnel_ed25519.pub`, aussi écrite dans `/tmp/km.log`) : on l'ajoute ensuite.
5. **kmcloud** (facultatif, réveil depuis Home Assistant) : une adresse IP à lui, une option
   `--appareil=<id>=<caméra>` par caméra, et une réécriture DNS de `*.dvr163.com` vers cette adresse,
   **pour la caméra seule** (AdGuard : `||dvr163.com^$dnsrewrite=<ip kmcloud>,client=<ip caméra>`).
   L'id : les chiffres qui suivent `B1E1` dans le n° de série (section 4.3).

## 4. Construire le firmware

### 4.1 Arborescence commune (une fois pour toutes les caméras)

```
git clone https://gitlab.com/buildroot.org/buildroot.git && cd buildroot && git checkout 2026.11
make O=$HOME/km-sortie BR2_EXTERNAL=<dépôt>/br2-km km_defconfig
make O=$HOME/km-sortie
```

Résultat : `$HOME/km-sortie/target/usr`, identique pour KM01 et KM02 (la caméra reconnaît son modèle
au démarrage). La chaîne est uClibc-ng, **pas musl ni la glibc 64 bits de Debian** : sur ce noyau 4.4,
leur `clock_gettime` donne une horloge fausse.

### 4.2 Réglages de la caméra

Dans `firmware/secrets/<caméra>/` (hors dépôt), à partir de `firmware/exemples/` :

| Fichier | À remplir |
|---|---|
| `wifi.conf` | réseau 2,4 GHz (la puce ne sait pas choisir la bande : voir `veille-et-reveil-wifi.md` §6 pour la config des bornes) |
| `mqtt.conf` | courtier, compte ; `TOPIC` = nom de la caméra (obligatoire, vérifié) |
| `km.conf` | `RTSP_URL` (go2rtc), `FRIGATE_CAMERA`, `TUNNEL…`, `FUSEAU`… |
| `lieu.conf` | latitude, longitude (soleil, infrarouge) |
| `authorized_keys` | votre clé SSH publique |
| `known_hosts` | clé d'hôte du serveur du tunnel (`ssh-keyscan -t ed25519 <serveur>`) |
| `console.hash` | facultatif : empreinte crypt du mot de passe root de la console série |
| `cloud.conf` | facultatif : réveil à distance (section 4.3) |

### 4.3 Identité pour kmcloud (`cloud.conf`)

`SN` = `JA` suivi du n° gravé de la caméra, que le firmware d'origine garde dans `/etc/jffs2/BurnSN`
(ex. `B1E11234567890` → `SN=JAB1E11234567890`, id kmcloud `1234567890`). `MODELE` : `DevModel` de
`/etc/jffs2/odm/product.json` (KM02 : `B4-Q-A6`) ; le reste comme dans l'exemple. On lit ces fichiers
une fois la caméra accessible (5.3 ou 6.4) : `cloud.conf` s'ajoute donc à la seconde installation.

### 4.4 Arborescence de la caméra

```
firmware/tools/arbo_camera.sh $HOME/km-sortie/target/usr <caméra> $HOME/km-<caméra>
```

donne `$HOME/km-<caméra>/usr`. Pour la **première** installation, écartez le réveil à distance
(`SANS="cloud.conf" firmware/tools/arbo_camera.sh …`) : sans tunnel encore autorisé, vous perdriez
le SSH direct.

## 5. Installer sur KM02

### 5.1 Une seule fois : autoriser le démarrage depuis la carte

À la console série (section 2), caméra démarrée : identifiant `root`, mot de passe d'origine `123456`,
puis :

```
touch /etc/jffs2/core_dump && sync
```

C'est tout ce qui est écrit sur la caméra. Le firmware d'origine, quand ce fichier existe, monte la
carte microSD et y lance `app.out_nostrip` à la place de son application. La console série ne resservira
plus : débranchez-la et refermez la caméra.

### 5.2 Préparer la carte

Carte FAT32, sur le PC :

```
firmware/tools/carte_km02.sh $HOME/km-km02/usr /media/<carte>
```

Elle reçoit `app.out_nostrip`, `run.sh`, `secours.sh`, `km02/usr.tar`, `km02/busybox` et
`km02/secours/` (Wi-Fi + SSH seuls). Éjectez-la proprement.

### 5.3 Premier démarrage

Carte dans la caméra, alimentation coupée 5 s (batterie débranchée ou bouton), puis rallumée. En
~15 s : Wi-Fi, SSH (`ssh root@<ip>`, votre clé), appareil dans Home Assistant (découverte MQTT).
Vérifiez :

```
cat /var/run/km/modele     # km02
tail /tmp/km.log
cat /etc/jffs2/tunnel_ed25519.pub   # à autoriser sur le serveur du tunnel (section 3.4)
cat /etc/jffs2/BurnSN               # pour cloud.conf (section 4.3)
```

### 5.4 Réveil à distance

Une fois le tunnel autorisé et `cloud.conf` écrit : reconstruire l'arborescence **avec** `cloud.conf`
(4.4), puis réécrire la carte depuis le PC, caméra en marche :

```
firmware/tools/carte_km02.sh $HOME/km-km02/usr --ssh <ip>
ssh root@<ip> 'setsid sh -c "sleep 1; reboot -f" >/dev/null 2>&1 </dev/null &'
```

Ensuite, la caméra n'accepte plus de connexion directe : SSH par le tunnel
(`ssh -p <port> root@127.0.0.1` sur le serveur), et `KM_SSH_PORT=<port> carte_km02.sh … --ssh 127.0.0.1`
pour les mises à jour.

### 5.5 Dépannage KM02

- **Firmware en flash** (README, « Firmware en flash ») : la carte n'est plus lue que si elle porte
  `km02/carte` (fichier vide) ; c'est le secours si le firmware en flash ne démarre plus.
- **Rien ne démarre** (firmware sur la carte) : retirez la carte → firmware d'origine. Sur la carte, créez
  `km02/secours/forcer` : au démarrage suivant, seulement le Wi-Fi et SSH (`secours.sh`).
- **Diagnostic** : un fichier vide `km02diag/faire` sur la carte → relevé de la plateforme dans
  `km02diag/<n>/` à chaque démarrage (ralentit le démarrage : retirez-le ensuite).
- Le firmware écrit seulement ses réglages dans `/etc/jffs2` (partition de configuration d'origine).

## 6. Installer sur KM01

### 6.1 Copie de la flash d'origine

Caméra **débranchée et sans batterie**, pince sur la puce flash SPI (XMC XM25QH128, boîtier SOIC-8) :

```
flashrom -p ch341a_spi -c XM25QH128C -r flash-origine.bin
flashrom -p ch341a_spi -c XM25QH128C -r flash-controle.bin
cmp flash-origine.bin flash-controle.bin
```

Deux lectures identiques, sinon recommencez (pince mal posée). Gardez cette copie : c'est votre seul
retour arrière, et la base de l'image.

### 6.2 Image

```
firmware/tools/build_rom.py    flash-origine.bin $HOME/km-km01/usr rom.bin --seul
firmware/tools/build_rootfs.py flash-origine.bin rom.bin rom-final.bin
```

`build_rom.py` remplace la partition `/usr` (APP, `0x5D0000`) par l'arborescence et refuse un `/usr`
sans `bin/app.out` ni `km/start`. `build_rootfs.py` ajoute à la partition système (`0x350000`) la
récupération par carte SD. Le reste de la flash est recopié à l'identique.

### 6.3 Écriture

```
flashrom -p ch341a_spi -c XM25QH128C -w rom-final.bin
```

(flashrom relit et vérifie.) Retirez la pince, rebranchez la batterie.

### 6.4 Premier démarrage, réveil à distance

Comme 5.3 (`cat /var/run/km/modele` → `km01`), puis 5.4 en remplaçant la réécriture de la carte par
la mise à jour par SSH :

```
firmware/tools/maj-app-ssh.sh rom-final.bin <ip>            # simulation
firmware/tools/maj-app-ssh.sh rom-final.bin <ip> --ecrire
```

### 6.5 Dépannage KM01

`/usr` cassé : `firmware/tools/app_sd.py rom.bin <carte FAT32>`, carte dans la caméra, batterie
débranchée 5 s ; la caméra réécrit `/usr` depuis la carte (README, « Récupération par carte SD »). En
dernier recours : réécrire `flash-origine.bin` à la pince.

## 7. Vérifier

- Home Assistant : appareil « Caméra <nom> » (batterie, charge, PIR, lumière, moteurs, photo…).
- Frigate : passer devant la caméra → elle se réveille, pousse son flux, Frigate l'allume et enregistre.
- Moteurs : bouton « Calibrer » (butée droite puis haute, puis milieu).
- Réveil à distance : laisser la caméra s'endormir (« État : en veille »), bouton « Réveiller ».
