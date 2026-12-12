#ifndef QNX_UNISTD_H
#define QNX_UNISTD_H
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
#define F_OK 0                /* [S] POSIX access(): existence test */
ssize_t read(int, void *, size_t);
ssize_t write(int, const void *, size_t);
int close(int);
int unlink(const char *);
int access(const char *, int);
unsigned alarm(unsigned);
pid_t getpid(void);
pid_t getppid(void);
int fsync(int);
void _exit(int) __attribute__((noreturn));
#ifdef __cplusplus
}
#endif
#endif
