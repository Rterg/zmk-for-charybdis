/* PC test of the speed arithmetic: cc -Wall -o test_math test_math.c && ./test_math */

#include <stdio.h>
#include <stdlib.h>

#include "../src/trackball_math.h"

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAILED line %d: %s\n", __LINE__, #cond);                                       \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

static int32_t move(int32_t raw, int times, int32_t cpi, int32_t slow) {
    int32_t rem = 0, sum = 0;
    for (int i = 0; i < times; i++) {
        sum += pers_scale_pointer(raw, cpi, slow, 3200, &rem);
    }
    return sum;
}

int main(void) {
    /* One inch at the sensor gives the chosen CPI, however it is split up. */
    CHECK(move(1, 3200, 400, 100) == 400);
    CHECK(move(-1, 3200, 400, 100) == -400);
    CHECK(move(7, 3200, 400, 100) == 2800);
    CHECK(move(1, 3200, 3200, 100) == 3200);
    CHECK(move(1, 3200, 1250, 100) == 1250);
    CHECK(move(1, 3200, 400, 50) == 200);
    CHECK(move(1, 3200, 100, 10) == 10);
    /* Largest possible report does not overflow. */
    CHECK(move(4096, 1, 3200, 100) == 4096);
    CHECK(move(-4096, 100, 3200, 100) == -409600);

    /* 71 counts at 400 CPI are 568 at 3200: one step. */
    struct pers_scroll_state s = {0};
    int horizontal = -1;
    s.y += pers_scroll_weight(567, 100, 100);
    CHECK(pers_take_scroll_steps(&s, 3200, &horizontal) == 0);
    s.y += pers_scroll_weight(1, 100, 100);
    CHECK(pers_take_scroll_steps(&s, 3200, &horizontal) == 1 && horizontal == 0);
    CHECK(s.y == 0);
    /* Slow mode at 50 % needs twice the movement. */
    s.x += pers_scroll_weight(-568, 100, 50);
    CHECK(pers_take_scroll_steps(&s, 3200, &horizontal) == 0);
    s.x += pers_scroll_weight(-568, 100, 50);
    CHECK(pers_take_scroll_steps(&s, 3200, &horizontal) == -1 && horizontal == 1);
    /* Vertical wins and clears sideways drift. */
    s.x = pers_scroll_weight(568, 100, 100);
    s.y = pers_scroll_weight(568, 100, 100);
    CHECK(pers_take_scroll_steps(&s, 3200, &horizontal) == 1 && horizontal == 0 && s.x == 0);
    /* Largest report at the highest speed. */
    s = (struct pers_scroll_state){0};
    s.y += pers_scroll_weight(4096, 400, 100);
    CHECK(pers_take_scroll_steps(&s, 3200, &horizontal) == 28);

    /* The resolution in use, 1600 CPI: same speeds from half the counts. */
    int32_t rem = 0, sum = 0;
    for (int i = 0; i < 1600; i++) {
        sum += pers_scale_pointer(1, 400, 100, 1600, &rem);
    }
    CHECK(sum == 400);
    s = (struct pers_scroll_state){0};
    s.y += pers_scroll_weight(283, 100, 100);
    CHECK(pers_take_scroll_steps(&s, 1600, &horizontal) == 0);
    s.y += pers_scroll_weight(1, 100, 100);
    CHECK(pers_take_scroll_steps(&s, 1600, &horizontal) == 1);

    puts("ok");
    return 0;
}
