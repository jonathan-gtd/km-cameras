/*
 * kmimp : capture vidéo de km03 (Ingenic T31Z, capteur sc3338) par libimp, flux H.264 brut (Annex B).
 *
 *   kmimp [-o FICHIER] [-r rtsp://HÔTE:PORT/NOM] [-t SECONDES] [-l LARGEUR -h HAUTEUR] [-f IPS] [-b KBPS]
 *         [-s ÉCHELLE] [-j PHOTO.jpg]
 *
 * Horodatage incrusté en haut à gauche (heure locale), police agrandie ÉCHELLE fois (défaut 3, 0 : sans).
 * -r publie le flux vers un serveur RTSP qui accepte les flux poussés (go2rtc). Sans -o ni -r, le flux
 * part sur la sortie standard.
 * -j : photo JPEG (2e canal de l'encodeur, comme les exemples Ingenic) écrite dans PHOTO.jpg 2 s après le
 * début, puis à chaque fois que /tmp/km/photo_demande apparaît (effacé une fois la photo prise).
 * Vision nocturne : le contenu de /tmp/km/nuit (1 nuit, 0 ou absent jour), relu chaque seconde, commande le
 * filtre infrarouge, les LED infrarouges (/dev/strnio, comme libppsmedia) et le mode nuit de l'ISP (noir
 * et blanc) ; tout est remis en mode jour à la fin. ppsapp doit être arrêté (il tient l'ISP) et `kmhi -d`
 * doit tourner, sinon la puce Wi-Fi coupe l'alimentation.
 */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>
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
#define PROFIL_JPEG (4 << 24)   /* IMP_ENC_TYPE_JPEG << 24 */
#define RC_FIXQP 0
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


/* ------------------------------------------------------- horodatage (OSD)
 * Région image de libimp, entre la source et l'encodeur (FS -> OSD -> ENC), comme ppsapp. Points de
 * 16 bits ARGB1555 : 0 transparent, 0xffff blanc, 0x8000 noir. Redessinée à chaque nouvelle seconde.
 */
/* police 8×16 du noyau Linux (drivers/video/console/font_8x16.c, GPL-2.0), caractères "0123456789/:- " */
static const char OSD_CAR[] = "0123456789/:- ";
static const uint8_t OSD_POLICE[14][16] = {
    { 0x00, 0x00, 0x38, 0x6c, 0xc6, 0xc6, 0xd6, 0xd6, 0xc6, 0xc6, 0x6c, 0x38, 0x00, 0x00, 0x00, 0x00 },   /* '0' */
    { 0x00, 0x00, 0x18, 0x38, 0x78, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x7e, 0x00, 0x00, 0x00, 0x00 },   /* '1' */
    { 0x00, 0x00, 0x7c, 0xc6, 0x06, 0x0c, 0x18, 0x30, 0x60, 0xc0, 0xc6, 0xfe, 0x00, 0x00, 0x00, 0x00 },   /* '2' */
    { 0x00, 0x00, 0x7c, 0xc6, 0x06, 0x06, 0x3c, 0x06, 0x06, 0x06, 0xc6, 0x7c, 0x00, 0x00, 0x00, 0x00 },   /* '3' */
    { 0x00, 0x00, 0x0c, 0x1c, 0x3c, 0x6c, 0xcc, 0xfe, 0x0c, 0x0c, 0x0c, 0x1e, 0x00, 0x00, 0x00, 0x00 },   /* '4' */
    { 0x00, 0x00, 0xfe, 0xc0, 0xc0, 0xc0, 0xfc, 0x06, 0x06, 0x06, 0xc6, 0x7c, 0x00, 0x00, 0x00, 0x00 },   /* '5' */
    { 0x00, 0x00, 0x38, 0x60, 0xc0, 0xc0, 0xfc, 0xc6, 0xc6, 0xc6, 0xc6, 0x7c, 0x00, 0x00, 0x00, 0x00 },   /* '6' */
    { 0x00, 0x00, 0xfe, 0xc6, 0x06, 0x06, 0x0c, 0x18, 0x30, 0x30, 0x30, 0x30, 0x00, 0x00, 0x00, 0x00 },   /* '7' */
    { 0x00, 0x00, 0x7c, 0xc6, 0xc6, 0xc6, 0x7c, 0xc6, 0xc6, 0xc6, 0xc6, 0x7c, 0x00, 0x00, 0x00, 0x00 },   /* '8' */
    { 0x00, 0x00, 0x7c, 0xc6, 0xc6, 0xc6, 0x7e, 0x06, 0x06, 0x06, 0x0c, 0x78, 0x00, 0x00, 0x00, 0x00 },   /* '9' */
    { 0x00, 0x00, 0x00, 0x00, 0x02, 0x06, 0x0c, 0x18, 0x30, 0x60, 0xc0, 0x80, 0x00, 0x00, 0x00, 0x00 },   /* '/' */
    { 0x00, 0x00, 0x00, 0x00, 0x18, 0x18, 0x00, 0x00, 0x00, 0x18, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00 },   /* ':' */
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xfe, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   /* '-' */
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },   /* ' ' */
};
#define OSD_NCAR 19                 /* « 16/12/2026 01:52:03 » */
#define OSD_COL  (OSD_NCAR * 8 + 2) /* bord compris */
#define OSD_LIG  (16 + 2)
#define OSD_GRP  0

