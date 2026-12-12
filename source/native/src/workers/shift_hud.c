#define _POSIX_C_SOURCE 200809L
#include "shift_hud.h"
#include <stdio.h>
#include <string.h>

/* ST_WAIT: nothing can be shown now (no display takes the picture yet, a refusal, no room): asked again after a pause that
 * grows up to SHIFT_HUD_RETRY_MAX_MS, at once on CAPS_CHANGED or after a service restart. Only the user's settings switch the
 * HUD off; ST_OFF is the end of the run (no service at all). */
enum { ST_CAPS, ST_CLAIM, ST_PROBE, ST_READY, ST_WAIT, ST_OFF };

static const char kAppDir[] = "/var/opt/hmi/data/ID5/Plugins/ShiftDeck";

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

int shift_hud_strip_size(const char *family, const struct chs_bitmap_info *bi, unsigned want_w, unsigned want_h,
                         unsigned *w, unsigned *h)
{
    const int digital = !strcmp(family, "mini-digital");
    *w = *h = 0;
    if (!bi->supported) return -1;
    if (want_w && shift_strip_supported(want_w, want_h) &&
        (digital || (want_w <= bi->nominal.w && want_h <= bi->nominal.h))) {
        *w = want_w; *h = want_h; return 0;
    }
    /* The MINI digital cluster ignores x / y and shows up to about 356 x 144 from a fixed origin. */
    if (digital) { *w = 356; *h = 96; return 0; }
    if (bi->nominal.w >= 248 && bi->nominal.h >= 72) { *w = 248; *h = 72; return 0; }
    return -1;
}

static int same(const struct shift_strip_state *a, const struct shift_strip_state *b)
{
    return a->gear == b->gear && a->rpm == b->rpm && a->shift == b->shift && a->start == b->start &&
           a->tone == b->tone && a->bar == b->bar && a->top_gear == b->top_gear && a->amber_pct == b->amber_pct &&
           a->red_pct == b->red_pct && a->hide_gear == b->hide_gear && a->hide_rpm == b->hide_rpm &&
           a->plain_digits == b->plain_digits && a->full_rpm == b->full_rpm;
}

int shift_hud_start(struct shift_hud *h, const char *prefs, const char *library)
{
    const char *slash = prefs ? strrchr(prefs, '/') : 0;
    memset(h, 0, sizeof *h);
    h->rpm = h->kph = -1;
    h->target = 6500u;    /* the plugin's default until the file says otherwise */
    h->prefs = prefs;
    h->gear_now = '-';
    shift_hud_prefs_defaults(&h->set);
    shift_light_config(&h->light_cfg, &h->set, h->target);
    shift_light_init(&h->light);
    shift_gear_init(&h->gear);
    /* Learnt gear ratios live next to the ShiftDeck settings, outside the plugin folder. */
    if (slash && snprintf(h->gears_path, sizeof h->gears_path, "%.*s/ShiftDeck.gears", (int)(slash - prefs), prefs) <
                     (int)sizeof h->gears_path)
    {
        (void)shift_gear_load(&h->gear, h->gears_path);
        snprintf(h->hud_path, sizeof h->hud_path, "%.*s/" SHIFT_HUD_PREFS_NAME, (int)(slash - prefs), prefs);
    } else h->gears_path[0] = 0;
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
    h->gear_now = shift_gear_update(&h->gear, rpm, kph);
    shift_light_sample(&h->light, now, rpm);
}

static void take_down(struct shift_hud *h);

/* Nothing can be shown for now: the picture down, the area given back, everything asked again later. */
static void wait_retry(struct shift_hud *h, uint64_t now, const char *why, int code)
{
    if (h->state == ST_WAIT || h->state == ST_OFF) return;
    take_down(h);
    if (h->claimed) h->api.release(h->chs, (uint8_t)h->display, (uint8_t)h->area);
    h->claimed = 0;
    h->state = ST_WAIT;
    h->retry_wait = h->retry_wait ? h->retry_wait * 2u : SHIFT_HUD_RETRY_MS;
    if (h->retry_wait > SHIFT_HUD_RETRY_MAX_MS) h->retry_wait = SHIFT_HUD_RETRY_MAX_MS;
    h->retry_ms = now + h->retry_wait;
    if (code == CHS_E_TOO_BIG || code == CHS_E_UNSUPPORTED) {
        struct chs_limit limit;
        memset(&limit, 0, sizeof limit);
        h->api.last_limit(h->chs, &limit);
        fprintf(stderr, "clusterhud: waiting (%s %d, limit %u %d/%d), again in %u ms\n", why, code, limit.what,
                (int)limit.asked, (int)limit.limit, h->retry_wait);
    } else fprintf(stderr, "clusterhud: waiting (%s %d), again in %u ms\n", why, code, h->retry_wait);
}

