#!/bin/bash
# Lancé dans le conteneur Debian (voir construire.sh)
set -euo pipefail
apt-get -qq update >/dev/null
apt-get -qq install -y --no-install-recommends gcc-mipsel-linux-gnu binutils-mipsel-linux-gnu qemu-user python3 >/dev/null
mipsel-linux-gnu-gcc -march=mips32 -mhard-float -mfp32 -mno-abicalls -fno-pic -fno-pie -no-pie -G0 -O2 -std=gnu11 -Wall \
  -fno-stack-protector -ffreestanding -fno-builtin -nostdlib -static -Wl,--build-id=none -Wl,-e,__start \
  -o kmsoleil kmsoleil.c
mipsel-linux-gnu-strip kmsoleil
mipsel-linux-gnu-readelf -h -A kmsoleil | grep -E "Flags|FP ABI|Type"
for a in "48.8566 2.3522" "0 0" "45 0" "-33.9 151.2 -6" "64.1 -21.9" "48,8566 2,3522"; do
  echo "$a => $(qemu-mipsel ./kmsoleil $a) / python $(python3 verif.py ${a//,/.})"
done
qemu-mipsel ./kmsoleil abc 0 || echo "lettres refusées : code $?"
qemu-mipsel ./kmsoleil 1 || echo "argument manquant : code $?"
chown -R "$(stat -c %u:%g /w)" /w
