/* ShiftDeck's cluster/HUD parts without a service: the gear learnt from the RPM-to-speed ratio, the settings
 * reader and the picture size per car. */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "shift_hud.h"

/* A made-up six-speed car: RPM per km/h in each gear. */
static const int kRatio[] = {0, 130, 75, 52, 40, 33, 27};

static char drive(struct shift_gear *g, int gear, int kph, int samples)
{
    char shown = '-';
    int i;
    for (i = 0; i < samples; ++i) shown = shift_gear_update(g, kph * kRatio[gear], kph);
    return shown;
}

static void test_gears(void)
{
    struct shift_gear g;
    char path[] = "/tmp/shift-gears.XXXXXX";
    int fd = mkstemp(path), gear;
    assert(fd >= 0);
    close(fd);
    shift_gear_init(&g);
    assert(drive(&g, 1, 20, 10) == '-');           /* seen, not yet confirmed */
    assert(drive(&g, 1, 20, SHIFT_GEAR_CONFIRM + 10) == '1');
    assert(drive(&g, 3, 50, 10) == '-');
    assert(drive(&g, 3, 50, SHIFT_GEAR_CONFIRM + 10) == '2');   /* only two learnt: numbered as seen */
    assert(drive(&g, 2, 35, SHIFT_GEAR_CONFIRM + 10) == '2');   /* the real second gear arrives ... */
    assert(drive(&g, 3, 50, 20) == '3');                        /* ... and the third moves up */
    for (gear = 4; gear <= 6; ++gear) assert(drive(&g, gear, 90, SHIFT_GEAR_CONFIRM + 10) == '0' + gear);
    assert(g.n == 6);
    assert(drive(&g, 1, 8, 10) == '-');             /* too slow to tell */
    assert(shift_gear_update(&g, 2000, -1) == '-');
    /* an unsteady ratio (clutch, shifting) shows nothing and learns nothing */
    {
        int i;
        char shown = 'x';
        for (i = 0; i < 40; ++i) shown = shift_gear_update(&g, 2000 + (i % 2) * 400, 40);
        assert(shown == '-' && g.n == 6);
    }
    /* a slightly different reading of a learnt gear is that gear */
    assert(drive(&g, 4, 91, 10) == '4');
    assert(shift_gear_save(&g, path) == 0);
    {
        struct shift_gear h;
        assert(shift_gear_load(&h, path) == 0 && h.n == 6);
        assert(drive(&h, 5, 100, SHIFT_GEAR_WINDOW) == '5');
    }
    {
        FILE *f = fopen(path, "wb");
        assert(f && fwrite("SG\1\11", 1, 4, f) == 4);   /* 9 ratios: more than there can be */
        fclose(f);
        assert(shift_gear_load(&g, path) == -1 && g.n == 0);
    }
    unlink(path);
    assert(shift_gear_load(&g, path) == -1 && g.n == 0);
}

static void test_prefs(void)
{
    char path[] = "/tmp/shift-hud-prefs.XXXXXX";
    unsigned target = 0;
    int metric = -1, fd = mkstemp(path);
    const unsigned char good[] = {'G', 1, 20, 1}, bad[] = {'G', 1, 21, 0};
    FILE *f;
    assert(fd >= 0);
    assert(write(fd, good, sizeof good) == (ssize_t)sizeof good);
    close(fd);
    assert(shift_hud_read_prefs(path, &target, &metric) == 0 && target == 8000 && metric == 1);
    f = fopen(path, "wb");
    assert(f && fwrite(bad, 1, sizeof bad, f) == sizeof bad);
    fclose(f);
    target = 1; metric = 0;
    assert(shift_hud_read_prefs(path, &target, &metric) == -1 && target == 1 && metric == 0);
    unlink(path);
    assert(shift_hud_read_prefs(path, &target, &metric) == -1);
}

