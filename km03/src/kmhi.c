/*
 * kmhi : commandes vers la puce Wi-Fi Hi3861L de km03, par le netlink 28 (celui de ppsapp, port 1100 ; le 30 sert à pps_dlink).
 *
 *   kmhi [-p PID] [-s SEQ] CMD [DONNEES_HEX]   envoie la commande CMD (hexadécimal, ex. 24) et affiche la réponse
 *   kmhi -d [-w]                               démon à la place de ppsapp (port 1100) : répond aux battements
 *                                              de la puce : battement 55 04 chaque seconde, réponse à ses
 *                                              requêtes (55 01 …), affiche le reste ;
 *                                              -w : nourrit aussi /dev/watchdog. SIGUSR1 : veille (commande 03).
 *                                              Au lancement : infos de démarrage (commande 24), écrites en JSON
 *                                              dans /tmp/km/bootinfo.
 *   kmhi -n [SERVEUR]                          met l'horloge à l'heure par SNTP (défaut : la passerelle).
 *   kmhi -l N [0|1]                            LED N (0, 1) de la carte : allume, éteint ou lit (/dev/strnio)
 *   kmhi -e LAT LON [SEUIL]                    « 1 » s'il fait nuit (soleil sous SEUIL degrés, -2 par défaut)
 *                                              ou « 0 », puis la hauteur du soleil (calcul de kmpower)
 *   kmhi -f CHEMIN                             Mo libres et Mo au total du système de fichiers
 *   kmhi -b                                    affiche les appuis sur les boutons du T31 (essai)
 *
 * Le démon compte aussi les requêtes de la puce (/tmp/km/rCMD) et les appuis sur les boutons du T31
 * (/tmp/km/boutonN), voir compte() et suivre_boutons().
 *
 * Trame (relevée avec strace sur ppsapp, voir docs/km03-keepalive.md) :
 *   en-tête netlink (type 0, port PID ; ppsapp utilise 1100)
 *   externe : 55 06 SEQ(16 bits) | compteur puce(16) | LONG(16)   (LONG = longueur de la trame interne)
 *   interne : 55 SEQ CMD 00 | 00 00 LONG 00 | données (LONG = 8 + données)
 * Réponse : externe 55 07 SEQ …, interne 55 SEQ CMD …, puis les données de la réponse.
 * Les trames externes 55 02 (événements) et 55 04 (battement) sont affichées puis ignorées.
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/statfs.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#include <linux/netlink.h>

#define PROTO_HI 28

static void hexa(const char *titre, const unsigned char *p, int n)
{
	printf("%s (%d) :", titre, n);
	for (int i = 0; i < n; i++)
		printf(" %02x", p[i]);
	printf("\n");
}

static int envoyer(int s, int pid, const unsigned char *t, int n)
{
	unsigned char buf[512];
	memset(buf, 0, NLMSG_HDRLEN);
	struct nlmsghdr *nh = (struct nlmsghdr *)buf;
	memcpy(buf + NLMSG_HDRLEN, t, n);
	nh->nlmsg_len = NLMSG_HDRLEN + n;
	nh->nlmsg_pid = pid;
	struct sockaddr_nl noyau = { .nl_family = AF_NETLINK };
	return sendto(s, buf, nh->nlmsg_len, 0, (struct sockaddr *)&noyau, sizeof(noyau));
}


/* Infos de démarrage (réponse à la commande 24, 32 octets ; décodage relevé dans ppsapp,
 * apps/pps_syslink_msg.c) : 0-2 date de version (aa mm jj), 3-5 version, 6 cause du réveil,
 * 7 état du réseau, 8 état de la batterie, 9 batterie en %, 12 signal Wi-Fi (int32), 16 heure unix
 * (u32 ; ppsapp la donne à son horloge, mais la puce rend quelques milliers : pas une date),
 * 20 fournisseur, 30 somme des octets 0-29 (u16). */
