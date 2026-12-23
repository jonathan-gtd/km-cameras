#!/bin/bash
# Construit kmsoleil (MIPS32 petit-boutiste, flottants matériels, statique sans libc) dans un conteneur
# Debian jetable sur tichnou (Docker n'est pas accessible sur Orion), le teste sous qemu-mipsel contre
# verif.py, et le rapporte à côté de ce script. SSH_OPTS : options ssh en plus (facultatif).
set -euo pipefail
D=$(cd "$(dirname "$0")" && pwd)
T=/tmp/kmsoleil-$$
s() { ssh -o BatchMode=yes ${SSH_OPTS:-} tichnou "$@"; }
s "mkdir -p $T"
s "cat > $T/kmsoleil.c" < "$D/kmsoleil.c"
s "cat > $T/verif.py" < "$D/verif.py"
s "cat > $T/dedans.sh" < "$D/dedans.sh"
s "docker run --rm -v $T:/w -w /w debian:trixie bash dedans.sh"
s "cat $T/kmsoleil" > "$D/kmsoleil"
s "rm -rf $T"
chmod +x "$D/kmsoleil"; ls -l "$D/kmsoleil"
