/* libm.so.2 [B] exports rint, round and fabs. Doubles travel in core registers (base AAPCS, softfp), as in the qcc build. */
#ifndef QNX_MATH_H
#define QNX_MATH_H
#ifdef __cplusplus
extern "C" {
#endif
double rint(double);
double round(double);
double fabs(double);
/* QNX's isfinite is a macro over _Dclass; the compiler's builtin gives the same answer for IEEE doubles [S] without an import. */
#define isfinite(x) __builtin_isfinite(x)
#ifdef __cplusplus
}
#endif
#endif