static void events(struct shift_hud *h, uint64_t now)
{
    struct chs_event ev;
    unsigned n;
    for (n = 0; n < 16; ++n) {
        int rc = h->api.poll(h->chs, &ev);
        if (rc <= 0) break;
        h->answered = 1;
        if (ev.type == CHS_EV_REFUSED && (h->state == ST_PROBE || h->state == ST_READY) && ev.display == h->display &&
            ev.area == h->area && (!strcmp(ev.app, "claim") || !strcmp(ev.app, "bitmap"))) {
            if (ev.detail == (uint8_t)-CHS_E_BUSY) h->have_sent = 0;   /* not taken after all: the newest state again */
            else wait_retry(h, now, ev.app, -(int)ev.detail);
        } else if (ev.type == CHS_EV_CAPS_CHANGED || ev.type == CHS_EV_RESTARTED) {
            if (h->state == ST_WAIT) {
                h->state = ST_CAPS;            /* the family or its displays may be known now */
                fprintf(stderr, "clusterhud: %s, asking again\n",
                        ev.type == CHS_EV_RESTARTED ? "service restarted" : "capabilities changed");
            } else if (h->state == ST_READY || h->state == ST_PROBE) h->state = ST_PROBE;   /* size again */
        }
    }
}

/* Where the picture goes. auto: the HUD's SIDE area if it takes pictures, else its MAP; on the MINI digital cluster
 * (no MOST HUD) the cluster's MAP. hud / cluster: only that display. */
static int choose(struct shift_hud *h, const struct chs_caps *caps, unsigned target)
{
    const struct chs_display_caps *hud = &caps->display[CHS_DISPLAY_HUD], *ic = &caps->display[CHS_DISPLAY_CLUSTER];
    if (target != SHIFT_HUD_TARGET_CLUSTER) {
        if (hud->installed && (hud->area[CHS_AREA_SIDE].installed & CHS_KIND_BITMAP)) {
            h->display = CHS_DISPLAY_HUD; h->area = CHS_AREA_SIDE; return 0;
        }
        if (hud->installed && (hud->area[CHS_AREA_MAP].installed & CHS_KIND_BITMAP)) {
            h->display = CHS_DISPLAY_HUD; h->area = CHS_AREA_MAP; return 0;
        }
    }
    if (target == SHIFT_HUD_TARGET_HUD) return -1;
    if ((target == SHIFT_HUD_TARGET_CLUSTER || !strcmp(caps->family, "mini-digital")) && ic->installed &&
        (ic->area[CHS_AREA_MAP].installed & CHS_KIND_BITMAP)) {
        h->display = CHS_DISPLAY_CLUSTER; h->area = CHS_AREA_MAP; return 0;
    }
    return -1;
}

/* Takes the picture down (pixels NULL). */
static void take_down(struct shift_hud *h)
{
    struct chs_bitmap b;
    int rc;
    if (!h->shown) return;
    memset(&b, 0, sizeof b);
    b.x = h->x; b.y = h->y; b.w = (uint16_t)h->w; b.h = (uint16_t)h->h;
    b.format = CHS_PIX_ARGB8888;
    rc = h->api.bitmap(h->chs, (uint8_t)h->display, (uint8_t)h->area, &b);
    if (rc == CHS_OK || rc == CHS_E_PENDING) { h->shown = 0; h->have_sent = 0; }
}