static void test_sizes(void)
{
    struct chs_bitmap_info bi;
    unsigned w, h;
    memset(&bi, 0, sizeof bi);
    bi.supported = 1;
    bi.nominal.w = 250; bi.nominal.h = 116;          /* MINI F5x HUD */
    assert(shift_hud_strip_size("mini-f5x-hud", &bi, 0, 0, &w, &h) == 0 && w == 248 && h == 72);
    assert(shift_strip_supported(w, h));
    bi.nominal.w = 356; bi.nominal.h = 144;          /* MINI digital cluster */
    assert(shift_hud_strip_size("mini-digital", &bi, 0, 0, &w, &h) == 0 && w == 356 && h == 96);
    assert(shift_strip_supported(w, h));
    bi.nominal.w = 200;                              /* too narrow for any strip */
    assert(shift_hud_strip_size("generic-most", &bi, 0, 0, &w, &h) == -1 && w == 0);
    /* a size asked for: taken where the box holds it, else automatic */
    bi.nominal.w = 250; bi.nominal.h = 116;
    assert(shift_hud_strip_size("mini-f5x-hud", &bi, 216, 72, &w, &h) == 0 && w == 216 && h == 72);
    assert(shift_hud_strip_size("mini-f5x-hud", &bi, 288, 96, &w, &h) == 0 && w == 248 && h == 72);
    assert(shift_hud_strip_size("mini-digital", &bi, 288, 96, &w, &h) == 0 && w == 288 && h == 96);
    bi.supported = 0;
    assert(shift_hud_strip_size("mini-digital", &bi, 0, 0, &w, &h) == -1);
}

/* One reading every 50 ms; the decision for the newest. */
static struct shift_strip_state at(struct shift_light *l, const struct shift_light_cfg *c, uint64_t *t, int rpm, char gear)
{
    struct shift_strip_state st;
    memset(&st, 0, sizeof st);
    *t += 50;
    shift_light_sample(l, *t, rpm);
    shift_light_decide(l, c, gear, 100, *t, &st);
    return st;
}

