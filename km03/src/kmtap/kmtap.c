/*
 * kmtap.so : bibliothèque intercalée devant libimp.so dans ppsapp (LD_PRELOAD).
 * Construite sans libc (-nostdlib) : les fonctions de la libc et dlsym sont prises dans ppsapp
 * (uClibc 0.9.33 de la caméra), ce qui évite tout mélange avec la uClibc-ng de notre chaîne.
 * Relève dans /tmp/kmtap.log les appels d'initialisation vidéo et le contenu brut des structures
 * passées (capteur, canaux, encodeur, liaisons), pour les rejouer dans notre propre programme.
 */
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <unistd.h>

/* dlfcn.h absent de la chaîne : uClibc définit RTLD_NEXT à -1 */
void *dlsym(void *, const char *);
#define RTLD_NEXT ((void *)-1l)

static void ecrire(const char *fmt, ...)
{
	char l[256];
	va_list ap;
	va_start(ap, fmt);
	int n = vsnprintf(l, sizeof(l), fmt, ap);
	va_end(ap);
	if (n > (int)sizeof(l) - 1)
		n = sizeof(l) - 1;
	int fd = open("/tmp/kmtap.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
	if (fd >= 0) {
		write(fd, l, n);
		close(fd);
	}
}

static void vider(const void *p, int len)
{
	const unsigned *w = p;
	for (int i = 0; i < len / 4; i += 8) {
		char l[128];
		int n = snprintf(l, sizeof(l), "  +%03x", i * 4);
		for (int j = i; j < i + 8 && j < len / 4; j++)
			n += snprintf(l + n, sizeof(l) - n, " %08x", w[j]);
		ecrire("%s\n", l);
	}
}

#define VRAIE(type, nom) \
	static type vraie; \
	if (!vraie) \
		vraie = (type)dlsym(RTLD_NEXT, nom)

typedef int (*f_p)(void *);
typedef int (*f_i)(int);
typedef int (*f_ii)(int, int);
typedef int (*f_ip)(int, void *);
typedef int (*f_pp)(void *, void *);
typedef int (*f_ipi)(int, void *, int);
typedef int (*f_def)(void *, int, int, int, int, int, int, int, int, int, int);

int IMP_ISP_AddSensor(void *s)
{
	VRAIE(f_p, "IMP_ISP_AddSensor");
	ecrire("ISP_AddSensor\n");
	vider(s, 0x50);
	return vraie(s);
}

int IMP_FrameSource_CreateChn(int c, void *a)
{
	VRAIE(f_ip, "IMP_FrameSource_CreateChn");
	ecrire("FS_CreateChn %d\n", c);
	vider(a, 0x50);
	return vraie(c, a);
}

int IMP_FrameSource_SetChnAttr(int c, void *a)
{
	VRAIE(f_ip, "IMP_FrameSource_SetChnAttr");
	ecrire("FS_SetChnAttr %d\n", c);
	vider(a, 0x50);
	return vraie(c, a);
}

int IMP_FrameSource_EnableChn(int c)
{
	VRAIE(f_i, "IMP_FrameSource_EnableChn");
	int r = vraie(c);
	ecrire("FS_EnableChn %d -> %d\n", c, r);
	return r;
}

int IMP_FrameSource_SetFrameDepth(int c, int d)
{
	VRAIE(f_ii, "IMP_FrameSource_SetFrameDepth");
	ecrire("FS_SetFrameDepth %d %d\n", c, d);
	return vraie(c, d);
}

int IMP_Encoder_CreateGroup(int g)
{
	VRAIE(f_i, "IMP_Encoder_CreateGroup");
	ecrire("ENC_CreateGroup %d\n", g);
	return vraie(g);
}

int IMP_Encoder_SetDefaultParam(void *a, int prof, int rc, int w, int h, int fn, int fd, int gop, int same, int qp, int br)
{
	VRAIE(f_def, "IMP_Encoder_SetDefaultParam");
	int r = vraie(a, prof, rc, w, h, fn, fd, gop, same, qp, br);
	ecrire("ENC_SetDefaultParam prof %x rc %d %dx%d %d/%d gop %d same %d qp %d br %d -> %d\n",
	       prof, rc, w, h, fn, fd, gop, same, qp, br, r);
	return r;
}

int IMP_Encoder_CreateChn(int c, void *a)
{
	VRAIE(f_ip, "IMP_Encoder_CreateChn");
	ecrire("ENC_CreateChn %d\n", c);
	vider(a, 0x120);
	return vraie(c, a);
}

int IMP_Encoder_RegisterChn(int g, int c)
{
	VRAIE(f_ii, "IMP_Encoder_RegisterChn");
	ecrire("ENC_RegisterChn %d %d\n", g, c);
	return vraie(g, c);
}

int IMP_Encoder_StartRecvPic(int c)
{
	VRAIE(f_i, "IMP_Encoder_StartRecvPic");
	int r = vraie(c);
	ecrire("ENC_StartRecvPic %d -> %d\n", c, r);
	return r;
}

int IMP_System_Bind(void *src, void *dst)
{
	VRAIE(f_pp, "IMP_System_Bind");
	const int *s = src, *d = dst;
	int r = vraie(src, dst);
	ecrire("SYS_Bind %d.%d.%d -> %d.%d.%d = %d\n", s[0], s[1], s[2], d[0], d[1], d[2], r);
	return r;
}

int IMP_System_Init(void)
{
	typedef int (*f_v)(void);
	VRAIE(f_v, "IMP_System_Init");
	int r = vraie();
	ecrire("SYS_Init -> %d\n", r);
	return r;
}

int IMP_ISP_EnableTuning(void)
{
	typedef int (*f_v)(void);
	VRAIE(f_v, "IMP_ISP_EnableTuning");
	int r = vraie();
	ecrire("ISP_EnableTuning -> %d\n", r);
	return r;
}

static int nb_flux[4];

int IMP_Encoder_GetStream(int c, void *s, int bloc)
{
	VRAIE(f_ipi, "IMP_Encoder_GetStream");
	int r = vraie(c, s, bloc);
	if (r == 0 && c >= 0 && c < 4 && nb_flux[c] < 4) {
		nb_flux[c]++;
		ecrire("ENC_GetStream %d\n", c);
		vider(s, 0x30);
	}
	return r;
}
