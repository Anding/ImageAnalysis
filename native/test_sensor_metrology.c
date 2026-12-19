#define _CRT_SECURE_NO_WARNINGS
#include "sensor_metrology.h"
#include <direct.h>
#include <locale.h>
#include <math.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); \
} } while (0)

static StarRecord stars[MAX_STARS + 1];
static char root[256];
static int32_t offsets[4];
static double turns[4], optima[18];
static uint32_t counts[18];
static const char *observation =
    "{\n\"event\":7,\"image_path\":\"retained\\\\image.fits\","
    "\"note\":\"quote: \\\" newline: \\n\",\"autofocus_accepted\":true\n}";
static const char *completion = "{\"status\":\"completed\",\"final_offsets\":[0,0,0,0]}";

static void directory(char *path, const char *name)
{
    CHECK(snprintf(path, 512, "%s\\%s", root, name) > 0);
    CHECK(_mkdir(path) == 0);
}

static void coordinates(int axis, int position)
{
    int i;
    for (i = 0; i < (axis == 2 ? 3 : 4); ++i)
        offsets[i] = position * (axis == 2 ? 1 :
            axis == 0 ? (i & 1 ? 1 : -1) : (i < 2 ? -1 : 1));
}

static int field(int axis, double position, int density)
{
    int region, i, count = 0;
    memset(stars, 0, sizeof(stars));
    for (region = 0; region < 9; ++region) {
        for (i = 0; i < (density && region == 0 ? 10 : 5); ++i) {
            StarRecord *star = stars + count++;
            double optimum;
            star->positive_pixel_count = 10;
            star->x = 30 + region % 3 * 100 + i * 12;
            /* Extra stars use a second row within the same region. */
            if (i >= 5) star->x = 30 + region % 3 * 100 + (i - 5) * 12;
            star->y = 30 + region / 3 * 100 + (i >= 5 ? 20 : 0);
            star->flux = 1000; star->roundness = 1;
            if (axis == 0)
                optimum = 0.4 + (region % 3 == 0 ? 0.5 : -0.5);
            else if (axis == 1)
                optimum = -0.3 + (region / 3 == 0 ? 0.5 : -0.5);
            else
                optimum = region == 4 ? -1.2 :
                    density ? (region == 0 ? 0.8 : 0.2) : 0.35;
            star->hfd = hypot(2.0, 3.0 * (position - optimum));
        }
    }
    return count;
}

static void tilt_solution(void)
{
    char path[512];
    int axis, point, i;
    directory(path, "tilt");
    CHECK(start_tilt_computation(path, 300, 300) == 0);
    CHECK(start_tilt_computation(path, 300, 300) == SENSOR_METROLOGY_STATE);
    CHECK(get_tilt_result(turns, counts, optima) == SENSOR_METROLOGY_INSUFFICIENT);
    CHECK(isnan(turns[0]) && counts[0] == 0);
    for (axis = 0; axis < 2; ++axis) {
        for (point = -8; point <= 8; ++point) {
            coordinates(axis, point * 25);
            field(axis, point / 4.0, 0);
            /* Changing discovery order must not change tracked identities. */
            if (point & 1) {
                StarRecord swap = stars[0]; stars[0] = stars[44]; stars[44] = swap;
            }
            CHECK(add_tilt_point(stars, axis, offsets, observation) == 0);
        }
    }
    CHECK(get_tilt_result(turns, counts, optima) == 0);
    CHECK(fabs(turns[0] + 0.1) < 1e-5);
    CHECK(fabs(turns[1] - 0.7) < 1e-5);
    CHECK(fabs(turns[2] + 0.7) < 1e-5);
    CHECK(fabs(turns[3] - 0.1) < 1e-5);
    for (i = 0; i < 18; ++i) CHECK(counts[i] == 5);
    /* A retake replaces a spoiled sample instead of averaging it into the fit. */
    coordinates(0, 25); field(0, 0.25, 0);
    for (i = 0; i < 45; ++i) stars[i].hfd = 1000;
    CHECK(add_tilt_point(stars, 0, offsets, observation) == 0);
    CHECK(get_tilt_result(turns, counts, optima) == SENSOR_METROLOGY_INSUFFICIENT);
    field(0, 0.25, 0);
    CHECK(add_tilt_point(stars, 0, offsets, observation) == 0);
    CHECK(get_tilt_result(turns, counts, optima) == 0);
    CHECK(fabs(turns[1] - 0.7) < 1e-5);
    /* Unequal partial motion is logged but cannot contaminate the pure-mode fit. */
    offsets[0]++;
    for (i = 0; i < 45; ++i) stars[i].hfd = 1000;
    CHECK(add_tilt_point(stars, 0, offsets, observation) == 0);
    CHECK(get_tilt_result(turns, counts, optima) == 0);
    CHECK(fabs(turns[1] - 0.7) < 1e-5);
    CHECK(finish_tilt_computation(completion) == 0);
    CHECK(get_tilt_result(turns, counts, optima) == SENSOR_METROLOGY_STATE);
}

