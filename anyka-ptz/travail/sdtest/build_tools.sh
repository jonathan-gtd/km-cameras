#!/bin/bash
# build_tools.sh - busybox complet + dropbear, statiques, pour la camera (ARM926EJ-S, uClibc-ng)
set -e
XT=/opt/xt/x-tools/arm-unknown-linux-uclibcgnueabi/bin
export PATH=$XT:$PATH
CROSS=arm-unknown-linux-uclibcgnueabi-
OUT=/work/fw/tools; mkdir -p $OUT
B=/fw/src; mkdir -p $B

what=${1:-all}

if [ "$what" = all -o "$what" = busybox ]; then
  rm -rf $B/busybox-1.36.1 && tar -xjf /work/src/busybox-1.36.1.tar.bz2 -C $B
  cd $B/busybox-1.36.1
  make -s defconfig >/dev/null
  # statique, prefixe croise, retrait de ce qui casse avec uClibc-ng 1.0.28 / noyau 4.4
  sed -i -e 's/^# CONFIG_STATIC is not set/CONFIG_STATIC=y/' \
         -e "s|^CONFIG_CROSS_COMPILER_PREFIX=.*|CONFIG_CROSS_COMPILER_PREFIX=\"$CROSS\"|" \
         -e 's/^CONFIG_TC=y/# CONFIG_TC is not set/' \
         -e 's/^CONFIG_FEATURE_TC_INGRESS=y/# CONFIG_FEATURE_TC_INGRESS is not set/' \
         -e 's/^CONFIG_SHA1_HWACCEL=y/# CONFIG_SHA1_HWACCEL is not set/' \
         -e 's/^CONFIG_SHA256_HWACCEL=y/# CONFIG_SHA256_HWACCEL is not set/' \
         -e 's/^CONFIG_NSENTER=y/# CONFIG_NSENTER is not set/' \
         -e 's/^CONFIG_UNSHARE=y/# CONFIG_UNSHARE is not set/' \
         .config
  echo 'CONFIG_EXTRA_CFLAGS="-march=armv5te -mtune=arm926ej-s"' >> .config
  yes "" | make -s oldconfig >/dev/null 2>&1 || true
  make -s -j"$(nproc)" 2>&1 | grep -E "error|Error" | head -20 || true
  ${CROSS}strip busybox
  cp busybox $OUT/busybox
  ./busybox --list > $OUT/busybox.applets 2>/dev/null || true
  file $OUT/busybox | cut -c1-90; ls -la $OUT/busybox
  echo "BUSYBOX_OK"
fi

if [ "$what" = all -o "$what" = dropbear ]; then
  rm -rf $B/dropbear-2024.86 && tar -xjf /work/src/dropbear-2024.86.tar.bz2 -C $B
  cd $B/dropbear-2024.86
  # cles autorisees dans /conf (rootfs en lecture seule, $HOME de root = /)
  cat > localoptions.h <<'EOF'
#define DROPBEAR_SVR_PASSWORD_AUTH 1
#define DROPBEAR_SVR_PUBKEY_AUTH 1
#define DSS_PRIV_FILENAME "/conf/dropbear/dss_host_key"
#define RSA_PRIV_FILENAME "/conf/dropbear/rsa_host_key"
#define ECDSA_PRIV_FILENAME "/conf/dropbear/ecdsa_host_key"
#define ED25519_PRIV_FILENAME "/conf/dropbear/ed25519_host_key"
#define DROPBEAR_DSS 0
#define DEFAULT_PATH "/bin:/sbin:/usr/bin:/usr/sbin:/app/bin"
#define DEFAULT_ROOT_PATH "/bin:/sbin:/usr/bin:/usr/sbin:/app/bin"
#define SFTPSERVER_PATH "/app/bin/sftp-server"
EOF
  # authorized_keys lu dans /conf/dropbear/authorized_keys au lieu de ~/.ssh/
  python3 /work/sdtest/patch_dropbear.py src/svr-authpubkey.c
  grep -n 'AUTHKEYS' src/svr-authpubkey.c | head -6
  ./configure --host=arm-unknown-linux-uclibcgnueabi --disable-zlib --disable-wtmp --disable-lastlog --disable-utmp --disable-utmpx --disable-wtmpx --disable-pututline --disable-pututxline --enable-static \
     CC=${CROSS}gcc CFLAGS="-Os -march=armv5te -mtune=arm926ej-s" >/dev/null
  make -s -j"$(nproc)" PROGRAMS="dropbear dbclient dropbearkey scp" MULTI=1 STATIC=1 2>&1 | grep -E "error|Error" | head -20 || true
  ${CROSS}strip dropbearmulti
  cp dropbearmulti $OUT/dropbearmulti
  file $OUT/dropbearmulti | cut -c1-90; ls -la $OUT/dropbearmulti
  echo "DROPBEAR_OK"
fi
