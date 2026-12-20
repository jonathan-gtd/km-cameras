#!/bin/sh
# boot.sh (sur tichnou) - flux complet et ordonne.
# Appele via un petit bootstrap tape en serie :
#   killall -9 daemon; ( while :; do echo 1>/dev/watchdog 2>/dev/null; sleep 1; done ) & \
#   killall -9 ipc; echo 0>/proc/sys/kernel/panic_on_oops; <wifi up>; \
#   wget -O /tmp/boot.sh http://192.168.2.2:8088/boot.sh && sh /tmp/boot.sh
# Pre-requis en entrant ici : cloud tue, feeder shell actif, Wi-Fi CONNECTE.
SRV=http://192.168.2.2:8088
export PATH=/bin:/sbin:/usr/bin:/usr/sbin:/app/bin
export LD_LIBRARY_PATH=/tmp:/app/lib:/lib

echo "=== boot.sh: IP ==="; ifconfig wlan0 | grep "inet addr"

# 1) watchdog fiable (C, priorite temps-reel, timeout long) -> remplace le feeder shell
wget -q -O /tmp/wdkeep $SRV/wdkeep && chmod +x /tmp/wdkeep && /tmp/wdkeep 60
sleep 1
cat /tmp/wdkeep.log 2>/dev/null
# couper le feeder shell (il ouvrait/fermait /dev/watchdog) : tuer les boucles sleep de fond
for pp in $(ps | grep -E "while|watchdog" | grep -v grep | awk '{print $1}'); do :; done
kill %1 2>/dev/null

# 2) desactiver offloads wifi (evite les gros bursts)
wget -q -O /tmp/notso $SRV/notso && chmod +x /tmp/notso && /tmp/notso wlan0

# 3) serveur RTSP
wget -q -O /tmp/up.sh $SRV/up.sh && sh /tmp/up.sh
echo "=== boot.sh fini ==="
