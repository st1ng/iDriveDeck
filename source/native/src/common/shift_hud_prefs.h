/* ShiftDeck's HUD settings: /var/opt/hmi/data/ID5/ShiftDeck.hud, next to ShiftDeck.v2.prefs and outside the
 * plugin folder, so a reinstall keeps them. Plain text, one key=value a line, '#' starts a comment; a missing file,
 * key or a value out of range means the default, which is ShiftDeck's behaviour without the file.
 *
 * The plugin's HUD menu flips the switches and writes the whole file back (comments are not kept); the worker reads
 * it every second, so a change shows without a restart. The numbers are edited in the file. Shared by the HMI plugin
 * (C++) and the worker (C99): header only, no allocation. Every key is in docs/CLUSTERHUD.md. */
#ifndef SHIFT_HUD_PREFS_H
#define SHIFT_HUD_PREFS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SHIFT_HUD_PREFS_NAME "ShiftDeck.hud"

enum { SHIFT_HUD_TARGET_AUTO, SHIFT_HUD_TARGET_HUD, SHIFT_HUD_TARGET_CLUSTER };

struct shift_hud_prefs {
    /* output */
    unsigned hud;                /* 1: the HUD picture is drawn (the service must be installed too) */
    unsigned target;             /* SHIFT_HUD_TARGET_*: auto = the HUD, the cluster where the car has only that */
    unsigned size_w, size_h;     /* 0 x 0 = from the car; else one of the sizes in kShiftHudSizes */
    int x_offset;                /* px to the right of the centred position, where the unit honours x */
    unsigned max_fps;            /* 0 = as fast as the unit takes pictures */
    unsigned show_gear, show_rpm, tone_digits;
    unsigned rpm_full;           /* rpm_format: 0 thousands ("6.3", the tachometer's x1000 scale), 1 full ("6300") */
    /* shift light */
    unsigned start;              /* the bar's empty end */
    unsigned shift;              /* 0 = ShiftDeck's shift-light target */
    unsigned shift_gear[9];      /* [1..8], 0 = the global shift point */
    unsigned limiter;            /* 0 = the shift point + 300 */
    unsigned top_gear;           /* 0 = the highest learnt gear once six are known */
    unsigned amber_pct, red_pct; /* zone starts in % of the bar */
    unsigned anticipation, reaction_ms, lead_max;
    unsigned hysteresis;
    unsigned limiter_blink, blink_hz;
};

/* The picture sizes the worker can draw (glyph heights 72 and 96). */
static const unsigned kShiftHudSizes[][2] = {{248, 72}, {216, 72}, {356, 96}, {288, 96}};

static inline void shift_hud_prefs_defaults(struct shift_hud_prefs *p)
{
    memset(p, 0, sizeof *p);
    p->hud = 1;
    p->show_gear = p->show_rpm = p->tone_digits = 1;
    p->start = 3000;
    p->amber_pct = 85;
    p->red_pct = 95;
    p->anticipation = 1;
    p->reaction_ms = 200;
    p->lead_max = 400;
    p->hysteresis = 200;
    p->limiter_blink = 1;
    p->blink_hz = 2;
}