static void test_light(void)
{
    struct shift_light_cfg c;
    struct shift_light l;
    struct shift_strip_state st;
    uint64_t t = 1000;
    int rpm;
    char path[] = "/tmp/shift-light.XXXXXX";
    int fd = mkstemp(path);
    FILE *f;

    struct shift_hud_prefs p;
    shift_hud_prefs_defaults(&p);
    shift_light_config(&c, &p, 6500);    /* amber from 3000 + 85 % of 3500 = 5975, red 6500, limiter 6800 */
    shift_light_init(&l);
    assert(at(&l, &c, &t, 5900, '3').tone == SHIFT_TONE_WHITE);
    st = at(&l, &c, &t, 5975, '3');
    assert(st.tone == SHIFT_TONE_AMBER && st.bar == SHIFT_BAR_FILL && st.shift == 6500 && st.start == 3000);
    /* hysteresis: amber until 200 below its threshold */
    assert(at(&l, &c, &t, 5800, '3').tone == SHIFT_TONE_AMBER);
    assert(at(&l, &c, &t, 5800, '3').tone == SHIFT_TONE_AMBER);
    assert(at(&l, &c, &t, 5800, '3').tone == SHIFT_TONE_AMBER);
    assert(at(&l, &c, &t, 5774, '3').tone == SHIFT_TONE_WHITE);
    /* steady at the shift point: red, no blink, whatever the time */
    shift_light_init(&l);
    for (rpm = 0; rpm < 20; ++rpm) {
        st = at(&l, &c, &t, 6550, '3');
        assert(st.tone == SHIFT_TONE_RED && st.bar == SHIFT_BAR_RED);
    }
    assert(at(&l, &c, &t, 6350, '3').bar == SHIFT_BAR_RED);           /* hysteresis on red */
    assert(at(&l, &c, &t, 6299, '3').tone == SHIFT_TONE_AMBER);
    /* the limiter blinks by the clock: 250 ms on, 250 ms off */
    shift_light_init(&l);
    {
        unsigned red = 0, dark = 0;
        for (rpm = 0; rpm < 20; ++rpm) {
            st = at(&l, &c, &t, 6850, '3');
            assert(st.tone == SHIFT_TONE_RED);
            assert(st.bar == (t / 250 % 2 ? SHIFT_BAR_DARK : SHIFT_BAR_RED));
            red += st.bar == SHIFT_BAR_RED; dark += st.bar == SHIFT_BAR_DARK;
        }
        assert(red >= 8 && dark >= 8);
    }
    assert(at(&l, &c, &t, 6650, '3').bar != SHIFT_BAR_FILL);          /* still the limiter: 6600 leaves it */
    assert(at(&l, &c, &t, 6599, '3').bar == SHIFT_BAR_RED);
    /* anticipation: 2000 RPM/s rising, 100 ms latency + 200 ms reaction = 600, capped at 400 */
    shift_light_init(&l);
    for (rpm = 5600; rpm < 6100; rpm += 100) st = at(&l, &c, &t, rpm, '2');
    assert(rpm - 100 == 6000 && st.tone == SHIFT_TONE_AMBER);   /* 6000 + 400 < 6500 */
    st = at(&l, &c, &t, 6100, '2');
    assert(st.tone == SHIFT_TONE_RED && st.bar == SHIFT_BAR_RED); /* 6100 + 400 reaches it */
    assert(shift_light_lead(&l, &c, 100) == 400);
    c.reaction_ms = 0;
    assert(shift_light_lead(&l, &c, 100) == 200);
    c.reaction_ms = 200;
    /* falling RPM: no lead */
    shift_light_init(&l);
    for (rpm = 6400; rpm > 6000; rpm -= 100) st = at(&l, &c, &t, rpm, '2');
    assert(shift_light_lead(&l, &c, 100) == 0 && st.tone == SHIFT_TONE_AMBER);
    /* per-gear shift point and the top gear, from the settings file */
    assert(fd >= 0);
    close(fd);
    f = fopen(path, "w");
    assert(f);
    fputs("# ShiftDeck HUD\nshift_gear1=5500\ntop_gear=6\nlimiter=7000\nreaction_ms=150\nbogus=1\nstart=x\n", f);
    fclose(f);
    assert(shift_hud_prefs_read(&p, path) == 2);   /* bogus and start=x refused, the rest taken */
    shift_light_config(&c, &p, 6500);
    assert(c.shift_gear[1] == 5500 && c.top_gear == 6 && c.limiter == 7000 && c.reaction_ms == 150 && c.start == 3000);
    shift_light_init(&l);
    st = at(&l, &c, &t, 5550, '1');
    assert(st.shift == 5500 && st.tone == SHIFT_TONE_RED);
    shift_light_init(&l);
    st = at(&l, &c, &t, 5550, '2');
    assert(st.shift == 6500 && st.tone == SHIFT_TONE_WHITE);
    shift_light_init(&l);
    st = at(&l, &c, &t, 7200, '6');
    assert(st.tone == SHIFT_TONE_AMBER && st.bar == SHIFT_BAR_FILL && st.top_gear);   /* no red, no blink */
    st = at(&l, &c, &t, 7200, '-');
    assert(st.bar == SHIFT_BAR_DARK || st.bar == SHIFT_BAR_RED);
    /* switches: no anticipation, no blink, other zones, other hysteresis, faster blink */
    shift_hud_prefs_defaults(&p);
    p.anticipation = 0;
    shift_light_config(&c, &p, 6500);
    shift_light_init(&l);
    for (rpm = 5600; rpm <= 6400; rpm += 100) st = at(&l, &c, &t, rpm, '2');
    assert(st.tone == SHIFT_TONE_AMBER && shift_light_lead(&l, &c, 100) == 0);
    p.anticipation = 1; p.lead_max = 100;
    shift_light_config(&c, &p, 6500);
    assert(shift_light_lead(&l, &c, 100) == 100);
    p.limiter_blink = 0;
    shift_light_config(&c, &p, 6500);
    shift_light_init(&l);
    for (rpm = 0; rpm < 20; ++rpm) assert(at(&l, &c, &t, 6900, '3').bar == SHIFT_BAR_RED);
    shift_hud_prefs_defaults(&p);
    p.blink_hz = 4; p.amber_pct = 70; p.red_pct = 90; p.hysteresis = 0;
    shift_light_config(&c, &p, 6500);
    shift_light_init(&l);
    {
        unsigned changes = 0, last = 99;
        for (rpm = 0; rpm < 40; ++rpm) {   /* 2 s at 4 Hz: about 16 phase changes */
            st = at(&l, &c, &t, 6900, '3');
            assert(st.bar == (t / 125 % 2 ? SHIFT_BAR_DARK : SHIFT_BAR_RED));
            changes += last != 99 && st.bar != last;
            last = st.bar;
        }
        assert(changes >= 12);
    }
    shift_light_init(&l);
    st = at(&l, &c, &t, 5450, '3');       /* 3000 + 70 % of 3500 = 5450 */
    assert(st.tone == SHIFT_TONE_AMBER && st.amber_pct == 70 && st.red_pct == 90);
    assert(at(&l, &c, &t, 5449, '3').tone == SHIFT_TONE_WHITE);   /* no hysteresis */
    unlink(path);
    assert(shift_hud_prefs_read(&p, path) == -1);
}

