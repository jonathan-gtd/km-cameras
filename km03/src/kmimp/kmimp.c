/*
 * kmimp : capture vidéo de km03 (Ingenic T31Z, capteur sc3338) par libimp, flux H.264 brut (Annex B).
 *
 *   kmimp [-o FICHIER] [-r rtsp://HÔTE:PORT/NOM] [-t SECONDES] [-l LARGEUR -h HAUTEUR] [-f IPS] [-b KBPS]
 *
 * -r publie le flux vers un serveur RTSP qui accepte les flux poussés (go2rtc). Sans -o ni -r, le flux
 * part sur la sortie standard. ppsapp doit être arrêté (il tient l'ISP) et `kmhi -d`
 * doit tourner, sinon la puce Wi-Fi coupe l'alimentation.
 */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include "imp.h"
#include "rtsp.h"

/* IMPSensorInfo (0x50 octets) : nom, bus I2C, type, adresse (sc3338 en 0-0030 dans /sys/bus/i2c) */
struct capteur {
	char nom[32];
	int bus;          /* 1 = I2C */
	char type[20];
	int adresse;
	int adaptateur;
	char reste[0x50 - 0x40];
};

/* IMPFSChnAttr (0x50 octets), champs nommés d'après les messages de libimp */
struct fs_attr {
	int largeur, hauteur, format;              /* format 10 = NV12 (table pixfmt_to_string) */
	int crop_actif, crop_g, crop_h, crop_l, crop_ht;
	int ech_actif, ech_l, ech_h;
	int ips_num, ips_den, nb_tampons, type;
	int fcrop[5];
};

#define PROFIL_AVC_MAIN 77
#define RC_CBR 1

static volatile int fin;
static void arreter(int s) { (void)s; fin = 1; }

static uint8_t g_image[1 << 20];    /* unité d'accès complète (une image), Annex B */

/* Publie une image ; ouvre la session à la première image qui porte SPS et PPS, la rouvre après une
   coupure (à l'image I suivante, demandée). */
static void publier(const char *url, const uint8_t *au, size_t n, uint32_t ts)
{
	static int ouvert, demande;
	const uint8_t *p = au, *fin = au + n, *apres, *nal, *sps = NULL, *pps = NULL;
	size_t l, nsps = 0, npps = 0;
	if (!ouvert) {
		while ((nal = nal_suivante(p, fin, &l, &apres))) {
			if ((nal[0] & 0x1f) == 7) { sps = nal; nsps = l; }
			if ((nal[0] & 0x1f) == 8) { pps = nal; npps = l; }
			p = apres;
		}
		if (!sps || !pps || nsps < 4) {
			if (!demande) {
				IMP_Encoder_RequestIDR(0);
				demande = 1;
			}
			return;
		}
		demande = 0;
		if (rtsp_ouvrir(url, sps, nsps, pps, npps)) {
			fprintf(stderr, "kmimp : connexion RTSP à %s impossible\n", url);
			return;
		}
		fprintf(stderr, "kmimp : flux publié vers %s\n", url);
		ouvert = 1;
	}
	if (rtsp_image(au, n, ts)) {
		fprintf(stderr, "kmimp : flux RTSP coupé\n");
		rtsp_fermer();
		ouvert = 0;
	}
}

static int ecrire_tout(int fd, const void *p, size_t n)
{
	const char *c = p;
	while (n) {
		ssize_t w = write(fd, c, n);
		if (w <= 0)
			return -1;
		c += w;
		n -= w;
	}
	return 0;
}

#define VERIFIER(appel) do { int r_ = (appel); if (r_) { fprintf(stderr, "kmimp : %s -> %d\n", #appel, r_); return 1; } } while (0)