static void bootinfo(const unsigned char *b)
{
	unsigned somme = 0;
	for (int i = 0; i < 30; i++)
		somme += b[i];
	int ok = (somme & 0xffff) == (unsigned)(b[30] | b[31] << 8);
	int rssi = (int)(b[12] | b[13] << 8 | b[14] << 16 | (unsigned)b[15] << 24);
	unsigned heure = b[16] | b[17] << 8 | b[18] << 16 | (unsigned)b[19] << 24; /* pas une date (≈ 5000) */
	mkdir("/tmp/km", 0755);
	FILE *f = fopen("/tmp/km/bootinfo.n", "w");
	if (!f)
		return;
	fprintf(f, "{\"reveil\":%d,\"reseau\":%d,\"batterie_etat\":%d,\"batterie_pct\":%d,\"rssi\":%d,"
		"\"horloge_puce\":%u,\"version\":\"%d.%d.%d.20%02d%02d%02d\",\"controle\":%s}\n",
		b[6], b[7], b[8], b[9], rssi, heure, b[3], b[4], b[5], b[0], b[1], b[2], ok ? "true" : "false");
	fclose(f);
	rename("/tmp/km/bootinfo.n", "/tmp/km/bootinfo");
}

/* SNTP (RFC 4330) : une requête, trois essais d'une seconde. Serveur par défaut : la passerelle
 * (/proc/net/route), comme ntpd sur km01/km02. */
static int heure_ntp(const char *serveur)
{
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(123) };
	if (serveur) {
		if (!inet_aton(serveur, &a.sin_addr)) {
			fprintf(stderr, "kmhi : adresse %s invalide\n", serveur);
			return 2;
		}
	} else {
		FILE *f = fopen("/proc/net/route", "r");
		char ligne[256], ifc[32];
		unsigned dest, gw, flags;
		while (f && fgets(ligne, sizeof(ligne), f))
			if (sscanf(ligne, "%31s %x %x %x", ifc, &dest, &gw, &flags) == 4 && dest == 0 && (flags & 2)) {
				a.sin_addr.s_addr = gw;
				break;
			}
		if (f)
			fclose(f);
		if (!a.sin_addr.s_addr) {
			fprintf(stderr, "kmhi : pas de passerelle\n");
			return 1;
		}
	}
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	struct timeval tv = { .tv_sec = 1 };
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	for (int essai = 0; essai < 3; essai++) {
		unsigned char m[48] = { 0x1b }; /* LI 0, version 3, mode client */
		if (sendto(s, m, sizeof(m), 0, (struct sockaddr *)&a, sizeof(a)) < 0)
			continue;
		struct sockaddr_in de;
		socklen_t l = sizeof(de);
		int n = recvfrom(s, m, sizeof(m), 0, (struct sockaddr *)&de, &l);
		if (n < 48 || de.sin_addr.s_addr != a.sin_addr.s_addr || (m[0] & 7) != 4 || !m[1])
			continue;
		uint32_t sec = (uint32_t)m[40] << 24 | m[41] << 16 | m[42] << 8 | m[43];
		uint32_t frac = (uint32_t)m[44] << 24 | m[45] << 16 | m[46] << 8 | m[47];
		struct timeval t = { .tv_sec = (time_t)(sec - 2208988800u), .tv_usec = (long)((uint64_t)frac * 1000000 >> 32) };
		if (settimeofday(&t, NULL) < 0) {
			perror("settimeofday");
			break;
		}
		close(s);
		printf("heure réglée par %s\n", inet_ntoa(a.sin_addr));
		return 0;
	}
	close(s);
	fprintf(stderr, "kmhi : pas de réponse NTP de %s\n", inet_ntoa(a.sin_addr));
	return 1;
}

static volatile sig_atomic_t veille;
static void sur_usr1(int n) { (void)n; veille = 1; }

static double maintenant(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec + t.tv_nsec / 1e9;
}

/* Trigonométrie réduite pour la hauteur du soleil (sans libm statique : ~20 Ko de moins dans la
 * partition cfg, presque pleine) ; précision bien meilleure que 0,1 degré. */
