#define _CRT_SECURE_NO_WARNINGS
#include "sensor_metrology.h"
#include "analysis_parameters.h"
#include "hfd_curve.h"
#include "star_matching.h"

#include <ctype.h>
#include <locale.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct SensorPoint {
    double position;
    double hfd[MAX_STARS];
} SensorPoint;

typedef struct SensorAxis {
    StarPosition identities[MAX_STARS];
    unsigned regions[MAX_STARS];
    int tracked;
    SensorPoint *points;
    size_t count, capacity;
} SensorAxis;

typedef struct Recorder {
    char *directory;
    FILE *observations;
    _locale_t locale;
    uint32_t sequence;
    int failed;
    uint32_t width, height;
    int is_tilt;
    SensorAxis axes[2];
} Recorder;

static Recorder tilt = {.is_tilt = 1};
static Recorder backfocus;

static int print(Recorder *run, FILE *file, const char *format, ...)
{
    int result;
    va_list args;
    va_start(args, format);
    result = _vfprintf_l(file, format, run->locale, args);
    va_end(args);
    if (result < 0) run->failed = 1;
    return result;
}

static int put(FILE *file, int c)
{
    return fputc(c, file) == EOF ? SENSOR_METROLOGY_IO : SENSOR_METROLOGY_OK;
}

static int json_string(FILE *file, const char *value, size_t length)
{
    size_t i;
    if (put(file, '"') != 0) return SENSOR_METROLOGY_IO;
    for (i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)value[i];
        if (c == '"' || c == '\\') {
            if (put(file, '\\') != 0) return SENSOR_METROLOGY_IO;
        }
        if (c < 32) {
            if (fprintf(file, "\\u%04x", (unsigned)c) < 0)
                return SENSOR_METROLOGY_IO;
        } else if (put(file, c) != 0) return SENSOR_METROLOGY_IO;
    }
    return put(file, '"');
}

static int object_envelope(const char *json)
{
    size_t length;
    if (!json) return 0;
    while (isspace((unsigned char)*json)) ++json;
    length = strlen(json);
    while (length && isspace((unsigned char)json[length - 1])) --length;
    return length >= 2 && json[0] == '{' && json[length - 1] == '}';
}

static int json_object(FILE *file, const char *json)
{
    int quoted = 0, escaped = 0;
    for (; *json; ++json) {
        unsigned char c = (unsigned char)*json;
        if (quoted || !isspace(c)) {
            if (put(file, c) != 0) return SENSOR_METROLOGY_IO;
        }
        if (escaped) escaped = 0;
        else if (quoted && c == '\\') escaped = 1;
        else if (c == '"') quoted = !quoted;
    }
    return SENSOR_METROLOGY_OK;
}

static FILE *open_file(Recorder *run, const char *name)
{
    size_t size = strlen(run->directory) + strlen(name) + 2;
    char *path = (char *)malloc(size);
    FILE *file;
    if (!path) return NULL;
    snprintf(path, size, "%s\\%s", run->directory, name);
    file = fopen(path, "wx");
    free(path);
    return file;
}

static void close_run(Recorder *run)
{
    int axis;
    if (run->observations) {
        if (fflush(run->observations) != 0) run->failed = 1;
        if (fclose(run->observations) != 0) run->failed = 1;
        run->observations = NULL;
    }
    free(run->directory);
    run->directory = NULL;
    if (run->locale) _free_locale(run->locale);
    run->locale = NULL;
    for (axis = 0; axis < 2; ++axis) {
        free(run->axes[axis].points);
        memset(&run->axes[axis], 0, sizeof(run->axes[axis]));
    }
}

