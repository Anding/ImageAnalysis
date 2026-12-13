#include "findfocus.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); \
} } while (0)

static StarRecord stars[MAX_STARS + 1];

static void frame(int count, double hfd, double roundness)
{
    int i;
    memset(stars, 0, sizeof(stars));
    for (i = 0; i < count; ++i) {
        stars[i].positive_pixel_count = 10;
        stars[i].hfd = hfd;
        stars[i].roundness = roundness;
    }
}

static void finish(int32_t best, int32_t start, int32_t end, int32_t increment)
{
    int32_t actual_best, actual_start, actual_end, actual_increment;
    CHECK(finish_findfocus(&actual_best, &actual_start, &actual_end,
        &actual_increment) == 0);
    CHECK(actual_best == best && actual_start == start && actual_end == end &&
        actual_increment == increment);
}

static void no_candidate(void)
{
    int32_t best = 11, start = 22, end = 33, increment = 44;
    CHECK(finish_findfocus(&best, &start, &end, &increment) == -1);
    CHECK(best == 11 && start == 22 && end == 33 && increment == 44);
}

static void score_winners(void)
{
    CHECK(start_findfocus(1000, 10000, 500) == 0);
    frame(1, 1.0, 1.0); /* Score 1. */
    CHECK(add_findfocus_point(stars, 2000) == 0);
    frame(8, 2.0, 1.0); /* Score 2; count outweighs the larger HFD. */
    CHECK(add_findfocus_point(stars, 3000) == 0);
    frame(8, 2.0, 0.5); /* Score 1; roundness must matter. */
    CHECK(add_findfocus_point(stars, 4000) == 0);
    frame(8, 4.0, 1.0); /* Score 0.5; HFD must be squared. */
    CHECK(add_findfocus_point(stars, 5000) == 0);
    finish(3000, 2750, 3250, 100);

    CHECK(start_findfocus(0, 1000, 100) == 0);
    frame(1, 1.0, 1.0); /* Score 1. */
    CHECK(add_findfocus_point(stars, 400) == 0);
    frame(3, 2.0, 1.0); /* Score 0.75, not 1.5: distinguish HFD squared. */
    CHECK(add_findfocus_point(stars, 500) == 0);
    finish(400, 350, 450, 20);

    CHECK(start_findfocus(0, 1000, 101) == 0);
    frame(1, 1.0, 1.0);
    CHECK(add_findfocus_point(stars, 400) == 0);
    frame(2, 1.0, 1.0);
    stars[0].roundness = 0.125; /* Score 2 * mean(0.125, 1) = 1.125. */
    CHECK(add_findfocus_point(stars, 500) == 0);
    frame(1, 1.0, 1.0);
    CHECK(add_findfocus_point(stars, 600) == 0);
    finish(500, 450, 550, 20);

    CHECK(start_findfocus(0, 1000, 25) == 0);
    frame(1, 1.0, 1.0);
    stars[0].roundness = 0.8; /* Score 0.8. */
    CHECK(add_findfocus_point(stars, 400) == 0);
    frame(3, 1.0, 1.0);
    stars[0].roundness = 0.1;
    stars[2].roundness = 0.2; /* Median score 0.6 loses; mean score 1.3 would win. */
    CHECK(add_findfocus_point(stars, 500) == 0);
    finish(400, 388, 412, 5);
}

static void empty_reset_and_lifetime(void)
{
    CHECK(start_findfocus(0, 100, 5) == 0);
    frame(0, 0.0, 0.0);
    CHECK(add_findfocus_point(stars, 50) == 0);
    no_candidate();
    CHECK(add_findfocus_point(stars, 50) == -1);
    no_candidate();

    CHECK(start_findfocus(0, 100, 5) == 0);
    frame(1, 1.0, 1.0);
    CHECK(add_findfocus_point(stars, 20) == 0);
    CHECK(add_findfocus_point(stars, 30) == 0); /* First exact tie wins. */
    memset(stars, 0, sizeof(stars)); /* No retained pointer to recompute later. */
    CHECK(add_findfocus_point(stars, 40) == 0); /* Empty cannot replace winner. */
    finish(20, 18, 22, 1);

    CHECK(start_findfocus(0, 100, 5) == 0);
    frame(1, 10.0, 0.1); /* Lower score than the previous sweep still wins. */
    CHECK(add_findfocus_point(stars, 70) == 0);
    finish(70, 68, 72, 1);
    CHECK(start_findfocus(0, 100, 5) == 0);
    frame(1, 1.0, 1.0);
    CHECK(add_findfocus_point(stars, 20) == 0);
    CHECK(start_findfocus(0, 100, 5) == 0); /* Start discards an unfinished sweep. */
    no_candidate();
}

