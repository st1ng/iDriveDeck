#ifndef QNX_TIME_H
#define QNX_TIME_H
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
struct timespec { time_t tv_sec; long tv_nsec; };  /* [C] chs_port.h: two longs */
#define CLOCK_REALTIME  0   /* [Q] most_open: g_clk = 0 when pthread_condattr_setclock fails */
#define CLOCK_MONOTONIC 2   /* [Q] bd_mono_ms: clock_gettime(2, ...); [C] chs_port.h */
int clock_gettime(clockid_t, struct timespec *);
#ifdef __cplusplus
}
#endif
#endif
