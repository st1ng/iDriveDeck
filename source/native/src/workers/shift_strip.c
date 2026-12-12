#define _POSIX_C_SOURCE 200809L
#include "shift_strip.h"
#include "shift_glyphs.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

/* The reference is Python: round() is round-half-to-even on doubles, which rint() is in the default rounding mode. */
static int r(double v) { return (int)rint(v); }

static const uint32_t kTrack = 0x2C2C2Cu;

static const struct shift_face *face_of(unsigned h)
{
    unsigned i;
    for (i = 0; i < sizeof kShiftFaces / sizeof kShiftFaces[0]; ++i)
        if (kShiftFaces[i].height == h) return &kShiftFaces[i];
    return 0;
}

int shift_strip_supported(unsigned w, unsigned h)
{
    return face_of(h) && w >= h * 3 && w % 4 == 0 && w <= 1024;
}

static void rect(uint32_t *px, unsigned w, unsigned h, int x0, int y0, int x1, int y1, uint32_t rgb)
{
    int x, y;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= (int)w) x1 = (int)w - 1;
    if (y1 >= (int)h) y1 = (int)h - 1;
    for (y = y0; y <= y1; ++y)
        for (x = x0; x <= x1; ++x) px[(unsigned)y * w + (unsigned)x] = 0xFF000000u | rgb;
}

/* Coverage over black: pixels the glyph does not cover keep what is there. */
static void glyph(uint32_t *px, unsigned w, unsigned h, const struct shift_glyph *g, int ox, int oy, unsigned tone)
{
    unsigned i, j;
    for (j = 0; j < g->h; ++j)
        for (i = 0; i < g->w; ++i) {
            unsigned k = j * g->w + i, lv = (kShiftGlyphBits[g->at + k / 4] >> (2 * (k % 4))) & 3u;
            int x = ox + g->x + (int)i, y = oy + g->y + (int)j;
            if (lv && x >= 0 && y >= 0 && x < (int)w && y < (int)h) {
                /* Neighbouring digits may touch: the stronger coverage wins, as in one rasterised string. */
                uint32_t *p = &px[(unsigned)y * w + (unsigned)x], have = *p & 0xFFFFFFu;
                unsigned k2;
                for (k2 = lv; k2 <= 3 && kShiftBlend[tone][k2] != have; ++k2) { }
                if (k2 > 3) *p = 0xFF000000u | kShiftBlend[tone][lv];
            }
        }
}

int shift_strip_render(uint32_t *px, unsigned w, unsigned h, const struct shift_strip_state *st)
{
    /* One continuous bar in three zones, few colour edges a line (a small C05). */
    struct { double a, b; unsigned tone; } zones[3];
    const struct shift_face *f = face_of(h);
    const double s = h / 72.0;
    const char *gp;
    unsigned i, tone;
    int gw, x0, x1, y0, sh, gap, L;
    double frac;

    if (!f || !shift_strip_supported(w, h) || !st || st->shift <= st->start || st->tone > SHIFT_TONE_RED) return -1;
    for (i = 0; i < w * h; ++i) px[i] = 0xFF000000u;
    tone = st->plain_digits ? SHIFT_TONE_WHITE : st->tone;
    zones[0].a = 0.0;
    zones[0].b = zones[1].a = (st->amber_pct ? st->amber_pct : 85u) / 100.0;
    zones[1].b = zones[2].a = (st->red_pct ? st->red_pct : 95u) / 100.0;
    zones[2].b = 1.0;
    zones[0].tone = SHIFT_TONE_WHITE; zones[1].tone = SHIFT_TONE_AMBER; zones[2].tone = SHIFT_TONE_RED;
    if (zones[1].b < zones[1].a) return -1;

    gp = strchr(kShiftGears, st->gear ? st->gear : '-');
    if (!gp || !*gp) gp = strchr(kShiftGears, '-');
    if (!st->hide_gear) glyph(px, w, h, &f->gear[gp - kShiftGears], 0, 0, tone);

    gw = r(52 * s);
    x0 = gw + r(14 * s);
    x1 = (int)w - r(2 * s);
    y0 = r(8 * s);
    sh = r(22 * s);
    gap = r(3 * s) > 2 ? r(3 * s) : 2;
    L = x1 - x0;
    frac = st->rpm < 0 ? 0.0 : (st->rpm - (double)st->start) / (double)(st->shift - st->start);
    if (st->bar != SHIFT_BAR_FILL || frac > 1) frac = 1.0;
    if (frac < 0) frac = 0.0;
    for (i = 0; i < sizeof zones / sizeof zones[0]; ++i) {
        const int za = x0 + r(zones[i].a * L) + (zones[i].a != 0.0 ? gap : 0);
        const int zb = x0 + r(zones[i].b * L) - 1;
        if (zb < za) continue;   /* an empty zone (red from 100 %, amber as wide as zero) */
        const int lit_end = x0 + r(frac * L) - 1;
        const unsigned zt = st->top_gear && zones[i].tone == SHIFT_TONE_RED ? SHIFT_TONE_AMBER : zones[i].tone;
        const uint32_t on = st->bar == SHIFT_BAR_RED ? kShiftBlend[SHIFT_TONE_RED][3]
                          : st->bar == SHIFT_BAR_DARK ? kTrack : kShiftBlend[zt][3];
        if (lit_end >= za) rect(px, w, h, za, y0, zb < lit_end ? zb : lit_end, y0 + sh - 1, on);
        if (lit_end < zb) rect(px, w, h, za > lit_end + 1 ? za : lit_end + 1, y0, zb, y0 + sh - 1, kTrack);
    }

    if (st->rpm >= 0 && !st->hide_rpm) {
        /* In thousands with one decimal, like the tachometer's x1000 scale ("6.3"), or the full number ("6300");
         * right-aligned to the bar's end, its bottom 4 px (at 72) above the picture's. */
        const struct shift_figure *fig = st->full_rpm ? &f->full : &f->thousands;
        char t[8];
        int shown = st->rpm / 100, n, pen = 0, ox, oy;
        if (shown > 99) shown = 99;
        if (st->full_rpm) n = snprintf(t, sizeof t, "%d", shown * 100);
        else n = snprintf(t, sizeof t, "%d.%d", shown / 10, shown % 10);
        for (i = 0; i + 1 < (unsigned)n; ++i) pen += fig->advance[strchr(kShiftFigure, t[i]) - kShiftFigure];
        ox = x1 - (pen + fig->right[strchr(kShiftFigure, t[n - 1]) - kShiftFigure]);
        oy = (int)h - r(4 * s) - fig->bottom;
        for (i = 0, pen = 0; i < (unsigned)n; ++i) {
            const unsigned k = (unsigned)(strchr(kShiftFigure, t[i]) - kShiftFigure);
            glyph(px, w, h, &fig->glyph[k], ox + pen, oy, tone);
            pen += fig->advance[k];
        }
    }
    return 0;
}
