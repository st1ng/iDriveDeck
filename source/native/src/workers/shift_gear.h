/* The gear for ShiftDeck's cluster/HUD picture. The DME reads ShiftDeck makes (OBD 01 0C RPM, 01 0D speed) carry
 * no gear, so it is worked out from the RPM-to-speed ratio: the ratios the car holds steadily are learnt as gears and
 * numbered from the highest ratio down (1 = the shortest gear seen). Neutral, park and reverse cannot be told from
 * these two readings: the picture shows '-' when the ratio is unknown, unsteady or not yet learnt. */
#ifndef SHIFT_GEAR_H
#define SHIFT_GEAR_H

#include <stdint.h>

enum { SHIFT_GEARS_MAX = 8,
       SHIFT_GEAR_WINDOW = 6,          /* readings in a row that must agree */
       SHIFT_GEAR_CONFIRM = 25 };      /* steady windows before a learnt ratio is shown as a gear */

struct shift_gear {
    unsigned n;                         /* learnt ratios */
    uint32_t ratio[SHIFT_GEARS_MAX];    /* RPM per km/h x 100 */
    uint32_t hits[SHIFT_GEARS_MAX];     /* steady windows seen */
    uint32_t window[SHIFT_GEAR_WINDOW];
    unsigned filled;
    int changed;                        /* learnt data changed since the last save */
};

void shift_gear_init(struct shift_gear *);
/* One reading (rpm or kph -1 when unknown). Returns '1'..'8' or '-'. */
char shift_gear_update(struct shift_gear *, int rpm, int kph);
/* The learnt ratios, kept between runs. 0 done, -1 not (a missing file leaves nothing learnt). */
int shift_gear_load(struct shift_gear *, const char *path);
int shift_gear_save(struct shift_gear *, const char *path);

#endif
