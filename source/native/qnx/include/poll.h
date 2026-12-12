#ifndef QNX_POLL_H
#define QNX_POLL_H
#ifdef __cplusplus
extern "C" {
#endif
/* [Q] ready(): fd stored at +0, events as a halfword at +4, revents read at +6. */
struct pollfd { int fd; short events; short revents; };
#define POLLIN  0x0005  /* [Q] ready(fd, POLLIN, ...) passes 5 (diag_link 0x10341c, 0x10391c) */
#define POLLOUT 0x0002  /* [Q] ready(fd, POLLOUT, ...) passes 2 (connect_ipv4 0x103bb4) */
typedef unsigned int nfds_t;
int poll(struct pollfd *, nfds_t, int);
#ifdef __cplusplus
}
#endif
#endif
