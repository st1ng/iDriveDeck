/* Writes one ShiftDeck strip as raw RGB to stdout:
 *   shift-strip-dump [--hide-gear] [--hide-rpm] [--plain] [--full-rpm] [--zones AMBER RED] W H GEAR RPM TONE BAR [TOP [SHIFT [START]]]
 * TONE white|amber|red, BAR fill|red|dark, TOP 1 for the top gear, zones in % of the bar. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "shift_strip.h"

int main(int argc, char **argv)
{
    static uint32_t px[1024 * 96];
    struct shift_strip_state st;
    unsigned w, h, i;
    memset(&st, 0, sizeof st);
    while (argc > 1 && !strncmp(argv[1], "--", 2)) {
        if (!strcmp(argv[1], "--hide-gear")) st.hide_gear = 1;
        else if (!strcmp(argv[1], "--hide-rpm")) st.hide_rpm = 1;
        else if (!strcmp(argv[1], "--plain")) st.plain_digits = 1;
        else if (!strcmp(argv[1], "--full-rpm")) st.full_rpm = 1;
        else if (!strcmp(argv[1], "--zones") && argc > 3) {
            st.amber_pct = (unsigned)atoi(argv[2]);
            st.red_pct = (unsigned)atoi(argv[3]);
            argv += 2; argc -= 2;
        } else return 2;
        ++argv; --argc;
    }
    if (argc < 7) return 2;
    w = (unsigned)atoi(argv[1]);
    h = (unsigned)atoi(argv[2]);
    st.gear = argv[3][0];
    st.rpm = atoi(argv[4]);
    st.tone = !strcmp(argv[5], "red") ? SHIFT_TONE_RED : !strcmp(argv[5], "amber") ? SHIFT_TONE_AMBER : SHIFT_TONE_WHITE;
    st.bar = !strcmp(argv[6], "red") ? SHIFT_BAR_RED : !strcmp(argv[6], "dark") ? SHIFT_BAR_DARK : SHIFT_BAR_FILL;
    st.top_gear = argc > 7 && atoi(argv[7]);
    st.shift = argc > 8 ? (unsigned)atoi(argv[8]) : 6500u;
    st.start = argc > 9 ? (unsigned)atoi(argv[9]) : SHIFT_STRIP_START_RPM;
    if (w * h > sizeof px / sizeof px[0] || shift_strip_render(px, w, h, &st) != 0) return 1;
    for (i = 0; i < w * h; ++i) {
        putchar((int)(px[i] >> 16 & 255));
        putchar((int)(px[i] >> 8 & 255));
        putchar((int)(px[i] & 255));
    }
    return 0;
}
