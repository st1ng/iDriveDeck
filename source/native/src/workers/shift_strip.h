/* ShiftDeck's cluster/HUD picture: gear, shift bar and RPM figure on black, one horizontal strip.
 * A C copy of the approved reference design (sizes scale by H / 72; glyphs from shift_glyphs.h). */
#ifndef SHIFT_STRIP_H
#define SHIFT_STRIP_H

#include <stdint.h>

enum { SHIFT_STRIP_START_RPM = 3000 };   /* the bar starts filling here */
enum { SHIFT_TONE_WHITE, SHIFT_TONE_AMBER, SHIFT_TONE_RED };
enum { SHIFT_BAR_FILL,    /* filled up to the RPM: white, amber from 85 %, red from 95 % to the shift point */
       SHIFT_BAR_RED,     /* the whole bar red: at the shift point, and the limiter's "on" phase */
       SHIFT_BAR_DARK };  /* the whole bar unlit: the limiter's "off" phase */

/* What one picture shows. Which tone and bar apply is decided by shift_light.c; the renderer only draws. */
struct shift_strip_state {
    char gear;          /* one of "NRP12345678-" */
    int rpm;            /* rounded down to 100 by the caller; < 0 unknown (no figure, empty bar) */
    unsigned shift;     /* the bar's full end */
    unsigned start;     /* the bar's empty end, below shift */
    unsigned tone;      /* SHIFT_TONE_* of the gear and the figure */
    unsigned bar;       /* SHIFT_BAR_* */
    int top_gear;       /* the red part of the bar is drawn amber (no red in the top gear) */
    unsigned amber_pct, red_pct;   /* zone starts in % of the bar; 0 = 85 and 95 */
    int hide_gear, hide_rpm;       /* leave out the gear or the figure */
    int plain_digits;              /* gear and figure always white, whatever the zone */
    int full_rpm;                  /* the figure as "6300" (34 px) instead of thousands, "6.3" (40 px) */
};

/* 1 when a strip of this height exists (72 or 96). */
int shift_strip_supported(unsigned w, unsigned h);
/* Fills w x h ARGB8888 pixels (0xAARRGGBB, opaque). 0, or -1 for an unsupported size. */
int shift_strip_render(uint32_t *argb, unsigned w, unsigned h, const struct shift_strip_state *);

#endif
