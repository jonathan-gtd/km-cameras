#!/bin/sh
# video.sh - serveur RTSP H.265 (rtsp://<ip>:554/vs0 et /vs1), relance s'il s'arrete
export LD_LIBRARY_PATH=/lib:/app/lib
INI=/app/etc/rtsp.ini
[ -f /conf/rtsp.ini ] && INI=/conf/rtsp.ini    # surcharge possible (debit, fps...)
sleep 3
while :; do
    /app/bin/rtspd -i $INI > /tmp/rtsp.log 2>&1
    echo "rtspd arrete (code $?), relance dans 5 s" >> /tmp/rtsp.log
    sleep 5
done
