/* The socket calls are exports of libsocket.so.3 [B]; ShiftDeck links them by name (NEEDED libsocket.so.3), as qcc does. */
#ifndef QNX_SYS_SOCKET_H
#define QNX_SYS_SOCKET_H
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef unsigned int socklen_t;  /* [C] chs_port.h; getsockopt's length word is 4 bytes (connect_ipv4 keeps it at sp+28) */
typedef uint8_t sa_family_t;     /* [Q] connect_ipv4 stores the family as one byte at +1 (strb) */
/* BSD layout with the length byte [C] (chs_port.h) [Q]: 16 bytes, connect(fd, &a, 16). */
struct sockaddr { uint8_t sa_len; sa_family_t sa_family; char sa_data[14]; };
#define AF_INET      2       /* [Q] socket(2, ...) and the family byte; [C] */
#define SOCK_STREAM  1       /* [Q] connect_ipv4: socket(2, 1, 0); [C] */
#define SOCK_DGRAM   2       /* [Q] discover_gateway: socket(2, 2, 0) */
#define SOL_SOCKET   0xffff  /* [Q] getsockopt(fd, 0xffff, ...) / setsockopt(fd, 0xffff, ...) */
#define SO_BROADCAST 0x0020  /* [Q] discover_gateway: setsockopt(fd, 0xffff, 32, &1, 4) */
#define SO_ERROR     0x1007  /* [Q] connect_ipv4: getsockopt(fd, 0xffff, 0x1007, ...) */
int socket(int, int, int);
int bind(int, const struct sockaddr *, socklen_t);
int connect(int, const struct sockaddr *, socklen_t);
ssize_t send(int, const void *, size_t, int);
ssize_t recv(int, void *, size_t, int);
ssize_t sendto(int, const void *, size_t, int, const struct sockaddr *, socklen_t);
ssize_t recvfrom(int, void *, size_t, int, struct sockaddr *, socklen_t *);
int setsockopt(int, int, int, const void *, socklen_t);
int getsockopt(int, int, int, void *, socklen_t *);
#ifdef __cplusplus
}
#endif
#endif
