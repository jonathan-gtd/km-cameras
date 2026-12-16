/* Essai du pilote ak_motor de la 2e caméra : motest <dev> <cmd_hex_nr> [valeur]  (ex. motest /dev/motor0 40 100) */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "motest <dev> <nr hexa> [valeur]\n"); return 2; }
    int fd = open(argv[1], O_RDWR);
    if (fd < 0) { perror(argv[1]); return 1; }
    unsigned nr = strtoul(argv[2], NULL, 16);
    int buf[16] = {0}; buf[0] = argc > 3 ? atoi(argv[3]) : 0; int val;
    unsigned long cmd = (1UL << 30) | (4UL << 16) | ('m' << 8) | nr;
    int r = ioctl(fd, cmd, buf); val = buf[0];
    printf("ioctl 0x%08lx valeur %d -> %d (%s) ; valeur après : %d\n", cmd, argc > 3 ? atoi(argv[3]) : 0, r, r < 0 ? strerror(errno) : "ok", val);
    printf("tampon : %d %d %d %d %d %d %d %d %d\n", buf[0],buf[1],buf[2],buf[3],buf[4],buf[5],buf[6],buf[7],buf[8]);
    close(fd);
    return r < 0;
}
