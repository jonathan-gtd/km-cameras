#!/bin/sh
# KM02 : démarre le firmware libre depuis la carte SD. Lancé par app.out_nostrip (rcS d'origine en
# « core dump mode », /etc/jffs2/core_dump présent). Rien n'est écrit en flash : sans carte, la
# caméra redémarre sur son firmware d'origine.
#   /mnt/tf/km02/usr.tar   arborescence /usr de la caméra (firmware/tools/carte_km02.sh)
#   /mnt/tf/km02/busybox   busybox statique (celui d'origine n'a pas tout)
#   /mnt/tf/km02/secours/  mode secours : Wi-Fi + SSH seulement (secours.sh), si le firmware ne
#                          démarre pas, ou si le fichier /mnt/tf/km02/secours/forcer existe
# L'arborescence est extraite en mémoire, montée sur /usr (celle d'origine reste visible sous
# /mnt/usr-origine), avec les modules du noyau de km02 ; puis /usr/km/start, comme sur km01.
# Tout est lu sur la carte AVANT de démarrer quoi que ce soit (deux accès simultanés la bloquent).
V=10
T=/mnt/tf; K=$T/km02; B=/tmp/km; A=/tmp/kmusr
secours() {
  echo "=== km02 : $1 : mode secours ===" > /dev/ttySAK0
  exec sh $T/secours.sh
}
[ -e $K/secours/forcer ] && secours "secours/forcer présent"
mkdir -p $B $A
cp $K/busybox $B/busybox && chmod 755 $B/busybox || secours "busybox absent"
$B/busybox tar xf $K/usr.tar -C $A 2>/dev/null || secours "usr.tar illisible"
[ -x $A/usr/km/start ] || secours "km/start absent de usr.tar"
rm -rf $A/usr/modules && cp -a /usr/modules $A/usr/modules        # modules du noyau de km02
mkdir -p /mnt/usr-origine && mount --bind /usr /mnt/usr-origine
mount --bind $A/usr /usr || secours "montage de /usr impossible"
echo "=== km02 : firmware $(cat /usr/km/version) depuis la carte (run.sh v$V) ===" > /dev/ttySAK0
rm -f /tmp/km.log
/usr/km/start > /tmp/km.log 2>&1 < /dev/null &
# rcS attend la fin de app.out_nostrip : on reste là, journal recopié sur la console série
exec /usr/bin/tail -f /tmp/km.log > /dev/ttySAK0 2>&1
