#!/bin/sh
# Test RTSP depuis la carte SD, sur le firmware d'origine (rien n'est flashe).
# Usage (console serie, en root) :  sh /mnt/sdcard/rtsp/run_rtsp.sh
# Flux : rtsp://<ip-camera>:554/vs0 (1080p)  et  rtsp://<ip-camera>:554/vs1 (360p)

SD=/mnt/sdcard/rtsp
export PATH=/bin:/sbin:/usr/bin:/usr/sbin:/app/bin
export LD_LIBRARY_PATH=/lib:/app/lib

echo "== 1. arret de l'application cloud (daemon + ipc) =="
killall daemon 2>/dev/null; sleep 1
killall ipc 2>/dev/null; sleep 1
killall -9 daemon ipc 2>/dev/null
ps | grep -E "daemon|ipc" | grep -v grep

echo "== 2. capteur =="
MOD=$(lsmod | awk '/^sensor_/ {print $1}' | head -1)
if [ -z "$MOD" ]; then
    echo "aucun module capteur charge, sondage I2C 0x40 comme le fait ipc..."
    for m in sensor_h63_h63p sensor_f2x_f3x sensor_f22_f23_f28_f28p_f35_f37 sensor_f26a; do
        insmod /app/ak/modules/$m.ko check_id=1 SENSOR_I2C_ADDR=0x40 2>/dev/null && { MOD=$m; break; }
    done
fi
echo "module capteur : ${MOD:-AUCUN}"
case "$MOD" in
    sensor_h63_h63p)                     CONF=/app/ak/sensor/isp_h63p_mipi_1lane_300l.conf ;;
    sensor_f2x_f3x)                      CONF=/app/ak/sensor/isp_f37p_mipi_2lane_ev300l.conf ;;
    sensor_f22_f23_f28_f28p_f35_f37)     CONF=/app/ak/sensor/isp_f28p_mipi_1lane_ev300l.conf ;;
    sensor_f26a)                         CONF=/app/ak/sensor/isp_f26a_mipi_2lane_av100_3mp.conf ;;
    *) echo "capteur inconnu -> stop"; exit 1 ;;
esac
echo "conf ISP : $CONF"
dmesg | grep -iE "sensor|isp" | tail -5

echo "== 3. ini =="
cat > /tmp/rtsp.ini <<EOF
[camera]
mode = 0
sensor_cnt = 1

[single_cfg]
isp_conf = $CONF
single_dev = 0

[video0]
code_type = h.264
width = 1920
height = 1080
fps = 15
target_kbps = 2048

[video1]
code_type = h.264
width = 640
height = 360
fps = 15
target_kbps = 400

[audio]
code_type = aac
sample_rate = 16000
EOF
cat /tmp/rtsp.ini

echo "== 4. reseau =="
ifconfig wlan0 2>/dev/null | grep "inet addr" || echo "(pas d'IP sur wlan0)"

echo "== 5. lancement RTSP (Ctrl-C pour arreter) =="
chmod +x $SD/ak_rtsp_server_sample
exec $SD/ak_rtsp_server_sample -i /tmp/rtsp.ini
