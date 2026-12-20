#!/bin/sh
# app_init.sh - firmware maison (plus de cloud). Lance par /etc/init.d/rc.local.
export PATH=/bin:/sbin:/usr/bin:/usr/sbin:/app/bin
export LD_LIBRARY_PATH=/lib:/app/lib
export TZ="CET-1CEST,M3.5.0,M10.5.0/3"
ulimit -s 256

echo 1 > /proc/sys/vm/overcommit_memory
echo 5 > /proc/sys/vm/dirty_background_ratio
echo 10 > /proc/sys/vm/dirty_ratio
echo 50 > /proc/sys/vm/dirty_writeback_centisecs
echo 100 > /proc/sys/vm/dirty_expire_centisecs
echo 10000 > /proc/sys/vm/vfs_cache_pressure
echo 1 > /proc/sys/kernel/panic_on_oops
echo 4 > /proc/sys/kernel/printk

[ -e /app/lib/firmware/atbm_txpwer_dcxo_cfg.txt ] && cp /app/lib/firmware/atbm_txpwer_dcxo_cfg.txt /tmp/

# chien de garde materiel : on le garde, nourri par wdkeep (si wdkeep meurt -> reboot en 60 s)
/app/bin/wdkeep 60

insmod /app/drivers/exfat.ko 2>/dev/null
/app/ak/load.sh            # modules Anyka (isp, venc, i2c, pcm...) + gv-gpio
sh /app/ak/sensor_drin.sh  # sonde I2C 0x40 et charge le module capteur (F26a = id 0852) ; faisait partie d'ipc

/app/init/net.sh &         # Wi-Fi + telnet
/app/init/video.sh &       # serveur RTSP (relance automatique)
[ -x /app/init/ircut.sh ] && /app/init/ircut.sh &
