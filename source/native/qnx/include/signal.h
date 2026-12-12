#ifndef QNX_SIGNAL_H
#define QNX_SIGNAL_H
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
#define SIGHUP   1   /* [Q] most_link's thread: sigaddset(&set, 1) */
#define SIGINT   2   /* [Q] diag_link: sigaction(2, ...) */
#define SIGPIPE 13   /* [Q] diag_link: signal(13, SIG_IGN) */
#define SIGALRM 14   /* [Q] diag_link: signal(14, ...), sigaddset(&set, 14) */
#define SIGTERM 15   /* [Q] diag_link: sigaction(15, ...); ShiftDeck::onFinalize: kill(pid, 15) */
#define SIG_DFL ((void (*)(int))0)  /* [Q] diag_link: signal(SIGALRM, SIG_DFL) passes 0 */
#define SIG_IGN ((void (*)(int))1)  /* [Q] diag_link: signal(SIGPIPE, SIG_IGN) passes 1 */
#define SIG_BLOCK   0  /* [Q] most_link's thread: pthread_sigmask(0, &set, NULL) */
#define SIG_UNBLOCK 1  /* [Q] diag_link: sigprocmask(1, &alarm_set, 0) */
typedef int sig_atomic_t;   /* only ShiftDeck's own flags; never passed to libc */
/* 8 bytes [Q]: diag_link keeps struct sigaction (16 bytes) at sp and the sigset_t right after it at sp+16;
 * launch() fills sigmask at +8 and sigdefault at +16 of struct inheritance (see spawn.h). */
typedef struct { long __bits[2]; } sigset_t;
/* [Q] diag_link: the handler is stored at +0, the flags (0) at +4, sa_mask follows at +8; 16 bytes in all. */
struct sigaction {
    void (*sa_handler)(int);
    int sa_flags;
    sigset_t sa_mask;
};
void (*signal(int, void (*)(int)))(int);
int sigaction(int, const struct sigaction *, struct sigaction *);
int sigemptyset(sigset_t *);
int sigfillset(sigset_t *);
int sigaddset(sigset_t *, int);
int sigprocmask(int, const sigset_t *, sigset_t *);
int kill(pid_t, int);
#ifdef __cplusplus
}
#endif
#endif
