/* wdkeep.c - garde /dev/watchdog nourri de maniere fiable.
 * - ouvre /dev/watchdog (une seule fois, persistant)
 * - tente d'allonger le timeout (WDIOC_SETTIMEOUT)
 * - se met en priorite temps-reel pour ne jamais etre affame
 * - nourrit via WDIOC_KEEPALIVE toutes les ~2 s
 * Usage : wdkeep [timeout_s]   (defaut 60)  -> se detache en arriere-plan
 */
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/watchdog.h>
#include <sched.h>
#include <sys/mman.h>

int main(int argc, char **argv)
{
    int to = argc > 1 ? atoi(argv[1]) : 60;

    pid_t pid = fork();
    if (pid < 0) { perror("fork"); return 1; }
    if (pid > 0) { printf("wdkeep lance pid=%d timeout_demande=%ds\n", pid, to); return 0; }

    /* enfant : daemon */
    setsid();

    int fd = open("/dev/watchdog", O_WRONLY);
    if (fd < 0) { open("/dev/watchdog0", O_WRONLY); }
    if (fd < 0) { fd = open("/dev/watchdog0", O_WRONLY); }
    if (fd < 0) { perror("open watchdog"); _exit(1); }

    int cur = 0;
    if (ioctl(fd, WDIOC_SETTIMEOUT, &to) == 0)
        ioctl(fd, WDIOC_GETTIMEOUT, &cur);

    FILE *f = fopen("/tmp/wdkeep.log", "w");
    if (f) { fprintf(f, "wdkeep: timeout demande=%d, effectif=%d\n", to, cur); fflush(f); }

    /* priorite temps-reel + verrou memoire pour ne pas etre affame/swappe */
    struct sched_param sp; sp.sched_priority = 50;
    sched_setscheduler(0, SCHED_FIFO, &sp);
    mlockall(MCL_CURRENT | MCL_FUTURE);

    int feed_int = cur > 3 ? cur / 3 : 1;
    for (;;) {
        ioctl(fd, WDIOC_KEEPALIVE, 0);
        sleep(feed_int);
    }
}
