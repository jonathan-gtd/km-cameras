/*
 * kmtrace : lance un programme (l'appli d'origine app.out, statique) sous ptrace et journalise
 * chaque ioctl 0x89F2 (SIOCDEVPRIVATE+2) vers le pilote Wi-Fi AIC8800M40B, avec le message
 * pointé par ifr_data : { char *buf; u32 len; u32 cap }. On obtient ainsi, dans l'ordre, tout ce
 * que l'appli envoie à la puce (commandes texte « 21\0cmd_… », trames DEVMSG PT et LPCM).
 *
 * Usage : kmtrace [-i] <journal> <programme> [args…]
 * -i : à la place, les commandes ISP passées par l'ioctl 0xc0cc5616 (tampon de 0xcc octets : [1] =
 *      commande, [2] = pointeur ; OSD de km02 : commandes 0x4004496d..f, 0x84 octets) et les ioctl
 *      de /dev/ion (0xc01c49xx), argument relu après l'appel (adresse physique rendue).
 * ARM EABI : numéro d'appel système dans r7, arguments r0..r2 ; ioctl = 54.
 * Licence : GPL-2.0-or-later.
 */
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef PTRACE_O_TRACECLONE
#define PTRACE_O_TRACECLONE 0x08
#define PTRACE_O_TRACEFORK  0x02
#define PTRACE_O_TRACEVFORK 0x04
#define PTRACE_O_TRACESYSGOOD 0x01
#endif
#ifndef PTRACE_O_TRACEEXEC
#define PTRACE_O_TRACEEXEC 0x10
#endif
#define NR_IOCTL 54
#define IOCTL_AIC 0x89F2
#define IOCTL_ISP 0xc0cc5616
static int g_isp;
#define MAXT 256

static FILE *g_log;
static struct { pid_t tid; int in; } g_t[MAXT];
static struct { pid_t tid; unsigned long req, arg; } g_ion[MAXT];

static int *etat(pid_t tid)
{
    for (int i = 0; i < MAXT; i++) if (g_t[i].tid == tid) return &g_t[i].in;
    for (int i = 0; i < MAXT; i++) if (!g_t[i].tid) { g_t[i].tid = tid; g_t[i].in = 0; return &g_t[i].in; }
    return &g_t[0].in;
}

static void oublier(pid_t tid)
{
    for (int i = 0; i < MAXT; i++) if (g_t[i].tid == tid) g_t[i].tid = 0;
}

static int lire(pid_t tid, unsigned long adr, uint8_t *dst, size_t n)
{
    for (size_t i = 0; i < n; i += sizeof(long)) {
        errno = 0;
        long w = ptrace(PTRACE_PEEKDATA, tid, (void *)(adr + i), NULL);
        if (errno) return -1;
        size_t k = n - i < sizeof(long) ? n - i : sizeof(long);
        memcpy(dst + i, &w, k);
    }
    return 0;
}

static void journal(pid_t tid, unsigned long ifr)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    uint32_t data;                                  /* struct ifreq : 16 octets de nom, puis ifr_data */
    if (lire(tid, ifr + 16, (uint8_t *)&data, 4) < 0) return;
    uint32_t msg[3];
    if (lire(tid, data, (uint8_t *)msg, 12) < 0) return;
    uint32_t len = msg[1] > 0x800 ? 0x800 : msg[1];
    static uint8_t b[0x800];
    if (lire(tid, msg[0], b, len) < 0) return;
    fprintf(g_log, "%ld.%03ld %d len=%u ", (long)tv.tv_sec, (long)tv.tv_usec / 1000, (int)tid, msg[1]);
    for (uint32_t i = 0; i < len; i++) fprintf(g_log, "%02x", b[i]);
    fputc('\n', g_log);
    fflush(g_log);
}

static void hexa(const char *quoi, pid_t tid, unsigned long adr, size_t n)
{
    static uint8_t b[0x200];
    if (n > sizeof b || lire(tid, adr, b, n) < 0) return;
    struct timeval tv;
    gettimeofday(&tv, NULL);
    fprintf(g_log, "%ld.%03ld %d %s ", (long)tv.tv_sec, (long)tv.tv_usec / 1000, (int)tid, quoi);
    for (size_t i = 0; i < n; i++) fprintf(g_log, "%02x", b[i]);
    fputc('\n', g_log);
    fflush(g_log);
}

