#include "focus_curve.h"
#include "analysis_parameters.h"
#include "star_matching.h"
#include "hfd_curve.h"

#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct FocusPoint {
    int32_t position;
    double hfd[MAX_STARS];
} FocusPoint;

typedef struct Identity {
    double x, y, quality, weight;
} Identity;

typedef struct Trial {
    int valid;
    int32_t position;
    int low_risk, samples;
    double risk_cost;
    double hfd[MAX_STARS];
    double x[MAX_STARS], y[MAX_STARS];
    unsigned char seen[MAX_STARS];
} Trial;

typedef HfdCurve FitResult;

static struct {
    int active, selected, tracked;
    double half_width, half_height;
    Identity identities[MAX_STARS];
    FocusPoint *points;
    size_t count, capacity;
    Trial trial;
} run;

static void reset(void)
{
    free(run.points);
    memset(&run, 0, sizeof(run));
}

int CALL start_computation(uint32_t width, uint32_t height)
{
    reset();
    if (width < 2 || height < 2)
        return -1;
    run.active = 1;
    run.half_width = (width - 1.0) / 2.0;
    run.half_height = (height - 1.0) / 2.0;
    return 0;
}

static int finite_centroid(const StarRecord *star)
{
    return isfinite(star->x) && isfinite(star->y);
}

static int valid_risk(const StarRecord *star)
{
    return isfinite(star->over_exposed_risk) &&
        isfinite(star->under_exposed_risk) &&
        star->over_exposed_risk >= 0.0 && star->over_exposed_risk <= 1.0 &&
        star->under_exposed_risk >= 0.0 && star->under_exposed_risk <= 1.0;
}

static int valid_scale(const StarRecord *star)
{
    return isfinite(star->exposure_scale) && star->exposure_scale > 0.0;
}

static int exposure_direction(const StarRecord *star)
{
    int over, under;
    if (!valid_risk(star) || !valid_scale(star))
        return 0;
    over = star->over_exposed_risk > MAX_EXPOSURE_RISK &&
        star->exposure_scale < 1.0;
    under = star->under_exposed_risk > MAX_EXPOSURE_RISK &&
        star->exposure_scale > 1.0;
    if (over && under)
        return star->over_exposed_risk >= star->under_exposed_risk ? -1 : 1;
    return over ? -1 : (under ? 1 : 0);
}

static int valid_sample(const StarRecord *star)
{
    return isfinite(star->hfd) && star->hfd > 0.0;
}

static double clamp_double(double value, double low, double high)
{
    return value < low ? low : (value > high ? high : value);
}

static int compare_double(const void *left, const void *right)
{
    double a = *(const double *)left, b = *(const double *)right;
    return (a > b) - (a < b);
}

static double median(double *values, size_t count)
{
    qsort(values, count, sizeof(*values), compare_double);
    return count & 1 ? values[count / 2] :
        values[count / 2 - 1] / 2.0 + values[count / 2] / 2.0;
}

typedef struct WeightedValue {
    double value, weight;
} WeightedValue;

static int compare_weighted_value(const void *left, const void *right)
{
    const WeightedValue *a = left, *b = right;
    return (a->value > b->value) - (a->value < b->value);
}

/* Preserve the value/weight association and leave the caller's arrays intact.
 * At an exact half-weight split, use the midpoint of the two bounding values.
 */
static double weighted_median(const double *values, const double *weights, size_t count)
{
    WeightedValue ordered[MAX_STARS];
    double total = 0.0, cumulative = 0.0;
    size_t i;
    for (i = 0; i < count; ++i) {
        ordered[i].value = values[i];
        ordered[i].weight = weights[i];
        total += weights[i];
    }
    qsort(ordered, count, sizeof(*ordered), compare_weighted_value);
    for (i = 0; i < count; ++i) {
        cumulative += ordered[i].weight;
        if (cumulative >= total / 2.0) {
            if (cumulative == total / 2.0 && i + 1 < count)
                return ordered[i].value / 2.0 + ordered[i + 1].value / 2.0;
            return ordered[i].value;
        }
    }
    return ordered[count - 1].value;
}

static int record_count(const StarRecord *stars)
{
    int count = 0;
    while (count < MAX_STARS && stars[count].positive_pixel_count != 0)
        ++count;
    return count;
}

