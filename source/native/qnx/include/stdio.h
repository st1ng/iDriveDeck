/* stdio: FILE stays opaque. stderr is the address of libc's _Stderr, which the qcc build imports (an 80-byte object in
 * shift-deck-qnx's dynamic symbols; the unit's libc.so.3 exports _Stderr with size 80) [Q][B]. */
#ifndef QNX_STDIO_H
#define QNX_STDIO_H
#include <stddef.h>
#include <stdarg.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct _Filet FILE;
extern FILE _Stderr;
#define stderr (&_Stderr)
#define EOF (-1)              /* [Q] ShiftDeck::onInit compares fgetc's result with -1 (cmn r0, #1) */
FILE *fopen(const char *, const char *);
int fclose(FILE *);
size_t fread(void *, size_t, size_t, FILE *);
size_t fwrite(const void *, size_t, size_t, FILE *);
int fgetc(FILE *);
char *fgets(char *, int, FILE *);
int fputc(int, FILE *);
int fputs(const char *, FILE *);
int ferror(FILE *);
int feof(FILE *);
int fprintf(FILE *, const char *, ...);
int vfprintf(FILE *, const char *, va_list);
int fscanf(FILE *, const char *, ...);
int snprintf(char *, size_t, const char *, ...);
int rename(const char *, const char *);
#ifdef __cplusplus
}
#endif
#endif
