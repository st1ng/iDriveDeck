#ifndef QNX_SYS_WAIT_H
#define QNX_SYS_WAIT_H
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
#define WNOHANG 0x0040  /* [Q] ShiftDeck::onFinalize: waitpid(child, 0, 64) */
pid_t waitpid(pid_t, int *, int);
#ifdef __cplusplus
}
#endif
#endif
