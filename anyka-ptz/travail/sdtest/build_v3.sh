set -e
export REPO=/work/anyka-ak3918ev300l-decloud WORK=/work SDK=/work/sdk/ANYKA_130L_SDK
find $REPO -type f ! -path "*/.git/*" \( -name "*.sh" -o -name "*.py" -o -name "*.conf" -o -name "*.ini" -o -name "*.c" -o -name cam-update -o -name ptz -o -name daynight \) -exec sed -i 's/\r$//' {} +
echo "== helpers =="; bash $REPO/tools/build_tools.sh helpers 2>&1 | grep -E "OK|rror"
echo "== rtsp ==";    bash $REPO/rtsp/build_rtsp.sh 2>&1 | grep -E "patch|OK|rror|warning: implicit|undefined"
echo "== mkapp ==";   bash $REPO/firmware/mkapp.sh 2>&1 | tail -2
B=$WORK/out/tools/busybox
for f in $REPO/firmware/overlay/init/*.sh $REPO/firmware/overlay/bin/cam-update $REPO/firmware/overlay/bin/ptz $REPO/firmware/overlay/bin/daynight; do
  qemu-arm-static $B sh -n $f 2>/tmp/e && echo "syntaxe OK $(basename $f)" || echo "ERR $(basename $f): $(cat /tmp/e)"
done
unsquashfs -l $WORK/out/app.sqfs | grep -E "bin/(ptz|daynight|stepper)$" | sed 's|squashfs-root||'
