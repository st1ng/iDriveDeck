/* ShiftDeck in the instrument cluster and head-up display through the clusterhud service.
 *
 * The worker that reads RPM and speed owns one clusterhud session (app id "shiftdeck") and claims the SIDE
 * area of both displays for a drawing: RPM (or SHIFT at the target) and speed in the text lines the area
 * has, plus an RPM bar where the area also takes polygons. The service decides what the car shows; when
 * the service is not installed, or never answers, nothing here runs and ShiftDeck stays on the iDrive
 * screen only, as before. */
#ifndef SHIFT_HUD_H
#define SHIFT_HUD_H

#include <stdint.h>
#include "clusterhud_bind.h"

enum { SHIFT_HUD_STALE_MS = 750,        /* the plugin's DRIVE_STALE_MS: an older reading is not shown */
       SHIFT_HUD_GIVE_UP_MS = 10000,    /* no service answer this long: stop trying for this run */
       SHIFT_HUD_MIN_REFRESH_MS = 100,  /* never faster than this, whatever the area says */
       SHIFT_HUD_PREFS_MS = 1000 };     /* settings are read again this often */

/* What one drawing shows. */
struct shift_hud_view {
    int rpm;         /* -1 unknown */
    int kph;         /* -1 unknown */
    unsigned target; /* shift-light RPM */
    int metric;      /* 1 km/h, 0 mph */
};

/* Builds the whole drawing for one area: 0, or -1 when the area can show none of it. Pure: no I/O. */
int shift_hud_compose(const struct shift_hud_view *, const struct chs_area_info *, struct chs_drawing *);

/* The ShiftDeck settings file: 'G', 1, target index (0..20 = 6000..8000 RPM), metric. 0 read, -1 not. */
int shift_hud_read_prefs(const char *path, unsigned *target, int *metric);

struct shift_hud_display {
    int state;                 /* SHD_* in shift_hud.c */
    struct chs_area_info info;
    uint64_t sent_ms;
    int drawn, shift;
    struct chs_drawing last;
};

struct shift_hud {
    struct clusterhud_api api;
    chs_t *chs;
    const char *prefs;
    uint64_t started_ms, prefs_ms, sampled_ms;
    int answered, rpm, kph, metric;
    unsigned target;
    struct shift_hud_display display[CHS_DISPLAYS];
    struct chs_drawing next;
};

/* 0 when the service is installed and a session is open; -1 leaves ShiftDeck as it was.
 * library: an explicit libclusterhud.so, or 0 for the default search. */
int shift_hud_start(struct shift_hud *, const char *prefs, const char *library);
/* A new reading (rpm or kph -1 when the ECU gave none). */
void shift_hud_sample(struct shift_hud *, uint64_t now, int rpm, int kph);
/* Call every loop: events, claims, pacing, staleness. Returns 0, or -1 when clusterhud was given up. */
int shift_hud_step(struct shift_hud *, uint64_t now);
/* Takes the drawings down and closes the session. */
void shift_hud_stop(struct shift_hud *);

#endif
