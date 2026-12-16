#!/bin/sh
# Arborescence /usr d'une caméra : l'arborescence commune (Buildroot, identique pour km01 et km02)
# plus les réglages propres à la caméra, gardés hors du dépôt dans firmware/secrets/<caméra>/.
#   arbo_camera.sh <arbo_commune/usr> <km01|km02> <sortie>      → <sortie>/usr
# Les réglages éventuellement présents dans l'arborescence commune sont d'abord retirés : une caméra
# ne reçoit jamais ceux d'une autre. SANS="cloud.conf …" en écarte (ex. premier démarrage sans réveil
# à distance : la puce refuse alors les connexions entrantes, et le tunnel doit déjà être prêt).
set -e
[ $# -eq 3 ] || { echo "usage : $0 <arbo_commune/usr> <camera> <sortie>" >&2; exit 2; }
BASE=$1; CAM=$2; OUT=$3
S=$(dirname "$(readlink -f "$0")")/../secrets/$CAM
[ -x "$BASE/km/start" ] || { echo "$BASE n'est pas une arborescence /usr (km/start absent)" >&2; exit 1; }
[ -d "$S" ] || { echo "$S absent" >&2; exit 1; }
REGLAGES="wifi.conf mqtt.conf km.conf known_hosts authorized_keys console.hash cloud.conf mcu_cfg_v2.txt lieu.conf"
rm -rf "$OUT/usr"; mkdir -p "$OUT"
cp -a "$BASE" "$OUT/usr"
for f in $REGLAGES; do
	rm -f "$OUT/usr/km/$f"
	case " $SANS " in *" $f "*) echo "arbo_camera : $f écarté (SANS)" >&2; continue ;; esac
	if [ -r "$S/$f" ]; then install -m 0600 "$S/$f" "$OUT/usr/km/$f"
	else echo "arbo_camera : $CAM/$f absent, la caméra n'aura pas ce réglage" >&2; fi
done
T=$(. "$OUT/usr/km/mqtt.conf" 2>/dev/null; echo "$TOPIC")
[ "$T" = "$CAM" ] || { echo "arbo_camera : TOPIC de $CAM/mqtt.conf = « $T », attendu $CAM" >&2; exit 1; }
echo "$OUT/usr : $(cat "$OUT/usr/km/version") pour $CAM"