#define PI 3.14159265358979
static double sin_(double x)
{
	x -= 2 * PI * (long)(x / (2 * PI));
	if (x > PI) x -= 2 * PI;
	if (x < -PI) x += 2 * PI;
	if (x > PI / 2) x = PI - x;
	if (x < -PI / 2) x = -PI - x;
	double x2 = x * x, t = x, r = x;
	for (int i = 1; i < 10; i++)
		t *= -x2 / ((2 * i) * (2 * i + 1)), r += t;
	return r;
}
static double cos_(double x) { return sin_(x + PI / 2); }
static double atan_(double x)
{
	if (x > 1) return PI / 2 - atan_(1 / x);
	if (x < -1) return -PI / 2 - atan_(1 / x);
	if (x > 0.4142 || x < -0.4142) /* atan x = 2 atan(x / (1 + sqrt(1 + x²))) */
	{
		double y = 1 + x * x, r = y;
		for (int i = 0; i < 30; i++) r = (r + y / r) / 2;
		return 2 * atan_(x / (1 + r));
	}
	double x2 = x * x, t = x, r = x;
	for (int i = 1; i < 30; i++)
		t *= -x2, r += t / (2 * i + 1);
	return r;
}
static double atan2_(double y, double x)
{
	if (x > 0) return atan_(y / x);
	if (x < 0) return atan_(y / x) + (y >= 0 ? PI : -PI);
	return y > 0 ? PI / 2 : -PI / 2;
}
static double asin_(double x)
{
	double c = 1 - x * x, r = c > 0 ? c : 1e-12;
	for (int i = 0; i < 40; i++) r = (r + c / r) / 2;
	return c <= 0 ? (x > 0 ? PI / 2 : -PI / 2) : atan_(x / r);
}

/* Requête de la puce (55 01, commande CMD) : compteur et octet 8 (données) dans /tmp/km/rCMD, lus par
 * local.sh. Commandes relevées dans ppsapp (apps/pps_syslink_msg.c) : 01 reset, 04 appui sur le bouton,
 * 05 PIR (toutes les ~3 s tant qu'il voit du mouvement), 0a état du réseau, 1c arrachement (octet 8 = état),
 * 25 maintien de kmcloud. La réponse au maintien (55 02, commande 02) donne l'état d'alimentation
 * (0 batterie, 1 en charge, 2 chargée, 3 : compté comme charge par ppsapp) : /tmp/km/puce. */
static void compte(const char *nom, unsigned long n, int v)
{
	char f[40], g[40];
	mkdir("/tmp/km", 0755);
	snprintf(f, sizeof(f), "/tmp/km/%s.n", nom);
	snprintf(g, sizeof(g), "/tmp/km/%s", nom);
	FILE *o = fopen(f, "w");
	if (!o)
		return;
	fprintf(o, "%lu %d\n", n, v);
	fclose(o);
	rename(f, g);
}

/* /dev/strnio (pilote de la carte, comme ppsapp, arch/.../pps_plat_strnio.c) : LED et boutons câblés au T31.
 *   ioctl 0x80044c02 {n° de LED, 0|1} : allume ou éteint ; 0x40044c01 {n°, état} : lit
 *   ioctl 0x40044202 {masque} : boutons enfoncés (bit 0 « reset », 1 « axp228 », 2 « doorbell ») */
static int strnio(void)
{
	static int fd = -2;
	if (fd == -2)
		fd = open("/dev/strnio", O_RDWR);
	return fd;
}

static int led(int n, int v)
{
	struct { int n, v; } a = { n, v };
	if (strnio() < 0)
		return -1;
	if (v >= 0)
		return ioctl(strnio(), 0x80044c02, &a);
	a.v = 0;
	return ioctl(strnio(), 0x40044c01, &a) ? -1 : (a.v & 0xff);
}

