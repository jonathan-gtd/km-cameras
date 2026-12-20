set +e
UB=/tmp/ub.bin
dd if=/work/dump.bin bs=65536 skip=0 count=4 of=$UB 2>/dev/null   # 256K uboot
echo "===== 1. chaines gvsdupdate / noms de fichiers SD attendus ====="
strings -n 4 $UB | grep -iE "gvsdupdate|sdupdate|fatload|fatls|mmc rescan|mmc dev|\.bin|\.img|\.gv|update|burn|factory|aotaa|ota" | sort -u | head -50
echo
echo "===== 2. autour de 'fatfs' / 'mout' (le message vu au boot) ====="
strings -n 3 $UB | grep -iE "fatfs|mout|mount|no card|card present|rescan" | sort -u | head
echo
echo "===== 3. commandes env liees a la MAJ SD ====="
strings -n 4 /work/dump.bin | grep -iE "^(gvsdupdate|sdupdate|update_|ota|burn)[a-z_]*=" | sort -u | head
echo
echo "===== 4. factory / aging cote ipc (mode test SD) ====="
strings -n 5 /fw/app/bin/ipc | grep -iE "jd_factory|jd_laohua|aging|factory_mode|gv_factory|/mnt/sdcard/[a-z_.]+|telnet" | sort -u | head -30
echo
echo "===== 5. le binaire 'update' (statique) : noms de partitions + fichiers ====="
strings -n 5 /fw/app/bin/update | grep -iE "uboot|kernel|rootfs|^app$|config|\.bin|/mnt|/tmp|partition|mtd|flashcp|%s" | sort -u | head -40
