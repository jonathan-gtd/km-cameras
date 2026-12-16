# Programmes de km03 (Ingenic T31Z, MIPS, noyau 3.10), installés dans la partition cfg (/home/cfg/km).
#   make            kmhi, kmbat, kmpub (statiques, chaîne Buildroot br2/km03_defconfig), kmimp et kmson
#                   (lié aux bibliothèques de la caméra : il faut leur extraction, CAM=…)
#   make installer  copie sur la caméra éveillée (tools/installer_cfg.sh)
CHAINE ?= $(HOME)/Projects/maison/cameras/sortie-km03/host/bin/mipsel-linux-
CAM ?= $(CURDIR)/../dumps/km03-extrait
CFLAGS := -O2 -std=gnu11 -Wall -static

all: bin/kmhi bin/kmbat bin/kmpub bin/kmimp bin/kmson

bin/kmhi: src/kmhi.c
	@mkdir -p bin
	$(CHAINE)gcc $(CFLAGS) -o $@ $< && $(CHAINE)strip $@

bin/kmbat: src/kmbat/kmbat.c
	@mkdir -p bin
	$(CHAINE)gcc $(CFLAGS) -o $@ $< && $(CHAINE)strip $@

bin/kmpub: ../firmware/kmpub/kmpub.c
	@mkdir -p bin
	$(CHAINE)gcc -O2 -std=gnu99 -Wall -static -o $@ $< && $(CHAINE)strip $@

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
