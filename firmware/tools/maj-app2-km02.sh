#!/bin/sh
# Écrit la partition APP2 de km02 (/dev/mtdblock8, 10232K) par SSH, sans pince : seuls les blocs de
# 4 Ko différents de l'image (build_app2_km02.py) sont envoyés, écrits, relus et comparés.
# Usage : maj-app2-km02.sh <app2.bin> <hôte> [--ecrire]   (simulation sans « --ecrire »)
#         KM_CLE=<clé SSH, chemin sans espace> (~/.ssh/km01_ed25519 par défaut).
#         KM_SSH_PORT=2223 pour passer par le tunnel (hôte 192.168.2.2).
# La caméra doit tourner sur notre firmware (carte SD ou flash) : la racine est déjà en mémoire,
# réécrire APP2 ne la dérange pas ; la nouvelle APP2 n'est lue qu'au redémarrage suivant.
# ATTENTION : APP2 contient aussi le démarrage du secours par carte ; une APP2 que le chargeur
# refuse ne démarre plus du tout (retour : console série ou pince, copie dumps/km02-final.bin).
set -eu
IMG=$1; H=$2; MODE=${3:-}
LEN=$((10232 * 1024)); MTD=/dev/mtdblock8
[ "$(stat -c%s "$IMG")" -eq "$LEN" ] || { echo "$IMG : taille différente de APP2 ($LEN)"; exit 1; }
S="ssh -n -o BatchMode=yes -o ConnectTimeout=8 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR -i ${KM_CLE:-$HOME/.ssh/km01_ed25519} -p ${KM_SSH_PORT:-22} root@$H"
SI=$(echo "$S" | sed 's/^ssh -n /ssh /')
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT

$S 'grep -q "^mtd8: 009fe000 00001000 \"APP2\"" /proc/mtd' || { echo "pas une km02 (mtd8 APP2 absent)"; exit 1; }
$S "dd if=$MTD bs=4096 2>/dev/null" > "$T/actuel"
[ "$(stat -c%s "$T/actuel")" -eq "$LEN" ] || { echo "lecture de $MTD incomplète"; exit 1; }

python3 -I - "$T/actuel" "$IMG" > "$T/plages" <<'PY'
import sys
a = open(sys.argv[1], 'rb').read(); b = open(sys.argv[2], 'rb').read()
out = []
for i in range(len(b) // 4096):
    if a[i*4096:(i+1)*4096] != b[i*4096:(i+1)*4096]:
        if out and out[-1][1] == i: out[-1][1] = i + 1
        else: out.append([i, i + 1])
for d, f in out:
    for k in range(d, f, 32): print(k, min(32, f - k))
PY
N=$(awk '{s += $2} END {print s + 0}' "$T/plages")
echo "blocs de 4 Ko à écrire : $N ($(wc -l < "$T/plages") morceaux)"
[ "$N" -eq 0 ] && { echo "déjà à jour"; exit 0; }
[ "$MODE" = "--ecrire" ] || { echo "simulation : relancer avec --ecrire pour écrire"; exit 0; }

# morceau par morceau (128 Ko : la caméra n'a qu'une dizaine de Mo libres) : envoi, écriture, relecture
# comparée ici ; on s'arrête au premier écart (relancer reprend : seuls les blocs encore différents partent)
$S 'mkdir -p /var/run/km/hold && touch /var/run/km/hold/maj'
k=0
while read d n; do
  k=$((k + 1))
  dd if="$IMG" bs=4096 skip="$d" count="$n" status=none > "$T/b"
  s=$(md5sum < "$T/b" | cut -d' ' -f1)
  r=$($SI "cat > /tmp/m.bin && dd if=/tmp/m.bin of=$MTD bs=4096 seek=$d count=$n conv=notrunc 2>/dev/null && sync && dd if=$MTD bs=4096 skip=$d count=$n 2>/dev/null | md5sum | cut -d' ' -f1; rm -f /tmp/m.bin" < "$T/b") || r="erreur ssh"
  if [ "$r" != "$s" ]; then echo "morceau $k ($d+$n) : relu « $r », attendu $s → ARRÊT (relancer pour reprendre)"; exit 2; fi
  printf '\rmorceaux écrits et relus : %d' "$k"
done < "$T/plages"
echo
t=$($S "dd if=$MTD bs=4096 2>/dev/null | md5sum | cut -d' ' -f1")
$S 'rm -f /var/run/km/hold/maj'
[ "$t" = "$(md5sum < "$IMG" | cut -d' ' -f1)" ] || { echo "APP2 relue entière : $t, différente de l'image"; exit 2; }
echo "APP2 écrite et relue entière : identique à l'image ($N blocs)."
