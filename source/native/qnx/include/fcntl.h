#ifndef QNX_FCNTL_H
#define QNX_FCNTL_H
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
#define O_RDONLY   0x0000  /* [C] chs_port.h, open(path, 0) on the unit */
#define O_WRONLY   0x0001  /* [C] chs_port.h, 0x109 = O_WRONLY|O_CREAT|O_APPEND in carplay-advanced */
#define O_RDWR     0x0002  /* [Q] launch() opens /dev/null with flag 2 (libShiftDeck.so, 0x37b0) */
#define O_NONBLOCK 0x0080  /* [Q] connect_ipv4: fcntl(fd, 4, 128); ShiftDeck::onInit the same */
#define F_SETFD    2       /* [Q] ShiftDeck::onInit: fcntl(fd, 2, 1) after F_SETFL */
#define F_GETFL    3       /* [C] chs_port.h */
#define F_SETFL    4       /* [Q] connect_ipv4: fcntl(fd, 4, O_NONBLOCK) */
#define FD_CLOEXEC 1       /* [Q] ShiftDeck::onInit: fcntl(fd, F_SETFD, 1) */
int open(const char *, int, ...);
int fcntl(int, int, ...);
#ifdef __cplusplus
}
#endif
#endif
