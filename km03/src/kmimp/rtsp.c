/* Publication RTSP d'un flux H.264 vers go2rtc (ANNOUNCE, SETUP en TCP entrelacé, RECORD),
 * paquets RTP selon la RFC 6184 (unité seule, STAP-A pour SPS/PPS, FU-A au-delà de RTP_MAX). */
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "rtsp.h"

#define RTP_MAX 1400

static int g_fd = -1, g_cseq;
static char g_url[160], g_session[64];
static uint16_t g_seq;

static int envoyer(const void *p, size_t n)
{
	const char *c = p;
	while (n) {
		ssize_t w = send(g_fd, c, n, MSG_NOSIGNAL);
		if (w <= 0)
			return -1;
		c += w;
		n -= w;
	}
	return 0;
}

static int requete(const char *methode, const char *url, const char *entetes, const char *corps)
{
	char req[2048], rep[1024];
	int n = snprintf(req, sizeof(req), "%s %s RTSP/1.0\r\nCSeq: %d\r\nUser-Agent: kmimp\r\n", methode, url,
			 ++g_cseq);
	if (*g_session)
		n += snprintf(req + n, sizeof(req) - n, "Session: %s\r\n", g_session);
	if (corps)
		n += snprintf(req + n, sizeof(req) - n,
			      "Content-Type: application/sdp\r\nContent-Length: %u\r\n", (unsigned)strlen(corps));
	n += snprintf(req + n, sizeof(req) - n, "%s\r\n%s", entetes ? entetes : "", corps ? corps : "");
	if (envoyer(req, n))
		return -1;
	size_t h = 0;
	while (h < sizeof(rep) - 1) {
		ssize_t r = recv(g_fd, rep + h, 1, 0);
		if (r <= 0)
			return -1;
		h++;
		if (h >= 4 && !memcmp(rep + h - 4, "\r\n\r\n", 4))
			break;
	}
	rep[h] = 0;
	if (strncmp(rep, "RTSP/1.0 200", 12)) {
		fprintf(stderr, "kmimp : rtsp %s : %.60s\n", methode, rep);
		return -1;
	}
	const char *se = strstr(rep, "Session:");
	if (se && !*g_session) {
		se += 8;
		while (*se == ' ')
			se++;
		size_t k = strcspn(se, ";\r\n");
		if (k >= sizeof(g_session))
			k = sizeof(g_session) - 1;
		memcpy(g_session, se, k);
		g_session[k] = 0;
	}
	return 0;
}

static void b64(const uint8_t *in, size_t n, char *out)
{
	static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	size_t i;
	for (i = 0; i + 2 < n; i += 3) {
		*out++ = T[in[i] >> 2];
		*out++ = T[((in[i] & 3) << 4) | (in[i + 1] >> 4)];
		*out++ = T[((in[i + 1] & 15) << 2) | (in[i + 2] >> 6)];
		*out++ = T[in[i + 2] & 63];
	}
	if (n - i == 1) {
		*out++ = T[in[i] >> 2];
		*out++ = T[(in[i] & 3) << 4];
		*out++ = '=';
		*out++ = '=';
	} else if (n - i == 2) {
		*out++ = T[in[i] >> 2];
		*out++ = T[((in[i] & 3) << 4) | (in[i + 1] >> 4)];
		*out++ = T[(in[i + 1] & 15) << 2];
		*out++ = '=';
	}
	*out = 0;
}

const uint8_t *nal_suivante(const uint8_t *p, const uint8_t *fin, size_t *len, const uint8_t **apres)
{
	while (p + 3 <= fin && !(p[0] == 0 && p[1] == 0 && (p[2] == 1 || (p + 4 <= fin && p[2] == 0 && p[3] == 1))))
		p++;
	if (p + 3 > fin)
		return NULL;
	p += p[2] == 1 ? 3 : 4;
	const uint8_t *q = p;
	while (q + 3 <= fin && !(q[0] == 0 && q[1] == 0 && (q[2] == 1 || (q + 4 <= fin && q[2] == 0 && q[3] == 1))))
		q++;
	if (q + 3 > fin)
		q = fin;
	*len = (size_t)(q - p);
	*apres = q;
	return p;
}

