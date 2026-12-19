#define _CRT_SECURE_NO_WARNINGS
#include "sensor_metrology.h"
#include "analysis_parameters.h"

#include <ctype.h>
#include <locale.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Recorder {
    char *directory;
    FILE *observations;
    _locale_t locale;
    uint32_t sequence;
    int failed;
} Recorder;

static Recorder tilt;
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
    if (run->observations) {
        if (fflush(run->observations) != 0) run->failed = 1;
        if (fclose(run->observations) != 0) run->failed = 1;
        run->observations = NULL;
    }
    free(run->directory);
    run->directory = NULL;
    if (run->locale) _free_locale(run->locale);
    run->locale = NULL;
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
    print(run, file, "{\"schema\":1,\"type\":\"%s\",\"run_uuid\":", type);
    if (json_string(file, directory + begin, length - begin) != 0) run->failed = 1;
    print(run, file, ",\"geometry\":{\"width\":%u,\"height\":%u},"
        "\"coordinates\":{\"origin\":\"zero-based bitmap pixel centres\","
        "\"x\":\"increases with bitmap column\",\"y\":\"increases with bitmap row\","
        "\"units\":\"bitmap pixels; moments pixels squared\","
        "\"sensor_mapping\":\"caller ROI/binning metadata\","
        "\"screw_labels\":%s,"
        "\"positive_rotation\":\"clockwise viewed at adjustment screw head\","
        "\"offset_units\":\"cumulative turns\"},"
        "\"star_retention\":{\"grid_columns\":%d,\"grid_rows\":%d,"
        "\"stars_per_sector\":%d,\"max_stars\":%d,"
        "\"unused_slots_reassigned\":false},"
        "\"implementation\":{\"source\":\"native/sensor_metrology.c\","
        "\"version\":1,\"compiler_msc\":%d,\"build\":\"%s %s\"},"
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

static int add(Recorder *run, const StarRecord *stars, const char *json)
{
    uint32_t count, i;
    char name[48];
    FILE *file;
    if (!run->directory) return SENSOR_METROLOGY_STATE;
    if (run->failed) return SENSOR_METROLOGY_IO;
    if (!stars || !object_envelope(json)) return SENSOR_METROLOGY_INVALID;
    for (count = 0; count <= MAX_STARS; ++count)
        if (!stars[count].positive_pixel_count) break;
    if (count > MAX_STARS) return SENSOR_METROLOGY_INVALID;
    if (run->sequence == UINT32_MAX) {
        run->failed = 1;
        return SENSOR_METROLOGY_IO;
    }
    ++run->sequence;
    snprintf(name, sizeof(name), "stars-%08u.tsv", run->sequence);
    file = open_file(run, name);
    if (!file) {
        run->failed = 1;
        return SENSOR_METROLOGY_IO;
    }
    print(run, file, "positive_pixel_count\tsaturated_pixel_count\tx\ty\tflux\t"
        "hfd\tqxx\tqyy\tqxy\tmax_pixel\troundness\tover_exposed_risk\t"
        "under_exposed_risk\texposure_scale\n");
    for (i = 0; i < count; ++i) {
        const StarRecord *s = &stars[i];
        print(run, file, "%u\t%u\t%.17g\t%.17g\t%.17g\t%.17g\t%.17g\t%.17g\t"
            "%.17g\t%u\t%.17g\t%.17g\t%.17g\t%.17g\n",
            s->positive_pixel_count, s->saturated_pixel_count, s->x, s->y,
            s->flux, s->hfd, s->qxx, s->qyy, s->qxy, (unsigned)s->max_pixel,
            s->roundness, s->over_exposed_risk, s->under_exposed_risk,
            s->exposure_scale);
    }
    if (fflush(file) != 0) run->failed = 1;
    if (fclose(file) != 0) run->failed = 1;
    if (run->failed) return SENSOR_METROLOGY_IO;
    print(run, run->observations, "{\"schema\":1,\"observation\":");
    if (json_object(run->observations, json) != 0) run->failed = 1;
    print(run, run->observations, ",\"star_count\":%u,\"stars_file\":\"%s\"}\n",
        count, name);
    if (fflush(run->observations) != 0) run->failed = 1;
    return run->failed ? SENSOR_METROLOGY_IO : SENSOR_METROLOGY_OK;
}

static int finish(Recorder *run, const char *json)
{
    FILE *file;
    if (!run->directory) return SENSOR_METROLOGY_STATE;
    if (!object_envelope(json)) return SENSOR_METROLOGY_INVALID;
    if (!run->failed) {
        file = open_file(run, "completion.json");
        if (!file) run->failed = 1;
        else {
            print(run, file, "{\"schema\":1,\"completion\":");
            if (json_object(file, json) != 0) run->failed = 1;
            print(run, file, "}\n");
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

EXPORT int CALL add_tilt_point(const StarRecord *stars, const char *observation_json)
{
    return add(&tilt, stars, observation_json);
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
    const char *observation_json)
{
    return add(&backfocus, stars, observation_json);
}

EXPORT int CALL finish_backfocus_computation(const char *completion_json)
{
    return finish(&backfocus, completion_json);
}
