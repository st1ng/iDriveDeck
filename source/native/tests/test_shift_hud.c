/* ShiftDeck's cluster/HUD drawing (shift_hud_compose) and settings reader, without a service. */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "shift_hud.h"

static struct chs_drawing d;

static struct chs_area_info text_area(unsigned roles, unsigned chars)
{
    struct chs_area_info info;
    memset(&info, 0, sizeof info);
    info.installed = info.allowed = info.available = CHS_KIND_DRAWING;
    info.text_roles = (uint8_t)roles;
    info.text_chars = (uint8_t)chars;
    return info;
}

static const char *line(uint8_t role)
{
    unsigned i;
    for (i = 0; i < d.n_text; ++i)
        if (d.text[i].role == role) return d.text[i].text;
    return 0;
}

static void test_text_lines(void)
{
    const unsigned both = (1u << CHS_TEXT_LINE1) | (1u << CHS_TEXT_LINE2);
    struct chs_area_info info = text_area(both, 32);
    struct shift_hud_view v = {6249, 100, 6500, 1};
    assert(shift_hud_compose(&v, &info, &d) == 0);
    assert(d.n_poly == 0 && d.n_text == 2 && d.bar == CHS_DRAW_NO_BAR && d.urgent == CHS_URGENT_NORMAL);
    assert(!strcmp(line(CHS_TEXT_LINE1), "6200 RPM"));
    assert(!strcmp(line(CHS_TEXT_LINE2), "100 km/h"));

    v.rpm = 6500; v.metric = 0;          /* at the target: SHIFT, urgent; 100 km/h is 62 mph */
    assert(shift_hud_compose(&v, &info, &d) == 0);
    assert(!strcmp(line(CHS_TEXT_LINE1), "SHIFT 6500"));
    assert(!strcmp(line(CHS_TEXT_LINE2), "62 mph"));
    assert(d.urgent == CHS_URGENT_HIGH);

    v.rpm = -1; v.kph = -1;              /* the ECU gave nothing */
    assert(shift_hud_compose(&v, &info, &d) == 0);
    assert(!strcmp(line(CHS_TEXT_LINE1), "-- RPM"));
    assert(!strcmp(line(CHS_TEXT_LINE2), "-- mph"));
    assert(d.urgent == CHS_URGENT_NORMAL);
}

static void test_short_lines_and_missing_roles(void)
{
    struct chs_area_info info = text_area(1u << CHS_TEXT_LINE2, 5);
    struct shift_hud_view v = {7020, 88, 7000, 1};
    assert(shift_hud_compose(&v, &info, &d) == 0);
    assert(d.n_text == 1);               /* the first line the area has gets RPM */
    assert(!strcmp(line(CHS_TEXT_LINE2), "SHIFT"));
    v.rpm = 3000;
    assert(shift_hud_compose(&v, &info, &d) == 0);
    assert(!strcmp(line(CHS_TEXT_LINE2), "3000"));
    info = text_area((1u << CHS_TEXT_LINE1) | (1u << CHS_TEXT_LINE3), 3);   /* 1000 never shows as 100 */
    v.rpm = 1000; v.kph = 120;
    assert(shift_hud_compose(&v, &info, &d) == 0);
    assert(d.n_text == 2 && !strcmp(line(CHS_TEXT_LINE1), "") && !strcmp(line(CHS_TEXT_LINE3), "120"));
    info = text_area(0, 32);             /* nothing it can show */
    assert(shift_hud_compose(&v, &info, &d) == -1);
}

static void test_bar(void)
{
    struct chs_area_info info = text_area(1u << CHS_TEXT_LINE1, 32);
    struct shift_hud_view v = {3250, 50, 6500, 1};
    unsigned i;
    info.width = 200; info.height = 40;
    info.poly_flags = CHS_POLY_FILLED | CHS_POLY_OUTLINE;
    info.poly_points = 40; info.poly_count = 16;
    assert(shift_hud_compose(&v, &info, &d) == 0);
    assert(d.n_poly == 2 && d.n_pt == 8);
    assert(!(d.poly[0].flags & CHS_DRAW_FILLED) && d.poly[0].tone == CHS_TONE_CONTEXT);
    assert((d.poly[1].flags & CHS_DRAW_FILLED) && d.poly[1].tone == CHS_TONE_ROUTE);
    assert(d.pt[d.poly[1].first + 1].x == 199 * 3250 / 6500);
    for (i = 0; i < d.n_pt; ++i)          /* inside the box: the service never clips */
        assert(d.pt[i].x >= 0 && d.pt[i].x < 200 && d.pt[i].y >= 0 && d.pt[i].y < 40);
    v.rpm = 9000;                          /* past the target: full and in the effect tone */
    assert(shift_hud_compose(&v, &info, &d) == 0);
    assert(d.poly[1].tone == CHS_TONE_EFFECT && d.pt[d.poly[1].first + 1].x == 199);
    info.poly_flags = CHS_POLY_FILLED;     /* no outlines: only the filled part */
    v.rpm = 100;
    assert(shift_hud_compose(&v, &info, &d) == 0 && d.n_poly == 1);
    v.rpm = 0;                             /* nothing to fill */
    assert(shift_hud_compose(&v, &info, &d) == 0 && d.n_poly == 0 && d.n_text == 1);
}

static void test_prefs(void)
{
    char path[] = "/tmp/shift-hud-prefs.XXXXXX";
    unsigned target = 0;
    int metric = -1, fd = mkstemp(path);
    const unsigned char good[] = {'G', 1, 20, 1}, bad[] = {'G', 1, 21, 0};
    assert(fd >= 0);
    assert(write(fd, good, sizeof good) == (ssize_t)sizeof good);
    close(fd);
    assert(shift_hud_read_prefs(path, &target, &metric) == 0 && target == 8000 && metric == 1);
    {
        FILE *f = fopen(path, "wb");
        assert(f && fwrite(bad, 1, sizeof bad, f) == sizeof bad);
        fclose(f);
    }
    target = 1; metric = 0;
    assert(shift_hud_read_prefs(path, &target, &metric) == -1 && target == 1 && metric == 0);
    unlink(path);
    assert(shift_hud_read_prefs(path, &target, &metric) == -1);
}

int main(void)
{
    test_text_lines();
    test_short_lines_and_missing_roles();
    test_bar();
    test_prefs();
    puts("shift hud: ok");
    return 0;
}