static int duplicate_centroid(const StarRecord *stars, int index, int count)
{
    int i;
    double radius2 = DUPLICATE_RADIUS_PIXELS * DUPLICATE_RADIUS_PIXELS;
    for (i = 0; i < index && i < count; ++i) {
        double dx, dy;
        if (!finite_centroid(stars + i))
            continue;
        dx = stars[index].x - stars[i].x;
        dy = stars[index].y - stars[i].y;
        if (dx * dx + dy * dy <= radius2)
            return 1;
    }
    return 0;
}

static int collect_candidates(const StarRecord *stars, Identity *identities,
    int *record_indices, int count)
{
    int candidate_indices[MAX_STARS];
    double fluxes[MAX_STARS];
    double flux_median;
    int i, candidates = 0;

    for (i = 0; i < count; ++i) {
        if (finite_centroid(stars + i) && isfinite(stars[i].flux) &&
            stars[i].flux > 0.0 && isfinite(stars[i].roundness) &&
            !duplicate_centroid(stars, i, count))
            candidate_indices[candidates++] = i;
    }
    if (candidates == 0)
        return 0;
    for (i = 0; i < candidates; ++i)
        fluxes[i] = stars[candidate_indices[i]].flux;
    flux_median = median(fluxes, (size_t)candidates);
    for (i = 0; i < candidates; ++i) {
        int index = candidate_indices[i];
        double roundness, brightness;
        roundness = clamp_double(stars[index].roundness, 0.0, 1.0);
        brightness = clamp_double(stars[index].flux / (2.0 * flux_median), 0.0, 1.0);
        identities[i].x = stars[index].x;
        identities[i].y = stars[index].y;
        identities[i].quality =
            ROUNDNESS_WEIGHT * roundness + BRIGHTNESS_WEIGHT * brightness;
        /* Freeze spatial influence at entry; tracking may later move x/y. */
        {
            double u = (stars[index].x - run.half_width) / run.half_width;
            double v = (stars[index].y - run.half_height) / run.half_height;
            identities[i].weight = 1.0 / (1.0 + u * u + v * v);
        }
        if (record_indices)
            record_indices[i] = index;
    }
    return candidates;
}

static void sort_indices_by_quality(Identity *identities, int *indices,
    int count)
{
    int i, j;
    for (i = 1; i < count; ++i) {
        int index = indices[i];
        Identity key = identities[i];
        j = i;
        while (j > 0 && identities[j - 1].quality < key.quality) {
            identities[j] = identities[j - 1];
            indices[j] = indices[j - 1];
            --j;
        }
        identities[j] = key;
        indices[j] = index;
    }
}

static uint32_t bounded_exposure(uint32_t exposure)
{
    if (exposure < MIN_EXPOSURE_US)
        return MIN_EXPOSURE_US;
    if (exposure > MAX_EXPOSURE_US)
        return MAX_EXPOSURE_US;
    return exposure;
}

static int recommend_exposure(const StarRecord *stars, const int *indices,
    int count, int top_count, int baseline, int low_risk, uint32_t *exposure)
{
    double scales[MAX_STARS], target;
    double over_weight = 0.0, under_weight = 0.0;
    uint32_t current = bounded_exposure(*exposure), recommended;
    int i, used = 0, needed = AF_EXPOSURE_TARGET_STARS - low_risk;
    int over_count = 0, under_count = 0, choose_under;

    if (!baseline && needed <= 0)
        return 0;
    if (baseline)
        needed = AF_EXPOSURE_TARGET_STARS;
    for (i = 0; i < count && i < top_count; ++i) {
        const StarRecord *star = stars + indices[i];
        if (!valid_scale(star))
            continue;
        if (baseline) {
            scales[used++] = star->exposure_scale;
            if (used == needed)
                break;
            continue;
        }
        if (!valid_risk(star))
            continue;
        if (exposure_direction(star) < 0) {
            ++over_count;
            over_weight += star->over_exposed_risk;
        }
        if (exposure_direction(star) > 0) {
            ++under_count;
            under_weight += star->under_exposed_risk;
        }
    }
    if (baseline) {
        if (used == 0)
            return 0;
        target = median(scales, (size_t)used);
    } else {
        if (over_count == 0 && under_count == 0)
            return 0;
        choose_under = under_count > over_count ||
            (under_count == over_count && under_weight > over_weight);
        used = 0;
        for (i = 0; i < count && i < top_count &&
            used < needed; ++i) {
            const StarRecord *star = stars + indices[i];
            int direction = exposure_direction(star);
            if ((choose_under && direction > 0) ||
                (!choose_under && direction < 0))
                scales[used++] = star->exposure_scale;
        }
        if (used == 0)
            return 0;
        target = median(scales, (size_t)used);
    }
    target = clamp_double((double)current * target,
        (double)MIN_EXPOSURE_US, (double)MAX_EXPOSURE_US);
    recommended = (uint32_t)floor(target + 0.5);
    if (recommended == current ||
        fabs((double)recommended - current) / current <
            MIN_EXPOSURE_CHANGE_FRACTION) {
        *exposure = current;
        return 0;
    }
    *exposure = recommended;
    return 1;
}

