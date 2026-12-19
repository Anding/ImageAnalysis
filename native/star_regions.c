#include "star_regions.h"
#include "star_matching.h"
#include "analysis_parameters.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int usable(const StarRecord *star, uint32_t width, uint32_t height)
{
    return !star->saturated_pixel_count &&
        isfinite(star->flux) && star->flux > 0.0 &&
        isfinite(star->hfd) && star->hfd > 0.0 &&
        isfinite(star->roundness) &&
        star->roundness > 0.0 && star->roundness <= 1.0 &&
        isfinite(star->x) && star->x >= 0.0 && star->x < width &&
        isfinite(star->y) && star->y >= 0.0 && star->y < height;
}

static int region(const StarRecord *star, uint32_t width, uint32_t height)
{
    int column = (int)(star->x * 3.0 / width);
    int row = (int)(star->y * 3.0 / height);
    return (row > 2 ? 2 : row) * 3 + (column > 2 ? 2 : column);
}

static int compare(const void *left, const void *right)
{
    double a = *(const double *)left, b = *(const double *)right;
    return (a > b) - (a < b);
}

static double median(double *values, uint32_t count)
{
    if (count < SENSOR_REGION_MIN_STARS)
        return NAN;
    qsort(values, count, sizeof(*values), compare);
    return count & 1 ? values[count / 2] :
        values[count / 2 - 1] / 2.0 + values[count / 2] / 2.0;
}

static int count_records(const StarRecord *stars)
{
    int count;
    for (count = 0; count <= MAX_STARS; ++count)
        if (!stars[count].positive_pixel_count)
            return count;
    return -1;
}

int CALL measure_star_regions(const StarRecord *current,
    const StarRecord *baseline, uint32_t width, uint32_t height,
    uint32_t *counts, uint32_t *matched, double *medians, double *deltas)
{
    double values[9][MAX_STARS], changes[9][MAX_STARS];
    StarPosition positions[MAX_STARS];
    const StarRecord *references[MAX_STARS];
    int count, baseline_count = 0, identities = 0, i;
    if (!current || !width || !height || !counts || !matched || !medians || !deltas)
        return -1;
    count = count_records(current);
    if (baseline)
        baseline_count = count_records(baseline);
    if (count < 0 || baseline_count < 0)
        return -1;
    memset(counts, 0, 9 * sizeof(*counts));
    memset(matched, 0, 9 * sizeof(*matched));
    for (i = 0; i < count; ++i) {
        int cell;
        if (!usable(current + i, width, height))
            continue;
        cell = region(current + i, width, height);
        values[cell][counts[cell]++] = current[i].hfd;
    }
    for (i = 0; i < baseline_count; ++i) {
        if (!usable(baseline + i, width, height))
            continue;
        positions[identities].x = baseline[i].x;
        positions[identities].y = baseline[i].y;
        references[identities++] = baseline + i;
    }
    for (i = 0; i < identities; ++i) {
        int cell, index = match_star(current, count, positions, identities, i);
        if (index < 0 || !usable(current + index, width, height))
            continue;
        cell = region(references[i], width, height);
        changes[cell][matched[cell]++] = current[index].hfd - references[i]->hfd;
    }
    for (i = 0; i < 9; ++i) {
        medians[i] = median(values[i], counts[i]);
        deltas[i] = median(changes[i], matched[i]);
    }
    return 0;
}
