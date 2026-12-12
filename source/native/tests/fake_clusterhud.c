/* A stand-in libclusterhud.so for the worker tests: answers like a service on a car with a picture surface, and
 * writes every call to $FAKE_CHS_LOG.
 *   FAKE_CHS_FAMILY=name   the car (default mini-f5x-hud: HUD SIDE takes pictures, box 250 x 116;
 *                          mini-digital: only the cluster's MAP takes pictures, 356 x 144; g30-high: no picture surface)
 *   FAKE_CHS_MODE=nosvc    the service never answers
 *   FAKE_CHS_MODE=busy     every other picture is refused with CHS_E_BUSY (the previous one still going out)
 *   FAKE_CHS_MODE=late     the first two answers to chs_caps know no display yet (the service has not found the car);
 *                          CAPS_CHANGED follows once it does, as the real service sends it
 *   FAKE_CHS_MODE=refused  the first picture gets a REFUSED event with CHS_E_BUSY, the second one with CHS_E_ARG
 *   FAKE_CHS_DUMP=dir      each picture taken is written there as raw RGB, <n>.rgb */
#define _POSIX_C_SOURCE 200809L
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "clusterhud/clusterhud.h"

struct chs { int asked, probes, pictures, calls, answered, changed, refusals; };
static struct chs session;

static void say(const char *format, ...)
{
    const char *path = getenv("FAKE_CHS_LOG");
    FILE *log = path ? fopen(path, "a") : 0;
    va_list args;
    if (!log) return;
    va_start(args, format);
    vfprintf(log, format, args);
    va_end(args);
    fclose(log);
}

static int mode(const char *name)
{
    const char *m = getenv("FAKE_CHS_MODE");
    return m && !strcmp(m, name);
}

static const char *family(void)
{
    const char *f = getenv("FAKE_CHS_FAMILY");
    return f && *f ? f : "mini-f5x-hud";
}

chs_t *chs_open(const char *app_id, uint32_t abi)
{
    say("open %s %u\n", app_id, (unsigned)abi);
    return &session;
}

void chs_close(chs_t *c) { (void)c; say("close\n"); }

int chs_poll(chs_t *c, struct chs_event *ev)
{
    if (mode("nosvc")) return CHS_E_NOSVC;
    if (mode("late") && c->answered >= 2 && !c->changed) {
        c->changed = 1;
        say("event caps_changed\n");
        if (ev) { memset(ev, 0, sizeof *ev); ev->type = CHS_EV_CAPS_CHANGED; }
        return 1;
    }
    if (mode("refused") && c->refusals < c->pictures && c->refusals < 2) {
        int busy = c->refusals++ == 0;
        say("event refused %s\n", busy ? "busy" : "arg");
        if (ev) {
            memset(ev, 0, sizeof *ev);
            ev->type = CHS_EV_REFUSED;
            ev->display = CHS_DISPLAY_HUD;
            ev->area = CHS_AREA_SIDE;
            ev->detail = (uint8_t)(busy ? -CHS_E_BUSY : -CHS_E_ARG);
            snprintf(ev->app, sizeof ev->app, "bitmap");
        }
        return 1;
    }
    return 0;
}

int chs_caps(chs_t *c, struct chs_caps *out)
{
    if (mode("nosvc")) return CHS_E_NOSVC;
    if (!c->asked++) return CHS_E_PENDING;   /* the first question waits for the service, as the library's does */
    memset(out, 0, sizeof *out);
    out->size = sizeof *out;
    snprintf(out->family, sizeof out->family, "%s", family());
    if (mode("late") && c->answered++ < 2) {   /* the service is up but has not detected the car yet */
        snprintf(out->family, sizeof out->family, "%s", "");
        say("caps none\n");
        return CHS_OK;
    }
    if (!strcmp(family(), "mini-digital")) {
        out->display[CHS_DISPLAY_CLUSTER].installed = 1;
        out->display[CHS_DISPLAY_CLUSTER].area[CHS_AREA_MAP].installed = CHS_KIND_BITMAP | CHS_KIND_VIDEO;
    } else if (!strcmp(family(), "mini-f5x-hud")) {
        out->display[CHS_DISPLAY_HUD].installed = 1;
        out->display[CHS_DISPLAY_HUD].area[CHS_AREA_SIDE].installed = CHS_KIND_DRAWING | CHS_KIND_BITMAP;
        out->display[CHS_DISPLAY_HUD].area[CHS_AREA_MAP].installed = CHS_KIND_BITMAP | CHS_KIND_VIDEO;
    } else {
        out->display[CHS_DISPLAY_HUD].installed = 1;
        out->display[CHS_DISPLAY_HUD].area[CHS_AREA_GUIDANCE].installed = CHS_KIND_GUIDANCE;
    }
    return CHS_OK;
}

int chs_claim(chs_t *c, uint8_t display, uint8_t area, uint8_t kinds, uint32_t flags)
{
    (void)c; (void)flags;
    say("claim %d %d %d\n", display, area, kinds);
    return CHS_OK;
}

int chs_bitmap_probe(chs_t *c, uint8_t display, uint8_t area, struct chs_bitmap_info *out)
{
    (void)display; (void)area;
    if (!c->probes++) return CHS_E_PENDING;
    memset(out, 0, sizeof *out);
    out->supported = 1;
    out->source = CHS_SRC_PROFILE;
    out->native_format = CHS_PIX_ARGB1555;
    if (!strcmp(family(), "mini-digital")) { out->nominal.w = 356; out->nominal.h = 144; }
    else { out->nominal.w = 250; out->nominal.h = 116; out->x_min = -158; out->x_max = 2; out->y_max = 44; }
    return CHS_OK;
}

int chs_bitmap(chs_t *c, uint8_t display, uint8_t area, const struct chs_bitmap *b)
{
    uint32_t sum = 0;
    unsigned i, n;
    if (!b->pixels) { say("bitmap %d %d remove\n", display, area); return CHS_OK; }
    if (mode("busy") && (c->calls++ & 1)) { say("bitmap busy\n"); return CHS_E_BUSY; }
    n = (unsigned)b->w * b->h;
    for (i = 0; i < n; ++i) sum = sum * 31u + ((const uint32_t *)b->pixels)[i];
    say("bitmap %d %d %dx%d at %d,%d sum %08x\n", display, area, b->w, b->h, b->x, b->y, (unsigned)sum);
    if (getenv("FAKE_CHS_DUMP")) {
        char path[512];
        FILE *f;
        snprintf(path, sizeof path, "%s/%d.rgb", getenv("FAKE_CHS_DUMP"), c->pictures);
        f = fopen(path, "wb");
        for (i = 0; f && i < n; ++i) {
            uint32_t v = ((const uint32_t *)b->pixels)[i];
            fputc((int)(v >> 16 & 255), f); fputc((int)(v >> 8 & 255), f); fputc((int)(v & 255), f);
        }
        if (f) fclose(f);
    }
    ++c->pictures;
    return CHS_OK;
}

int chs_release(chs_t *c, uint8_t display, uint8_t area)
{
    (void)c;
    say("release %d %d\n", display, area);
    return CHS_OK;
}

int chs_last_limit(chs_t *c, struct chs_limit *out) { (void)c; memset(out, 0, sizeof *out); return CHS_OK; }