static void backfocus_solution(int density)
{
    char path[512];
    int point;
    directory(path, density ? "weighted" : "backfocus");
    CHECK(start_backfocus_computation(path, 300, 300) == 0);
    for (point = -8; point <= 8; ++point) {
        coordinates(2, point * 25); field(2, point / 4.0, density);
        CHECK(add_backfocus_point(stars, 2, offsets, observation) == 0);
    }
    CHECK(get_backfocus_result(turns, counts, optima) == 0);
    CHECK(turns[0] == turns[1] && turns[1] == turns[2]);
    CHECK(fabs(optima[4] + 1.2) < 1e-5);
    if (density) {
        double a = 3 * (turns[0] - 0.8), b = 3 * (turns[0] - 0.2);
        CHECK(counts[0] == 10 && counts[1] == 5);
        CHECK(fabs(a / hypot(2, a) + 7 * b / hypot(2, b)) < 1e-5);
    } else CHECK(fabs(turns[0] - 0.35) < 1e-5);
    if (!density) {
        offsets[2]++;
        CHECK(add_backfocus_point(stars, 2, offsets, observation) == 0);
        CHECK(get_backfocus_result(turns, counts, optima) == 0);
        CHECK(fabs(turns[0] - 0.35) < 1e-5);
    }
    CHECK(finish_backfocus_computation(completion) == 0);
}

static void rejected_data(void)
{
    char path[512];
    int point, i;
    directory(path, "insufficient");
    CHECK(start_tilt_computation(path, 300, 300) == 0);
    coordinates(0, 0);
    CHECK(add_tilt_point(NULL, 0, offsets, observation) == SENSOR_METROLOGY_INVALID);
    CHECK(add_tilt_point(stars, 2, offsets, observation) == SENSOR_METROLOGY_INVALID);
    memset(stars, 0, sizeof(stars));
    CHECK(add_tilt_point(stars, 0, offsets, observation) == 0);
    for (point = 0; point < 7; ++point) {
        field(0, point / 4.0, 0); coordinates(0, point * 25);
        /* Four stars only in a relevant zone, and all optima outside travel. */
        stars[0].saturated_pixel_count = 1;
        for (i = 0; i < 45; ++i) stars[i].hfd = hypot(2, 3 * (point / 4.0 + 5));
        CHECK(add_tilt_point(stars, 0, offsets, observation) == 0);
    }
    CHECK(get_tilt_result(turns, counts, optima) == SENSOR_METROLOGY_INSUFFICIENT);
    CHECK(isnan(turns[0]) && counts[0] == 0);
    CHECK(finish_tilt_computation("[]") == SENSOR_METROLOGY_INVALID);
    CHECK(finish_tilt_computation("{\"status\":\"interrupted\"}") == 0);
    directory(path, "bounds");
    CHECK(start_backfocus_computation(path, 300, 300) == 0);
    memset(stars, 0, sizeof(stars));
    for (i = 0; i <= MAX_STARS; ++i) stars[i].positive_pixel_count = 1;
    CHECK(add_backfocus_point(stars, 2, offsets, observation) == SENSOR_METROLOGY_INVALID);
    stars[MAX_STARS].positive_pixel_count = 0;
    coordinates(2, 0);
    CHECK(add_backfocus_point(stars, 2, offsets, observation) == 0);
    CHECK(finish_backfocus_computation(completion) == 0);
}

