#ifndef QNX_NETINET_IN_H
#define QNX_NETINET_IN_H
#include <sys/socket.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef uint16_t in_port_t;
typedef uint32_t in_addr_t;
struct in_addr { in_addr_t s_addr; };
/* [Q] connect_ipv4: length byte at +0, family at +1, port (network order, halfword) at +2, address at +4 (inet_pton's
 * destination), 8 zero bytes; 16 in all. [C] chs_port.h has the same byte layout. */
struct sockaddr_in {
    uint8_t sin_len;
    sa_family_t sin_family;
    in_port_t sin_port;
    struct in_addr sin_addr;
    char sin_zero[8];
};
#define IPPROTO_TCP 6                       /* [Q] connect_ipv4: setsockopt(fd, 6, TCP_NODELAY, ...); [S] protocol number */
#define INADDR_ANY      ((in_addr_t)0x00000000)  /* [S] */
#define INADDR_LOOPBACK ((in_addr_t)0x7f000001)  /* [S] 127.0.0.1; [Q] ShiftDeck::onInit stores 0x0100007f */
#define INET_ADDRSTRLEN 16                   /* [S] */
/* The unit is little-endian (ELF header); QNX provides these as macros too, so the qcc build imports none of them. */
static inline uint16_t qnx_bswap16(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }
static inline uint32_t qnx_bswap32(uint32_t v) {
    return (v >> 24) | ((v >> 8) & 0xff00u) | ((v << 8) & 0xff0000u) | (v << 24);
}
#define htons(v) qnx_bswap16((uint16_t)(v))
#define ntohs(v) qnx_bswap16((uint16_t)(v))
#define htonl(v) qnx_bswap32((uint32_t)(v))
#define ntohl(v) qnx_bswap32((uint32_t)(v))
#ifdef __cplusplus
}
#endif
#endif