static void invalid_measurements_and_capacity(void)
{
    static const double invalid_hfd[] = {0.0, -1.0, NAN, INFINITY, -INFINITY};
    static const double invalid_roundness[] = {0.0, -1.0, 1.1, NAN, INFINITY};
    int i;
    CHECK(start_findfocus(0, 100, 9) == 0);
    frame(1, 1.0, 1.0);
    CHECK(add_findfocus_point(stars, 50) == 0);
    frame(11, 1.0, 1.0);
    stars[0].roundness = 0.5;
    for (i = 0; i < 5; ++i) {
        stars[1 + i].hfd = invalid_hfd[i];
        stars[6 + i].roundness = invalid_roundness[i];
    }
    CHECK(add_findfocus_point(stars, 60) == 0); /* Only one valid star: score 0.5. */
    finish(50, 46, 54, 1);

    CHECK(start_findfocus(0, 100, 9) == 0);
    frame(2, 1.0, 0.0);
    CHECK(add_findfocus_point(stars, 50) == 0);
    no_candidate();

    CHECK(start_findfocus(0, 100, 9) == 0);
    frame(MAX_STARS, 1.0, 1.0);
    for (i = 0; i < MAX_STARS; ++i)
        stars[i].saturated_pixel_count = 10; /* Saturation is not a cutoff. */
    CHECK(add_findfocus_point(stars, 20) == 0);
    frame(MAX_STARS - 1, 1.0, 1.0);
    CHECK(add_findfocus_point(stars, 30) == 0);
    finish(20, 16, 24, 1);

    CHECK(start_findfocus(0, 100, 9) == 0);
    frame(1, 1.0, 0.5);
    stars[2].positive_pixel_count = 10; /* Records after terminator are ignored. */
    stars[2].hfd = stars[2].roundness = 1.0;
    CHECK(add_findfocus_point(stars, 20) == 0);
    frame(1, 1.0, 0.75);
    CHECK(add_findfocus_point(stars, 30) == 0);
    finish(30, 26, 34, 1);

    CHECK(start_findfocus(0, 100, 9) == 0);
    frame(2, DBL_MIN, 1.0); /* Nonfinite contributions are ignored. */
    CHECK(add_findfocus_point(stars, 20) == 0);
    no_candidate();

    CHECK(start_findfocus(0, 100, 9) == 0);
    frame(2, 1e-154, 1.0); /* Median and count product would overflow naively. */
    CHECK(add_findfocus_point(stars, 20) == 0);
    frame(1, 1e-154, 1.0);
    CHECK(add_findfocus_point(stars, 30) == 0);
    finish(20, 16, 24, 1);
}

static void refinement_and_invalid_calls(void)
{
    int32_t output;
    frame(1, 1.0, 1.0);
    CHECK(add_findfocus_point(stars, 50) == -1);
    CHECK(start_findfocus(100, 0, 5) == -1);
    CHECK(start_findfocus(0, 100, 0) == -1);
    CHECK(start_findfocus(0, 100, -1) == -1);
    no_candidate();

    CHECK(start_findfocus(1000, 10000, 500) == 0);
    CHECK(add_findfocus_point(NULL, 1000) == -1);
    CHECK(add_findfocus_point(stars, 999) == -1);
    CHECK(add_findfocus_point(stars, 10001) == -1);
    no_candidate();
    CHECK(start_findfocus(1000, 10000, 500) == 0);
    CHECK(add_findfocus_point(stars, 1000) == 0);
    finish(1000, 1000, 1250, 100);
    CHECK(start_findfocus(1000, 10000, 500) == 0);
    CHECK(add_findfocus_point(stars, 10000) == 0);
    finish(10000, 9750, 10000, 100);

    CHECK(start_findfocus(0, 100, 4) == 0);
    CHECK(add_findfocus_point(stars, 50) == 0);
    CHECK(add_findfocus_point(stars, 101) == -1);
    finish(50, 48, 52, 1);
    CHECK(start_findfocus(0, 100, 1) == 0);
    CHECK(add_findfocus_point(stars, 50) == 0);
    finish(50, 50, 50, 1);
    CHECK(start_findfocus(50, 50, 5) == 0);
    CHECK(add_findfocus_point(stars, 50) == 0);
    finish(50, 50, 50, 1);

    CHECK(start_findfocus(INT32_MIN, INT32_MAX, INT32_MAX) == 0);
    CHECK(add_findfocus_point(stars, INT32_MIN) == 0);
    finish(INT32_MIN, INT32_MIN, INT32_MIN + INT32_MAX / 2, INT32_MAX / 5);
    CHECK(start_findfocus(INT32_MIN, INT32_MAX, INT32_MAX) == 0);
    CHECK(add_findfocus_point(stars, INT32_MAX) == 0);
    finish(INT32_MAX, INT32_MAX - INT32_MAX / 2, INT32_MAX, INT32_MAX / 5);

    CHECK(start_findfocus(0, 100, 4) == 0);
    CHECK(add_findfocus_point(stars, 50) == 0);
    CHECK(finish_findfocus(NULL, &output, &output, &output) == -1);
    no_candidate();
    CHECK(start_findfocus(0, 100, 4) == 0);
    CHECK(add_findfocus_point(stars, 50) == 0);
    CHECK(start_findfocus(0, 100, 0) == -1); /* Invalid start also resets. */
    no_candidate();
}