static void picture(struct shift_hud *h, uint64_t now)
{
    struct shift_strip_state want;
    struct chs_bitmap b;
    int rc, fresh;
    unsigned cfg_top = 0;

    fresh = h->sampled_ms && now >= h->sampled_ms && now - h->sampled_ms < SHIFT_HUD_STALE_MS;
    memset(&b, 0, sizeof b);
    b.x = h->x; b.y = h->y; b.w = (uint16_t)h->w; b.h = (uint16_t)h->h;
    b.format = CHS_PIX_ARGB8888;
    if (!fresh || !h->set.hud) {
        /* A frozen reading shows nothing rather than a wrong number; HUD output switched off shows nothing. */
        take_down(h);
        return;
    }
    if (h->set.max_fps && h->have_sent && now - h->sent_ms < 1000u / h->set.max_fps) return;
    memset(&want, 0, sizeof want);
    want.gear = h->gear_now;
    /* 100 RPM steps: the picture changes only when the figure or the bar must. */
    want.rpm = h->rpm < 0 ? -1 : h->rpm / 100 * 100;
    if (!h->light_cfg.top_gear && h->gear.n >= 6) {
        /* the highest learnt gear is the top gear once six are known (no car here has fewer) */
        unsigned i, confirmed = 0;
        for (i = 0; i < h->gear.n; ++i) confirmed += h->gear.hits[i] >= SHIFT_GEAR_CONFIRM;
        cfg_top = confirmed >= 6 ? confirmed : 0;
    }
    {
        struct shift_light_cfg cfg = h->light_cfg;
        if (!cfg.top_gear) cfg.top_gear = cfg_top;
        /* the reading is this old now and the picture takes about SHIFT_HUD_DELIVERY_MS more to show */
        shift_light_decide(&h->light, &cfg, want.gear, (unsigned)(now - h->sampled_ms) + SHIFT_HUD_DELIVERY_MS, now,
                           &want);
    }
    want.hide_gear = !h->set.show_gear;
    want.hide_rpm = !h->set.show_rpm;
    want.plain_digits = !h->set.tone_digits;
    want.full_rpm = h->set.rpm_full != 0;
    if (h->have_sent && same(&want, &h->sent)) return;   /* never the same picture twice */
    if (!h->have_drawn || !same(&want, &h->drawn)) {
        if (shift_strip_render(h->pixels, h->w, h->h, &want) != 0) { wait_retry(h, now, "render", 0); return; }
        h->drawn = want;
        h->have_drawn = 1;
    }
    b.pixels = h->pixels;
    rc = h->api.bitmap(h->chs, (uint8_t)h->display, (uint8_t)h->area, &b);
    if (rc == CHS_OK || rc == CHS_E_PENDING) {
        /* Taken: the next state goes out as soon as the service has read this one (CHS_E_BUSY until then). */
        h->sent = want;
        h->sent_ms = now;
        h->have_sent = 1;
        h->shown = 1;
        h->retry_wait = 0;   /* shown: the next wait starts short again */
        ++h->pictures;
    } else if (rc == CHS_E_NO_CLAIM) h->state = ST_CLAIM;
    else if (rc != CHS_E_BUSY && rc != CHS_E_NOSVC) wait_retry(h, now, "bitmap", rc);
}