static int g_osd = -1, g_osd_e, g_osd_l, g_osd_h;
static uint16_t *g_osd_img;

/* crée la région (après la liaison FS -> OSD -> ENC) ; en cas d'échec la vidéo continue sans */
static void osd_creer(int e, int x, int y)
{
	g_osd_e = e;
	g_osd_l = (OSD_COL * e + 3) & ~3;
	g_osd_h = OSD_LIG * e;
	g_osd_img = calloc((size_t)g_osd_l * g_osd_h, 2);
	int h = IMP_OSD_CreateRgn(NULL);
	if (!g_osd_img || h < 0) {
		fprintf(stderr, "kmimp : osd : création impossible\n");
		return;
	}
	IMPOSDRgnAttr r = { .type = 5, .p0 = { x, y }, .p1 = { x + g_osd_l - 1, y + g_osd_h - 1 }, .fmt = 0x19 };
	IMPOSDGrpRgnAttr g;
	memset(&g, 0, sizeof(g));
	int a = IMP_OSD_RegisterRgn(h, OSD_GRP, NULL), b = a < 0 ? -1 : IMP_OSD_SetRgnAttr(h, &r);
	int c = b < 0 ? -1 : IMP_OSD_GetGrpRgnAttr(h, OSD_GRP, &g);
	if (!c) {
		g.show = 0;
		g.off.x = g.off.y = 0;
		g.scalex = g.scaley = 1.0f;
		g.gAlphaEn = 1;
		g.fgAlpha = 0xff;
		g.bgAlpha = 0;
		g.layer = 3;
	}
	int d = c ? -1 : IMP_OSD_SetGrpRgnAttr(h, OSD_GRP, &g);
	int f = d < 0 ? -1 : IMP_OSD_Start(OSD_GRP);
	int k = f ? -1 : IMP_OSD_ShowRgn(h, OSD_GRP, 1);
	if (a < 0 || b < 0 || c || d < 0 || f || k) {
		fprintf(stderr, "kmimp : osd : Register %d SetRgnAttr %d GetGrp %d SetGrp %d Start %d Show %d\n",
			a, b, c, d, f, k);
		return;
	}
	g_osd = h;
	fprintf(stderr, "kmimp : osd %dx%d en (%d,%d)\n", g_osd_l, g_osd_h, x, y);
}

