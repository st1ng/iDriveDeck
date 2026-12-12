#define _POSIX_C_SOURCE 200809L
#include "shift_hud.h"
#include <stdio.h>
#include <string.h>

/* Display states. */
enum { SHD_CLAIM, SHD_INFO, SHD_READY, SHD_IDLE, SHD_OFF };

static const char kAppDir[] = "/var/opt/hmi/data/ID5/Plugins/ShiftDeck";

/* ---- the drawing ---------------------------------------------------------------------------- */

static int speed_of(const struct shift_hud_view *v)
{
    return v->metric ? v->kph : (v->kph * 621371 + 500000) / 1000000;
}

/* Writes the longest form that fits in chars (0: no limit known). A number is never cut: a line too short
 * for even the brief form stays blank. */
static void put_text(struct chs_drawing *d, uint8_t role, unsigned chars, const char *full, const char *brief)
{
    struct chs_draw_text *t = &d->text[d->n_text++];
    const char *s = !chars || strlen(full) <= chars ? full : strlen(brief) <= chars ? brief : "";
    t->role = role;
    snprintf(t->text, sizeof t->text, "%s", s);
}

static void put_rect(struct chs_drawing *d, int x0, int y0, int x1, int y1, uint8_t tone, uint8_t flags)
{
    struct chs_draw_poly *p = &d->poly[d->n_poly++];
    struct chs_pt *pt = &d->pt[d->n_pt];
    p->first = d->n_pt;
    p->n = 4;
    p->tone = tone;
    p->flags = flags;
    pt[0].x = (int16_t)x0; pt[0].y = (int16_t)y0;
    pt[1].x = (int16_t)x1; pt[1].y = (int16_t)y0;
    pt[2].x = (int16_t)x1; pt[2].y = (int16_t)y1;
    pt[3].x = (int16_t)x0; pt[3].y = (int16_t)y1;
    d->n_pt = (uint16_t)(d->n_pt + 4);
}

int shift_hud_compose(const struct shift_hud_view *v, const struct chs_area_info *info, struct chs_drawing *d)
{
    static const uint8_t lines[] = {CHS_TEXT_LINE1, CHS_TEXT_LINE2, CHS_TEXT_LINE3};
    const int shift = v->rpm >= 0 && v->target && (unsigned)v->rpm >= v->target;
    const unsigned chars = info->text_chars;
    char full[48], brief[48];
    unsigned i, line = 0;
    int polygons = info->width >= 8 && info->height >= 4 && info->poly_count >= 1 &&
                   info->poly_points >= 4 && (info->poly_flags & CHS_POLY_FILLED);

    memset(d, 0, sizeof *d);
    d->bar = CHS_DRAW_NO_BAR;
    d->urgent = shift ? CHS_URGENT_HIGH : CHS_URGENT_NORMAL;
    for (i = 0; i < sizeof lines && line < 2; ++i) {
        if (!(info->text_roles & (1u << lines[i]))) continue;
        if (line == 0) {
            /* 100 RPM steps: the cluster and HUD redraw far slower than the iDrive screen. */
            const int shown = v->rpm < 0 ? -1 : (v->rpm + 50) / 100 * 100;
            if (shown < 0) snprintf(full, sizeof full, "-- RPM");
            else if (shift) snprintf(full, sizeof full, "SHIFT %d", shown);
            else snprintf(full, sizeof full, "%d RPM", shown);
            if (shift) snprintf(brief, sizeof brief, "SHIFT");
            else if (shown < 0) snprintf(brief, sizeof brief, "--");
            else snprintf(brief, sizeof brief, "%d", shown);
        } else {
            const char *unit = v->metric ? "km/h" : "mph";
            if (v->kph < 0) { snprintf(full, sizeof full, "-- %s", unit); snprintf(brief, sizeof brief, "--"); }
            else {
                snprintf(full, sizeof full, "%d %s", speed_of(v), unit);
                snprintf(brief, sizeof brief, "%d", speed_of(v));
            }
        }
        put_text(d, lines[i], chars, full, brief);
        ++line;
    }
    if (polygons && v->rpm > 0 && v->target) {
        /* RPM bar along the bottom quarter, full and in the effect tone at the target. */
        const int right = (int)info->width - 1, bottom = (int)info->height - 1;
        const int top = bottom - ((int)info->height / 4 > 1 ? (int)info->height / 4 : 1);
        const unsigned rpm = (unsigned)v->rpm > v->target ? v->target : (unsigned)v->rpm;
        const int x1 = (int)((unsigned)right * rpm / v->target);
        if (info->poly_count >= 2 && (info->poly_flags & CHS_POLY_OUTLINE))
            put_rect(d, 0, top, right, bottom, CHS_TONE_CONTEXT, 0);
        if (x1 > 0) put_rect(d, 0, top, x1, bottom, shift ? CHS_TONE_EFFECT : CHS_TONE_ROUTE, CHS_DRAW_FILLED);
    }
    return d->n_text || d->n_poly ? 0 : -1;
}