static void isp(pid_t tid, unsigned long arg)
{
    uint32_t b[3];
    if (lire(tid, arg, (uint8_t *)b, 12) < 0) return;
    char q[32];
    snprintf(q, sizeof q, "isp %08x", b[1]);
    hexa(q, tid, b[2], (b[1] & 0xFFFF0000u) == 0x40040000u && (b[1] & 0xFF00) == 0x4900 ? 0x84 : 16);
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "-i")) { g_isp = 1; argv++; argc--; }
    if (argc < 3) { fprintf(stderr, "usage : kmtrace [-i] <journal> <programme> [args…]\n"); return 2; }
    g_log = fopen(argv[1], "a");
    if (!g_log) { perror(argv[1]); return 1; }
    pid_t pid = fork();
    if (pid == 0) {
        ptrace(PTRACE_TRACEME, 0, NULL, NULL);
        raise(SIGSTOP);
        execv(argv[2], argv + 2);
        _exit(127);
    }
    int st;
    waitpid(pid, &st, 0);
    ptrace(PTRACE_SETOPTIONS, pid, NULL,
           (void *)(PTRACE_O_TRACECLONE | PTRACE_O_TRACEFORK | PTRACE_O_TRACEVFORK | PTRACE_O_TRACESYSGOOD |
                   PTRACE_O_TRACEEXEC));
    ptrace(PTRACE_SYSCALL, pid, NULL, NULL);
    fprintf(g_log, "# kmtrace : %s (pid %d)\n", argv[2], (int)pid);
    fflush(g_log);
    for (;;) {
        pid_t t = waitpid(-1, &st, __WALL);
        if (t < 0) { if (errno == EINTR) continue; break; }
        if (WIFEXITED(st) || WIFSIGNALED(st)) {
            oublier(t);
            if (t == pid) {
                fprintf(g_log, "# fin du programme (%d)\n", WIFEXITED(st) ? WEXITSTATUS(st) : -WTERMSIG(st));
                fflush(g_log);
                return 0;
            }
            continue;
        }
        if (!WIFSTOPPED(st)) continue;
        int sig = WSTOPSIG(st), deliver = 0;
        if (sig == (SIGTRAP | 0x80)) {             /* arrêt sur appel système */
            int *in = etat(t);
            *in = !*in;
            if (*in) {
                struct user_regs r;
                if (ptrace(PTRACE_GETREGS, t, NULL, &r) == 0 && r.uregs[7] == NR_IOCTL) {
                    if (!g_isp && (r.uregs[1] & 0xFFFF) == IOCTL_AIC) journal(t, r.uregs[2]);
                    if (g_isp && r.uregs[1] == IOCTL_ISP) isp(t, r.uregs[2]);
                    if (g_isp && (r.uregs[1] & 0xFFFFFF00u) == 0xc01c4900u) {   /* ion : relu en sortie */
                        for (int i = 0; i < MAXT; i++) if (!g_ion[i].tid || g_ion[i].tid == t) {
                            g_ion[i].tid = t; g_ion[i].req = r.uregs[1]; g_ion[i].arg = r.uregs[2]; break; }
                    }
                }
            } else if (g_isp) {
                for (int i = 0; i < MAXT; i++) if (g_ion[i].tid == t) {
                    char q[24];
                    snprintf(q, sizeof q, "ion %08lx", g_ion[i].req);
                    hexa(q, t, g_ion[i].arg, 28);
                    g_ion[i].tid = 0;
                }
            }
        } else if (sig == SIGTRAP && (st >> 16)) {  /* événement clone/fork/exec : rien à transmettre */
        } else if (sig == SIGSTOP) {
        } else {
            deliver = sig;
        }
        ptrace(PTRACE_SYSCALL, t, NULL, (void *)(long)deliver);
    }
    return 0;
}