/* dessine le texte : blanc cerné de noir, sur fond transparent */
static void osd_dessiner(const char *texte)
{
	static uint8_t g[OSD_LIG][OSD_COL];
	if (g_osd < 0)
		return;
	memset(g, 0, sizeof(g));
	for (int c = 0; texte[c] && c < OSD_NCAR; c++) {
		const char *k = strchr(OSD_CAR, texte[c]);
		if (!k)
			continue;
		const uint8_t *gl = OSD_POLICE[k - OSD_CAR];
		for (int j = 0; j < 16; j++)
			for (int i = 0; i < 8; i++)
				if (gl[j] & (0x80 >> i))
					g[1 + j][1 + c * 8 + i] = 1;
	}
	for (int j = 0; j < OSD_LIG; j++)
		for (int i = 0; i < OSD_COL; i++) {
			if (g[j][i] == 1)
				continue;
			for (int dj = -1; dj <= 1 && !g[j][i]; dj++)
				for (int di = -1; di <= 1; di++) {
					int y = j + dj, x = i + di;
					if (y >= 0 && y < OSD_LIG && x >= 0 && x < OSD_COL && g[y][x] == 1) {
						g[j][i] = 2;
						break;
					}
				}
		}
	static const uint16_t couleur[3] = { 0, 0xffff, 0x8000 };
	for (int j = 0; j < g_osd_h; j++)
		for (int i = 0; i < g_osd_l; i++) {
			int gi = i / g_osd_e;
			g_osd_img[(size_t)j * g_osd_l + i] = gi < OSD_COL ? couleur[g[j / g_osd_e][gi]] : 0;
		}
	void *donnees[2] = { g_osd_img, 0 };
	int r = IMP_OSD_UpdateRgnAttrData(g_osd, donnees);
	if (r) {
		fprintf(stderr, "kmimp : osd : mise à jour -> %d, horodatage arrêté\n", r);
		g_osd = -1;
	}
}

static void osd_heure(void)
{
	static time_t avant;
	time_t t = time(NULL);
	if (t == avant)
		return;
	avant = t;
	struct tm tm;
	char txt[32];
	localtime_r(&t, &tm);
	strftime(txt, sizeof(txt), "%d/%m/%Y %H:%M:%S", &tm);
	osd_dessiner(txt);
}

/* Vision nocturne : filtre IR (ioctl 0x80045202 {0, 1 = retiré}) et LED infrarouges (0x80044602 {0, 1}) de
 * /dev/strnio, mode de l'ISP (IMP_ISP_Tuning_SetISPRunningMode : 0 jour, 1 nuit), comme pps_media_ircut. */
static void nuit_appliquer(int n)
{
	static int fd = -2;
	struct { int a, v; } x = { 0, n };
	if (fd == -2)
		fd = open("/dev/strnio", O_RDWR);
	if (fd >= 0 && n)
		ioctl(fd, 0x80045202, &x);
	int r = IMP_ISP_Tuning_SetISPRunningMode(n);
	if (fd >= 0) {
		ioctl(fd, 0x80044602, &x);
		if (!n)
			ioctl(fd, 0x80045202, &x);
	}
	fprintf(stderr, "kmimp : mode %s (ISP %d, strnio %s)\n", n ? "nuit" : "jour", r, fd >= 0 ? "ok" : "absent");
}

static void nuit_suivre(int forcer)
{
	static int avant = -1;
	static time_t vu;
	time_t t = time(NULL);
	if (!forcer && t == vu)
		return;
	vu = t;
	int n = 0, fd = open("/tmp/km/nuit", O_RDONLY);
	if (fd >= 0) {
		char c = '0';
		if (read(fd, &c, 1) == 1)
			n = c == '1';
		close(fd);
	}
	if (n != avant || forcer)
		nuit_appliquer(n);
	avant = n;
}

/* Une image JPEG du canal 1 dans le fichier (écrit en .n puis renommé) */
static void photo(const char *fichier)
{
	char tmp[256];
	snprintf(tmp, sizeof(tmp), "%s.n", fichier);
	if (IMP_Encoder_StartRecvPic(1)) {
		fprintf(stderr, "kmimp : photo : StartRecvPic en échec\n");
		return;
	}
	int ok = 0;
	for (int essai = 0; essai < 3 && !ok; essai++) {
		if (IMP_Encoder_PollingStream(1, 2000))
			continue;
		IMPEncoderStream s;
		memset(&s, 0, sizeof(s));
		if (IMP_Encoder_GetStream(1, &s, 1))
			continue;
		int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
		size_t n = 0;
		for (unsigned i = 0; fd >= 0 && i < s.packCount; i++) {
			IMPEncoderPack *p = &s.pack[i];
			uint32_t off = p->offset, l = p->length;
			if (off + l <= s.streamSize) {
				write(fd, (char *)s.virAddr + off, l);
			} else {
				uint32_t a = s.streamSize - off;
				write(fd, (char *)s.virAddr + off, a);
				write(fd, (char *)s.virAddr, l - a);
			}
			n += l;
		}
		IMP_Encoder_ReleaseStream(1, &s);
		if (fd >= 0) {
			close(fd);
			ok = n > 0 && !rename(tmp, fichier);
			fprintf(stderr, "kmimp : photo %s (%zu octets)\n", fichier, n);
		}
	}
	IMP_Encoder_StopRecvPic(1);
	if (!ok)
		fprintf(stderr, "kmimp : photo en échec\n");
}

