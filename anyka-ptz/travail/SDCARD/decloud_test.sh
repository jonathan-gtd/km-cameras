#!/bin/sh
# Test en live, sans reflasher : coupe le cloud, connecte le Wi-Fi, lance le RTSP.
# A lancer depuis le shell root :   sh /mnt/sdcard/decloud_test.sh
# Flux attendu : rtsp://<ip-camera>:554/vs0 (1080p) et /vs1 (360p)

SD=/mnt/sdcard
export PATH=/bin:/sbin:/usr/bin:/usr/sbin:/app/bin
export LD_LIBRARY_PATH=/tmp:/app/lib:/lib

WIFI_SSID="<retire>"
WIFI_PSK="<retire>"

echo "===== 1. arret du cloud + prise en main du watchdog ====="
# 'daemon' tient /dev/watchdog (chien de garde materiel) et reboote si ipc meurt.
# On le tue, on recupere /dev/watchdog AUSSITOT, et on le nourrit nous-memes.
killall -9 daemon 2>/dev/null
# feeder watchdog en tache de fond : ouvre /dev/watchdog des qu'il est libre et le nourrit
( while :; do echo 1 > /dev/watchdog 2>/dev/null; sleep 1; done ) &
WDFEED=$!
echo "watchdog feeder PID=$WDFEED"
sleep 1
killall -9 ipc 2>/dev/null; sleep 2
ps | grep -E "daemon|ipc" | grep -v grep | grep -v decloud
echo "(watchdog nourri par nous ; la camera ne doit PLUS rebooter)"

echo "===== 2. Wi-Fi (${WIFI_SSID}) ====="
cat > /tmp/wpa.conf <<EOF
ctrl_interface=/var/run/wpa_supplicant
update_config=1
network={
    scan_ssid=1
    ssid="${WIFI_SSID}"
    psk="${WIFI_PSK}"
    key_mgmt=WPA-PSK
}
EOF
killall -9 wpa_supplicant 2>/dev/null; sleep 1
ifconfig wlan0 up
connect() {
    DRV=$1
    echo "-- essai wpa_supplicant -D$DRV --"
    killall -9 wpa_supplicant 2>/dev/null; sleep 1
    /app/bin/wpa_supplicant -B -i wlan0 -D$DRV -c /tmp/wpa.conf
    i=0
    while [ $i -lt 15 ]; do
        /app/bin/wpa_cli -i wlan0 status 2>/dev/null | grep -q "wpa_state=COMPLETED" && return 0
        sleep 1; i=$((i+1))
    done
    return 1
}
connect nl80211 || connect wext
/app/bin/wpa_cli -i wlan0 status 2>/dev/null | grep -E "wpa_state|^ssid"

echo "-- DHCP --"
udhcpc -i wlan0 -s /usr/share/udhcpc/default.script -n -q 2>/dev/null
ifconfig wlan0 | grep -q "inet addr" || udhcpc -i wlan0 -s /usr/share/udhcpc/default.script -b
sleep 3
IP=$(ifconfig wlan0 | grep "inet addr" | grep -o "addr:[0-9.]*" | grep -o "[0-9.]*")

echo "=================================================="
echo "   IP CAMERA : ${IP:-AUCUNE (wifi KO)}"
echo "   RTSP      : rtsp://${IP}:554/vs0   (1080p)"
echo "               rtsp://${IP}:554/vs1   (360p)"
echo "=================================================="
[ -z "$IP" ] && { echo "Wi-Fi non connecte : voir wpa_cli status ci-dessus."; exit 1; }

echo "===== 3. serveur RTSP ====="
cp $SD/rtsp/ak_rtsp_server_sample /tmp/ && cp $SD/rtsp/librtsp_server.so /tmp/
chmod +x /tmp/ak_rtsp_server_sample
cat > /tmp/rtsp.ini <<EOF
[camera]
mode = 0
sensor_cnt = 1

[single_cfg]
isp_conf = /app/ak/sensor/isp_f26a_mipi_2lane_av100_3mp.conf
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
echo "lancement (Ctrl-C pour arreter)..."
/tmp/ak_rtsp_server_sample -i /tmp/rtsp.ini