static void drifting_stars(void)
{
    char path[512];
    int point, i;
    directory(path, "drift");
    CHECK(start_backfocus_computation(path, 300, 300) == 0);
    for (point = -8; point <= 8; ++point) {
        double drift = (point + 8) * 0.7;
        field(2, point / 4.0, 0); coordinates(2, point * 25);
        for (i = 0; i < 45; ++i) stars[i].x += drift;
        stars[4].x = 94 + drift; /* Cross a region edge without changing identity. */
        CHECK(add_backfocus_point(stars, 2, offsets, observation) == 0);
    }
    CHECK(get_backfocus_result(turns, counts, optima) == 0);
    CHECK(fabs(turns[0] - 0.35) < 1e-5 && counts[0] == 5);
    CHECK(finish_backfocus_computation(completion) == 0);
}

static void coverage_and_samples(void)
{
    char path[512];
    int point, repeat;
    directory(path, "coverage");
    CHECK(start_backfocus_computation(path, 300, 300) == 0);
    for (point = -8; point <= 8; ++point) {
        field(2, point / 4.0, 0); coordinates(2, point * 25);
        stars[0].saturated_pixel_count = 1;
        for (repeat = 0; repeat < 3; ++repeat)
            CHECK(add_backfocus_point(stars, 2, offsets, observation) == 0);
        if (point == -5) {
            CHECK(get_backfocus_result(turns, counts, optima) == SENSOR_METROLOGY_INSUFFICIENT);
            CHECK(counts[1] == 0); /* Twelve retakes are only four distinct positions. */
        }
    }
    CHECK(get_backfocus_result(turns, counts, optima) == SENSOR_METROLOGY_INSUFFICIENT);
    CHECK(counts[0] == 4 && counts[1] == 5 && isnan(optima[0]) && isnan(turns[0]));
    CHECK(finish_backfocus_computation(completion) == 0);
}

static void persistence_failure(void)
{
    char path[512], filename[600];
    FILE *file;
    directory(path, "io");
    CHECK(start_tilt_computation(path, 300, 300) == 0);
    CHECK(snprintf(filename, sizeof(filename), "%s\\completion.json", path) > 0);
    file = fopen(filename, "wx");
    CHECK(file != NULL && fclose(file) == 0);
    CHECK(finish_tilt_computation(completion) == SENSOR_METROLOGY_IO);
    CHECK(get_tilt_result(turns, counts, optima) == SENSOR_METROLOGY_STATE);
    CHECK(start_tilt_computation(path, 300, 300) == SENSOR_METROLOGY_IO);
    CHECK(start_tilt_computation(NULL, 300, 300) == SENSOR_METROLOGY_INVALID);
}

int main(void)
{
    CHECK(snprintf(root, sizeof(root), "bld\\sensor-metrology-%d", _getpid()) > 0);
    CHECK(_mkdir(root) == 0);
    CHECK(setlocale(LC_NUMERIC, "German") != NULL);
    CHECK(get_tilt_result(turns, counts, optima) == SENSOR_METROLOGY_STATE);
    CHECK(isnan(turns[3]) && isnan(optima[17]) && counts[17] == 0);
    tilt_solution(); backfocus_solution(0); backfocus_solution(1);
    rejected_data(); drifting_stars(); coverage_and_samples(); persistence_failure();
    printf("PASS tracked tilt/backfocus, retakes, regional weighting, insufficient data and ABI bounds\n");
    printf("DATASET=%s\n", root);
    return 0;
}
