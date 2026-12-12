/* inet_pton / inet_ntop are libc.so.3 exports on the unit [B] and imports of the qcc build [Q]. */
#ifndef QNX_ARPA_INET_H
#define QNX_ARPA_INET_H
#include <netinet/in.h>
#ifdef __cplusplus
extern "C" {
#endif
int inet_pton(int, const char *, void *);
const char *inet_ntop(int, const void *, char *, socklen_t);
#ifdef __cplusplus
}
#endif
#endif
