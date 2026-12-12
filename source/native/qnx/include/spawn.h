#ifndef QNX_SPAWN_H
#define QNX_SPAWN_H
#include <sys/types.h>
#include <signal.h>
#ifdef __cplusplus
extern "C" {
#endif
#define SPAWN_SETSIGMASK 0x0002  /* [Q] launch(): flags = SPAWN_SETSIGDEF | SPAWN_SETSIGMASK = 6 */
#define SPAWN_SETSIGDEF  0x0004  /* [Q] the same store; which bit is which is QNX's spawn.h order (unchecked, both are set) */
/* [Q] launch() clears 88 bytes, stores flags at +0, fills sigdefault at +16 (sigfillset) and empties sigmask at +8. */
struct inheritance {
    unsigned long flags;
    pid_t pgroup;
    sigset_t sigmask;
    sigset_t sigdefault;
    char __rest[64];
};
pid_t spawn(const char *, int, const int *, const struct inheritance *, char *const *, char *const *);
#ifdef __cplusplus
}
#endif
#endif
