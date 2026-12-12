#ifndef QNX_PTHREAD_H
#define QNX_PTHREAD_H
#include <sys/types.h>
#include <signal.h>
#include <time.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef int pthread_t;  /* [Q] most_open: pthread_create writes 4 bytes at +32, the next field is at +36 */
/* [Q] g_mu, g_send_mu and g_cv are 8-byte objects in shift-deck-qnx's symbol table. */
typedef struct { int __count; unsigned int __owner; } pthread_mutex_t;
typedef struct { int __count; unsigned int __owner; } pthread_cond_t;
/* [B] {_NTO_SYNC_NONRECURSIVE, _NTO_SYNC_INITIALIZER}: the pair 0x80000000, 0xffffffff is the statically initialised
 * mutex pattern of the unit's libsocket.so.3 (.data holds it seven times). Not checked against a qcc build of ShiftDeck,
 * whose release sources still called pthread_mutex_init. */
#define PTHREAD_MUTEX_INITIALIZER { (int)0x80000000, 0xffffffffu }
/* Only passed by pointer. Larger than QNX's (most_open keeps it at sp with the next local at sp+32). */
typedef struct { long long __opaque[8]; } pthread_condattr_t;
typedef struct { long long __opaque[8]; } pthread_mutexattr_t;
typedef struct { long long __opaque[16]; } pthread_attr_t;
int pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
int pthread_join(pthread_t, void **);
int pthread_mutex_init(pthread_mutex_t *, const pthread_mutexattr_t *);
int pthread_mutex_lock(pthread_mutex_t *);
int pthread_mutex_unlock(pthread_mutex_t *);
int pthread_cond_init(pthread_cond_t *, const pthread_condattr_t *);
int pthread_cond_broadcast(pthread_cond_t *);
int pthread_cond_timedwait(pthread_cond_t *, pthread_mutex_t *, const struct timespec *);
int pthread_condattr_init(pthread_condattr_t *);
int pthread_condattr_destroy(pthread_condattr_t *);
int pthread_condattr_setclock(pthread_condattr_t *, clockid_t);
int pthread_sigmask(int, const sigset_t *, sigset_t *);
#ifdef __cplusplus
}
#endif
#endif