#define VERIFIER(appel) do { int r_ = (appel); if (r_) { fprintf(stderr, "kmimp : %s -> %d\n", #appel, r_); return 1; } } while (0)

int main(int argc, char **argv)
{
	const char *sortie = NULL, *url = NULL, *jpeg = NULL;
	int duree = 0, l = 2304, h = 1296, ips = 15, kbps = 1500, echelle = 3, o;
	while ((o = getopt(argc, argv, "o:r:t:l:h:f:b:s:j:")) != -1) {
		switch (o) {
		case 'o': sortie = optarg; break;
		case 'r': url = optarg; break;
		case 't': duree = atoi(optarg); break;
		case 'l': l = atoi(optarg); break;
		case 'h': h = atoi(optarg); break;
		case 'f': ips = atoi(optarg); break;
		case 'b': kbps = atoi(optarg); break;
		case 's': echelle = atoi(optarg); break;
		case 'j': jpeg = optarg; break;
		default:
			fprintf(stderr, "usage : kmimp [-o FICHIER] [-r URL] [-t S] [-l L -h H] [-f IPS] [-b KBPS] [-s ÉCHELLE]\n");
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
	if (echelle > 0)
		IMP_OSD_SetPoolSize(0x80000); /* avant IMP_System_Init, comme ppsapp */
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
	if (jpeg) {
		unsigned ja[0x100];
		memset(ja, 0, sizeof(ja));
		int a = IMP_Encoder_SetDefaultParam(ja, PROFIL_JPEG, RC_FIXQP, l, h, ips, 1, 0, 0, 25, 0);
		int b = a ? -1 : IMP_Encoder_CreateChn(1, ja);
		int c = b ? -1 : IMP_Encoder_RegisterChn(0, 1);
		if (a || b || c) {
			fprintf(stderr, "kmimp : photo : SetDefaultParam %d CreateChn %d RegisterChn %d, sans photo\n", a, b, c);
			jpeg = NULL;
		}
	}

	IMPCell src = { DEV_FS, 0, 0 }, osd = { DEV_OSD, OSD_GRP, 0 }, dst = { DEV_ENC, 0, 0 };
	int avec_osd = echelle > 0;
	if (avec_osd) {
		int a = IMP_OSD_CreateGroup(OSD_GRP), b = a ? -1 : IMP_System_Bind(&src, &osd);
		int c = b ? -1 : IMP_System_Bind(&osd, &dst);
		if (a || b || c) {
			fprintf(stderr, "kmimp : osd : CreateGroup %d Bind FS %d Bind ENC %d, sans horodatage\n", a, b, c);
			avec_osd = 0;
			if (!b)
				IMP_System_UnBind(&src, &osd);
		}
	}
	if (!avec_osd)
		VERIFIER(IMP_System_Bind(&src, &dst));
	else
		osd_creer(echelle, 16, 16);
	VERIFIER(IMP_FrameSource_EnableChn(0));
	VERIFIER(IMP_Encoder_StartRecvPic(0));
	fprintf(stderr, "kmimp : capture %dx%d %d i/s %d kb/s\n", l, h, ips, kbps);

	time_t debut = time(NULL);
	unsigned images = 0, octets = 0;
	nuit_suivre(1);
	int photo_faite = 0;
	while (!fin && (!duree || time(NULL) - debut < duree)) {
		osd_heure();
		nuit_suivre(0);
		if (jpeg && ((!photo_faite && time(NULL) - debut >= 2) || !access("/tmp/km/photo_demande", F_OK))) {
			unlink("/tmp/km/photo_demande");
			photo(jpeg);
			photo_faite = 1;
		}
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
	nuit_appliquer(0);   /* LED infrarouges éteintes hors flux */
	if (url)
		rtsp_fermer();
	if (fd > 1)
		close(fd);
	return 0;
}