static void configurable_settings(void)
{
    CHECK(configure_findfocus(100, 3, 100, 100, 100) == 0);
    CHECK(start_findfocus(0, 2000, 501) == 0);
    frame(1, 1.0, 1.0);
    CHECK(add_findfocus_point(stars, 1000) == 0);
    CHECK(configure_findfocus(50, 5, 100, 100, 100) == -1);
    finish(1000, 499, 1501, 167);

    CHECK(configure_findfocus(25, 10, 100, 100, 100) == 0);
    CHECK(start_findfocus(1000, 5500, 500) == 0);
    CHECK(add_findfocus_point(stars, 1000) == 0);
    finish(1000, 1000, 1125, 50);

    CHECK(configure_findfocus(50, 5, 0, 100, 100) == 0);
    CHECK(start_findfocus(0, 1000, 100) == 0);
    frame(1, 1.0, 1.0);
    CHECK(add_findfocus_point(stars, 400) == 0);
    frame(8, 2.0, 1.0);
    CHECK(add_findfocus_point(stars, 500) == 0);
    finish(400, 350, 450, 20);

    CHECK(configure_findfocus(50, 5, 100, 0, 100) == 0);
    CHECK(start_findfocus(0, 1000, 100) == 0);
    frame(1, 1.0, 0.1);
    CHECK(add_findfocus_point(stars, 400) == 0);
    frame(1, 2.0, 1.0);
    CHECK(add_findfocus_point(stars, 500) == 0);
    finish(400, 350, 450, 20);

    CHECK(configure_findfocus(50, 5, 100, 100, 0) == 0);
    CHECK(start_findfocus(0, 1000, 100) == 0);
    frame(1, 1.0, 0.5);
    CHECK(add_findfocus_point(stars, 400) == 0);
    frame(1, 10.0, 1.0);
    CHECK(add_findfocus_point(stars, 500) == 0);
    finish(500, 450, 550, 20);

    CHECK(configure_findfocus(50, 5, 50, 100, 100) == 0);
    CHECK(start_findfocus(0, 1000, 100) == 0);
    frame(1, 1.0, 1.0);
    CHECK(add_findfocus_point(stars, 400) == 0);
    frame(8, 2.0, 1.0); /* sqrt(8)/4 < 1; full count weighting would win. */
    CHECK(add_findfocus_point(stars, 500) == 0);
    finish(400, 350, 450, 20);

    CHECK(configure_findfocus(50, 5, 100, 50, 100) == 0);
    CHECK(start_findfocus(0, 1000, 100) == 0);
    frame(1, 1.0, 0.25);
    CHECK(add_findfocus_point(stars, 400) == 0);
    frame(1, 1.5, 1.0); /* 0.5 > 1/2.25; full roundness weighting would lose. */
    CHECK(add_findfocus_point(stars, 500) == 0);
    finish(400, 350, 450, 20);

    CHECK(configure_findfocus(50, 5, 100, 100, 50) == 0);
    CHECK(start_findfocus(0, 1000, 100) == 0);
    frame(1, 1.0, 1.0);
    CHECK(add_findfocus_point(stars, 400) == 0);
    frame(3, 2.0, 1.0); /* 3/2 > 1; full size weighting would lose. */
    CHECK(add_findfocus_point(stars, 500) == 0);
    finish(500, 450, 550, 20);

    CHECK(configure_findfocus(0, 5, 100, 100, 100) == -1);
    CHECK(configure_findfocus(50, 1, 100, 100, 100) == -1);
    CHECK(configure_findfocus(50, 5, -1, 100, 100) == -1);
    CHECK(configure_findfocus(50, 5, 100, 101, 100) == -1);
    CHECK(configure_findfocus(50, 5, 100, 100, 101) == -1);
    CHECK(configure_findfocus(50, 5, 0, 0, 0) == -1);
    CHECK(configure_findfocus(INT32_MAX, 5, 100, 100, 100) == 0);
    CHECK(start_findfocus(INT32_MIN, INT32_MAX, INT32_MAX) == 0);
    frame(1, 1.0, 1.0);
    CHECK(add_findfocus_point(stars, 0) == 0);
    finish(0, INT32_MIN, INT32_MAX, INT32_MAX / 5);
    CHECK(configure_findfocus(50, 5, 100, 100, 100) == 0);
}

int main(void)
{
    score_winners();
    empty_reset_and_lifetime();
    invalid_measurements_and_capacity();
    refinement_and_invalid_calls();
    configurable_settings();
    puts("PASS findfocus scoring, sweep isolation, input lifetime and refinement");
    return 0;
}
