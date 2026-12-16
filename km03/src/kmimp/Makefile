# kmimp (vidéo) et kmson (son) de km03 : lié aux bibliothèques de la caméra (uClibc 0.9.33, libimp du SDK T31)
# et non à la uClibc-ng de notre chaîne : deux libc dans un même processus ne cohabitent pas.
CHAINE ?= $(HOME)/Projects/maison/cameras/sortie-km03/host/bin/mipsel-linux-
CAM ?= $(HOME)/Projects/maison/cameras/km-firmware/dumps/km03-extrait
SYSROOT := $(shell $(CHAINE)gcc -print-sysroot)
LIBGCC := $(shell $(CHAINE)gcc -print-libgcc-file-name)
LIBS := $(CAM)/app/lib/libimp.so $(CAM)/app/lib/libalog.so $(CAM)/rootfs/lib/librt.so.0 \
	$(CAM)/rootfs/lib/libm.so.0 $(CAM)/rootfs/lib/libpthread.so.0 $(CAM)/rootfs/lib/libdl.so.0 \
	$(CAM)/rootfs/lib/libc.so.0
CFLAGS := -O2 -std=gnu11 -Wall -Wextra

kmimp: kmimp.o rtsp.o
	$(CHAINE)gcc -nostdlib -o $@ $(SYSROOT)/usr/lib/crt1.o $(SYSROOT)/usr/lib/crti.o $^ $(LIBS) $(LIBGCC) \
		$(SYSROOT)/usr/lib/crtn.o -Wl,-dynamic-linker,/lib/ld-uClibc.so.0 \
		-Wl,-rpath-link,$(CAM)/rootfs/lib -Wl,--allow-shlib-undefined
	$(CHAINE)strip $@

kmson: kmson.o
	$(CHAINE)gcc -nostdlib -o $@ $(SYSROOT)/usr/lib/crt1.o $(SYSROOT)/usr/lib/crti.o $^ $(LIBS) $(LIBGCC) \
		$(SYSROOT)/usr/lib/crtn.o -Wl,-dynamic-linker,/lib/ld-uClibc.so.0 \
		-Wl,-rpath-link,$(CAM)/rootfs/lib -Wl,--allow-shlib-undefined
	$(CHAINE)strip $@

%.o: %.c imp.h rtsp.h
	$(CHAINE)gcc $(CFLAGS) -c -o $@ $<

clean:
	rm -f kmimp kmson *.o
