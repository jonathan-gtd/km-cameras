set -e
export REPO=/work/anyka-ak3918ev300l-decloud WORK=/work SDK=/work/sdk/ANYKA_130L_SDK
find $REPO -type f \( -name "*.sh" -o -name "*.py" -o -name "*.conf" -o -name "*.ini" -o -name "cam-update" \) -exec sed -i 's/\r$//' {} +
echo "== extract ==";  bash $REPO/firmware/extract_dump.sh | tail -2
echo "== tools ==";    bash $REPO/tools/build_tools.sh all 2>&1 | grep -E "_OK|patch busybox|rror" | grep -v "error_msg\|error_to_string"
echo "== rtsp ==";     bash $REPO/rtsp/build_rtsp.sh 2>&1 | grep -E "patch|OK|rror"
echo "== onvif ==";    bash $REPO/tools/build_onvif.sh 2>&1 | grep -E "OK|rror"
echo "== mkapp ==";    bash $REPO/firmware/mkapp.sh 2>&1 | tail -2
unsquashfs -l $WORK/out/app.sqfs | grep -E "www/(snapshot.jpg|onvif/device_service|onvif/onvif_simple_server|wsd_files)$|bin/(wsd_simple_server|rtspd|httpd)$|init/web.sh$|etc/onvif_simple_server.conf$" | sed 's|squashfs-root||'