static void write_parameters(Recorder *run, FILE *file)
{
    int first = 1;
#define PARAMETER(name) do { \
    print(run, file, "%s\"" #name "\":%.17g", first ? "" : ",", (double)(name)); \
    first = 0; \
} while (0)
    PARAMETER(MIN_SIGNAL_INCREMENT_ADU);
    PARAMETER(MAD_MULTIPLIER);
    PARAMETER(MIN_COMPONENT_PIXELS);
    PARAMETER(APERTURE_RADIUS_PIXELS);
    PARAMETER(RADIAL_BINS_PER_PIXEL);
    PARAMETER(MIN_HFD_PIXELS);
    PARAMETER(MAX_HFD_PIXELS);
    PARAMETER(ROUNDNESS_WEIGHT);
    PARAMETER(BRIGHTNESS_WEIGHT);
    PARAMETER(DUPLICATE_RADIUS_PIXELS);
    PARAMETER(MATCH_RADIUS_PIXELS);
    PARAMETER(SENSOR_REGION_MIN_STARS);
    PARAMETER(SENSOR_MIN_POSITIONS);
    PARAMETER(SENSOR_MIN_FIT_R_SQUARED);
    PARAMETER(TARGET_PEAK_SIGMA);
    PARAMETER(MIN_NOISE_ADU);
    PARAMETER(SAFE_PEAK_FRACTION);
    PARAMETER(TARGET_PEAK_FRACTION);
    PARAMETER(AF_EXPOSURE_TOP_STARS);
    PARAMETER(AF_EXPOSURE_TARGET_STARS);
    PARAMETER(MAX_EXPOSURE_RISK);
    PARAMETER(MIN_EXPOSURE_CHANGE_FRACTION);
    PARAMETER(MIN_EXPOSURE_US);
    PARAMETER(MAX_EXPOSURE_US);
    PARAMETER(MIN_FOCUS_POSITIONS);
    PARAMETER(MIN_FIT_R_SQUARED);
    PARAMETER(FIT_MAX_ITERATIONS);
    PARAMETER(FIT_RELATIVE_TOLERANCE);
    PARAMETER(FIT_INITIAL_DAMPING);
#undef PARAMETER
}

static int start(Recorder *run, const char *directory, uint32_t width,
    uint32_t height, const char *type)
{
    size_t length, begin;
    FILE *file;
    if (run->directory) return SENSOR_METROLOGY_STATE;
    if (!directory || !*directory || !width || !height)
        return SENSOR_METROLOGY_INVALID;
    memset(run, 0, sizeof(*run));
    run->width = width;
    run->height = height;
    run->is_tilt = strcmp(type, "tilt") == 0;
    length = strlen(directory);
    while (length && (directory[length - 1] == '\\' || directory[length - 1] == '/'))
        --length;
    if (!length) return SENSOR_METROLOGY_INVALID;
    run->directory = (char *)malloc(length + 1);
    run->locale = _create_locale(LC_NUMERIC, "C");
    if (!run->directory || !run->locale) {
        close_run(run);
        return SENSOR_METROLOGY_MEMORY;
    }
    memcpy(run->directory, directory, length);
    run->directory[length] = '\0';
    file = open_file(run, "run.json");
    if (!file) {
        close_run(run);
        return SENSOR_METROLOGY_IO;
    }
    begin = length;
    while (begin && directory[begin - 1] != '\\' && directory[begin - 1] != '/')
        --begin;
    print(run, file, "{\"schema\":2,\"type\":\"%s\",\"run_uuid\":", type);
    if (json_string(file, directory + begin, length - begin) != 0) run->failed = 1;
    print(run, file, ",\"geometry\":{\"width\":%u,\"height\":%u},"
        "\"coordinates\":{\"origin\":\"zero-based bitmap pixel centres\","
        "\"x\":\"increases with bitmap column\",\"y\":\"increases with bitmap row\","
        "\"units\":\"bitmap pixels; moments pixels squared\","
        "\"sensor_mapping\":\"caller ROI/binning metadata\","
        "\"image_corners\":\"TL,TR,BL,BR in the fixed capture view; no preview transform\","
        "\"screw_labels\":%s,"
        "\"positive_rotation\":\"clockwise viewed at adjustment screw head\","
        "\"offset_units\":\"cumulative turns\"},"
        "\"star_retention\":{\"grid_columns\":%d,\"grid_rows\":%d,"
        "\"stars_per_sector\":%d,\"max_stars\":%d,"
        "\"unused_slots_reassigned\":false},"
        "\"implementation\":{\"source\":\"native/sensor_metrology.c\","
        "\"version\":2,\"compiler_msc\":%d,\"build\":\"%s %s\"},"
        "\"analysis_parameters\":{", width, height,
        strcmp(type, "tilt") == 0 ? "[\"TL\",\"TR\",\"BL\",\"BR\"]" : "[\"B1\",\"B2\",\"B3\"]",
        SECTOR_AXIS, SECTOR_AXIS, STARS_PER_SECTOR, MAX_STARS,
        _MSC_VER, __DATE__, __TIME__);
    write_parameters(run, file);
    print(run, file, "}}\n");
    if (fflush(file) != 0) run->failed = 1;
    if (fclose(file) != 0) run->failed = 1;
    if (!run->failed) run->observations = open_file(run, "observations.jsonl");
    if (!run->observations) run->failed = 1;
    if (run->failed) {
        close_run(run);
        return SENSOR_METROLOGY_IO;
    }
    return SENSOR_METROLOGY_OK;
}

