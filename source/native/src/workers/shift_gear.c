#define _POSIX_C_SOURCE 200809L
#include "shift_gear.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { MIN_KPH = 12, MIN_RPM = 900,
       STEADY_PCT = 3,   /* the window agrees within 3 % */
       MATCH_PCT = 5,    /* a steady ratio within 5 % of a learnt one is that gear */
       MERGE_PCT = 8 };  /* two learnt ratios closer than this are one gear */

void shift_gear_init(struct shift_gear *g) { memset(g, 0, sizeof *g); }

static int within(uint32_t a, uint32_t b, unsigned pct)
{
    uint32_t hi = a > b ? a : b, lo = a > b ? b : a;
    return (uint64_t)(hi - lo) * 100u <= (uint64_t)lo * pct;
}

/* Gears in order: ratios from high (1st) to low, with their hits. */
static void sort(struct shift_gear *g)
{
    unsigned i, j;
    for (i = 1; i < g->n; ++i)
        for (j = i; j > 0 && g->ratio[j] > g->ratio[j - 1]; --j) {
            uint32_t r = g->ratio[j], h = g->hits[j];
            g->ratio[j] = g->ratio[j - 1]; g->hits[j] = g->hits[j - 1];
            g->ratio[j - 1] = r; g->hits[j - 1] = h;
        }
}

static void merge(struct shift_gear *g)
{
    unsigned i, k;
    sort(g);
    for (i = 0; i + 1 < g->n;) {
        if (!within(g->ratio[i], g->ratio[i + 1], MERGE_PCT)) { ++i; continue; }
        if (g->hits[i + 1] > g->hits[i]) g->ratio[i] = g->ratio[i + 1];
        g->hits[i] += g->hits[i + 1];
        for (k = i + 1; k + 1 < g->n; ++k) { g->ratio[k] = g->ratio[k + 1]; g->hits[k] = g->hits[k + 1]; }
        --g->n;
    }
}

char shift_gear_update(struct shift_gear *g, int rpm, int kph)
{
    uint32_t r, lo, hi, best_d = 0;
    unsigned i, best = SHIFT_GEARS_MAX, rank = 0;
    if (rpm < MIN_RPM || kph < MIN_KPH) { g->filled = 0; return '-'; }
    r = (uint32_t)rpm * 100u / (uint32_t)kph;
    memmove(g->window, g->window + 1, sizeof g->window - sizeof g->window[0]);
    g->window[SHIFT_GEAR_WINDOW - 1] = r;
    if (g->filled < SHIFT_GEAR_WINDOW) ++g->filled;
    if (g->filled < SHIFT_GEAR_WINDOW) return '-';
    lo = hi = g->window[0];
    for (i = 1; i < SHIFT_GEAR_WINDOW; ++i) {
        if (g->window[i] < lo) lo = g->window[i];
        if (g->window[i] > hi) hi = g->window[i];
    }
    if (!within(lo, hi, STEADY_PCT)) return '-';   /* shifting, clutch slipping, wheels spinning */
    for (i = 0; i < g->n; ++i) {
        const uint32_t d = r > g->ratio[i] ? r - g->ratio[i] : g->ratio[i] - r;
        if (within(g->ratio[i], r, MATCH_PCT) && (best == SHIFT_GEARS_MAX || d < best_d)) { best = i; best_d = d; }
    }
    if (best == SHIFT_GEARS_MAX) {
        if (g->n == SHIFT_GEARS_MAX) {              /* full: replace the least seen unconfirmed ratio */
            unsigned least = 0;
            for (i = 1; i < g->n; ++i) if (g->hits[i] < g->hits[least]) least = i;
            if (g->hits[least] >= SHIFT_GEAR_CONFIRM) return '-';
            g->ratio[least] = r; g->hits[least] = 1;
        } else { g->ratio[g->n] = r; g->hits[g->n] = 1; ++g->n; }
        g->changed = 1;
        merge(g);
        return '-';
    }
    g->ratio[best] = (g->ratio[best] * 15u + r + 8u) / 16u;   /* follows tyre wear and speed reading slowly */
    if (g->hits[best] < 0xFFFFFFu) ++g->hits[best];
    g->changed = 1;
    if (g->hits[best] < SHIFT_GEAR_CONFIRM) { merge(g); return '-'; }
    {
        const uint32_t mine = g->ratio[best];
        merge(g);
        for (i = 0; i < g->n; ++i)
            if (g->hits[i] >= SHIFT_GEAR_CONFIRM) {
                ++rank;
                if (within(g->ratio[i], mine, MATCH_PCT)) return rank <= 8 ? (char)('0' + rank) : '-';
            }
    }
    return '-';
}

int shift_gear_load(struct shift_gear *g, const char *path)
{
    unsigned char b[4 + SHIFT_GEARS_MAX * 8];
    unsigned i, n;
    size_t got;
    FILE *f = fopen(path, "rb");
    shift_gear_init(g);
    if (!f) return -1;
    got = fread(b, 1, sizeof b, f);
    fclose(f);
    if (got < 4 || b[0] != 'S' || b[1] != 'G' || b[2] != 1 || b[3] > SHIFT_GEARS_MAX || got != 4u + b[3] * 8u) return -1;
    n = b[3];
    for (i = 0; i < n; ++i) {
        const unsigned char *p = b + 4 + i * 8;
        g->ratio[i] = (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
        g->hits[i] = (uint32_t)p[4] | (uint32_t)p[5] << 8 | (uint32_t)p[6] << 16 | (uint32_t)p[7] << 24;
        if (!g->ratio[i]) { shift_gear_init(g); return -1; }
    }
    g->n = n;
    merge(g);
    return 0;
}

int shift_gear_save(struct shift_gear *g, const char *path)
{
    unsigned char b[4 + SHIFT_GEARS_MAX * 8];
    char tmp[256];
    unsigned i, k;
    size_t len = 4u + g->n * 8u;
    FILE *f;
    b[0] = 'S'; b[1] = 'G'; b[2] = 1; b[3] = (unsigned char)g->n;
    for (i = 0; i < g->n; ++i)
        for (k = 0; k < 4; ++k) {
            b[4 + i * 8 + k] = (unsigned char)(g->ratio[i] >> (8 * k));
            b[8 + i * 8 + k] = (unsigned char)(g->hits[i] >> (8 * k));
        }
    if (snprintf(tmp, sizeof tmp, "%s.new", path) >= (int)sizeof tmp) return -1;
    f = fopen(tmp, "wb");
    if (!f) return -1;
    if (fwrite(b, 1, len, f) != len) { fclose(f); unlink(tmp); return -1; }
    if (fclose(f) != 0 || rename(tmp, path) != 0) { unlink(tmp); return -1; }
    g->changed = 0;
    return 0;
}
