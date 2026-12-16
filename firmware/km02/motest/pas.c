/* Pas à pas des moteurs de la 2e caméra en espace utilisateur (28BYJ-48, 4 phases sur GPIO du SoC).
 * pas <0|1> <pas signés> [hz]   moteur 0 : GPIO 2,3,11,6 ; moteur 1 : GPIO 7,8,4,5 (DTB) ;
 * séquence pleine (DTB pwm-tbl-cw) 0x09 0x03 0x06 0x0C, bit i -> broche i ; bobines coupées à la fin. */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static const int PINS[2][4] = { { 2, 3, 11, 6 }, { 7, 8, 4, 5 } };
static const unsigned char SEQ[4] = { 0x09, 0x03, 0x06, 0x0C };
static int fdv[4];
static void ecrit(const char *p, const char *v) { int f = open(p, O_WRONLY); if (f >= 0) { if (write(f, v, strlen(v)) < 0) {} close(f); } }
static void phase(unsigned char m) { for (int i = 0; i < 4; i++) if (write(fdv[i], (m >> i) & 1 ? "1" : "0", 1) < 0) {} }
int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "pas <0|1> <pas> [hz]\n"); return 2; }
    int m = atoi(argv[1]) ? 1 : 0, n = atoi(argv[2]), hz = argc > 3 ? atoi(argv[3]) : 200;
    char p[64];
    for (int i = 0; i < 4; i++) {
        snprintf(p, sizeof p, "%d", PINS[m][i]); ecrit("/sys/class/gpio/export", p);
        snprintf(p, sizeof p, "/sys/class/gpio/gpio%d/direction", PINS[m][i]); ecrit(p, "out");
        snprintf(p, sizeof p, "/sys/class/gpio/gpio%d/value", PINS[m][i]);
        if ((fdv[i] = open(p, O_WRONLY)) < 0) { perror(p); return 1; }
    }
    int dir = n < 0 ? -1 : 1, k = 0, us = 1000000 / (hz > 0 ? hz : 200);
    for (int s = 0; s < abs(n); s++) { k = (k + dir + 4) % 4; phase(SEQ[k]); usleep(us); }
    phase(0);
    printf("moteur %d : %d pas à %d Hz\n", m, n, hz);
    return 0;
}
