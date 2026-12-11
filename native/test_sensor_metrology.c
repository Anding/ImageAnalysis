#define _CRT_SECURE_NO_WARNINGS
#include "sensor_metrology.h"

#include <direct.h>
#include <locale.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); \
} } while (0)

static StarRecord stars[MAX_STARS + 1];
static char root[256];
static const char *observation =
    " {\n \"event\":\"event-7\", \"image_uuid\":\"image-1\","
    "\"image_path\":\"retained\\\\image-1.fits\","
    "\"offsets\":[0.25,-0.25,0,0],"
    "\"metadata\":{\"exposure_us\":123456,\"focus\":987,\"filter\":\"L\","
    "\"roi\":[1,2,640,480],\"binning\":[1,1],\"temperature\":-10.25},"
    "\"note\":\"quote: \\\" and slash: \\\\ and newline: \\n\" \n} ";
static const char *back_observation =
    "{\"event\":\"event-b\",\"image_uuid\":\"image-b\","
    "\"image_path\":\"retained\\\\post-af.fits\",\"offsets\":[0.25,0.25,0.25],"
    "\"metadata\":{\"focus\":456},"
    "\"autofocus\":{\"run_uuid\":\"af-9\",\"accepted\":true,"
    "\"resulting_focus\":456,\"error\":12}}";
static const char *completion =
    "{\n\"status\":\"completed\",\"final_offsets\":[0,0,0,0]\n}";

static void path(char *result, size_t capacity, const char *run, const char *name)
{
    CHECK(snprintf(result, capacity, "%s\\%s%s%s", root, run,
        name ? "\\" : "", name ? name : "") > 0);
}

static void make_run(char *directory, size_t capacity, const char *name)
{
    path(directory, capacity, name, NULL);
    CHECK(_mkdir(directory) == 0);
}

static char *read_file(const char *run, const char *name)
{
    char filename[512], *text;
    long length;
    FILE *file;
    path(filename, sizeof(filename), run, name);
    file = fopen(filename, "rb");
    CHECK(file != NULL);
    CHECK(fseek(file, 0, SEEK_END) == 0);
    length = ftell(file);
    CHECK(length >= 0);
    rewind(file);
    text = (char *)malloc((size_t)length + 1);
    CHECK(text != NULL);
    CHECK(fread(text, 1, (size_t)length, file) == (size_t)length);
    text[length] = '\0';
    CHECK(fclose(file) == 0);
    return text;
}

static void check_fields(void)
{
    char *text = read_file("tilt", "stars-00000001.tsv");
    char *row = strchr(text, '\n');
    StarRecord actual = {0};
    unsigned peak;
    CHECK(row != NULL);
    CHECK(sscanf(row + 1, "%u%u%lf%lf%lf%lf%lf%lf%lf%u%lf%lf%lf%lf",
        &actual.positive_pixel_count, &actual.saturated_pixel_count,
        &actual.x, &actual.y, &actual.flux, &actual.hfd,
        &actual.qxx, &actual.qyy, &actual.qxy, &peak,
        &actual.roundness, &actual.over_exposed_risk, &actual.under_exposed_risk,
        &actual.exposure_scale) == 14);
    CHECK(actual.positive_pixel_count == stars[0].positive_pixel_count);
    CHECK(actual.saturated_pixel_count == stars[0].saturated_pixel_count);
    CHECK(actual.x == stars[0].x && actual.y == stars[0].y);
    CHECK(actual.flux == stars[0].flux && actual.hfd == stars[0].hfd);
    CHECK(actual.qxx == stars[0].qxx && actual.qyy == stars[0].qyy);
    CHECK(actual.qxy == stars[0].qxy && peak == stars[0].max_pixel);
    CHECK(actual.roundness == stars[0].roundness);
    CHECK(actual.over_exposed_risk == stars[0].over_exposed_risk);
    CHECK(actual.under_exposed_risk == stars[0].under_exposed_risk);
    CHECK(actual.exposure_scale == stars[0].exposure_scale);
    free(text);
}