int shift_hud_read_prefs(const char *path, unsigned *target, int *metric)
{
    unsigned char data[4];
    FILE *file = fopen(path, "rb");
    int valid;
    if (!file) return -1;
    valid = fread(data, 1, sizeof data, file) == sizeof data && fgetc(file) == EOF && !ferror(file) &&
            data[0] == 'G' && data[1] == 1 && data[2] <= 20 && data[3] <= 1;
    fclose(file);
    if (!valid) return -1;
    *target = 6000u + 100u * data[2];   /* the plugin's kShiftTargets */
    *metric = data[3];
    return 0;
}

/* ---- the session ---------------------------------------------------------------------------- */

static void load_prefs(struct shift_hud *h, uint64_t now)
{
    h->prefs_ms = now;
    if (h->prefs) (void)shift_hud_read_prefs(h->prefs, &h->target, &h->metric);
}

int shift_hud_start(struct shift_hud *h, const char *prefs, const char *library)
{
    memset(h, 0, sizeof *h);
    h->rpm = h->kph = -1;
    h->target = 6500u;    /* the plugin's default until the file says otherwise */
    h->prefs = prefs;
    if (!clusterhud_installed()) return -1;
    if (clusterhud_bind(&h->api, library, kAppDir) != 0) return -1;
    h->chs = h->api.open("shiftdeck", CHS_ABI);
    if (!h->chs) return -1;
    fprintf(stderr, "clusterhud: session open\n");
    return 0;
}

void shift_hud_sample(struct shift_hud *h, uint64_t now, int rpm, int kph)
{
    h->sampled_ms = now;
    h->rpm = rpm;
    h->kph = kph;
}

static void turn_off(struct shift_hud *h, unsigned display, const char *why, int code)
{
    struct shift_hud_display *d = &h->display[display];
    if (d->state == SHD_OFF) return;
    d->state = SHD_OFF;
    if (code == CHS_E_TOO_BIG || code == CHS_E_UNSUPPORTED) {
        struct chs_limit limit;
        memset(&limit, 0, sizeof limit);
        h->api.last_limit(h->chs, &limit);
        fprintf(stderr, "clusterhud: display %u off (%s %d, limit %u %d/%d)\n", display, why, code,
                limit.what, (int)limit.asked, (int)limit.limit);
    } else fprintf(stderr, "clusterhud: display %u off (%s %d)\n", display, why, code);
}

static void events(struct shift_hud *h)
{
    struct chs_event ev;
    unsigned i, n;
    for (n = 0; n < 16; ++n) {
        int rc = h->api.poll(h->chs, &ev);
        if (rc <= 0) break;
        h->answered = 1;
        if (ev.type == CHS_EV_REFUSED && ev.display < CHS_DISPLAYS && ev.area == CHS_AREA_SIDE &&
            (!strcmp(ev.app, "claim") || !strcmp(ev.app, "draw")))
            turn_off(h, ev.display, ev.app, -(int)ev.detail);
        else if (ev.type == CHS_EV_CAPS_CHANGED)
            for (i = 0; i < CHS_DISPLAYS; ++i)
                if (h->display[i].state == SHD_READY || h->display[i].state == SHD_IDLE)
                    h->display[i].state = SHD_INFO;
    }
}