static int usable(const Recorder *run, const StarRecord *star)
{
    return !star->saturated_pixel_count && isfinite(star->x) &&
        isfinite(star->y) && star->x >= 0.0 && star->x < run->width &&
        star->y >= 0.0 && star->y < run->height &&
        isfinite(star->flux) && star->flux > 0.0 &&
        isfinite(star->hfd) && star->hfd > 0.0 &&
        isfinite(star->roundness) && star->roundness > 0.0 &&
        star->roundness <= 1.0;
}

static unsigned region(const Recorder *run, const StarRecord *star)
{
    unsigned column = (unsigned)(3.0 * star->x / run->width);
    unsigned row = (unsigned)(3.0 * star->y / run->height);
    return 3 * (row > 2 ? 2 : row) + (column > 2 ? 2 : column);
}

static int pure_position(int is_tilt, int axis, const int32_t *offsets,
    double *position)
{
    int i;
    int64_t coordinate = is_tilt ? offsets[axis == 0 ? 1 : 2] : offsets[0];
    for (i = 0; i < (is_tilt ? 4 : 3); ++i) {
        int sign = !is_tilt ? 1 : (axis == 0 ? (i & 1 ? 1 : -1) :
            (i < 2 ? -1 : 1));
        if ((int64_t)offsets[i] != coordinate * sign) return 0;
    }
    *position = (double)coordinate / 100.0;
    return 1;
}

static int retain_point(Recorder *run, SensorAxis *axis, const StarRecord *stars,
    int count, double position)
{
    size_t index;
    int i;
    SensorPoint *point;
    StarPosition next_positions[MAX_STARS];
    if (!axis->tracked) {
        for (i = 0; i < count; ++i) {
            if (usable(run, stars + i)) {
                int identity = axis->tracked++;
                axis->identities[identity].x = stars[i].x;
                axis->identities[identity].y = stars[i].y;
                axis->regions[identity] = region(run, stars + i);
            }
        }
    }
    for (index = 0; index < axis->count; ++index)
        if (axis->points[index].position >= position) break;
    if (index == axis->count || axis->points[index].position != position) {
        if (axis->count == axis->capacity) {
            size_t capacity = axis->capacity ? axis->capacity * 2 : 32;
            SensorPoint *points;
            if (capacity < axis->capacity || capacity > SIZE_MAX / sizeof(*points))
                return SENSOR_METROLOGY_MEMORY;
            points = (SensorPoint *)realloc(axis->points, capacity * sizeof(*points));
            if (!points) return SENSOR_METROLOGY_MEMORY;
            axis->points = points; axis->capacity = capacity;
        }
        memmove(axis->points + index + 1, axis->points + index,
            (axis->count - index) * sizeof(*axis->points));
        ++axis->count;
    }
    point = axis->points + index;
    memset(point, 0, sizeof(*point));
    point->position = position;
    memcpy(next_positions, axis->identities, sizeof(next_positions));
    for (i = 0; i < axis->tracked; ++i) {
        int match = match_star(stars, count, axis->identities, axis->tracked, i);
        if (match >= 0 && usable(run, stars + match)) {
            point->hfd[i] = stars[match].hfd;
            next_positions[i].x = stars[match].x;
            next_positions[i].y = stars[match].y;
        }
    }
    /* Advance all centroids together, as autofocus does; freeze entry regions. */
    memcpy(axis->identities, next_positions, sizeof(next_positions));
    return SENSOR_METROLOGY_OK;
}

