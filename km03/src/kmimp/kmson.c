/* kmson : joue un son de la caméra km03 sur son haut-parleur (sirène, carillon).
 *
 *   kmson [-v VOLUME] [-d SECONDES] FICHIER
 *
 * FICHIER : G.711 µ-law brut (.g711u), WAV (µ-law ou PCM 16 bits) ou PCM 16 bits brut (.pcm), 8 kHz mono,
 * comme les sons d'origine de /app/sound. -d : rejoue le son en boucle pendant ce nombre de secondes
 * (0, par défaut : une seule fois). -v : volume de libimp (-30 à 120, 100 par défaut). SIGTERM arrête.
 *
 * Comme ppsapp (libppsmedia : pps_media_set_amplifier_pwr, pps_media_ao_*) : l'ampli du haut-parleur
 * s'allume par l'ioctl 0x40044701 de /dev/strnio sur la broche « AcShdn », puis le son passe par la
 * sortie audio 0 de libimp, voie 0, en trames de 16 bits ; une trame refusée (file pleine) est renvoyée. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include "imp.h"

#define TAUX 8000
#define ECH_TRAME 400 /* 50 ms */

static volatile sig_atomic_t fin;
static void arret(int s) { (void)s; fin = 1; }

/* ampli : 1 allumé, 0 coupé */
static int ampli(int marche)
{
	struct { char nom[20]; int val; } a;
	memset(&a, 0, sizeof(a));
	strcpy(a.nom, "AcShdn");
	a.val = marche;
	int fd = open("/dev/strnio", O_RDWR);
	if (fd < 0) {
		perror("kmson : /dev/strnio");
		return -1;
	}
	int r = ioctl(fd, 0x40044701, &a);
	if (r)
		perror("kmson : ampli");
	close(fd);
	return r;
}

static int16_t ulaw(uint8_t u)
{
	u = ~u;
	int t = ((u & 0x0f) << 3) + 0x84;
	t <<= (u & 0x70) >> 4;
	return (u & 0x80) ? 0x84 - t : t - 0x84;
}

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* lit le fichier et le rend en échantillons 16 bits */
static int16_t *charger(const char *nom, int *nech)
{
	FILE *f = fopen(nom, "rb");
	if (!f) {
		perror(nom);
		return NULL;
	}
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *d = malloc(n > 0 ? n : 1);
	if (!d || fread(d, 1, n, f) != (size_t)n) {
		fclose(f);
		free(d);
		return NULL;
	}
	fclose(f);
	const uint8_t *p = d;
	long np = n;
	int format = strstr(nom, ".pcm") ? 1 : 7; /* 1 PCM 16 bits, 7 µ-law */
	if (n > 12 && !memcmp(d, "RIFF", 4) && !memcmp(d + 8, "WAVE", 4)) {
		long i = 12;
		np = 0;
		while (i + 8 <= n) {
			uint32_t t = le32(d + i + 4);
			if (!memcmp(d + i, "fmt ", 4) && t >= 16) {
				format = d[i + 8] | d[i + 9] << 8;
				if (le32(d + i + 12) != TAUX || (d[i + 10] | d[i + 11] << 8) != 1)
					fprintf(stderr, "kmson : %s n'est pas en 8 kHz mono, joué tel quel\n", nom);
			} else if (!memcmp(d + i, "data", 4)) {
				p = d + i + 8;
				np = t <= (uint32_t)(n - i - 8) ? (long)t : n - i - 8;
				break;
			}
			i += 8 + t + (t & 1);
		}
		if (format != 1 && format != 7) {
			fprintf(stderr, "kmson : format WAV %d non pris en charge\n", format);
			free(d);
			return NULL;
		}
	}
	int k = format == 1 ? np / 2 : np;
	int16_t *e = malloc((k + ECH_TRAME) * sizeof(int16_t));
	if (!e) {
		free(d);
		return NULL;
	}
	for (int j = 0; j < k; j++)
		e[j] = format == 1 ? (int16_t)(p[2 * j] | p[2 * j + 1] << 8) : ulaw(p[j]);
	free(d);
	*nech = k;
	return e;
}

int main(int argc, char **argv)
{
	int vol = 100, duree = 0, o;
	while ((o = getopt(argc, argv, "v:d:")) != -1) {
		if (o == 'v')
			vol = atoi(optarg);
		else if (o == 'd')
			duree = atoi(optarg);
		else
			optind = argc + 1;
	}
	if (optind != argc - 1) {
		fprintf(stderr, "usage : kmson [-v VOLUME] [-d SECONDES] FICHIER\n");
		return 2;
	}
	int n;
	int16_t *son = charger(argv[optind], &n);
	if (!son || n == 0)
		return 1;
	signal(SIGTERM, arret);
	signal(SIGINT, arret);

	IMPAudioIOAttr attr = { TAUX, 16, 1, 20, ECH_TRAME, 1 };
	int r;
	if ((r = IMP_AO_SetPubAttr(0, &attr)) || (r = IMP_AO_Enable(0)) || (r = IMP_AO_EnableChn(0, 0))) {
		fprintf(stderr, "kmson : sortie audio refusée (%d)\n", r);
		return 1;
	}
	if (IMP_AO_SetVol(0, 0, vol))
		fprintf(stderr, "kmson : volume %d refusé\n", vol);
	ampli(1);
	usleep(150000); /* comme ppsapp, le temps que l'ampli démarre */

	/* échantillons à jouer : le son une fois, ou la durée demandée (en boucle, coupé net) */
	long total = duree > 0 ? (long)duree * TAUX : n, joues = 0;
	int16_t trame[ECH_TRAME];
	int pos = 0, seq = 0;
	while (!fin) {
		int k = 0;
		while (k < ECH_TRAME && joues < total) {
			if (pos >= n)
				pos = 0;
			int m = n - pos < ECH_TRAME - k ? n - pos : ECH_TRAME - k;
			if (m > total - joues)
				m = total - joues;
			joues += m;
			memcpy(trame + k, son + pos, m * sizeof(int16_t));
			k += m;
			pos += m;
		}
		if (k == 0)
			break;
		memset(trame + k, 0, (ECH_TRAME - k) * sizeof(int16_t));
		IMPAudioFrame f = { 16, 1, trame, 0, 0, seq++, sizeof(trame) };
		/* file pleine (20 trames) : SendFrame refuse au lieu d'attendre ; comme ppsapp, on réessaie */
		int essais = 0;
		while ((r = IMP_AO_SendFrame(0, 0, &f, 1)) && !fin && ++essais < 100)
			usleep(20000);
		if (r && !fin) {
			fprintf(stderr, "kmson : trame %d refusée (%d)\n", seq - 1, r);
			break;
		}
		if (k < ECH_TRAME)
			break;
	}
	if (fin)
		IMP_AO_ClearChnBuf(0, 0);   /* arrêt demandé : on jette la file */
	else {
		IMP_AO_FlushChnBuf(0, 0);   /* fin du son : il reste jusqu'à frmNum trames en file */
		usleep(attr.frmNum * 50000 + 100000);
	}
	ampli(0);
	IMP_AO_DisableChn(0, 0);
	IMP_AO_Disable(0);
	free(son);
	return 0;
}
