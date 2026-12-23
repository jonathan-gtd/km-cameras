#!/usr/bin/env python3
"""Partition APP2 de km02 avec le firmware libre en flash (démarrage sans carte SD).

    build_app2_km02.py <flash d'origine km02> <arbo>/usr <app2.bin>

APP2 (10232K @ 0x580000) = en-tête texte 'S\\n2048\\n[nom]…' puis les fichiers ; le chargeur rapide
du SPL (« FAST ») décompresse ramfs4.cpio.lz4 (flux LZ4 « legacy », un seul bloc) en mémoire
(initrd 0x83800000, 8 Mo au plus) : c'est le système de fichiers racine.

On ne change QUE ce flux, à la même place et à la même longueur exacte (en-tête et autres fichiers
intacts : le chargeur lit la même zone qu'avant) :
  - usr/bin/app.out (appli d'origine, 5,2 Mo) retiré : sans cela la racine dépasserait 8 Mo ;
  - /kmusr/usr = notre arborescence (sans usr/modules : ceux de km02 y sont montés au démarrage) ;
  - etc/init.d/rcS : notre firmware démarre depuis la flash ; carte SD portant km02/carte (avec
    /etc/jffs2/core_dump, déjà présent) → démarrage sur la carte comme avant (secours sans pince) ;
  - etc/init.d/km : lanceur (comme run.sh de la carte).
Le bloc LZ4 est écrit en littéraux seuls, complété par des zéros (après la fin du cpio, ignorés)
pour retomber sur la longueur d'origine. Vérifié par un décompresseur indépendant (python3-lz4).
"""
import os, stat, struct, sys

APP2_OFF, APP2_LEN = 0x580000, 10232 * 1024
RAMFS_OFF, RAMFS_LEN = 0x1C1DE9, 5808352      # dans APP2 ; taille écrite dans l'en-tête
MAGIC = b'\x02\x21\x4c\x18'
INITRD_MAX = 8 << 20

RCS_ORIGINE_SD = b'''    if [ -f /mnt/tf/app.out_nostrip ];then
        /mnt/tf/app.out_nostrip
        sync
        umount /mnt/tf
        exit -1
    fi
    app.out&
elif [ -f /etc/jffs2/no_start_app ];then
    echo "skip app start..."
else
    app.out&
fi
'''
RCS_NOUVEAU_SD = b'''    # km02 : firmware libre en flash ; la carte ne sert que si elle porte km02/carte (secours)
    if [ -f /mnt/tf/app.out_nostrip ] && [ -e /mnt/tf/km02/carte -o ! -x /kmusr/usr/km/start ];then
        /mnt/tf/app.out_nostrip
        sync
        umount /mnt/tf
        exit -1
    fi
    exec /etc/init.d/km
elif [ -f /etc/jffs2/no_start_app ];then
    echo "skip app start..."
else
    exec /etc/init.d/km
fi
'''
# Meme longueur que le lanceur de la 0.14.6 : rien n'est decale, quelques blocs de flash seulement changent.
LANCEUR = b'''#!/bin/sh
# km02 : firmware libre depuis la flash (/kmusr/usr) monte sur /usr (origine : /mnt/usr-origine) ;
# modules : sous-montage a refaire, sinon /usr/modules est vide (ni micro ni sirene).
#-------------------------------------------------------------------
mount --bind /usr/modules /kmusr/usr/modules
mkdir -p /mnt/usr-origine && mount --bind /usr /mnt/usr-origine
mount --bind /kmusr/usr /usr
mount --bind /mnt/usr-origine/modules /usr/modules
echo "=== km02 : firmware $(cat /usr/km/version) depuis la flash ===" > /dev/ttySAK0
rm -f /tmp/km.log
/usr/km/start >> /tmp/km.log 2>&1 < /dev/null &
exec /usr/bin/tail -f /tmp/km.log > /dev/ttySAK0 2>&1
'''


def legacy_lz4_un_bloc(flux):
    assert flux[:4] == MAGIC, "pas un flux LZ4 legacy"
    n = struct.unpack_from('<I', flux, 4)[0]
    assert 8 + n == len(flux), "le flux n'est pas fait d'un seul bloc"
    return flux[8:]