int shift_hud_step(struct shift_hud *h, uint64_t now)
{
    int rc;
    if (!h->chs) return -1;
    if (!h->started_ms) h->started_ms = h->gears_saved_ms = now ? now : 1;
    if (h->prefs && (!h->prefs_ms || now - h->prefs_ms >= SHIFT_HUD_PREFS_MS)) {
        h->prefs_ms = now;
        (void)shift_hud_read_prefs(h->prefs, &h->target, &h->metric);
        if (h->hud_path[0]) (void)shift_hud_prefs_read(&h->set, h->hud_path);
        shift_light_config(&h->light_cfg, &h->set, h->target);
        if (h->state == ST_WAIT && (h->set.target != h->on_target || h->set.size_w != h->on_w ||
                                    h->set.size_h != h->on_h)) {
            h->state = ST_CAPS;   /* the user changed what to show: try at once */
        } else if (h->state == ST_READY || h->state == ST_PROBE) {
            if (h->set.target != h->on_target) {
                /* another display: the picture down, the area given back, chosen again */
                take_down(h);
                if (h->claimed) h->api.release(h->chs, (uint8_t)h->display, (uint8_t)h->area);
                h->claimed = 0;
                h->state = ST_CAPS;
            } else if (h->set.size_w != h->on_w || h->set.size_h != h->on_h || h->set.x_offset != h->on_x_offset) {
                take_down(h);
                h->state = ST_PROBE;   /* sized and placed again */
            }
        }
    }
    /* learnt ratios are written to the flash once a minute at most, and at the end */
    if (h->gear.changed && h->gears_path[0] && now - h->gears_saved_ms >= SHIFT_HUD_GEARS_SAVE_MS) {
        h->gears_saved_ms = now;
        (void)shift_gear_save(&h->gear, h->gears_path);
    }
    events(h, now);
    if (h->state == ST_WAIT && now >= h->retry_ms) h->state = ST_CAPS;
    if (h->state == ST_CAPS) {
        static struct chs_caps caps;
        rc = h->api.caps(h->chs, &caps);
        if (rc == CHS_OK) {
            h->answered = 1;
            h->on_target = h->set.target;
            /* the first answer may come before the service knows the car: wait, CAPS_CHANGED follows */
            if (choose(h, &caps, h->set.target) != 0) wait_retry(h, now, "no display takes the picture", 0);
            else {
                h->state = ST_CLAIM;
                snprintf(h->family, sizeof h->family, "%s", caps.family);
            }
        }
    }
    if (h->state == ST_CLAIM) {
        rc = h->api.claim(h->chs, (uint8_t)h->display, (uint8_t)h->area, CHS_KIND_BITMAP, 0);
        if (rc == CHS_OK) { h->state = ST_PROBE; h->claimed = 1; }
        else if (rc != CHS_E_PENDING && rc != CHS_E_NOSVC) wait_retry(h, now, "claim", rc);
    }
    if (h->state == ST_PROBE) {
        struct chs_bitmap_info bi;
        rc = h->api.bitmap_probe(h->chs, (uint8_t)h->display, (uint8_t)h->area, &bi);
        if (rc == CHS_OK) {
            unsigned w, hh;
            h->on_w = h->set.size_w; h->on_h = h->set.size_h; h->on_x_offset = h->set.x_offset;
            if (shift_hud_strip_size(h->family, &bi, h->set.size_w, h->set.size_h, &w, &hh) != 0 || w > SHIFT_HUD_MAX_W ||
                hh > SHIFT_HUD_MAX_H) {
                wait_retry(h, now, "no room for the picture", 0);
            } else {
                int x = bi.nominal.x + ((int)bi.nominal.w - (int)w) / 2 + h->set.x_offset,
                    y = bi.nominal.y + ((int)bi.nominal.h - (int)hh) / 2;
                if (x < bi.x_min) x = bi.x_min;
                if (x > bi.x_max) x = bi.x_max;
                if (y < bi.y_min) y = bi.y_min;
                if (y > bi.y_max) y = bi.y_max;
                if (w != h->w || hh != h->h || x != h->x || y != h->y) h->have_sent = h->have_drawn = 0;
                h->w = w; h->h = hh; h->x = (int16_t)x; h->y = (int16_t)y;
                h->state = ST_READY;
                fprintf(stderr, "clusterhud: %s, picture %ux%u at %d,%d on display %u area %u\n", h->family, w, hh, x, y,
                        h->display, h->area);
            }
        } else if (rc != CHS_E_PENDING && rc != CHS_E_NOSVC) wait_retry(h, now, "probe", rc);
    }
    if (h->state == ST_READY) picture(h, now);
    if (h->state == ST_OFF || (!h->answered && now - h->started_ms >= SHIFT_HUD_GIVE_UP_MS)) {
        if (h->state != ST_OFF) fprintf(stderr, "clusterhud: no answer from the service\n");
        fprintf(stderr, "clusterhud: ShiftDeck stays on the iDrive screen\n");
        shift_hud_stop(h);
        return -1;
    }
    return 0;
}

void shift_hud_stop(struct shift_hud *h)
{
    if (h->gears_path[0] && h->gear.changed) (void)shift_gear_save(&h->gear, h->gears_path);
    if (!h->chs) return;
    take_down(h);
    fprintf(stderr, "clusterhud: %u pictures\n", h->pictures);
    h->api.close(h->chs);
    h->chs = 0;
}