static void captures(void)
{
    char directory[512], back_directory[512], *text;
    make_run(directory, sizeof(directory), "tilt");
    make_run(back_directory, sizeof(back_directory), "backfocus");
    CHECK(setlocale(LC_NUMERIC, "German") != NULL);
    CHECK(start_tilt_computation(directory, 640, 480) == 0);
    CHECK(start_backfocus_computation(back_directory, 640, 480) == 0);
    CHECK(start_tilt_computation(directory, 640, 480) == SENSOR_METROLOGY_STATE);
    text = read_file("tilt", "run.json");
    CHECK(strstr(text, "\"type\":\"tilt\"") != NULL);
    CHECK(strstr(text, "\"width\":640,\"height\":480") != NULL);
    CHECK(strstr(text, "\"analysis_parameters\":{") != NULL);
    CHECK(strstr(text, "\"implementation\":{") != NULL);
    free(text);

    memset(stars, 0xa5, sizeof(stars));
    stars[0].positive_pixel_count = 123;
    stars[0].saturated_pixel_count = 9;
    stars[0].x = 123.45678901234567;
    stars[0].y = 234.56789012345678;
    stars[0].flux = 987654.3210987654;
    stars[0].hfd = 3.141592653589793;
    stars[0].qxx = 1.2345678901234567;
    stars[0].qyy = 8.765432109876543;
    stars[0].qxy = -0.12345678901234567;
    stars[0].max_pixel = 65535;
    stars[0].roundness = 0.7654321098765432;
    stars[0].over_exposed_risk = 0.9876543210987654;
    stars[0].under_exposed_risk = 0.012345678901234567;
    stars[0].exposure_scale = 1.8765432109876543;
    stars[1].positive_pixel_count = 0;
    CHECK(add_tilt_point(stars, observation) == 0);
    CHECK(setlocale(LC_NUMERIC, "C") != NULL);
    check_fields(); /* Read before finish: completed observations must be visible. */
    text = read_file("tilt", "observations.jsonl");
    CHECK(strstr(text, "\"event\":\"event-7\"") != NULL);
    CHECK(strstr(text, "\"image_path\":\"retained\\\\image-1.fits\"") != NULL);
    CHECK(strstr(text, "\"offsets\":[0.25,-0.25,0,0]") != NULL);
    CHECK(strstr(text, "\"star_count\":1") != NULL);
    CHECK(strchr(text, '\n') == text + strlen(text) - 1);
    free(text);
    CHECK(add_backfocus_point(stars, back_observation) == 0);
    CHECK(add_tilt_point(stars, observation) == 0);
    memset(stars, 0, sizeof(stars));
    CHECK(add_tilt_point(stars, "{\"event\":\"empty\",\"image_uuid\":\"empty\"}") == 0);
    text = read_file("tilt", "stars-00000003.tsv");
    CHECK(strchr(text, '\n') == text + strlen(text) - 1);
    free(text);
    text = read_file("tilt", "observations.jsonl");
    CHECK(strstr(text, "\"stars_file\":\"stars-00000002.tsv\"") != NULL);
    CHECK(strstr(text, "\"star_count\":0") != NULL);
    free(text);
    CHECK(finish_tilt_computation(completion) == 0);
    CHECK(add_tilt_point(stars, "{}") == SENSOR_METROLOGY_STATE);
    CHECK(add_backfocus_point(stars, back_observation) == 0);
    CHECK(finish_backfocus_computation(
        "{\"status\":\"interrupted\",\"final_offsets\":[0.25,0.25,0.25]}") == 0);
    text = read_file("backfocus", "observations.jsonl");
    CHECK(strstr(text, "\"run_uuid\":\"af-9\",\"accepted\":true") != NULL);
    CHECK(strstr(text, "\"resulting_focus\":456,\"error\":12") != NULL);
    free(text);
    text = read_file("tilt", "completion.json");
    CHECK(strstr(text, "\"status\":\"completed\"") != NULL);
    free(text);
    CHECK(start_tilt_computation(directory, 640, 480) == SENSOR_METROLOGY_IO);
    CHECK(finish_tilt_computation("{}") == SENSOR_METROLOGY_STATE);
    puts("PASS full fields, associations, empty/repeated, flush, independent contexts");
}

