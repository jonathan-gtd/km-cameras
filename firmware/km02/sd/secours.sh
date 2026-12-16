#!/bin/sh
# KM02, MODE SECOURS (run.sh le lance si le firmware ne peut pas démarrer, ou si la carte porte
# /mnt/tf/km02/secours) : Wi-Fi par la puce (kmpower de km01, même
# canal /dev/aic_cdev), signaux de vie au MCU, puis SSH (dropbear, clé seulement). Rien en flash.
# Fichiers attendus dans /mnt/tf/km02/secours : kmpower, dropbear, busybox (km01, statique), wifi.conf,
# authorized_keys. Le busybox d'origine n'a ni setsid, ni cut, ni uname : on utilise le nôtre.
# 1) TOUT copier en mémoire d'abord : la carte se bloque si deux processus y accèdent en même temps.
# 2) kmpower aussitôt après : sans dialogue avec lui, le MCU coupe le SoC au bout d'une minute.
# Journaux en mémoire (/tmp/km/*.log), recopiés sur la carte une fois le réseau monté.
V=9
T=/mnt/tf; K=$T/km02/secours; B=/tmp/km; L=$T/km02diag; H=/tmp/km/root
mkdir -p $B /var/run/km/hold $H/.ssh $L
touch /var/run/km/hold/dev                       # pas de veille tant qu'on travaille
cp $K/kmpower $K/busybox $K/dropbear $K/wifi.conf $K/authorized_keys $B/
chmod 755 $B/kmpower $B/busybox $B/dropbear
$B/busybox setsid $B/kmpower run -m 86400 -M 86400 -w $B/wifi.conf > $B/kmpower.log 2>&1 < /dev/null &
# commandes busybox dans un dossier à part : installées dans $B, le lien « passwd » écrasait busybox
mkdir -p $B/bin; $B/busybox --install -s $B/bin 2>/dev/null; export PATH=$B/bin:$B:$PATH
ln -sf dropbear $B/dropbearkey
# dossier de root dédié (comme km01) : / vient du squelette en 775, que dropbear refuse
chmod 755 / /tmp $B $H; chmod 700 $H/.ssh
cp $B/authorized_keys $H/.ssh/authorized_keys && chmod 600 $H/.ssh/authorized_keys
sed "s|^root:\([^:]*\):0:0:root:[^:]*:|root:\1:0:0:root:$H:|" /etc/passwd > $B/passwd.km && cat $B/passwd.km > /etc/passwd
[ -s $B/hk ] || $B/dropbearkey -t ed25519 -f $B/hk >/dev/null 2>&1
# port 22 : lancé exactement comme en v3 (qui écoutait) ; port 2222 : même chose avec journal
$B/dropbear -r $B/hk -s -p 22 > /dev/null 2>&1 < /dev/null
$B/busybox setsid $B/dropbear -F -E -r $B/hk -s -p 2222 > $B/dropbear.log 2>&1 < /dev/null &
i=0; while ! ifconfig wlan0 2>/dev/null | grep -q 'inet addr' && [ $i -lt 90 ]; do sleep 1; i=$((i + 1)); done
{ echo "secours.sh v$V"; grep '^root' /etc/passwd; ifconfig wlan0; netstat -ltn; ps; } > $L/run-version.txt 2>&1
cp $B/kmpower.log $B/dropbear.log $L/ 2>/dev/null
sync
echo "=== km02 : $(ifconfig wlan0 | grep 'inet addr') ; SSH de secours lancé (secours.sh v$V) ===" > /dev/ttySAK0