/* One "key=value" (no spaces around '='; trailing spaces and comments ignored). 0 taken, -1 refused. */
static inline int shift_hud_prefs_set(struct shift_hud_prefs *p, const char *key, const char *value)
{
    char *end;
    long v;
    unsigned i;
    if (!strcmp(key, "target")) {
        if (!strncmp(value, "auto", 4)) p->target = SHIFT_HUD_TARGET_AUTO;
        else if (!strncmp(value, "hud", 3)) p->target = SHIFT_HUD_TARGET_HUD;
        else if (!strncmp(value, "cluster", 7)) p->target = SHIFT_HUD_TARGET_CLUSTER;
        else return -1;
        return 0;
    }
    if (!strcmp(key, "rpm_format")) {
        if (!strncmp(value, "thousands", 9)) p->rpm_full = 0;
        else if (!strncmp(value, "full", 4)) p->rpm_full = 1;
        else return -1;
        return 0;
    }
    if (!strcmp(key, "size")) {
        unsigned w, h;
        if (!strncmp(value, "auto", 4)) { p->size_w = p->size_h = 0; return 0; }
        w = (unsigned)strtoul(value, &end, 10);
        if (*end != 'x') return -1;
        h = (unsigned)strtoul(end + 1, &end, 10);
        for (i = 0; i < sizeof kShiftHudSizes / sizeof kShiftHudSizes[0]; ++i)
            if (kShiftHudSizes[i][0] == w && kShiftHudSizes[i][1] == h) { p->size_w = w; p->size_h = h; return 0; }
        return -1;
    }
    v = strtol(value, &end, 10);
    if (end == value || (*end && *end != ' ' && *end != '\t' && *end != '#' && *end != '\r' && *end != '\n'))
        return -1;
#define SHIFT_HUD_KEY(name, lo, hi) \
    if (!strcmp(key, #name)) { if (v < (lo) || v > (hi)) return -1; p->name = (unsigned)v; return 0; }
    SHIFT_HUD_KEY(hud, 0, 1)
    SHIFT_HUD_KEY(max_fps, 0, 50)
    SHIFT_HUD_KEY(show_gear, 0, 1)
    SHIFT_HUD_KEY(show_rpm, 0, 1)
    SHIFT_HUD_KEY(tone_digits, 0, 1)
    SHIFT_HUD_KEY(start, 1000, 8000)
    SHIFT_HUD_KEY(limiter, 0, 9900)
    SHIFT_HUD_KEY(top_gear, 0, 8)
    SHIFT_HUD_KEY(amber_pct, 50, 100)
    SHIFT_HUD_KEY(red_pct, 50, 100)
    SHIFT_HUD_KEY(anticipation, 0, 1)
    SHIFT_HUD_KEY(reaction_ms, 0, 1000)
    SHIFT_HUD_KEY(lead_max, 0, 1500)
    SHIFT_HUD_KEY(hysteresis, 0, 1000)
    SHIFT_HUD_KEY(limiter_blink, 0, 1)
    SHIFT_HUD_KEY(blink_hz, 1, 8)
#undef SHIFT_HUD_KEY
    if (!strcmp(key, "shift")) {
        if (v != 0 && (v < 2000 || v > 9900)) return -1;
        p->shift = (unsigned)v;
        return 0;
    }
    if (!strcmp(key, "x_offset")) {
        if (v < -200 || v > 200) return -1;
        p->x_offset = (int)v;
        return 0;
    }
    if (!strncmp(key, "shift_gear", 10) && key[10] >= '1' && key[10] <= '8' && !key[11]) {
        if (v != 0 && (v < 2000 || v > 9900)) return -1;
        p->shift_gear[key[10] - '0'] = (unsigned)v;
        return 0;
    }
    return -1;
}

/* Values that only make sense together: the red zone not before the amber one. */
static inline void shift_hud_prefs_check(struct shift_hud_prefs *p)
{
    if (p->red_pct < p->amber_pct) p->red_pct = p->amber_pct;
}

/* Reads the file over the defaults. Returns the number of lines refused (0 all good), -1 no file. */
static inline int shift_hud_prefs_read(struct shift_hud_prefs *p, const char *path)
{
    char line[128];
    int refused = 0;
    FILE *f;
    shift_hud_prefs_defaults(p);
    f = path ? fopen(path, "r") : 0;
    if (!f) return -1;
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '='), *k = line;
        size_t n;
        while (*k == ' ' || *k == '\t') ++k;
        if (*k == '#' || *k == '\n' || *k == '\r' || !*k) continue;
        if (!eq) { ++refused; continue; }
        n = (size_t)(eq - k);
        while (n && (k[n - 1] == ' ' || k[n - 1] == '\t')) --n;
        {
            char key[32];
            const char *value = eq + 1;
            if (n == 0 || n >= sizeof key) { ++refused; continue; }
            memcpy(key, k, n);
            key[n] = 0;
            while (*value == ' ' || *value == '\t') ++value;
            if (shift_hud_prefs_set(p, key, value) != 0) ++refused;
        }
    }
    fclose(f);
    shift_hud_prefs_check(p);
    return refused;
}

/* The whole file text, every key. Returns the length, or -1 when it does not fit. */
static inline int shift_hud_prefs_format(const struct shift_hud_prefs *p, char *out, size_t size)
{
    static const char *const targets[] = {"auto", "hud", "cluster"};
    char sz[16];
    int n, i;
    size_t used;
    if (p->size_w) snprintf(sz, sizeof sz, "%ux%u", p->size_w, p->size_h);
    else strcpy(sz, "auto");
    n = snprintf(out, size,
                 "# ShiftDeck HUD settings (docs/CLUSTERHUD.md). Written by the ShiftDeck menu; numbers can be edited here.\n"
                 "hud=%u\ntarget=%s\nsize=%s\nx_offset=%d\nmax_fps=%u\nshow_gear=%u\nshow_rpm=%u\nrpm_format=%s\ntone_digits=%u\n"
                 "start=%u\nshift=%u\nlimiter=%u\ntop_gear=%u\namber_pct=%u\nred_pct=%u\n"
                 "anticipation=%u\nreaction_ms=%u\nlead_max=%u\nhysteresis=%u\nlimiter_blink=%u\nblink_hz=%u\n",
                 p->hud, targets[p->target < 3 ? p->target : 0], sz, p->x_offset, p->max_fps, p->show_gear, p->show_rpm,
                 p->rpm_full ? "full" : "thousands", p->tone_digits, p->start, p->shift, p->limiter, p->top_gear, p->amber_pct, p->red_pct,
                 p->anticipation, p->reaction_ms, p->lead_max, p->hysteresis, p->limiter_blink, p->blink_hz);
    if (n < 0 || (size_t)n >= size) return -1;
    used = (size_t)n;
    for (i = 1; i <= 8; ++i) {
        n = snprintf(out + used, size - used, "shift_gear%d=%u\n", i, p->shift_gear[i]);
        if (n < 0 || (size_t)n >= size - used) return -1;
        used += (size_t)n;
    }
    return (int)used;
}

#endif