def lire_cpio(d):
    """newc → liste de (entête dict, nom, données) ; s'arrête à TRAILER!!!"""
    out, i = [], 0
    champs = ('ino mode uid gid nlink mtime filesize devmajor devminor rdevmajor rdevminor '
              'namesize check').split()
    while True:
        assert d[i:i+6] == b'070701', f"cpio : magie attendue à {i}"
        h = {k: int(d[i+6+8*j:i+14+8*j], 16) for j, k in enumerate(champs)}
        i += 110
        nom = d[i:i+h['namesize']-1].decode(); i = (i + h['namesize'] + 3) & ~3
        data = d[i:i+h['filesize']]; i = (i + h['filesize'] + 3) & ~3
        if nom == 'TRAILER!!!':
            return out
        out.append((h, nom, data))


def ecrire_cpio(entrees):
    o = bytearray(); ino = 1
    for h, nom, data in entrees + [({'mode': 0, 'nlink': 1}, 'TRAILER!!!', b'')]:
        nb = nom.encode() + b'\0'
        v = [ino, h.get('mode', 0), h.get('uid', 0), h.get('gid', 0), h.get('nlink', 1),
             h.get('mtime', 0), len(data), h.get('devmajor', 0), h.get('devminor', 0),
             h.get('rdevmajor', 0), h.get('rdevminor', 0), len(nb), 0]
        o += b'070701' + b''.join(b'%08X' % x for x in v) + nb
        o += b'\0' * (-len(o) % 4) + data
        o += b'\0' * (-len(o) % 4)
        ino += 1
    return bytes(o)


def arbo_en_cpio(racine, prefixe):
    """Arborescence locale → entrées cpio (propriétaire root, modes conservés), sans usr/modules."""
    out = [({'mode': stat.S_IFDIR | 0o755, 'nlink': 2}, prefixe, b'')]
    base = os.path.dirname(os.path.abspath(racine))       # …/usr → on garde « usr/… »
    for d, dirs, files in os.walk(racine):
        dirs.sort(); files.sort()
        rel = os.path.relpath(d, base)
        if rel == 'usr':
            dirs[:] = [x for x in dirs if x != 'modules']
        liens = [x for x in dirs if os.path.islink(os.path.join(d, x))]   # liens vers des dossiers
        dirs[:] = [x for x in dirs if x not in liens]
        files = sorted(files + liens)
        out.append(({'mode': stat.S_IFDIR | (os.lstat(d).st_mode & 0o7777), 'nlink': 2},
                    f'{prefixe}/{rel}', b''))
        for f in files:
            p = os.path.join(d, f); st = os.lstat(p)
            if stat.S_ISLNK(st.st_mode):
                data = os.readlink(p).encode()
            elif stat.S_ISREG(st.st_mode):
                data = open(p, 'rb').read()
            else:
                sys.exit(f"type de fichier non géré : {p}")
            out.append(({'mode': st.st_mode, 'nlink': 1}, f'{prefixe}/{rel}/{f}', data))
    out.append(({'mode': stat.S_IFDIR | 0o755, 'nlink': 2}, f'{prefixe}/usr/modules', b''))
    return out


