#!/usr/bin/env python3
"""Décode la flash de la 2e caméra (révision ak3918av100 SDK, agencement différent de km01).
Partitions (env U-Boot) : KERNEL 3584K@0x50000, ROOTFS 1664K@0x3D0000 (squelette cpio newc),
CONFIG 64K@0x570000, APP2 10232K@0x580000, APP_CONF 512K@0xF7E000, FACTORY 8K@0xFFE000.
APP2 = en-tête 'S\\n2048\\n' + manifeste texte '[nom]<type>\\n<taille>\\n' puis données ;
les données utiles (modules .ko, configs, ramfs4.cpio.lz4) sont des flux LZ4 'legacy' (02 21 4c 18)
à repérer par magie. ramfs4.cpio.lz4 = vrai rootfs (busybox, app.out dvr163/kp2p, modules).
Usage : extract_km02.py <dump.bin> <dossier>"""
import sys, os, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import akromfs

def legacy_lz4(data, off):
    assert data[off:off+4] == b'\x02\x21\x4c\x18'
    i = off + 4; out = bytearray()
    while i + 4 <= len(data):
        ln = struct.unpack_from('<I', data, i)[0]; i += 4
        if ln == 0 or ln > 0x800000 or i + ln > len(data): break
        if data[i:i+4] == b'\x02\x21\x4c\x18': break
        out += akromfs.lz4_block_decompress(data[i:i+ln], 8 << 20); i += ln
        if data[i:i+4] == b'\x02\x21\x4c\x18': break
    return bytes(out)

def main():
    b = open(sys.argv[1], 'rb').read(); out = sys.argv[2]; os.makedirs(out, exist_ok=True)
    open(f'{out}/dtb.bin', 'wb').write(b[0x40000:0x50000])
    app = b[0x580000:0x580000 + 10232*1024]
    # tous les flux LZ4 legacy -> décompresser ; garder ceux qui sont des cpio
    i = 0; n = 0
    while True:
        i = app.find(b'\x02\x21\x4c\x18', i)
        if i < 0: break
        try:
            d = legacy_lz4(app, i)
            if d[:6] == b'070701':
                name = 'ramfs-principal.cpio' if len(d) > 2_000_000 else f'cpio-{i:06x}.cpio'
                open(f'{out}/{name}', 'wb').write(d); print(f'0x{0x580000+i:x} -> {name} ({len(d)} o)'); n += 1
        except Exception:
            pass
        i += 4
    print(f'{n} cpio extraits dans {out} (extraire ramfs-principal.cpio : cpio -idm < …)')

if __name__ == '__main__':
    main()
