#!/bin/sh
# build_app.sh SORTIE.bin [VERSION] : image flash complète de km03 (8 Mo) = copie d'origine dont seule la
# partition app (squashfs xz, 2400 Ko à 0x4A8000) est refaite avec /app/km (lanceur, dropbear, clés)
# et l'appel ajouté à la fin de /app/init/initrun.sh. Tout le reste est recopié octet pour octet.
set -e
D=$(cd "$(dirname "$0")/.." && pwd)            # ~/dev/anyka/km03
A=$D/..                                         # ~/dev/anyka
ORIG=$A/dumps/km03-final.bin
SEC=$A/firmware/secrets/km03
OUT=$1; VERSION=${2:-0.1}
[ -n "$OUT" ] || { echo "usage : $0 sortie.bin [version]" >&2; exit 1; }
echo "a0d20d30567d986f8550258d2b77e63df8f17204baccff26de5ef17718df69ea  $ORIG" | sha256sum -c --quiet
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
dd if="$ORIG" of="$T/app.orig" bs=1024 skip=$((0x4A8000/1024)) count=2400 status=none
unsquashfs -q -d "$T/app" "$T/app.orig" >/dev/null
grep -q '/app/km/start' "$T/app/init/initrun.sh" && { echo "initrun.sh déjà modifié ?" >&2; exit 1; }
printf '\n# km03 : SSH et tunnel (voir /app/km/start)\n[ -x /app/km/start ] && /app/km/start &\n' >> "$T/app/init/initrun.sh"
mkdir -p "$T/app/km/bin"
cp "$D/app/km/start" "$T/app/km/start"; chmod 755 "$T/app/km/start"
install -m 755 "$D/bin/dropbear" "$T/app/km/bin/dropbearmulti"
for b in dropbear dbclient dropbearkey scp; do ln -s dropbearmulti "$T/app/km/bin/$b"; done
install -m 600 "$SEC/dropbear_ed25519_host_key" "$SEC/tunnel_ed25519" "$T/app/km/"
install -m 644 "$SEC/authorized_keys" "$SEC/known_hosts" "$T/app/km/"
echo "$VERSION" > "$T/app/km/version"
# garde-fous : ce qui doit y être
for f in init/initrun.sh km/start km/bin/dropbearmulti km/bin/dbclient km/dropbear_ed25519_host_key km/tunnel_ed25519 km/authorized_keys km/known_hosts lib/libimp.so bin/pps_dlink; do
  [ -e "$T/app/$f" ] || { echo "manque /app/$f" >&2; exit 1; }
done
file -L "$T/app/km/bin/dropbearmulti" | grep -q 'MIPS.*statically' || { echo "dropbear n'est pas un MIPS statique" >&2; exit 1; }
mksquashfs "$T/app" "$T/app.new" -comp xz -b 131072 -all-root -noappend -quiet >/dev/null
N=$(stat -c %s "$T/app.new"); MAX=$((2400*1024))
[ "$N" -le "$MAX" ] || { echo "app trop grande : $N > $MAX" >&2; exit 1; }
cp "$ORIG" "$OUT"
python3 -I - "$OUT" "$T/app.new" <<'PY'
import sys
out, app = sys.argv[1], open(sys.argv[2], 'rb').read()
d = bytearray(open(out, 'rb').read()); o = 0x4A8000; n = 2400*1024
d[o:o+n] = app + b'\xff' * (n - len(app)); open(out, 'wb').write(d)
PY
echo "app : $N octets sur $MAX ; image : $OUT"
sha256sum "$OUT"
