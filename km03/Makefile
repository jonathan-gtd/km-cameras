# Programmes de km03 (Ingenic T31Z, MIPS, noyau 3.10), installés dans la partition cfg (/home/cfg/km).
#   make            kmhi, kmbat, kmpub, kmimp, kmson (chaîne Buildroot br2/km03_defconfig), tous liés aux
#                   bibliothèques de la caméra (il faut leur extraction, CAM=…)
#   make installer  copie sur la caméra éveillée (tools/installer_cfg.sh)
CHAINE ?= $(HOME)/Projects/maison/cameras/sortie-km03/host/bin/mipsel-linux-
CAM ?= $(CURDIR)/../dumps/km03-extrait
CFLAGS := -O2 -std=gnu11 -Wall -static

all: bin/kmhi bin/kmbat bin/kmpub bin/kmimp bin/kmson

# kmhi, kmbat, kmpub : liés à la uClibc 0.9.33 de la caméra (comme kmimp) plutôt que statiques : ~190 Ko
# de moins dans la partition cfg (448 Ko). clock_gettime est dans librt pour cette uClibc.
SYSROOT = $(shell $(CHAINE)gcc -print-sysroot)
LIBGCC = $(shell $(CHAINE)gcc -print-libgcc-file-name)
LIER = $(CHAINE)gcc -nostdlib -o $@ $(SYSROOT)/usr/lib/crt1.o $(SYSROOT)/usr/lib/crti.o $(basename $@).o \
	$(CAM)/rootfs/lib/librt.so.0 $(CAM)/rootfs/lib/libc.so.0 $(LIBGCC) $(SYSROOT)/usr/lib/crtn.o \
	-Wl,-dynamic-linker,/lib/ld-uClibc.so.0 -Wl,-rpath-link,$(CAM)/rootfs/lib && $(CHAINE)strip $@ && rm -f $(basename $@).o

bin/kmhi: src/kmhi.c
	@mkdir -p bin
	$(CHAINE)gcc -O2 -std=gnu11 -Wall -c -o bin/kmhi.o $<
	$(LIER)

bin/kmbat: src/kmbat/kmbat.c
	@mkdir -p bin
	$(CHAINE)gcc -O2 -std=gnu11 -Wall -c -o bin/kmbat.o $<
	$(LIER)

bin/kmpub: ../firmware/kmpub/kmpub.c
	@mkdir -p bin
	$(CHAINE)gcc -O2 -std=gnu99 -Wall -c -o bin/kmpub.o $<
	$(LIER)

bin/kmimp: src/kmimp/kmimp.c src/kmimp/rtsp.c src/kmimp/imp.h src/kmimp/rtsp.h
	@mkdir -p bin
	$(MAKE) -C src/kmimp CHAINE=$(CHAINE) CAM=$(CAM)
	cp src/kmimp/kmimp $@

bin/kmson: src/kmimp/kmson.c src/kmimp/imp.h
	@mkdir -p bin
	$(MAKE) -C src/kmimp kmson CHAINE=$(CHAINE) CAM=$(CAM)
	cp src/kmimp/kmson $@

installer: all
	tools/installer_cfg.sh

clean:
	rm -f bin/kmhi bin/kmbat bin/kmpub bin/kmimp bin/kmson
	$(MAKE) -C src/kmimp clean

.PHONY: all installer clean
