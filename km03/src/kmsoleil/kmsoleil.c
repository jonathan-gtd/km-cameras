/*
 * kmsoleil LAT LON [SEUIL] : « 1 » s'il fait nuit (soleil sous SEUIL degrés, -2 par défaut) ou « 0 »,
 * puis la hauteur du soleil, comme « kmhi -e » (même calcul, celui de kmpower).
 *
 * Pourquoi un programme à part : kmhi est compilé en flottant logiciel, la uClibc de km03 en flottant
 * matériel ; atof() y renvoie toujours 0, si bien que « kmhi -e » calculait le soleil pour LAT 0, LON 0
 * (relevé le 21/12/2026 : 14,6° à 8 h, lever vu vers 6 h 50 au lieu de 8 h 45).
 * Ici rien ne passe par la libc : binaire statique, appels système directs (o32), lecture des nombres
 * maison, flottants matériels (le T31 a une FPU).
 *
 * Construction : voir construire.sh (gcc-mipsel-linux-gnu de Debian, dans un conteneur).
 */
#define PI 3.14159265358979

static long sys1(long n, long a)
{
	register long v0 __asm__("$2") = n, a0 __asm__("$4") = a, a3 __asm__("$7");
	__asm__ volatile("syscall" : "+r"(v0), "=r"(a3) : "r"(a0) : "$1", "$3", "$5", "$6", "$8", "$9", "$10",
			 "$11", "$12", "$13", "$14", "$15", "$24", "$25", "hi", "lo", "memory");
	return a3 ? -v0 : v0;
}
static long sys3(long n, long a, long b, long c)
{
	register long v0 __asm__("$2") = n, a0 __asm__("$4") = a, a1 __asm__("$5") = b, a2 __asm__("$6") = c,
		a3 __asm__("$7");
	__asm__ volatile("syscall" : "+r"(v0), "=r"(a3) : "r"(a0), "r"(a1), "r"(a2) : "$1", "$3", "$8", "$9",
			 "$10", "$11", "$12", "$13", "$14", "$15", "$24", "$25", "hi", "lo", "memory");
	return a3 ? -v0 : v0;
}
#define SYS_EXIT 4001
#define SYS_WRITE 4004
#define SYS_TIME 4013

static double nombre(const char *s, int *ok)
{
	double v = 0, f = 1;
	int signe = 1, chiffres = 0;
	if (*s == '-' || *s == '+') signe = *s++ == '-' ? -1 : 1;
	for (; *s >= '0' && *s <= '9'; s++, chiffres++) v = v * 10 + (*s - '0');
	if (*s == '.' || *s == ',')
		for (s++; *s >= '0' && *s <= '9'; s++, chiffres++) f /= 10, v += (*s - '0') * f;
	*ok = chiffres > 0 && *s == 0;
	return signe * v;
}

/* Trigonométrie réduite, reprise de kmhi.c */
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
	if (x > 0.4142 || x < -0.4142) {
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

static int ecrire_entier(char *p, int v)
{
	char t[12];
	int n = 0, k = 0;
	unsigned u = v < 0 ? -v : v;
	do t[n++] = '0' + u % 10, u /= 10; while (u);
	if (v < 0) p[k++] = '-';
	while (n) p[k++] = t[--n];
	return k;
}

int main(int argc, char **argv)
{
	int ok1, ok2, ok3 = 1;
	if (argc < 3) return 2;
	double la0 = nombre(argv[1], &ok1), lo = nombre(argv[2], &ok2), seuil = argc > 3 ? nombre(argv[3], &ok3) : -2;
	if (!ok1 || !ok2 || !ok3 || la0 < -90 || la0 > 90 || lo < -180 || lo > 180) return 2;
	long t = sys1(SYS_TIME, 0);
	if (t < 0) return 1;
	double la = la0 * PI / 180, r = PI / 180;
	double d = (double)(unsigned long)t / 86400 - 10957.5;
	double g = (357.529 + 0.98560028 * d) * r, q = 280.459 + 0.98564736 * d;
	double L = (q + 1.915 * sin_(g) + 0.020 * sin_(2 * g)) * r, e = (23.439 - 0.00000036 * d) * r;
	double ra = atan2_(cos_(e) * sin_(L), cos_(L)), dec = asin_(sin_(e) * sin_(L));
	double gmst = 18.697374558 + 24.06570982441908 * d, ha = (gmst * 15 + lo) * r - ra;
	double h = asin_(sin_(la) * sin_(dec) + cos_(la) * cos_(dec) * cos_(ha)) / r;
	int d10 = (int)(h * 10 + (h >= 0 ? 0.5 : -0.5));
	char b[32];
	int k = 0;
	b[k++] = h < seuil ? '1' : '0';
	b[k++] = ' ';
	if (d10 < 0) b[k++] = '-';
	k += ecrire_entier(b + k, (d10 < 0 ? -d10 : d10) / 10);
	b[k++] = '.';
	b[k++] = '0' + (d10 < 0 ? -d10 : d10) % 10;
	b[k++] = '\n';
	return sys3(SYS_WRITE, 1, (long)b, k) == k ? 0 : 1;
}

__asm__(".text\n"
	".globl __start\n"
	".type __start, @function\n"
	".set noreorder\n"
	"__start:\n"
	"	lw $4, 0($29)\n"
	"	addiu $5, $29, 4\n"
	"	addiu $29, $29, -32\n"
	"	jal main\n"
	"	nop\n"
	"	move $4, $2\n"
	"	li $2, 4001\n"
	"	syscall\n"
	"1:	b 1b\n"
	"	nop\n"
	".set reorder\n");
