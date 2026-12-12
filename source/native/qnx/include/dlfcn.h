#ifndef QNX_DLFCN_H
#define QNX_DLFCN_H
#ifdef __cplusplus
extern "C" {
#endif
#define RTLD_NOW    0x0002  /* [Q] most_dsi_bind: dlopen(name, 0x102); [C] chs_port.h */
#define RTLD_GLOBAL 0x0100  /* [Q] most_dsi_bind: dlopen(name, RTLD_NOW | RTLD_GLOBAL) = 0x102 */
/* QNX's own RTLD_LOCAL value is not known here. 0 keeps the meaning: the unit's dlopen (libc.so.3) only treats 0x100 as
 * global [B], so dlopen(path, RTLD_NOW | RTLD_LOCAL) becomes dlopen(path, RTLD_NOW), the call nbtevo-carplay-advanced
 * makes on the unit [C]. */
#define RTLD_LOCAL  0
void *dlopen(const char *, int);
void *dlsym(void *, const char *);
int dlclose(void *);
char *dlerror(void);
#ifdef __cplusplus
}
#endif
#endif
