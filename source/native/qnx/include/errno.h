/* errno is per thread: libc's __get_errno_ptr() [C] (chs_port.h; also what the qcc build calls). */
#ifndef QNX_ERRNO_H
#define QNX_ERRNO_H
#ifdef __cplusplus
extern "C" {
#endif
int *__get_errno_ptr(void);
#define errno (*__get_errno_ptr())
#define EINTR        4    /* [Q] ready(): poll() < 0 and errno == 4 retries */
#define ECHILD      10    /* [Q] ShiftDeck::onFinalize: waitpid < 0, errno == 10 */
#define EAGAIN      11    /* [Q] transfer(): recv < 0, errno == 4 or 11 retries */
#define EWOULDBLOCK 11    /* [Q] the same compare covers both names: one value on QNX */
#define ERANGE      34    /* [Q] strtod's errno is compared with 34 (gauge_core, 0x102dd4) */
#define EINPROGRESS 236   /* [Q] connect_ipv4: connect < 0, errno == 236 waits for the socket */
#define EADDRINUSE  248   /* [Q] take_lease / diag_link_up: bind fails with errno == 248 */
#define ETIMEDOUT   260   /* [Q] wait_until: pthread_cond_timedwait() == 260 */
#ifdef __cplusplus
}
#endif
#endif
