#!/bin/sh
# video.sh - H.265 RTSP server (rtsp://<ip>:554/vs0 and /vs1), respawned if it exits
export LD_LIBRARY_PATH=/lib:/app/lib
export SNAP_PATH=/tmp/snapshot.jpg SNAP_FPS=1   # JPEG snapshot served as http://<ip>/snapshot.jpg
INI=/app/etc/rtsp.ini
[ -f /conf/rtsp.ini ] && INI=/conf/rtsp.ini    # optional override (bitrate, fps...)
# optional day/night thresholds (DN_D2N, DN_NIGHT, DN_N2D, DN_PROBE, DN_PROBE_MAX, DN_BRIGHTER: see daynight)
# and timestamp overlay switch (OSD=0 removes the date and time from the picture)
for f in /conf/daynight.conf /conf/osd.conf; do [ -f $f ] && { set -a; . $f; set +a; }; done
LOG=/tmp/rtsp.log
: > $LOG
# /tmp is RAM and rtspd logs its frame rate every second (~8 MB a day): empty the log past 512 KiB
( while sleep 600; do [ "$(wc -c < $LOG)" -gt 524288 ] && : > $LOG; done ) &
sleep 3
while :; do
    /app/bin/rtspd -i $INI >> $LOG 2>&1
    echo "rtspd exited (code $?), restarting in 5 s" >> $LOG
    sleep 5
done
