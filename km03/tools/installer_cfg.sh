#!/bin/bash
# installer_cfg.sh [ip] : installe sur km03 éveillée (SSH root par clé) les programmes de bin/ et
# app/cfg/local.sh dans /home/cfg/km (jffs2), avec mqtt.conf pris dans firmware/secrets/km03.
# Chaque fichier est écrit sous un nom provisoire puis renommé (le local.sh en cours n'est pas touché),
# puis relu et comparé. La flash (partition app) n'est pas modifiée.
set -eu
D=$(cd "$(dirname "$0")/.." && pwd)
IP=${1:-192.168.2.37}
SEC=$D/../firmware/secrets/km03
K="ssh -o ConnectTimeout=5 -o ServerAliveInterval=3 -o ServerAliveCountMax=3 -o BatchMode=yes -i $HOME/.ssh/km01_ed25519 root@$IP"
$K true || { echo "km03 ($IP) ne répond pas : la réveiller d'abord (bouton Réveiller de HA)" >&2; exit 1; }
for f in "$D/bin/kmhi" "$D/bin/kmimp" "$D/bin/kmbat" "$D/bin/kmpub" "$D/app/cfg/local.sh" "$SEC/mqtt.conf"; do
  [ -r "$f" ] || { echo "manque $f" >&2; exit 1; }
  b=$(basename "$f"); m=755; [ "$b" = mqtt.conf ] && m=600
  $K "cat > /home/cfg/km/$b.n && chmod $m /home/cfg/km/$b.n && mv /home/cfg/km/$b.n /home/cfg/km/$b" < "$f"
  $K "cat /home/cfg/km/$b" | cmp -s - "$f" || { echo "$b : relecture différente" >&2; exit 1; }
  echo "$b : installé"
done