static int boutons(void)
{
	unsigned m = 0;
	if (strnio() < 0 || ioctl(strnio(), 0x40044202, &m))
		return 0;
	return m;
}

/* Boutons du T31 : à chaque relâchement, /tmp/km/boutonN = « nombre durée_ms ». */
static void suivre_boutons(double t)
{
	static unsigned avant;
	static double debut[8];
	static unsigned long nb[8];
	unsigned m = boutons();
	for (int i = 0; i < 8; i++) {
		unsigned b = 1u << i;
		if ((m & b) && !(avant & b))
			debut[i] = t, printf("%.1f bouton %d enfoncé\n", t, i);
		if (!(m & b) && (avant & b)) {
			char nom[16];
			int ms = (int)((t - debut[i]) * 1000);
			snprintf(nom, sizeof(nom), "bouton%d", i);
			compte(nom, ++nb[i], ms);
			printf("%.1f bouton %d relâché (%d ms)\n", t, i, ms);
		}
	}
	avant = m;
}

/* Démon : ce que fait ppsapp vis-à-vis de la puce pour que le T31 reste alimenté. */
static int demon(int chien)
{
	int pid = 1100, wd = -1;
	if (chien)
		for (int i = 0; i < 10 && wd < 0; i++) {
			wd = open("/dev/watchdog", O_WRONLY);
			if (wd < 0)
				sleep(1);
		}
	if (chien && wd < 0) {
		perror("/dev/watchdog");
		return 1;
	}
	int s = socket(AF_NETLINK, SOCK_RAW, PROTO_HI);
	struct sockaddr_nl moi = { .nl_family = AF_NETLINK, .nl_pid = pid };
	if (s < 0 || bind(s, (struct sockaddr *)&moi, sizeof(moi)) < 0) {
		perror("netlink");
		return 1;
	}
	struct timeval tv = { .tv_usec = 100000 };
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	signal(SIGUSR1, sur_usr1);
	setvbuf(stdout, NULL, _IOLBF, 0);
	unsigned seq = 0x80;
	double vu = 0, maintien = 0, bat = 0;
	unsigned long battements = 0;
	unsigned char seq24 = 0;
	unsigned long req[256] = { 0 };
	int infos = 0; /* infos de démarrage : demandées au lancement, redemandées sans réponse */
	double demande = -10;
	for (;;) {
		double t = maintenant();
		if (wd >= 0)
			write(wd, "k", 1);
		if (t - bat >= 1) { /* battement du T31, comme ppsapp : 55 04 00 … */
			static const unsigned char b4[8] = { 0x55, 0x04 };
			envoyer(s, pid, b4, 8);
			bat = t;
		}
		if (t - maintien >= 9) { /* comme ppsapp : 55 01 SEQ … | 55 SEQ 02 … */
			unsigned char m[16] = { 0x55, 0x01, seq & 0xff, 0, 0, 0, 8, 0, 0x55, seq & 0xff, 0x02, 0, 0, 0, 8, 0 };
			envoyer(s, pid, m, 16);
			seq++;
			maintien = t;
		}
		if (!infos && t - demande >= 3) { /* commande 24, synchrone : 55 06 SEQ … | 55 SEQ 24 … */
			seq24 = seq & 0xff;
			unsigned char m[16] = { 0x55, 0x06, seq24, 0, 0, 0, 8, 0, 0x55, seq24, 0x24, 0, 0, 0, 8, 0 };
			envoyer(s, pid, m, 16);
			seq++;
			demande = t;
		}
		if (veille) {
			unsigned char m[28] = { 0x55, 0x06, seq & 0xff, 0, 0, 0, 20, 0, 0x55, seq & 0xff, 0x03, 0, 0, 0, 20, 0, 1 };
			hexa("veille", m, 28);
			envoyer(s, pid, m, 28);
			seq++;
			veille = 0;
		}
		suivre_boutons(t);
		unsigned char buf[512];
		int n = recv(s, buf, sizeof(buf), 0);
		if (n < NLMSG_HDRLEN + 8)
			continue;
		unsigned char *e = buf + NLMSG_HDRLEN;
		int ne = n - NLMSG_HDRLEN;
		if (e[1] == 0x04) {
			if (++battements % 60 == 1)
				printf("%.1f battement n° %lu\n", t, battements);
			vu = t;
			continue;
		}
		printf("%.1f ", t);
		hexa("reçu", e, ne);
		if (!infos && e[1] == 0x07 && e[2] == seq24 && ne >= 16 + 32 && e[10] == 0x24) {
			bootinfo(e + 16);
			infos = 1;
		}
		if (e[1] == 0x02 && ne >= 16 + 12 && e[10] == 0x02) { /* réponse au maintien (pps_syslink_msg.c) :
			 * réseau, ?, état d'alimentation, batterie %, signal (int32) -> /tmp/km/puce */
			FILE *f = fopen("/tmp/km/puce.n", "w");
			if (f) {
				int rssi = e[20] | e[21] << 8 | e[22] << 16 | e[23] << 24;
				fprintf(f, "%d %d %d %d\n", e[16], e[18], e[19], rssi);
				fclose(f);
				rename("/tmp/km/puce.n", "/tmp/km/puce");
			}
		}
		if (e[1] == 0x01 && ne >= 16) { /* requête de la puce : compteur par commande */
			char nom[8];
			snprintf(nom, sizeof(nom), "r%02x", e[10]);
			compte(nom, ++req[e[10]], ne > 16 ? e[16] : -1);
		}
		if (e[1] == 0x01 && ne <= (int)sizeof(buf) - NLMSG_HDRLEN) { /* requête de la puce : écho en 55 02, octet 4 = 1 */
			e[1] = 0x02;
			e[4] = 0x01;
			envoyer(s, pid, e, ne);
		}
		(void)vu;
	}
}