int CALL select_focus_stars(const StarRecord *stars, uint32_t *exposure)
{
    Identity candidates[MAX_STARS];
    int indices[MAX_STARS], count, i, selected, top_count;
    uint32_t bounded;

    if (!run.active || run.selected || !stars || !exposure)
        return -1;
    run.selected = 1;
    count = record_count(stars);
    selected = collect_candidates(stars, candidates, indices, count);
    if (selected == 0)
        return -1;
    sort_indices_by_quality(candidates, indices, selected);
    run.tracked = selected;
    for (i = 0; i < selected; ++i)
        run.identities[i] = candidates[i];

    bounded = bounded_exposure(*exposure);
    *exposure = bounded;
    top_count = AF_EXPOSURE_TOP_STARS;
    if (top_count > selected)
        top_count = selected;
    (void)recommend_exposure(stars, indices, top_count, top_count, 1, 0,
        exposure);
    return 0;
}

static int better_trial(const Trial *candidate, const Trial *best)
{
    if (!best->valid)
        return 1;
    if (candidate->low_risk != best->low_risk)
        return candidate->low_risk > best->low_risk;
    if (candidate->risk_cost != best->risk_cost)
        return candidate->risk_cost < best->risk_cost;
    return candidate->samples > best->samples;
}

int CALL add_focus_point(const StarRecord *stars, int32_t position,
    uint32_t *exposure)
{
    int indices[MAX_STARS], low_risk = 0, count, i;
    StarPosition positions[MAX_STARS];
    Trial candidate;
    int exposure_changed;
    uint32_t original_exposure;

    if (!run.active || !run.selected || !stars || !exposure)
        return -1;
    original_exposure = *exposure;
    *exposure = bounded_exposure(*exposure);
    count = record_count(stars);
    memset(&candidate, 0, sizeof(candidate));
    candidate.position = position;
    for (i = 0; i < run.tracked; ++i) {
        positions[i].x = run.identities[i].x;
        positions[i].y = run.identities[i].y;
    }
    for (i = 0; i < run.tracked; ++i) {
        int index = match_star(stars, count, positions, run.tracked, i);
        indices[i] = index;
        if (index < 0)
            continue;
        candidate.seen[i] = 1;
        candidate.x[i] = stars[index].x;
        candidate.y[i] = stars[index].y;
        if (valid_sample(stars + index)) {
            candidate.hfd[i] = stars[index].hfd;
            ++candidate.samples;
            if (valid_risk(stars + index)) {
                candidate.risk_cost += stars[index].over_exposed_risk +
                    stars[index].under_exposed_risk;
                if (stars[index].over_exposed_risk <= MAX_EXPOSURE_RISK &&
                    stars[index].under_exposed_risk <= MAX_EXPOSURE_RISK)
                    ++low_risk;
            } else {
                candidate.risk_cost += 2.0;
            }
        }
    }
    if (candidate.samples == 0)
        return -1;
    candidate.risk_cost += 2.0 * (run.tracked - candidate.samples);
    candidate.low_risk = low_risk;
    candidate.valid = 1;
    if (better_trial(&candidate, &run.trial))
        run.trial = candidate;

    count = 0;
    for (i = 0; i < run.tracked && count < MAX_STARS; ++i) {
        if (indices[i] >= 0)
            indices[count++] = indices[i];
    }
    {
        int top_count = AF_EXPOSURE_TOP_STARS;
        if (top_count > count)
            top_count = count;
        exposure_changed = recommend_exposure(stars, indices, count,
            top_count, 0, low_risk, exposure);
    }
    return exposure_changed || original_exposure != *exposure ? 1 : 0;
}

