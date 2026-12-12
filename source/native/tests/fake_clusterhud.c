/* A stand-in libclusterhud.so for the worker tests: answers like a service on a MOST car whose SIDE area
 * has two text lines, and writes every call to $FAKE_CHS_LOG.
 *   FAKE_CHS_MODE=nosvc   the service never answers (area questions stay CHS_E_NOSVC)
 *   FAKE_CHS_MODE=hud     only the HUD takes the claim; the cluster answers CHS_E_UNSUPPORTED
 *   FAKE_CHS_SIZE=WxH     the SIDE area also takes polygons in a W x H box (default 0x0: text lines only) */
#define _POSIX_C_SOURCE 200809L
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "clusterhud/clusterhud.h"

struct chs { int asked; };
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

chs_t *chs_open(const char *app_id, uint32_t abi)
{
    say("open %s %u\n", app_id, (unsigned)abi);
    return &session;
}

void chs_close(chs_t *c) { (void)c; say("close\n"); }

int chs_poll(chs_t *c, struct chs_event *ev) { (void)c; (void)ev; return mode("nosvc") ? CHS_E_NOSVC : 0; }

int chs_claim(chs_t *c, uint8_t display, uint8_t area, uint8_t kinds, uint32_t flags)
{
    (void)c; (void)flags;
    say("claim %d %d %d\n", display, area, kinds);
    return mode("hud") && display == CHS_DISPLAY_CLUSTER ? CHS_E_UNSUPPORTED : CHS_OK;
}

int chs_area_info(chs_t *c, uint8_t display, uint8_t area, struct chs_area_info *out)
{
    unsigned w = 0, h = 0;
    const char *size = getenv("FAKE_CHS_SIZE");
    (void)display;
    if (mode("nosvc")) return CHS_E_NOSVC;
    if (!c->asked++) return CHS_E_PENDING;   /* the first question waits for the service, as the library's does */
    if (area != CHS_AREA_SIDE) return CHS_E_UNSUPPORTED;
    if (size && sscanf(size, "%ux%u", &w, &h) != 2) w = h = 0;
    memset(out, 0, sizeof *out);
    out->installed = out->allowed = out->available = CHS_KIND_DRAWING;
    out->source = CHS_SRC_PROFILE;
    out->width = (uint16_t)w;
    out->height = (uint16_t)h;
    out->text_slots = 2;
    out->text_chars = 32;
    out->text_roles = (1u << CHS_TEXT_LINE1) | (1u << CHS_TEXT_LINE2);
    out->refresh_ms = 100;
    if (w && h) {
        out->poly_flags = CHS_POLY_FILLED | CHS_POLY_OUTLINE;
        out->poly_points = 40;
        out->poly_count = 16;
    }
    return CHS_OK;
}

int chs_draw(chs_t *c, uint8_t display, uint8_t area, const struct chs_drawing *d)
{
    char text[256] = "";
    unsigned i;
    (void)c;
    if (!d) { say("draw %d %d remove\n", display, area); return CHS_OK; }
    for (i = 0; i < d->n_text; ++i) {
        size_t n = strlen(text);
        snprintf(text + n, sizeof text - n, "%s[%u:%s]", i ? " " : "", d->text[i].role, d->text[i].text);
    }
    say("draw %d %d urgent=%d polys=%d %s\n", display, area, d->urgent, d->n_poly, text);
    return CHS_OK;
}

int chs_last_limit(chs_t *c, struct chs_limit *out) { (void)c; memset(out, 0, sizeof *out); return CHS_OK; }