int main(int argc, char **argv)
{
	if (argc > 1 && !strcmp(argv[1], "-d"))
		return demon(argc > 2 && !strcmp(argv[2], "-w"));
	if (argc > 1 && !strcmp(argv[1], "-n"))
		return heure_ntp(argc > 2 ? argv[2] : NULL);
	if (argc > 2 && !strcmp(argv[1], "-l")) { /* LED : kmhi -l N [0|1] */
		int r = led(atoi(argv[2]), argc > 3 ? atoi(argv[3]) : -1);
		if (r < 0) {
			perror("/dev/strnio");
			return 1;
		}
		if (argc <= 3)
			printf("%d\n", r);
		return 0;
	}
	if (argc > 3 && !strcmp(argv[1], "-e")) { /* kmhi -e LAT LON [SEUIL] : « NUIT HAUTEUR » (calcul de kmpower) */
		double la = atof(argv[2]) * PI / 180, lo = atof(argv[3]), seuil = argc > 4 ? atof(argv[4]) : -2;
		double d = (double)time(NULL) / 86400 - 10957.5, r = PI / 180;
		double g = (357.529 + 0.98560028 * d) * r, q = 280.459 + 0.98564736 * d;
		double L = (q + 1.915 * sin_(g) + 0.020 * sin_(2 * g)) * r, e = (23.439 - 0.00000036 * d) * r;
		double ra = atan2_(cos_(e) * sin_(L), cos_(L)), dec = asin_(sin_(e) * sin_(L));
		double gmst = 18.697374558 + 24.06570982441908 * d, ha = (gmst * 15 + lo) * r - ra;
		double h = asin_(sin_(la) * sin_(dec) + cos_(la) * cos_(dec) * cos_(ha)) / r;
		printf("%d %.1f\n", h < seuil, h);
		return 0;
	}
	if (argc > 2 && !strcmp(argv[1], "-f")) { /* kmhi -f CHEMIN : Mo libres, Mo au total (pas de df ici) */
		struct statfs st;
		if (statfs(argv[2], &st))
			return 1;
		printf("%llu %llu\n", (unsigned long long)st.f_bavail * st.f_bsize >> 20,
		       (unsigned long long)st.f_blocks * st.f_bsize >> 20);
		return 0;
	}
	if (argc > 1 && !strcmp(argv[1], "-b")) { /* boutons, en continu (essai) */
		setvbuf(stdout, NULL, _IOLBF, 0);
		if (strnio() < 0) {
			perror("/dev/strnio");
			return 1;
		}
		for (;;) {
			suivre_boutons(maintenant());
			usleep(100000);
		}
	}

	int pid = 1101, a = 1, seq16 = -1;
	for (;;) {
		if (argc > a + 1 && !strcmp(argv[a], "-p")) {
			pid = atoi(argv[a + 1]);
			a += 2;
		} else if (argc > a + 1 && !strcmp(argv[a], "-s")) {
			seq16 = (int)strtol(argv[a + 1], NULL, 16);
			a += 2;
		} else
			break;
	}
	if (argc <= a) {
		fprintf(stderr, "usage : kmhi [-p PID] [-s SEQ_HEX] CMD [DONNEES_HEX] | -d [-w] | -n [SERVEUR]\n");
		return 2;
	}
	int cmd = (int)strtol(argv[a], NULL, 16);
	unsigned char data[256];
	int nd = 0;
	if (argc > a + 1) {
		const char *h = argv[a + 1];
		while (h[0] && h[1] && nd < (int)sizeof(data)) {
			unsigned v;
			sscanf(h, "%2x", &v);
			data[nd++] = v;
			h += 2;
		}
	}

	int s = socket(AF_NETLINK, SOCK_RAW, PROTO_HI);
	if (s < 0) {
		perror("socket");
		return 1;
	}
	struct sockaddr_nl moi = { .nl_family = AF_NETLINK, .nl_pid = pid };
	if (bind(s, (struct sockaddr *)&moi, sizeof(moi)) < 0) {
		perror("bind");
		return 1;
	}
	struct timeval tv = { .tv_sec = 3 };
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

	if (seq16 < 0)
		seq16 = getpid() & 0xffff;
	unsigned char seq = seq16 & 0xff;
	unsigned char buf[512];
	memset(buf, 0, sizeof(buf));
	struct nlmsghdr *nh = (struct nlmsghdr *)buf;
	unsigned char *ext = buf + NLMSG_HDRLEN, *in = ext + 8;
	int nin = 8 + nd;
	ext[0] = 0x55; ext[1] = 0x06; ext[2] = seq; ext[3] = seq16 >> 8; ext[6] = nin;
	in[0] = 0x55; in[1] = seq; in[2] = cmd; in[6] = nin;
	memcpy(in + 8, data, nd);
	nh->nlmsg_len = NLMSG_HDRLEN + 8 + nin;
	nh->nlmsg_pid = pid;
	struct sockaddr_nl noyau = { .nl_family = AF_NETLINK };
	hexa("envoi", ext, 8 + nin);
	if (sendto(s, buf, nh->nlmsg_len, 0, (struct sockaddr *)&noyau, sizeof(noyau)) < 0) {
		perror("sendto");
		return 1;
	}
	for (int essais = 0; essais < 20; essais++) {
		int n = recv(s, buf, sizeof(buf), 0);
		if (n < 0) {
			fprintf(stderr, "pas de réponse : %s\n", strerror(errno));
			return 1;
		}
		if (n < NLMSG_HDRLEN + 8)
			continue;
		unsigned char *e = buf + NLMSG_HDRLEN;
		int ne = n - NLMSG_HDRLEN;
		if ((e[1] == 0x07 || e[1] == 0x02) && e[2] == seq && e[3] == (seq16 >> 8)) {
			hexa("réponse", e, ne);
			if (ne > 16)
				hexa("données", e + 16, ne - 16);
			return 0;
		}
		hexa(e[1] == 0x04 ? "battement" : "autre", e, ne);
	}
	fprintf(stderr, "réponse introuvable\n");
	return 1;
}
