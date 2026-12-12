/* ShiftDeck's shift-light logic for the cluster/HUD picture: which tone and bar a reading shows.
 * Defaults (each a setting in ShiftDeck.hud, src/common/shift_hud_prefs.h):
 *
 *   white -> amber   at 85 % of the bar (start .. shift point)
 *   amber -> red     at the shift point, reached early by the RPM rise rate x (picture latency + reaction time),
 *                    at most 400 RPM early: the whole bar, the gear and the figure red and steady
 *   red -> limiter   at the limiter: the bar blinks red / dark at 2 Hz, the phase from the clock
 *
 * Every boundary has 200 RPM of hysteresis: a zone is left only that far below the threshold that entered it.
 * The shift point can be set per gear; in the top gear there is no red and no blink. No oil or coolant
 * temperature is read by ShiftDeck, so there is no warm-up limit. */
#ifndef SHIFT_LIGHT_H
#define SHIFT_LIGHT_H

#include <stdint.h>
#include "shift_strip.h"
#include "shift_hud_prefs.h"

enum { SHIFT_LIGHT_SAMPLES = 5 };

struct shift_light_cfg {
    unsigned shift;              /* the global shift point */
    unsigned shift_gear[9];      /* per gear 1..8, 0 = use shift */
    unsigned start;              /* the bar's empty end */
    unsigned limiter;            /* 0 = shift point + 300 */
    unsigned top_gear;           /* 0 = not known: red everywhere */
    unsigned amber_pct, red_pct; /* zone starts in % of the bar */
    unsigned anticipation, reaction_ms, lead_max;
    unsigned hysteresis;
    unsigned limiter_blink, blink_hz;
};

struct shift_light {
    uint64_t t[SHIFT_LIGHT_SAMPLES];
    int rpm[SHIFT_LIGHT_SAMPLES];
    unsigned n;
    int zone;                    /* 0 white, 1 amber, 2 red, 3 limiter */
};

/* The settings: the HUD settings file's values, the global shift point from ShiftDeck's own target unless the
 * file names one. */
void shift_light_config(struct shift_light_cfg *, const struct shift_hud_prefs *, unsigned target);
void shift_light_init(struct shift_light *);
void shift_light_sample(struct shift_light *, uint64_t t, int rpm);
/* The anticipation in RPM for a picture shown latency_ms after the newest reading. */
unsigned shift_light_lead(const struct shift_light *, const struct shift_light_cfg *, unsigned latency_ms);
/* Fills tone, bar, top_gear, shift and start of *out for the newest reading, gear ('1'..'8' or '-') and time. */
void shift_light_decide(struct shift_light *, const struct shift_light_cfg *, char gear, unsigned latency_ms,
                        uint64_t now, struct shift_strip_state *out);

#endif
