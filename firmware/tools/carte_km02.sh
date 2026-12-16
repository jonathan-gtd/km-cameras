#!/bin/sh
# Contenu de la carte SD de km02 (le firmware démarre depuis la carte, rien en flash) :
#   carte_km02.sh <arbo>/usr <dossier>      prépare <dossier> (racine de la carte)
#   carte_km02.sh <arbo>/usr --ssh <hôte>   l'écrit directement sur la carte de la caméra en marche
#                                           (/mnt/tf), par SSH root (clé ~/.ssh/km01_ed25519 ; KM_SSH_PORT=2223
#                                           avec 127.0.0.1 : par son tunnel, en mode réveil à distance)
# <arbo>/usr vient de arbo_camera.sh <commune> km02 <arbo>. Fichiers posés :
#   app.out_nostrip, run.sh, secours.sh   (firmware/km02/sd)
#   km02/usr.tar, km02/busybox            firmware
#   km02/secours/{kmpower,dropbear,busybox,wifi.conf,authorized_keys}   mode secours (Wi-Fi + SSH)
# La carte garde ses autres fichiers (dossier km01/ de secours de l'autre caméra, clips…).
set -e
[ $# -ge 2 ] || { echo "usage : $0 <arbo>/usr <dossier> | $0 <arbo>/usr --ssh <hôte>" >&2; exit 2; }
U=$1; shift
D=$(dirname "$(readlink -f "$0")")/..
[ -x "$U/km/start" ] && [ -x "$U/bin/busybox" ] && [ -x "$U/bin/kmpower" ] || { echo "$U : arborescence incomplète" >&2; exit 1; }
T=$(. "$U/km/mqtt.conf" 2>/dev/null; echo "$TOPIC")
[ "$T" = km02 ] || { echo "$U : réglages de « $T », pas de km02 (arbo_camera.sh … km02 …)" >&2; exit 1; }
O=$(mktemp -d); trap 'rm -rf "$O"' EXIT
mkdir -p "$O/km02/secours"
cp "$D/km02/sd/app.out_nostrip" "$D/km02/sd/run.sh" "$D/km02/sd/secours.sh" "$O/"
tar -C "$(dirname "$U")" --owner=0 --group=0 --numeric-owner -cf "$O/km02/usr.tar" usr
cp "$U/bin/busybox" "$O/km02/busybox"
cp "$U/bin/kmpower" "$U/bin/busybox" "$U/sbin/dropbear" "$U/km/wifi.conf" "$U/km/authorized_keys" "$O/km02/secours/"
(cd "$O" && find . -type f | sort | xargs sha256sum) > "$O.sha256" && mv "$O.sha256" "$O/km02/sha256"
if [ "$1" = --ssh ]; then
	H=$2; P=${KM_SSH_PORT:-22}
	S="ssh -i $HOME/.ssh/km01_ed25519 -o UserKnownHostsFile=/dev/null -o StrictHostKeyChecking=no -o LogLevel=ERROR -p $P root@$H"
	# écrit sous des noms provisoires, vérifie, puis renomme : une copie interrompue ne casse rien
	tar -C "$O" -cf - . | $S 'set -e; export PATH=/tmp/km/bin:/usr/bin:/usr/sbin:/bin:/sbin; mkdir -p /mnt/tf/.nouveau && cd /mnt/tf/.nouveau && tar xf - &&
		sha256sum -c km02/sha256 > /dev/null &&
		mkdir -p /mnt/tf/km02/secours &&
		for f in km02/usr.tar km02/busybox km02/secours/kmpower km02/secours/busybox km02/secours/dropbear km02/secours/wifi.conf km02/secours/authorized_keys km02/sha256 secours.sh run.sh app.out_nostrip; do mv -f "$f" "/mnt/tf/$f"; done &&
		cd / && rm -rf /mnt/tf/.nouveau && sync && cd /mnt/tf && sha256sum -c km02/sha256 && echo "carte de km02 écrite"'
else
	mkdir -p "$1" && cp -r "$O/." "$1/" && echo "$1 : carte de km02 prête"
fi
