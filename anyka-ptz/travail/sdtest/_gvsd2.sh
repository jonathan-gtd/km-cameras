set +e
OD=/opt/xt/x-tools/arm-unknown-linux-uclibcgnueabi/bin/arm-unknown-linux-uclibcgnueabi-objdump
UB=/tmp/ub.bin
dd if=/work/dump.bin bs=65536 skip=0 count=4 of=$UB 2>/dev/null

echo "===== contexte autour des noms de fichiers SD (offsets) ====="
for s in akv300Lall akv300Lsd akv300Lota gvsdupdate; do
  echo "-- $s --"
  grep -aob "$s" $UB | head
done

echo
echo "===== desassemblage brut autour de gvsdupdate : recherche magic / crc / decrypt / sf update ====="
# U-Boot charge en RAM a une base inconnue ; on desassemble en binaire ARM et on cherche les motifs texte
strings -n 4 $UB | grep -iE "crc|magic|sign|verify|decrypt|check.*sum|header|0x[0-9a-fA-F]{6,8}|sf update|sf write|sf erase|flashcp|AK_IMG|anyka|pack" | sort -u | head -40

echo
echo "===== y a-t-il une entete attendue ? (chaines proches de 'img' / 'pack' / 'head') ====="
strings -n 4 $UB | grep -iE "img|pack|head|magic|len|size|version|md5|sha" | grep -iE "head|magic|pack|\.img|verif|len=|size=|total" | sort -u | head -30

echo
echo "===== la partition 'app' du dump : est-elle en clair (squashfs) ou chiffree ? ====="
dd if=/work/dump.bin bs=65536 skip=48 count=1 2>/dev/null | od -A x -t x1z -N 16 | head -1
echo "(hsqs = squashfs en clair)"

echo
echo "===== format image OTA : header ? (zone 0x300000 debut app) ====="
dd if=/work/dump.bin bs=1 skip=$((0x300000)) count=64 2>/dev/null | od -A x -t x1z | head -4