static int add(Recorder *run, const StarRecord *stars, int axis,
    const int32_t *offsets, const char *json)
{
    int count, included, status;
    double position = 0.0;
    if (!run->directory) return SENSOR_METROLOGY_STATE;
    if (run->failed) return SENSOR_METROLOGY_IO;
    if (!stars || !offsets || !object_envelope(json) ||
        (run->is_tilt ? (axis < 0 || axis > 1) : axis != 2))
        return SENSOR_METROLOGY_INVALID;
    for (count = 0; count <= MAX_STARS; ++count)
        if (!stars[count].positive_pixel_count) break;
    if (count > MAX_STARS) return SENSOR_METROLOGY_INVALID;
    if (run->sequence == UINT32_MAX) return SENSOR_METROLOGY_STATE;
    included = pure_position(run->is_tilt, axis, offsets, &position);
    if (included) {
        status = retain_point(run, &run->axes[run->is_tilt ? axis : 0],
            stars, count, position);
        if (status) return status;
    }
    ++run->sequence;
    print(run, run->observations, "{\"schema\":2,\"observation\":");
    if (json_object(run->observations, json) != 0) run->failed = 1;
    print(run, run->observations, ",\"star_count\":%d,\"fit_included\":%s}\n",
        count, included ? "true" : "false");
    if (fflush(run->observations) != 0) run->failed = 1;
    return run->failed ? SENSOR_METROLOGY_IO : SENSOR_METROLOGY_OK;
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

static int fit_axis(const SensorAxis *axis, HfdCurve *curves, unsigned *regions,
    uint32_t *counts, double *optima, int *fitted)
{
    double regional[9][MAX_STARS], *storage, *x, *y;
    int identity, cell;
    *fitted = 0;
    memset(counts, 0, 9 * sizeof(*counts));
    for (cell = 0; cell < 9; ++cell) optima[cell] = NAN;
    if (axis->count < SENSOR_MIN_POSITIONS) return 0;
    if (axis->count > SIZE_MAX / (2 * sizeof(double)))
        return SENSOR_METROLOGY_MEMORY;
    storage = (double *)malloc(2 * axis->count * sizeof(double));
    if (!storage) return SENSOR_METROLOGY_MEMORY;
    x = storage; y = storage + axis->count;
    for (identity = 0; identity < axis->tracked; ++identity) {
        size_t i, count = 0;
        HfdCurve curve;
        for (i = 0; i < axis->count; ++i) {
            if (axis->points[i].hfd[identity] > 0.0) {
                x[count] = axis->points[i].position;
                y[count++] = axis->points[i].hfd[identity];
            }
        }
        if (fit_hfd_curve(x, y, count, SENSOR_MIN_POSITIONS,
            SENSOR_MIN_FIT_R_SQUARED, &curve)) {
            unsigned r = axis->regions[identity];
            curves[*fitted] = curve;
            regions[(*fitted)++] = r;
            regional[r][counts[r]++] = curve.focus;
        }
    }
    free(storage);
    for (cell = 0; cell < 9; ++cell)
        if (counts[cell] >= SENSOR_REGION_MIN_STARS)
            optima[cell] = median(regional[cell], counts[cell]);
    return 0;
}

static int tilt_mode(const uint32_t *counts, const double *optima, int axis,
    double *mode)
{
    double midpoints[3];
    int i;
    for (i = 0; i < 3; ++i) {
        int a = axis == 0 ? i * 3 : i;
        int b = axis == 0 ? i * 3 + 2 : i + 6;
        if (counts[a] < SENSOR_REGION_MIN_STARS ||
            counts[b] < SENSOR_REGION_MIN_STARS) return 0;
        midpoints[i] = optima[a] / 2.0 + optima[b] / 2.0;
    }
    *mode = median(midpoints, 3);
    return isfinite(*mode);
}

static double outer_derivative(const HfdCurve *curves, const unsigned *regions,
    int fitted, const uint32_t *counts, double position)
{
    double derivative = 0.0;
    int i;
    for (i = 0; i < fitted; ++i) {
        const HfdCurve *curve = curves + i;
        double offset;
        if (regions[i] == 4) continue;
        offset = curve->slope * (position - curve->focus);
        derivative += curve->slope * offset /
            hypot(curve->minimum_hfd, offset) / counts[regions[i]];
    }
    return derivative / 8.0;
}

static int result(Recorder *run, double *turns, uint32_t *counts, double *optima)
{
    HfdCurve curves[MAX_STARS];
    unsigned regions[MAX_STARS];
    double modes[2], lower = -HUGE_VAL, upper = HUGE_VAL;
    int axis, fitted = 0, status, complete = 1, i;
    if (!turns || !counts || !optima) return SENSOR_METROLOGY_INVALID;
    for (i = 0; i < (run->is_tilt ? 4 : 3); ++i) turns[i] = NAN;
    memset(counts, 0, (run->is_tilt ? 18 : 9) * sizeof(*counts));
    for (i = 0; i < (run->is_tilt ? 18 : 9); ++i) optima[i] = NAN;
    if (!run->directory) return SENSOR_METROLOGY_STATE;
    if (run->failed) return SENSOR_METROLOGY_IO;
    for (axis = 0; axis < (run->is_tilt ? 2 : 1); ++axis) {
        status = fit_axis(run->axes + axis, curves, regions, counts + 9 * axis,
            optima + 9 * axis, &fitted);
        if (status) return status;
        if (run->is_tilt) {
            if (!tilt_mode(counts + 9 * axis, optima + 9 * axis, axis,
                modes + axis)) complete = 0;
            else {
                lower = -HUGE_VAL; upper = HUGE_VAL;
                for (i = 0; i < fitted; ++i) {
                    if (axis == 0 ? regions[i] % 3 == 1 : regions[i] / 3 == 1)
                        continue;
                    lower = fmax(lower, curves[i].lower);
                    upper = fmin(upper, curves[i].upper);
                }
                if (!(modes[axis] > lower && modes[axis] < upper)) complete = 0;
            }
        }
    }
    if (run->is_tilt) {
        if (!complete) return SENSOR_METROLOGY_INSUFFICIENT;
        turns[0] = -modes[0] - modes[1];
        turns[1] = modes[0] - modes[1];
        turns[2] = -modes[0] + modes[1];
        turns[3] = modes[0] + modes[1];
        return 0;
    }
    for (i = 0; i < 9; ++i)
        if (i != 4 && counts[i] < SENSOR_REGION_MIN_STARS)
            return SENSOR_METROLOGY_INSUFFICIENT;
    for (i = 0; i < fitted; ++i) {
        if (regions[i] == 4) continue;
        lower = fmax(lower, curves[i].lower);
        upper = fmin(upper, curves[i].upper);
    }
    if (!(upper > lower) || !(outer_derivative(curves, regions, fitted,
        counts, lower) < 0.0) || !(outer_derivative(curves, regions, fitted,
        counts, upper) > 0.0)) return SENSOR_METROLOGY_INSUFFICIENT;
    /* Positive-HFD hyperbolas are convex. Equal regional means give a
     * monotone derivative, so bisection finds the unique bounded minimum.
     */
    for (i = 0; i < 80; ++i) {
        double middle = lower / 2.0 + upper / 2.0;
        if (outer_derivative(curves, regions, fitted, counts, middle) < 0.0)
            lower = middle;
        else upper = middle;
    }
    turns[0] = turns[1] = turns[2] = lower / 2.0 + upper / 2.0;
    return 0;
}

static void numbers(Recorder *run, FILE *file, const double *values, int count)
{
    int i;
    print(run, file, "[");
    for (i = 0; i < count; ++i) {
        if (i) print(run, file, ",");
        if (isfinite(values[i])) print(run, file, "%.17g", values[i]);
        else print(run, file, "null");
    }
    print(run, file, "]");
}

static int finish(Recorder *run, const char *json)
{
    FILE *file;
    double turns[4], optima[18];
    uint32_t counts[18];
    int i, status;
    if (!run->directory) return SENSOR_METROLOGY_STATE;
    if (!object_envelope(json)) return SENSOR_METROLOGY_INVALID;
    status = result(run, turns, counts, optima);
    if (status == SENSOR_METROLOGY_MEMORY) {
        close_run(run);
        return status;
    }
    if (!run->failed) {
        file = open_file(run, "completion.json");
        if (!file) run->failed = 1;
        else {
            print(run, file, "{\"schema\":2,\"completion\":");
            if (json_object(file, json) != 0) run->failed = 1;
            print(run, file, ",\"result\":{\"valid\":%s,\"screw_turns\":",
                status == 0 ? "true" : "false");
            numbers(run, file, turns, run->is_tilt ? 4 : 3);
            print(run, file, ",\"regional_best_turns\":");
            numbers(run, file, optima, run->is_tilt ? 18 : 9);
            print(run, file, ",\"fitted_stars\":[");
            for (i = 0; i < (run->is_tilt ? 18 : 9); ++i)
                print(run, file, "%s%u", i ? "," : "", counts[i]);
            print(run, file, "]}}\n");
            if (fflush(file) != 0) run->failed = 1;
            if (fclose(file) != 0) run->failed = 1;
        }
    }
    close_run(run);
    return run->failed ? SENSOR_METROLOGY_IO : SENSOR_METROLOGY_OK;
}

EXPORT int CALL start_tilt_computation(const char *directory,
    uint32_t width, uint32_t height)
{
    return start(&tilt, directory, width, height, "tilt");
}

EXPORT int CALL add_tilt_point(const StarRecord *stars, int32_t axis,
    const int32_t *offsets, const char *observation_json)
{
    return add(&tilt, stars, axis, offsets, observation_json);
}

EXPORT int CALL get_tilt_result(double *turns, uint32_t *counts, double *optima)
{
    return result(&tilt, turns, counts, optima);
}
EXPORT int CALL finish_tilt_computation(const char *completion_json)
{
    return finish(&tilt, completion_json);
}

EXPORT int CALL start_backfocus_computation(const char *directory,
    uint32_t width, uint32_t height)
{
    return start(&backfocus, directory, width, height, "backfocus");
}

EXPORT int CALL add_backfocus_point(const StarRecord *stars,
    int32_t axis, const int32_t *offsets, const char *observation_json)
{
    return add(&backfocus, stars, axis, offsets, observation_json);
}

EXPORT int CALL get_backfocus_result(double *turns, uint32_t *counts, double *optima)
{
    return result(&backfocus, turns, counts, optima);
}
EXPORT int CALL finish_backfocus_computation(const char *completion_json)
{
    return finish(&backfocus, completion_json);
}
