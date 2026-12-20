#!/bin/bash
# mkapp.sh - construit la partition app du firmware maison a partir de l'app d'origine
set -e
W=/work/fw
OUT=$W/app_maison.sqfs
LIMIT=$((0x4A0000))          # taille de la partition app (mtd4)
rm -rf /fw/app_new
dd if=/work/dump.bin of=/fw/app_orig.sqfs bs=65536 skip=48 count=74 status=none
unsquashfs -q -d /fw/app_new /fw/app_orig.sqfs >/dev/null
cd /fw/app_new

# --- retrait du cloud ---
rm -f bin/ipc bin/daemon bin/update bin/log bin/wifi
rm -f lib/libgv_*.so* lib/libhome_security_sdk.so lib/libgv_device_id_decryption.so*
rm -f drivers/atbm613x_wifi_usb.ko          # puce = 6132C
rm -rf sound music

# --- ajout du firmware maison ---
mkdir -p etc
cp $W/app_overlay/init/*.sh init/
cp $W/app_overlay/etc/* etc/
cp /work/fw/rtspd bin/rtspd
cp /fw/build/rtsplib/librtsp_server.so lib/
cp /work/serve/wdkeep /work/serve/notso bin/
cp $W/app_overlay/bin/cam-update bin/

# --- outils : busybox complet (liens pour les commandes absentes du busybox d'origine) + dropbear ---
cp $W/tools/busybox bin/busybox
for a in $(comm -13 $W/tools/rootfs_applets <(sort -u $W/tools/busybox.applets)); do
    [ -e bin/$a ] || ln -s busybox bin/$a
done
cp $W/tools/dropbearmulti bin/dropbearmulti
for a in dropbear dbclient dropbearkey scp ssh; do ln -sf dropbearmulti bin/$a; done

sed -i 's/\r$//' init/*.sh etc/* bin/cam-update
chmod 755 init/*.sh bin/rtspd bin/wdkeep bin/notso bin/cam-update bin/busybox bin/dropbearmulti
chmod 644 etc/*
echo "liens busybox ajoutes: $(find bin -type l -lname busybox | wc -l)"

echo "--- contenu init/ et bin/ ---"; ls -la init bin | grep -v '^total'
rm -f $OUT
mksquashfs /fw/app_new $OUT -comp xz -b 65536 -noappend -all-root -no-progress >/dev/null
SZ=$(stat -c %s $OUT)
echo "app_maison.sqfs = $SZ octets (limite $LIMIT, marge $((LIMIT-SZ)))"
[ $SZ -le $LIMIT ] || { echo "TROP GROS"; exit 1; }
unsquashfs -l $OUT | grep -cE "^squashfs-root" | sed 's/^/entrees: /'
md5sum $OUT
cp /fw/app_orig.sqfs $W/app_origine.sqfs && md5sum $W/app_origine.sqfs
echo MKAPP_OK