static void step_display(struct shift_hud *h, unsigned i, uint64_t now)
{
    struct shift_hud_display *d = &h->display[i];
    struct shift_hud_view view;
    int rc, fresh, shift;
    uint64_t refresh;

    if (d->state == SHD_CLAIM) {
        rc = h->api.claim(h->chs, (uint8_t)i, CHS_AREA_SIDE, CHS_KIND_DRAWING, 0);
        /* Before the service's first answer a claim is accepted; only an answer counts as one. */
        if (rc == CHS_E_PENDING || rc == CHS_E_NOSVC) return;
        if (rc != CHS_OK) { turn_off(h, i, "claim", rc); return; }
        d->state = SHD_INFO;
    }
    if (d->state == SHD_INFO) {
        rc = h->api.area_info(h->chs, (uint8_t)i, CHS_AREA_SIDE, &d->info);
        if (rc == CHS_E_PENDING || rc == CHS_E_NOSVC) return;
        h->answered = 1;
        if (rc != CHS_OK) { turn_off(h, i, "area", rc); return; }
        /* Not drawable now (coding, a setting): keep the claim and look again when the caps change. */
        d->state = d->info.installed & d->info.allowed & CHS_KIND_DRAWING ? SHD_READY : SHD_IDLE;
        d->sent_ms = 0;
    }
    if (d->state != SHD_READY) return;

    fresh = h->sampled_ms && now >= h->sampled_ms && now - h->sampled_ms < SHIFT_HUD_STALE_MS;
    if (!fresh) {
        /* A frozen reading shows nothing rather than a wrong number. */
        if (d->drawn) {
            rc = h->api.draw(h->chs, (uint8_t)i, CHS_AREA_SIDE, 0);
            if (rc == CHS_OK || rc == CHS_E_PENDING) d->drawn = 0;
        }
        return;
    }
    view.rpm = h->rpm;
    view.kph = h->kph;
    view.target = h->target;
    view.metric = h->metric;
    if (shift_hud_compose(&view, &d->info, &h->next) != 0) { turn_off(h, i, "nothing to show", 0); return; }
    shift = h->next.urgent == CHS_URGENT_HIGH;
    if (d->drawn && !memcmp(&h->next, &d->last, sizeof h->next)) return;
    refresh = d->info.refresh_ms > SHIFT_HUD_MIN_REFRESH_MS ? d->info.refresh_ms : SHIFT_HUD_MIN_REFRESH_MS;
    /* Reaching or leaving the target goes out at once; other changes at the rate the unit can draw. */
    if (d->drawn && shift == d->shift && now - d->sent_ms < refresh) return;
    rc = h->api.draw(h->chs, (uint8_t)i, CHS_AREA_SIDE, &h->next);
    if (rc == CHS_OK || rc == CHS_E_PENDING) {
        memcpy(&d->last, &h->next, sizeof d->last);
        d->drawn = 1;
        d->shift = shift;
        d->sent_ms = now;
    } else if (rc == CHS_E_NO_CLAIM) d->state = SHD_CLAIM;
    else if (rc != CHS_E_BUSY && rc != CHS_E_NOSVC) turn_off(h, i, "draw", rc);
}

int shift_hud_step(struct shift_hud *h, uint64_t now)
{
    unsigned i, live = 0;
    if (!h->chs) return -1;
    if (!h->started_ms) h->started_ms = now ? now : 1;
    if (!h->prefs_ms || now - h->prefs_ms >= SHIFT_HUD_PREFS_MS) load_prefs(h, now);
    events(h);
    for (i = 0; i < CHS_DISPLAYS; ++i) {
        step_display(h, i, now);
        if (h->display[i].state != SHD_OFF) ++live;
    }
    if (!live || (!h->answered && now - h->started_ms >= SHIFT_HUD_GIVE_UP_MS)) {
        fprintf(stderr, "clusterhud: %s, ShiftDeck stays on the iDrive screen\n",
                live ? "no answer from the service" : "no display takes the drawing");
        shift_hud_stop(h);
        return -1;
    }
    return 0;
}

void shift_hud_stop(struct shift_hud *h)
{
    unsigned i;
    if (!h->chs) return;
    for (i = 0; i < CHS_DISPLAYS; ++i)
        if (h->display[i].drawn) (void)h->api.draw(h->chs, (uint8_t)i, CHS_AREA_SIDE, 0);
    h->api.close(h->chs);   /* releases both claims */
    h->chs = 0;
}
