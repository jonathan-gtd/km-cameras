set -e
cd /fw
ROOTFS_OFF=$((0x210000))
ROOTFS_LEN=$((0x300000 - 0x210000))   # 0xF0000 = 983040
echo "rootfs partition: offset=0x210000 len=0x$(printf %x $ROOTFS_LEN) ($ROOTFS_LEN octets)"

# 1. extraire proprement le rootfs du dump (depuis l'offset, pas le fichier carve)
rm -rf rootfs_mod rootfs_orig.sqfs
dd if=/work/dump.bin of=rootfs_orig.sqfs bs=65536 skip=33 count=15 2>/dev/null
# taille reelle du squashfs (champ bytes_used, offset 0x28, 8 octets LE)
REAL=$(od -An -t u4 -j 40 -N 4 rootfs_orig.sqfs | tr -d ' ')
echo "taille squashfs d'origine: $REAL octets"
unsquashfs -q -n -d rootfs_mod rootfs_orig.sqfs >/dev/null
echo "--- shadow AVANT ---"; cat rootfs_mod/etc/shadow

# 2. vider le mot de passe root (champ hash vide => login root sans mot de passe)
sed -i 's#^root:[^:]*:#root::#' rootfs_mod/etc/shadow
echo "--- shadow APRES ---"; cat rootfs_mod/etc/shadow

# 3. reconstruire le squashfs (meme compresseur xz, meme bloc 64K)
rm -f rootfs_new.sqfs
mksquashfs rootfs_mod rootfs_new.sqfs -comp xz -b 65536 -noappend -no-progress -all-root >/dev/null
NEW=$(stat -c %s rootfs_new.sqfs)
echo "nouveau squashfs: $NEW octets (limite $ROOTFS_LEN)"
if [ "$NEW" -gt "$ROOTFS_LEN" ]; then echo "!!! TROP GROS, abandon"; exit 1; fi

# 4. verifier qu'il se remonte et que shadow est bon
rm -rf verify && unsquashfs -q -n -d verify rootfs_new.sqfs >/dev/null
echo "--- verif shadow dans le nouveau squashfs ---"; grep "^root:" verify/etc/shadow
unsquashfs -s rootfs_new.sqfs | grep -iE "compression|block size|inodes" | head

# 5. fabriquer l'image 8 Mo complete = dump original + rootfs remplace
cp /work/dump.bin /work/dump_decloud_v1.bin
# effacer la zone rootfs a 0xFF puis ecrire le nouveau squashfs
python3 - <<EOF
off=0x210000; ln=0xF0000
d=bytearray(open('/work/dump_decloud_v1.bin','rb').read())
new=open('/fw/rootfs_new.sqfs','rb').read()
d[off:off+ln]=b'\xff'*ln
d[off:off+len(new)]=new
open('/work/dump_decloud_v1.bin','wb').write(d)
print("image ecrite:", len(d), "octets ; rootfs insere:", len(new), "octets")
EOF

ls -la /work/dump_decloud_v1.bin
echo "SHA256:"; sha256sum /work/dump_decloud_v1.bin
echo "--- controle: zones inchangees (uboot/dtb/kernel/app/config identiques au dump) ---"
python3 - <<EOF
a=open('/work/dump.bin','rb').read(); b=open('/work/dump_decloud_v1.bin','rb').read()
import sys
segs={'uboot':(0,0x40000),'dtb':(0x40000,0x50000),'kernel':(0x50000,0x210000),
      'rootfs':(0x210000,0x300000),'app':(0x300000,0x7a0000),'config':(0x7a0000,0x800000)}
for n,(s,e) in segs.items():
    print(f"{n:8s} {'IDENTIQUE' if a[s:e]==b[s:e] else 'MODIFIE'}")
EOF
