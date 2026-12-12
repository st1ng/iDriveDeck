/* localeconv(): gauge_core.c reads only decimal_point. ShiftDeck never calls setlocale, so the program runs in the "C"
 * locale, whose decimal point is "." [S]. Returning that here avoids depending on the layout of QNX's struct lconv, which
 * no build of these sources has used on the unit. */
#ifndef QNX_LOCALE_H
#define QNX_LOCALE_H
struct lconv { const char *decimal_point; };
static inline const struct lconv *qnx_c_localeconv(void) {
    static const struct lconv c_locale = { "." };
    return &c_locale;
}
#define localeconv qnx_c_localeconv
#endif