static void test_hud_prefs(void)
{
    struct shift_hud_prefs p, q;
    char text[1024], path[] = "/tmp/shift-hud.XXXXXX";
    int fd = mkstemp(path), n;
    FILE *f;
    shift_hud_prefs_defaults(&p);
    assert(p.hud == 1 && p.target == SHIFT_HUD_TARGET_AUTO && p.size_w == 0 && p.max_fps == 0 && p.show_gear &&
           p.show_rpm && p.tone_digits && p.start == 3000 && p.shift == 0 && p.amber_pct == 85 && p.red_pct == 95 &&
           p.anticipation && p.reaction_ms == 200 && p.lead_max == 400 && p.hysteresis == 200 && p.limiter_blink &&
           p.blink_hz == 2);
    /* ranges */
    assert(shift_hud_prefs_set(&p, "hud", "2") == -1 && p.hud == 1);
    assert(shift_hud_prefs_set(&p, "target", "cluster") == 0 && p.target == SHIFT_HUD_TARGET_CLUSTER);
    assert(shift_hud_prefs_set(&p, "target", "side") == -1);
    assert(shift_hud_prefs_set(&p, "size", "356x96") == 0 && p.size_w == 356 && p.size_h == 96);
    assert(shift_hud_prefs_set(&p, "size", "300x72") == -1 && p.size_w == 356);
    assert(shift_hud_prefs_set(&p, "size", "auto") == 0 && p.size_w == 0);
    assert(shift_hud_prefs_set(&p, "x_offset", "-158") == 0 && p.x_offset == -158);
    assert(shift_hud_prefs_set(&p, "x_offset", "201") == -1);
    assert(shift_hud_prefs_set(&p, "max_fps", "51") == -1 && shift_hud_prefs_set(&p, "max_fps", "10") == 0);
    assert(shift_hud_prefs_set(&p, "start", "999") == -1);
    assert(shift_hud_prefs_set(&p, "shift", "1500") == -1 && shift_hud_prefs_set(&p, "shift", "7200") == 0);
    assert(shift_hud_prefs_set(&p, "shift_gear9", "6000") == -1 && shift_hud_prefs_set(&p, "shift_gear8", "6000") == 0);
    assert(shift_hud_prefs_set(&p, "amber_pct", "49") == -1 && shift_hud_prefs_set(&p, "red_pct", "101") == -1);
    assert(shift_hud_prefs_set(&p, "blink_hz", "0") == -1 && shift_hud_prefs_set(&p, "blink_hz", "9") == -1);
    assert(shift_hud_prefs_set(&p, "reaction_ms", "1001") == -1 && shift_hud_prefs_set(&p, "lead_max", "1501") == -1);
    assert(shift_hud_prefs_set(&p, "hysteresis", "12x") == -1 && shift_hud_prefs_set(&p, "hysteresis", "") == -1);
    assert(shift_hud_prefs_set(&p, "hysteresis", "150 # comment") == 0 && p.hysteresis == 150);
    assert(shift_hud_prefs_set(&p, "show_gear", "0") == 0 && !p.show_gear);
    assert(p.rpm_full == 0 && shift_hud_prefs_set(&p, "rpm_format", "full") == 0 && p.rpm_full == 1);
    assert(shift_hud_prefs_set(&p, "rpm_format", "hundreds") == -1 && p.rpm_full == 1);
    /* round trip through the file the menu writes */
    p.amber_pct = 80; p.red_pct = 90;
    n = shift_hud_prefs_format(&p, text, sizeof text);
    assert(n > 0 && fd >= 0);
    assert(write(fd, text, (size_t)n) == n);
    close(fd);
    assert(shift_hud_prefs_read(&q, path) == 0);
    assert(!memcmp(&p, &q, sizeof p));
    assert(shift_hud_prefs_format(&p, text, 100) == -1);
    /* red before amber: red moves up to amber */
    f = fopen(path, "w");
    assert(f);
    fputs("  amber_pct = 90\nred_pct=80\nnot a setting\n\n", f);
    fclose(f);
    assert(shift_hud_prefs_read(&q, path) == 1 && q.amber_pct == 90 && q.red_pct == 90);
    unlink(path);
}

int main(void)
{
    test_light();
    test_hud_prefs();
    test_gears();
    test_prefs();
    test_sizes();
    puts("shift hud: ok");
    return 0;
}
