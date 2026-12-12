/* ShiftDeck in the head-up display through the clusterhud service.
 *
 * The worker that reads RPM and speed owns one clusterhud session (app id "shiftdeck") and sends one picture:
 * gear, shift bar and RPM figure on black (shift_strip.c), as a bitmap that the service turns into MOST C05
 * calls. The picture goes to the HUD; on the MINI digital cluster, whose only picture surface is the cluster's
 * junction view, it goes there. Pictures follow each other as fast as the service takes them: the newest state
 * only, never the same picture twice. When the service is not installed, or never answers, nothing here runs and
 * ShiftDeck stays on the iDrive screen only, as before. */
#ifndef SHIFT_HUD_H
#define SHIFT_HUD_H

#include <stdint.h>
#include "clusterhud_bind.h"
#include "shift_gear.h"
#include "shift_light.h"
#include "shift_strip.h"

enum { SHIFT_HUD_STALE_MS = 750,        /* the plugin's DRIVE_STALE_MS: an older reading is not shown */
       SHIFT_HUD_GIVE_UP_MS = 10000,    /* no service answer this long: stop trying for this run */
       SHIFT_HUD_DELIVERY_MS = 100,     /* one picture's way to the glass, for the shift light's anticipation */
       SHIFT_HUD_PREFS_MS = 1000,       /* settings are read again this often */
       SHIFT_HUD_GEARS_SAVE_MS = 60000, /* learnt gear ratios are written at most this often, and at the end */
       SHIFT_HUD_RETRY_MS = 1000,       /* nothing can be shown: asked again after this, doubling each time ... */
       SHIFT_HUD_RETRY_MAX_MS = 16000,  /* ... up to this (CAPS_CHANGED or a service restart: at once) */
       SHIFT_HUD_MAX_W = 356, SHIFT_HUD_MAX_H = 96 };

/* The ShiftDeck settings file: 'G', 1, target index (0..20 = 6000..8000 RPM), metric. 0 read, -1 not. */
int shift_hud_read_prefs(const char *path, unsigned *target, int *metric);
/* The picture size for a family and a bitmap box: the size asked for (want_w x want_h, 0 x 0 = automatic) if the
 * box takes it, else 356 x 96 on the MINI digital cluster (which shows from a fixed origin whatever the box), 248 x 72
 * where the box takes it. 0, or -1 with *w = *h = 0 when no strip fits. */
int shift_hud_strip_size(const char *family, const struct chs_bitmap_info *, unsigned want_w, unsigned want_h,
                         unsigned *w, unsigned *h);

struct shift_hud {
    struct clusterhud_api api;
    chs_t *chs;
    const char *prefs;
    char gears_path[256];
    struct shift_gear gear;
    char hud_path[256];                     /* ShiftDeck.hud: the HUD settings (src/common/shift_hud_prefs.h) */
    struct shift_hud_prefs set;             /* as read; applied: */
    unsigned on_target, on_w, on_h;         /* target and size the claim and the picture were made for */
    int on_x_offset;
    uint64_t sent_ms;                       /* last picture taken, for max_fps */
    struct shift_light_cfg light_cfg;
    struct shift_light light;
    uint64_t started_ms, prefs_ms, sampled_ms, gears_saved_ms;
    int answered, rpm, kph, metric, state;
    unsigned target, display, area, w, h;
    int16_t x, y;
    char gear_now;
    char family[24];                        /* the car as clusterhud names it */
    struct shift_strip_state sent, drawn;   /* last picture the service took; the picture in pixels[] */
    int have_sent, have_drawn, shown;
    int claimed;                            /* the area is claimed (given back while waiting) */
    unsigned retry_wait;                    /* the pause before asking again; 0 after a picture was shown */
    uint64_t retry_ms;                      /* when to ask again (ST_WAIT) */
    unsigned pictures;                      /* pictures the service took, for the log */
    uint32_t pixels[SHIFT_HUD_MAX_W * SHIFT_HUD_MAX_H];
};

/* 0 when the service is installed and a session is open; -1 leaves ShiftDeck as it was.
 * library: an explicit libclusterhud.so, or 0 for the default search. */
int shift_hud_start(struct shift_hud *, const char *prefs, const char *library);
/* A new reading (rpm or kph -1 when the ECU gave none). */
void shift_hud_sample(struct shift_hud *, uint64_t now, int rpm, int kph);
/* Call every loop: events, claim, sizing, the next picture. Returns 0, or -1 when clusterhud was given up. */
int shift_hud_step(struct shift_hud *, uint64_t now);
/* Takes the picture down and closes the session. */
void shift_hud_stop(struct shift_hud *);

#endif
