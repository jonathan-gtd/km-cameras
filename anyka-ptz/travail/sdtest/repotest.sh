set -e
export REPO=/work/anyka-ak3918ev300l-decloud WORK=/tmp/repotest SDK=/work/sdk/ANYKA_130L_SDK
rm -rf $WORK && mkdir -p $WORK/local $WORK/src
cp /work/dump.bin $WORK/dump.bin
cp /work/src/*.tar.bz2 $WORK/src/
sed 's/YOUR_SSID/TestSSID/; s/YOUR_WIFI_PASSWORD/TestPassword/' $REPO/firmware/overlay/etc/wpa_supplicant.conf.example > $WORK/local/wpa_supplicant.conf
echo "ssh-ed25519 AAAAtestkey test@example" > $WORK/local/authorized_keys
cd $SDK && echo "SDK propre: $(git status --porcelain platform/sample/rtsp | wc -l) fichier(s) modifie(s)"
for s in firmware/extract_dump.sh tools/build_tools.sh rtsp/build_rtsp.sh firmware/mkapp.sh; do sed -i 's/\r$//' $REPO/$s; done
echo "== 1 extract ==";  bash $REPO/firmware/extract_dump.sh | tail -3
echo "== 2 tools ==";    bash $REPO/tools/build_tools.sh all 2>&1 | grep -E "_OK|rror" | grep -v "error_msg\|error_to_string"
echo "== 3 rtsp ==";     bash $REPO/rtsp/build_rtsp.sh 2>&1 | grep -E "patch|OK|rror"
echo "== 4 mkapp ==";    bash $REPO/firmware/mkapp.sh 2>&1 | tail -3
echo "== comparaison avec l'image flashee (hors fichiers perso) =="
unsquashfs -l $WORK/out/app.sqfs | sed 's|^squashfs-root||' | sort > /tmp/new.lst
unsquashfs -l /work/fw/app_maison.sqfs | sed 's|^squashfs-root||' | sort > /tmp/old.lst
diff /tmp/old.lst /tmp/new.lst && echo "MEMES FICHIERS que l'image installee"
echo "== secrets absents de l'image de test ? =="
unsquashfs -cat $WORK/out/app.sqfs etc/wpa_default.conf | grep -E "ssid|psk"