int rtsp_ouvrir(const char *url, const uint8_t *sps, size_t nsps, const uint8_t *pps, size_t npps)
{
	char hote[64];
	int port = 554;
	const char *h = strncmp(url, "rtsp://", 7) ? NULL : url + 7;
	if (!h)
		return -1;
	size_t k = strcspn(h, ":/");
	if (k >= sizeof(hote))
		return -1;
	memcpy(hote, h, k);
	hote[k] = 0;
	if (h[k] == ':')
		port = atoi(h + k + 1);
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(port) };
	if (inet_aton(hote, &a.sin_addr) == 0)
		return -1;
	g_fd = socket(AF_INET, SOCK_STREAM, 0);
	if (g_fd < 0)
		return -1;
	struct timeval tv = { .tv_sec = 5 };
	setsockopt(g_fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
	setsockopt(g_fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
	int un = 1;
	setsockopt(g_fd, IPPROTO_TCP, TCP_NODELAY, &un, sizeof(un));
	if (connect(g_fd, (struct sockaddr *)&a, sizeof(a))) {
		close(g_fd);
		g_fd = -1;
		return -1;
	}
	snprintf(g_url, sizeof(g_url), "%s", url);
	g_session[0] = 0;
	char s1[256], s2[128], sdp[768], piste[200];
	b64(sps, nsps, s1);
	b64(pps, npps, s2);
	snprintf(sdp, sizeof(sdp),
		 "v=0\r\no=- 0 0 IN IP4 0.0.0.0\r\ns=km03\r\nc=IN IP4 0.0.0.0\r\nt=0 0\r\n"
		 "m=video 0 RTP/AVP 96\r\na=rtpmap:96 H264/90000\r\n"
		 "a=fmtp:96 packetization-mode=1;profile-level-id=%02X%02X%02X;sprop-parameter-sets=%s,%s\r\n"
		 "a=control:trackID=0\r\n",
		 sps[1], sps[2], sps[3], s1, s2);
	snprintf(piste, sizeof(piste), "%s/trackID=0", g_url);
	if (requete("ANNOUNCE", g_url, NULL, sdp) ||
	    requete("SETUP", piste, "Transport: RTP/AVP/TCP;unicast;interleaved=0-1;mode=record\r\n", NULL) ||
	    requete("RECORD", g_url, "Range: npt=0.000-\r\n", NULL)) {
		rtsp_fermer();
		return -1;
	}
	return 0;
}

static int rtp(int marque, uint32_t ts, const uint8_t *h, size_t nh, const uint8_t *d, size_t nd)
{
	uint8_t e[16];
	size_t len = 12 + nh + nd;
	uint16_t sq = g_seq++;
	e[0] = '$';
	e[1] = 0;
	e[2] = (uint8_t)(len >> 8);
	e[3] = (uint8_t)len;
	e[4] = 0x80;
	e[5] = (uint8_t)((marque ? 0x80 : 0) | 96);
	e[6] = (uint8_t)(sq >> 8);
	e[7] = (uint8_t)sq;
	e[8] = (uint8_t)(ts >> 24);
	e[9] = (uint8_t)(ts >> 16);
	e[10] = (uint8_t)(ts >> 8);
	e[11] = (uint8_t)ts;
	e[12] = 'K';
	e[13] = 'M';
	e[14] = '0';
	e[15] = '3';
	if (envoyer(e, 16) || (nh && envoyer(h, nh)))
		return -1;
	return envoyer(d, nd);
}

int rtsp_image(const uint8_t *au, size_t len, uint32_t ts)
{
	const uint8_t *p = au, *fin = au + len, *apres, *n;
	uint8_t stap[RTP_MAX];
	size_t nstap = 0, nl;
	while ((n = nal_suivante(p, fin, &nl, &apres))) {
		size_t l2;
		const uint8_t *a2;
		int derniere = !nal_suivante(apres, fin, &l2, &a2);
		int type = n[0] & 0x1f;
		if ((type == 7 || type == 8 || type == 6) && !derniere && nstap + 2 + nl <= RTP_MAX - 1) {
			if (!nstap)
				stap[nstap++] = (n[0] & 0x60) | 24;
			stap[nstap++] = (uint8_t)(nl >> 8);
			stap[nstap++] = (uint8_t)nl;
			memcpy(stap + nstap, n, nl);
			nstap += nl;
			p = apres;
			continue;
		}
		if (nstap) {
			if (rtp(0, ts, NULL, 0, stap, nstap))
				return -1;
			nstap = 0;
		}
		if (nl <= RTP_MAX) {
			if (rtp(derniere, ts, NULL, 0, n, nl))
				return -1;
		} else {
			uint8_t h[2] = { (uint8_t)((n[0] & 0x60) | 28), 0 };
			for (size_t o = 1; o < nl; o += RTP_MAX) {
				size_t k = nl - o < RTP_MAX ? nl - o : RTP_MAX;
				h[1] = (uint8_t)((o == 1 ? 0x80 : 0) | (o + k >= nl ? 0x40 : 0) | type);
				if (rtp(derniere && o + k >= nl, ts, h, 2, n + o, k))
					return -1;
			}
		}
		p = apres;
	}
	if (nstap && rtp(1, ts, NULL, 0, stap, nstap))
		return -1;
	return 0;
}

void rtsp_fermer(void)
{
	if (g_fd >= 0) {
		requete("TEARDOWN", g_url, NULL, NULL);
		close(g_fd);
	}
	g_fd = -1;
}