def bloc_litteraux(contenu, taille_bloc):
    """Un bloc LZ4 fait d'une seule séquence de littéraux, de longueur EXACTE taille_bloc :
    contenu + zéros. Bloc = jeton (0xF0) + octets de longueur + littéraux."""
    def longueur(L):
        return 1 + ((L - 15) // 255 + 1) + L
    L = taille_bloc - 2 - (taille_bloc // 256)
    while longueur(L) < taille_bloc: L += 1
    while longueur(L) > taille_bloc: L -= 1
    if longueur(L) != taille_bloc:
        sys.exit("longueur exacte impossible (cas limite des octets de longueur)")
    assert L >= len(contenu), "contenu trop grand pour la place d'origine"
    r = L - 15; ext = b'\xff' * (r // 255) + bytes([r % 255])
    return b'\xf0' + ext + contenu + b'\0' * (L - len(contenu)), L


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    flash, usr, sortie = sys.argv[1:]
    for p in ('km/start', 'km/version', 'bin/busybox', 'bin/kmpower'):
        if not os.path.exists(os.path.join(usr, p)):
            sys.exit(f"{usr} : {p} absent (donner le dossier …/usr d'une arborescence complète)")
    if 'TOPIC=km02' not in open(os.path.join(usr, 'km/mqtt.conf')).read():
        sys.exit(f"{usr} : réglages qui ne sont pas ceux de km02 (arbo_camera.sh … km02 …)")

    b = open(flash, 'rb').read()
    assert len(b) == 16 << 20, "copie de flash de 16 Mo attendue"
    app = b[APP2_OFF:APP2_OFF + APP2_LEN]
    assert app[:7] == b'S\n2048\n' and b'[ramfs4.cpio.lz4]#\n?\n' + MAGIC + b'%d\n' % RAMFS_LEN in app[:0x200], \
        "en-tête APP2 inattendu (pas la flash d'origine de km02 ?)"
    flux = app[RAMFS_OFF:RAMFS_OFF + RAMFS_LEN]
    import lz4.block
    orig = lz4.block.decompress(legacy_lz4_un_bloc(flux), uncompressed_size=INITRD_MAX)
    entrees = lire_cpio(orig)
    noms = {n for _, n, _ in entrees}
    assert {'etc/init.d/rcS', 'usr/bin/app.out', 'usr/modules'} <= noms, "racine d'origine inattendue"

    nouv = []
    for h, nom, data in entrees:
        if nom == 'usr/bin/app.out':
            continue
        if nom == 'etc/init.d/rcS':
            assert data.count(RCS_ORIGINE_SD) == 1, "rcS d'origine inattendu"
            data = data.replace(RCS_ORIGINE_SD, RCS_NOUVEAU_SD)
        nouv.append((h, nom, data))
    rcs = [e for e in nouv if e[1] == 'etc/init.d/rcS'][0][0]
    nouv.append(({'mode': stat.S_IFREG | 0o755, 'nlink': 1, 'mtime': rcs.get('mtime', 0)},
                 'etc/init.d/km', LANCEUR))
    nouv += arbo_en_cpio(usr, 'kmusr')
    cpio = ecrire_cpio(nouv)

    bloc, L = bloc_litteraux(cpio, RAMFS_LEN - 8)
    assert L <= INITRD_MAX, f"racine décompressée {L} > 8 Mo"
    nflux = MAGIC + struct.pack('<I', len(bloc)) + bloc
    assert len(nflux) == RAMFS_LEN
    napp = app[:RAMFS_OFF] + nflux + app[RAMFS_OFF + RAMFS_LEN:]
    assert len(napp) == APP2_LEN and napp[:RAMFS_OFF] == app[:RAMFS_OFF]
    assert napp[RAMFS_OFF + RAMFS_LEN:] == app[RAMFS_OFF + RAMFS_LEN:]

    # contre-vérification indépendante : décompression python3-lz4 puis relecture du cpio
    d = lz4.block.decompress(legacy_lz4_un_bloc(napp[RAMFS_OFF:RAMFS_OFF + RAMFS_LEN]),
                             uncompressed_size=INITRD_MAX)
    assert d[:len(cpio)] == cpio and set(d[len(cpio):]) <= {0}
    relu = {n: data for _, n, data in lire_cpio(d)}
    assert 'usr/bin/app.out' not in relu and relu['etc/init.d/km'] == LANCEUR
    assert relu['kmusr/usr/km/start'] == open(os.path.join(usr, 'km/start'), 'rb').read()
    assert b'exec /etc/init.d/km' in relu['etc/init.d/rcS']

    open(sortie, 'wb').write(napp)
    print(f"{sortie} : APP2 de km02, firmware {open(os.path.join(usr, 'km/version')).read().strip()} "
          f"en flash ; racine {len(cpio)} o (origine {len(orig.rstrip(bytes(1)))} o), "
          f"décompressée {L} o ≤ {INITRD_MAX} ; seuls les octets 0x{APP2_OFF+RAMFS_OFF:x}…"
          f"0x{APP2_OFF+RAMFS_OFF+RAMFS_LEN:x} changent")


if __name__ == '__main__':
    main()
