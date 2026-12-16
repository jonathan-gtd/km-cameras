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
#include <sys/socket.h>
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

/* PIR : nombre de détections depuis le lancement, dans /tmp/km/pir (lu par local.sh) */
static void pir(unsigned long n)
{
	mkdir("/tmp/km", 0755);
	FILE *f = fopen("/tmp/km/pir.n", "w");
	if (!f)
		return;
	fprintf(f, "%lu\n", n);
	fclose(f);
	rename("/tmp/km/pir.n", "/tmp/km/pir");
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
	struct timeval tv = { .tv_usec = 300000 };
	setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	signal(SIGUSR1, sur_usr1);
	setvbuf(stdout, NULL, _IOLBF, 0);
	unsigned seq = 0x80;
	double vu = 0, maintien = 0, bat = 0;
	unsigned long battements = 0;
	unsigned char seq24 = 0;
	unsigned long pirs = 0;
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
		if (e[1] == 0x01 && ne >= 16 && e[10] == 0x05) /* PIR (caméra allumée) : toutes les ~3 s tant qu'il voit du mouvement */
			pir(++pirs);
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