int main(int argc, char **argv)
{
	const char *sortie = NULL, *url = NULL;
	int duree = 0, l = 2304, h = 1296, ips = 15, kbps = 1500, o;
	while ((o = getopt(argc, argv, "o:r:t:l:h:f:b:")) != -1) {
		switch (o) {
		case 'o': sortie = optarg; break;
		case 'r': url = optarg; break;
		case 't': duree = atoi(optarg); break;
		case 'l': l = atoi(optarg); break;
		case 'h': h = atoi(optarg); break;
		case 'f': ips = atoi(optarg); break;
		case 'b': kbps = atoi(optarg); break;
		default:
			fprintf(stderr, "usage : kmimp [-o FICHIER] [-r URL] [-t S] [-l L -h H] [-f IPS] [-b KBPS]\n");
			return 2;
		}
	}
	int fd = sortie ? open(sortie, O_WRONLY | O_CREAT | O_TRUNC, 0644) : url ? -1 : 1;
	if (fd < 0 && sortie) {
		perror(sortie);
		return 1;
	}
	signal(SIGINT, arreter);
	signal(SIGTERM, arreter);
	signal(SIGPIPE, arreter);

	struct capteur c;
	memset(&c, 0, sizeof(c));
	strcpy(c.nom, "sc3338");
	c.bus = 1;
	strcpy(c.type, "sc3338");
	c.adresse = 0x30;
	VERIFIER(IMP_ISP_Open());
	if (IMP_ISP_AddSensor(&c)) {
		/* capteur resté enregistré dans le noyau par ppsapp : l'arrêter, le retirer, recommencer */
		int d = IMP_ISP_DisableSensor();
		int e = IMP_ISP_DelSensor(&c);
		int f = IMP_ISP_Close();
		int g = IMP_ISP_Open();
		fprintf(stderr, "kmimp : capteur déjà présent ; Disable %d Del %d Close %d Open %d\n", d, e, f, g);
		VERIFIER(IMP_ISP_AddSensor(&c));
	}
	VERIFIER(IMP_ISP_EnableSensor());
	VERIFIER(IMP_System_Init());
	if (IMP_ISP_EnableTuning())
		fprintf(stderr, "kmimp : EnableTuning en échec, on continue\n");

	struct fs_attr fa;
	memset(&fa, 0, sizeof(fa));
	fa.largeur = l;
	fa.hauteur = h;
	fa.format = 10;
	fa.ips_num = ips;
	fa.ips_den = 1;
	fa.nb_tampons = 2;
	VERIFIER(IMP_FrameSource_CreateChn(0, &fa));
	VERIFIER(IMP_FrameSource_SetChnAttr(0, &fa));

	unsigned enc[0x100];   /* IMPEncoderChnAttr : 0x70 octets remplis par SetDefaultParam, marge au-delà */
	memset(enc, 0, sizeof(enc));
	VERIFIER(IMP_Encoder_CreateGroup(0));
	VERIFIER(IMP_Encoder_SetDefaultParam(enc, PROFIL_AVC_MAIN, RC_CBR, l, h, ips, 1, ips * 2, 2, -1, kbps));
	VERIFIER(IMP_Encoder_CreateChn(0, enc));
	VERIFIER(IMP_Encoder_RegisterChn(0, 0));

	IMPCell src = { DEV_FS, 0, 0 }, dst = { DEV_ENC, 0, 0 };
	VERIFIER(IMP_System_Bind(&src, &dst));
	VERIFIER(IMP_FrameSource_EnableChn(0));
	VERIFIER(IMP_Encoder_StartRecvPic(0));
	fprintf(stderr, "kmimp : capture %dx%d %d i/s %d kb/s\n", l, h, ips, kbps);

	time_t debut = time(NULL);
	unsigned images = 0, octets = 0;
	while (!fin && (!duree || time(NULL) - debut < duree)) {
		if (IMP_Encoder_PollingStream(0, 1000))
			continue;
		IMPEncoderStream s;
		memset(&s, 0, sizeof(s));
		if (IMP_Encoder_GetStream(0, &s, 1))
			continue;
		size_t n = 0;
		for (unsigned i = 0; i < s.packCount; i++) {
			IMPEncoderPack *p = &s.pack[i];
			uint32_t off = p->offset, l = p->length;
			if (n + l > sizeof(g_image))
				break;
			if (off + l <= s.streamSize) {
				memcpy(g_image + n, (char *)s.virAddr + off, l);
			} else { /* le tampon circulaire repart au début */
				uint32_t a = s.streamSize - off;
				memcpy(g_image + n, (char *)s.virAddr + off, a);
				memcpy(g_image + n + a, (char *)s.virAddr, l - a);
			}
			n += l;
		}
		uint32_t ts = s.packCount ? (uint32_t)(s.pack[0].timestamp * 9 / 100) : 0;
		IMP_Encoder_ReleaseStream(0, &s);
		octets += n;
		if (fd >= 0 && ecrire_tout(fd, g_image, n))
			fin = 1;
		if (url)
			publier(url, g_image, n, ts);
		if (images < 3)
			fprintf(stderr, "kmimp : image %u, %u paquets, taille tampon %u\n", images, s.packCount,
				s.streamSize);
		images++;
	}
	fprintf(stderr, "kmimp : %u images, %u octets\n", images, octets);
	if (url)
		rtsp_fermer();
	if (fd > 1)
		close(fd);
	return 0;
}
