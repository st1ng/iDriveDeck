#define _POSIX_C_SOURCE 200809L
#include "shift_light.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void shift_light_config(struct shift_light_cfg *c, const struct shift_hud_prefs *p, unsigned target)
{
    memset(c, 0, sizeof *c);
    c->shift = p->shift ? p->shift : target;
    memcpy(c->shift_gear, p->shift_gear, sizeof c->shift_gear);
    c->start = p->start;
    c->limiter = p->limiter;
    c->top_gear = p->top_gear;
    c->amber_pct = p->amber_pct;
    c->red_pct = p->red_pct;
    c->anticipation = p->anticipation;
    c->reaction_ms = p->reaction_ms;
    c->lead_max = p->lead_max;
    c->hysteresis = p->hysteresis;
    c->limiter_blink = p->limiter_blink;
    c->blink_hz = p->blink_hz;
}

void shift_light_init(struct shift_light *l) { memset(l, 0, sizeof *l); }

void shift_light_sample(struct shift_light *l, uint64_t t, int rpm)
{
    if (rpm < 0) { l->n = 0; return; }
    if (l->n == SHIFT_LIGHT_SAMPLES) {
        memmove(l->t, l->t + 1, sizeof l->t - sizeof l->t[0]);
        memmove(l->rpm, l->rpm + 1, sizeof l->rpm - sizeof l->rpm[0]);
        --l->n;
    }
    l->t[l->n] = t;
    l->rpm[l->n] = rpm;
    ++l->n;
}

unsigned shift_light_lead(const struct shift_light *l, const struct shift_light_cfg *c, unsigned latency_ms)
{
    int64_t rise, lead;
    uint64_t span;
    if (l->n < 3 || !c->anticipation) return 0;
    span = l->t[l->n - 1] - l->t[0];
    rise = (int64_t)l->rpm[l->n - 1] - l->rpm[0];   /* over the window: smooths one noisy reading */
    if (!span || rise <= 0) return 0;
    lead = rise * (int64_t)(latency_ms + c->reaction_ms) / (int64_t)span;
    return lead > (int64_t)c->lead_max ? c->lead_max : (unsigned)lead;
}

void shift_light_decide(struct shift_light *l, const struct shift_light_cfg *c, char gear, unsigned latency_ms,
                        uint64_t now, struct shift_strip_state *out)
{
    const int rpm = l->n ? l->rpm[l->n - 1] : -1;
    const unsigned g = gear >= '1' && gear <= '8' ? (unsigned)(gear - '0') : 0;
    const unsigned shift = g && c->shift_gear[g] ? c->shift_gear[g] : c->shift;
    const unsigned start = c->start + 500 <= shift ? c->start : shift - 500;
    const int top = c->top_gear && g == c->top_gear;
    const int amber = (int)(start + (shift - start) * c->amber_pct / 100), red = (int)shift;
    const int limiter = (int)(c->limiter > shift ? c->limiter : shift + 300);
    const int lead = (int)shift_light_lead(l, c, latency_ms);
    const int hy = (int)c->hysteresis;
    const unsigned half = 500u / (c->blink_hz ? c->blink_hz : 2u);
    int zone = l->zone;

    out->shift = shift;
    out->start = start;
    out->top_gear = top;
    out->amber_pct = c->amber_pct;
    out->red_pct = c->red_pct;
    if (rpm < 0) {
        l->zone = 0;
        out->tone = SHIFT_TONE_WHITE;
        out->bar = SHIFT_BAR_FILL;
        return;
    }
    /* Up: as far as the reading reaches. Down: a zone is left 200 RPM below the threshold that entered it. */
    if (rpm >= limiter && !top) zone = 3;
    else if (rpm + lead >= red && !top) zone = zone > 2 && rpm >= limiter - hy ? 3 : 2;
    else if (rpm >= amber) zone = zone >= 2 && !top && rpm + lead >= red - hy ? 2 : 1;
    else zone = zone >= 1 && rpm >= amber - hy ? 1 : 0;
    if (zone > 1 && top) zone = 1;
    l->zone = zone;
    out->tone = zone >= 2 ? SHIFT_TONE_RED : zone == 1 ? SHIFT_TONE_AMBER : SHIFT_TONE_WHITE;
    out->bar = zone == 3 && c->limiter_blink ? ((now / half) & 1u ? SHIFT_BAR_DARK : SHIFT_BAR_RED)
             : zone >= 2 ? SHIFT_BAR_RED : SHIFT_BAR_FILL;
}
