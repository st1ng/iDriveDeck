/* QNX 6.5 basic types, ARMv7 little-endian, 32-bit. See ../README.md for the marks. */
#ifndef QNX_SYS_TYPES_H
#define QNX_SYS_TYPES_H
#include <stddef.h>
#include <stdint.h>
typedef int ssize_t;          /* [C] 32-bit (chs_port.h: long, the same size and call convention) */
typedef int pid_t;            /* [Q] spawn/waitpid/kill take and return it in one register (ShiftDeck::onInit) */
typedef long off_t;           /* [C] 32-bit offsets (chs_port.h lseek); unused by ShiftDeck */
typedef unsigned int mode_t;  /* [C] chs_port.h mkdir/chmod take unsigned */
typedef long time_t;          /* [C] chs_port.h struct timespec { long tv_sec, tv_nsec; } */
typedef int clockid_t;        /* [C] chs_port.h clock_gettime(int, ...) */
#endif
