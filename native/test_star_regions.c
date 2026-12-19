#include "star_regions.h"
#include "star_matching.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); \
} } while (0)

static StarRecord current[MAX_STARS + 1], baseline[MAX_STARS + 1];
static uint32_t counts[9], matched[9];
static double medians[9], deltas[9];

static void field(int per_region)
{
    int cell, i;
    memset(baseline, 0, sizeof(baseline));
    memset(current, 0, sizeof(current));
    for (cell = 0; cell < 9; ++cell) {
        for (i = 0; i < per_region; ++i) {
            StarRecord *star = baseline + cell * per_region + i;
            star->positive_pixel_count = 10;
            star->x = cell % 3 * 30 + 3 + i * 5;
            star->y = cell / 3 * 30 + 15;
            star->flux = 1000;
            star->hfd = 3 + i * 0.1;
            star->roundness = 1;
            current[cell * per_region + i] = *star;
            current[cell * per_region + i].x += 1;
            current[cell * per_region + i].hfd += cell * 0.1 - 0.2;
        }
    }
}

static void measure(const StarRecord *reference)
{
    CHECK(measure_star_regions(current, reference, 90, 90,
        counts, matched, medians, deltas) == 0);
}

static void absolute_and_matching(void)
{
    int i;
    field(5);
    measure(NULL);
    for (i = 0; i < 9; ++i) {
        CHECK(counts[i] == 5 && matched[i] == 0);
        CHECK(fabs(medians[i] - (3 + i * 0.1)) < 1e-10);
        CHECK(isnan(deltas[i]));
    }
    for (i = 0; i < 45 / 2; ++i) {
        StarRecord swap = current[i];
        current[i] = current[44 - i];
        current[44 - i] = swap;
    }
    measure(baseline);
    for (i = 0; i < 9; ++i) {
        CHECK(counts[i] == 5 && matched[i] == 5);
        CHECK(fabs(deltas[i] - (i * 0.1 - 0.2)) < 1e-10);
    }
}

static void insufficient_and_invalid(void)
{
    int i;
    field(4);
    measure(baseline);
    for (i = 0; i < 9; ++i)
        CHECK(counts[i] == 4 && matched[i] == 4 &&
            isnan(medians[i]) && isnan(deltas[i]));
    for (i = 0; i < 7; ++i) {
        field(5);
        switch (i) {
        case 0: current[0].saturated_pixel_count = 1; break;
        case 1: current[0].hfd = NAN; break;
        case 2: current[0].flux = 0; break;
        case 3: current[0].roundness = 0; break;
        case 4: current[0].x = -1; break;
        case 5: current[0].y = 90; break;
        case 6: current[0].hfd = INFINITY; break;
        }
        measure(baseline);
        CHECK(counts[0] == 4 && isnan(medians[0]) && isnan(deltas[0]));
    }
}

static void changed_population_and_boundaries(void)
{
    field(5);
    current[45] = current[0];
    current[45].x = 15;
    current[45].y = 29;
    current[45].hfd = 15;
    measure(baseline);
    CHECK(counts[0] == 6 && matched[0] == 5);
    CHECK(fabs(deltas[0] + 0.2) < 1e-10);
    field(6);
    baseline[5].x = 29.5;
    current[5].x = 30.5;
    measure(baseline);
    CHECK(counts[0] == 5 && matched[0] == 6);
    CHECK(fabs(deltas[0] + 0.2) < 1e-10);
    field(5);
    current[0].x = 30;
    current[0].y = 60;
    measure(NULL);
    CHECK(counts[0] == 4 && counts[7] == 6);
}

static void ambiguous_matches(void)
{
    StarPosition positions[2] = {{10, 10}, {12, 10}};
    memset(current, 0, sizeof(current));
    current[0].x = 9; current[0].y = 10;
    current[1].x = 11; current[1].y = 10;
    CHECK(match_star(current, 2, positions, 1, 0) == -1);
    current[0].x = 11;
    CHECK(match_star(current, 1, positions, 2, 0) == -1);
    current[0].x = 18;
    CHECK(match_star(current, 1, positions, 1, 0) == 0);
    current[0].x = 19;
    CHECK(match_star(current, 1, positions, 1, 0) == -1);
    field(5);
    current[45] = current[0];
    measure(baseline);
    CHECK(matched[0] == 4 && isnan(deltas[0]));
}

static void capacity_and_contract(void)
{
    int i;
    field(1);
    for (i = 0; i < MAX_STARS; ++i)
        current[i] = baseline[0];
    memset(current + MAX_STARS, 0, sizeof(current[MAX_STARS]));
    measure(NULL);
    CHECK(counts[0] == MAX_STARS && medians[0] == 3);
    current[MAX_STARS] = baseline[0];
    CHECK(measure_star_regions(current, NULL, 90, 90,
        counts, matched, medians, deltas) == -1);
    CHECK(measure_star_regions(NULL, NULL, 90, 90,
        counts, matched, medians, deltas) == -1);
    CHECK(measure_star_regions(baseline, NULL, 0, 90,
        counts, matched, medians, deltas) == -1);
    memset(current, 0, sizeof(current));
    measure(NULL);
    for (i = 0; i < 9; ++i)
        CHECK(counts[i] == 0 && isnan(medians[i]) && isnan(deltas[i]));
}

int main(void)
{
    absolute_and_matching();
    insufficient_and_invalid();
    changed_population_and_boundaries();
    ambiguous_matches();
    capacity_and_contract();
    puts("PASS regional medians, matched deltas, missing coverage, "
        "population changes, boundaries, ties and capacity");
    return 0;
}
