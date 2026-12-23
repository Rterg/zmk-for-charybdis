/*
 * Speed arithmetic of the trackball module. Free of Zephyr so it can be tested on a PC
 * (../tests/test_math.c).
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdint.h>

/*
 * Speed of the scroll wheel at 100 %: one step per 71 counts at 400 CPI. This is what the
 * PMW3610 driver did with CONFIG_PMW3610_SCROLL_TICK=70 before this module took over.
 */
#define PERS_SCROLL_COUNTS_PER_STEP 71
#define PERS_SCROLL_REFERENCE_CPI 400

struct pers_scroll_state {
    int32_t x;
    int32_t y;
};

/*
 * Scales sensor counts taken at sensor_cpi down to `cpi`, times slow_percent. The fraction
 * that does not make a whole count stays in *remainder, so no movement gets lost.
 * |raw| <= 4096, cpi <= sensor_cpi <= 3200 and slow_percent <= 100 keep this in 32 bits.
 */
static inline int32_t pers_scale_pointer(int32_t raw, int32_t cpi, int32_t slow_percent,
                                         int32_t sensor_cpi, int32_t *remainder) {
    const int32_t divisor = sensor_cpi * 100;
    const int32_t scaled = raw * cpi * slow_percent + *remainder;
    const int32_t out = scaled / divisor;
    *remainder = scaled - out * divisor;
    return out;
}

static inline int32_t pers_scroll_weight(int32_t raw, int32_t percent, int32_t slow_percent) {
    return raw * percent * slow_percent;
}

/*
 * Takes whole wheel steps out of the collected movement. Only one axis scrolls at a time and
 * vertical goes first, like in the driver. Returns the steps and sets *horizontal.
 */
static inline int32_t pers_take_scroll_steps(struct pers_scroll_state *state, int32_t sensor_cpi,
                                             int *horizontal) {
    const int32_t step =
        PERS_SCROLL_COUNTS_PER_STEP * (sensor_cpi / PERS_SCROLL_REFERENCE_CPI) * 100 * 100;
    int32_t steps = state->y / step;
    if (steps != 0) {
        *horizontal = 0;
        state->y -= steps * step;
        state->x = 0;
        return steps;
    }
    steps = state->x / step;
    if (steps != 0) {
        *horizontal = 1;
        state->x -= steps * step;
        state->y = 0;
    }
    return steps;
}
