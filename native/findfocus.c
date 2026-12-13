#include "findfocus.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static struct {
    int active, has_best;
    int32_t lower, upper, increment, best;
    double score;
} sweep;

int CALL start_findfocus(int32_t lower_limit, int32_t upper_limit,
    int32_t increment)
{
    memset(&sweep, 0, sizeof(sweep));
    if (lower_limit > upper_limit || increment <= 0)
        return -1;
    sweep.active = 1;
    sweep.lower = lower_limit;
    sweep.upper = upper_limit;
    sweep.increment = increment;
    return 0;
}

static int compare_score(const void *a, const void *b)
{
    double left = *(const double *)a, right = *(const double *)b;
    return (left > right) - (left < right);
}

int CALL add_findfocus_point(const StarRecord *stars, int32_t position)
{
    double values[MAX_STARS], median, score;
    int i, count = 0;
    if (!sweep.active || !stars || position < sweep.lower || position > sweep.upper)
        return -1;
    for (i = 0; i < MAX_STARS && stars[i].positive_pixel_count; ++i) {
        double hfd = stars[i].hfd, roundness = stars[i].roundness, value;
        if (!isfinite(hfd) || hfd <= 0.0 ||
            !isfinite(roundness) || roundness <= 0.0 || roundness > 1.0)
            continue;
        value = (roundness / hfd) / hfd;
        if (isfinite(value) && value > 0.0)
            values[count++] = value;
    }
    if (!count)
        return 0;
    qsort(values, (size_t)count, sizeof(values[0]), compare_score);
    median = values[count / 2];
    if (!(count % 2))
        median = 0.5 * values[count / 2 - 1] + 0.5 * median;
    /* A common scale keeps the ranking finite even for very small valid HFDs. */
    score = median * ((double)count / MAX_STARS);
    if (!sweep.has_best || score > sweep.score) {
        sweep.has_best = 1;
        sweep.best = position;
        sweep.score = score;
    }
    return 0;
}

int CALL finish_findfocus(int32_t *best, int32_t *start,
    int32_t *end, int32_t *increment)
{
    int64_t lower, upper;
    int valid = sweep.active && sweep.has_best && best && start && end && increment;
    if (!valid) {
        memset(&sweep, 0, sizeof(sweep));
        return -1;
    }
    lower = (int64_t)sweep.best - sweep.increment / 2;
    upper = (int64_t)sweep.best + sweep.increment / 2;
    *best = sweep.best;
    *start = lower < sweep.lower ? sweep.lower : (int32_t)lower;
    *end = upper > sweep.upper ? sweep.upper : (int32_t)upper;
    *increment = sweep.increment / 5;
    if (*increment < 1)
        *increment = 1;
    memset(&sweep, 0, sizeof(sweep));
    return 0;
}