static int commit_trial(void)
{
    FocusPoint *grown;
    size_t capacity;
    int i;
    if (!run.trial.valid)
        return -1;
    if (run.count == run.capacity) {
        capacity = run.capacity ? run.capacity * 2 : 16;
        if (capacity < run.capacity || capacity > SIZE_MAX / sizeof(*grown))
            return -1;
        grown = (FocusPoint *)realloc(run.points, capacity * sizeof(*grown));
        if (!grown)
            return -1;
        run.points = grown;
        run.capacity = capacity;
    }
    memset(&run.points[run.count], 0, sizeof(run.points[run.count]));
    run.points[run.count].position = run.trial.position;
    for (i = 0; i < run.tracked; ++i) {
        run.points[run.count].hfd[i] = run.trial.hfd[i];
        if (run.trial.seen[i]) {
            run.identities[i].x = run.trial.x[i];
            run.identities[i].y = run.trial.y[i];
        }
    }
    ++run.count;
    memset(&run.trial, 0, sizeof(run.trial));
    return 0;
}

int CALL finish_focus_point(void)
{
    if (!run.active || !run.selected)
        return -1;
    if (!run.trial.valid)
        return -1;
    return commit_trial();
}

typedef struct CurveSample {
    double x, y;
} CurveSample;

static int sample_order(const void *left, const void *right)
{
    double a = ((const CurveSample *)left)->x;
    double b = ((const CurveSample *)right)->x;
    return (a > b) - (a < b);
}

static int fit_identity(int identity, FitResult *result)
{
    CurveSample *samples;
    double *storage, *positions, *values;
    size_t count = 0, combined = 0, i, j;
    int fitted;

    for (i = 0; i < run.count; ++i) {
        if (run.points[i].hfd[identity] > 0.0)
            ++count;
    }
    if (count < MIN_FOCUS_POSITIONS ||
        count > SIZE_MAX / sizeof(*samples) ||
        count > SIZE_MAX / (2 * sizeof(*storage)))
        return 0;
    samples = (CurveSample *)malloc(count * sizeof(*samples));
    storage = (double *)malloc(2 * count * sizeof(*storage));
    if (!samples || !storage) {
        free(samples);
        free(storage);
        return 0;
    }
    positions = storage;
    values = storage + count;
    for (i = 0, j = 0; i < run.count; ++i) {
        if (run.points[i].hfd[identity] > 0.0) {
            samples[j].x = run.points[i].position;
            samples[j].y = run.points[i].hfd[identity];
            ++j;
        }
    }
    qsort(samples, count, sizeof(*samples), sample_order);
    for (i = 0; i < count;) {
        double sum = 0.0;
        size_t repeats = 0;
        j = i;
        while (j < count && samples[j].x == samples[i].x) {
            sum += samples[j++].y;
            ++repeats;
        }
        positions[combined] = samples[i].x;
        values[combined] = sum / repeats;
        ++combined;
        i = j;
    }
    free(samples);
    fitted = fit_hfd_curve(positions, values, combined, MIN_FOCUS_POSITIONS, MIN_FIT_R_SQUARED, result);
    free(storage);
    return fitted;
}

int CALL finish_computation(int32_t *best_focus, uint32_t *error)
{
    FitResult results[MAX_STARS];
    double focuses[MAX_STARS], deviations[MAX_STARS], uncertainties[MAX_STARS];
    double weights[MAX_STARS];
    double central, spread, uncertainty, rounded;
    size_t count = 0, i;
    int identity, status = -1;

    if (error)
        *error = UINT32_MAX;
    if (!run.active)
        return -1;
    if (run.trial.valid && commit_trial() != 0)
        goto done;
    if (!best_focus || !error || !run.selected)
        goto done;
    for (identity = 0; identity < run.tracked; ++identity) {
        if (fit_identity(identity, &results[count])) {
            focuses[count] = results[count].focus;
            uncertainties[count] = results[count].uncertainty;
            weights[count] = run.identities[identity].weight;
            ++count;
        }
    }
    if (count == 0)
        goto done;
    central = weighted_median(focuses, weights, count);
    for (i = 0; i < count; ++i)
        deviations[i] = fabs(focuses[i] - central);
    spread = 1.4826 * weighted_median(deviations, weights, count);
    uncertainty = ceil(fmax(1.0,
        fmax(weighted_median(uncertainties, weights, count), spread)));
    rounded = round(central);
    if (!isfinite(rounded) || rounded < INT32_MIN || rounded > INT32_MAX ||
        !isfinite(uncertainty) || uncertainty > UINT32_MAX)
        goto done;
    *best_focus = (int32_t)rounded;
    *error = (uint32_t)uncertainty;
    status = 0;
done:
    reset();
    return status;
}