static void bounds_and_input(void)
{
    char directory[512];
    unsigned i;
    CHECK(start_tilt_computation(NULL, 1, 1) == SENSOR_METROLOGY_INVALID);
    CHECK(start_tilt_computation("", 1, 1) == SENSOR_METROLOGY_INVALID);
    CHECK(start_tilt_computation(root, 0, 1) == SENSOR_METROLOGY_INVALID);
    CHECK(start_tilt_computation(root, 1, 0) == SENSOR_METROLOGY_INVALID);
    CHECK(add_backfocus_point(stars, "{}") == SENSOR_METROLOGY_STATE);
    CHECK(finish_backfocus_computation("{}") == SENSOR_METROLOGY_STATE);
    make_run(directory, sizeof(directory), "bounds");
    CHECK(start_tilt_computation(directory, 1, 1) == 0);
    CHECK(add_tilt_point(NULL, "{}") == SENSOR_METROLOGY_INVALID);
    CHECK(add_tilt_point(stars, NULL) == SENSOR_METROLOGY_INVALID);
    CHECK(add_tilt_point(stars, "[]") == SENSOR_METROLOGY_INVALID);
    CHECK(finish_tilt_computation(NULL) == SENSOR_METROLOGY_INVALID);
    CHECK(finish_tilt_computation("[]") == SENSOR_METROLOGY_INVALID);
    memset(stars, 0, sizeof(stars));
    for (i = 0; i <= MAX_STARS; ++i) stars[i].positive_pixel_count = 1;
    CHECK(add_tilt_point(stars, "{}") == SENSOR_METROLOGY_INVALID);
    stars[MAX_STARS].positive_pixel_count = 0;
    CHECK(add_tilt_point(stars, "{}") == 0);
    CHECK(finish_tilt_computation("{}") == 0);
    puts("PASS 256-star boundary, missing terminator, input/lifecycle errors");
}

static void write_errors(void)
{
    char directory[512], blocked[512];
    memset(stars, 0, sizeof(stars));
    path(directory, sizeof(directory), "missing\\run", NULL);
    CHECK(start_tilt_computation(directory, 1, 1) == SENSOR_METROLOGY_IO);
    make_run(directory, sizeof(directory), "blocked-start");
    path(blocked, sizeof(blocked), "blocked-start", "observations.jsonl");
    CHECK(_mkdir(blocked) == 0);
    CHECK(start_tilt_computation(directory, 1, 1) == SENSOR_METROLOGY_IO);
    CHECK(add_tilt_point(stars, "{}") == SENSOR_METROLOGY_STATE);
    make_run(directory, sizeof(directory), "blocked-add");
    CHECK(start_tilt_computation(directory, 1, 1) == 0);
    path(blocked, sizeof(blocked), "blocked-add", "stars-00000001.tsv");
    CHECK(_mkdir(blocked) == 0);
    CHECK(add_tilt_point(stars, "{}") == SENSOR_METROLOGY_IO);
    CHECK(add_tilt_point(stars, "{}") == SENSOR_METROLOGY_IO);
    CHECK(finish_tilt_computation("{}") == SENSOR_METROLOGY_IO);
    CHECK(finish_tilt_computation("{}") == SENSOR_METROLOGY_STATE);
    make_run(directory, sizeof(directory), "blocked-finish");
    CHECK(start_tilt_computation(directory, 1, 1) == 0);
    CHECK(add_tilt_point(stars, "{}") == 0);
    path(blocked, sizeof(blocked), "blocked-finish", "completion.json");
    CHECK(_mkdir(blocked) == 0);
    CHECK(finish_tilt_computation("{}") == SENSOR_METROLOGY_IO);
    make_run(directory, sizeof(directory), "restart");
    CHECK(start_tilt_computation(directory, 1, 1) == 0);
    CHECK(finish_tilt_computation("{}") == 0);
    puts("PASS start/add/finish write failures, poisoned-run close and restart");
}

int main(void)
{
    CHECK(snprintf(root, sizeof(root), "bld\\sensor-metrology-%d", _getpid()) > 0);
    CHECK(_mkdir(root) == 0);
    captures();
    bounds_and_input();
    write_errors();
    printf("DATASET=%s\n", root);
    puts("sensor metrology tests passed");
    return 0;
}
