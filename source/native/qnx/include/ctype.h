/* Functions, not QNX's table macros (_Ctype's layout is not needed): the unit's libc.so.3 exports both [B]. */
#ifndef QNX_CTYPE_H
#define QNX_CTYPE_H
#ifdef __cplusplus
extern "C" {
#endif
int isspace(int);
int isdigit(int);
#ifdef __cplusplus
}
#endif
#endif
