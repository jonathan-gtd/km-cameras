set +e
cd /fw
python3 - <<'PY'
import lzma
d=open('/fw/kernel.uimg','rb').read()
out=None
for i in [j for j in range(len(d)) if d.startswith(b'\xfd7zXZ\x00', j)][:5]:
    try:
        dec=lzma.LZMADecompressor(format=lzma.FORMAT_XZ)
        out=dec.decompress(d[i:])
        print("xz @", hex(i), "->", len(out), "octets")
        if len(out) > 1000000: break
    except Exception as e:
        print("xz @", hex(i), "erreur", e)
if out: open('/fw/vmlinux.bin','wb').write(out)
PY
ls -la /fw/vmlinux.bin
echo "== systemes de fichiers =="
strings -n 3 /fw/vmlinux.bin | grep -xE "ext2|ext3|ext4|vfat|msdos|exfat|squashfs|jffs2|tmpfs|ramfs|nfs|cifs|ubifs|f2fs|overlay|fuse|devpts|debugfs" | sort -u | tr "\n" " "; echo
echo "== indices reseau / fs =="
strings -n 5 /fw/vmlinux.bin | grep -E "^(EXT4-fs|EXT2-fs|FAT-fs|overlayfs|fuse init|tun: |bridge: |IPv6|ip_tables|nf_conntrack)" | cut -c1-60 | sort -u | head -15
