/* Build with image_analysis.c; no equipment, files or third-party libraries. */
#include "image_analysis.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #test); exit(1); \
} } while (0)
#define NEAR(value, expected, tolerance) CHECK(fabs((value) - (expected)) < (tolerance))

static StarRecord stars[MAX_STARS + 2];

static void fill(uint16_t *pixels, unsigned count, uint16_t value)
{
    unsigned i;
    for (i = 0; i < count; ++i)
        pixels[i] = value;
}

static int analyze_background(uint16_t *pixels, unsigned width, unsigned height,
    unsigned background)
{
    int result;
    memset(stars, 0xa5, sizeof(stars));
    result = AnalyzeStars(pixels, width, height, background, 0, stars);
    CHECK(result >= 0 && result <= MAX_STARS);
    CHECK(stars[result].positive_pixel_count == 0);
    return result;
}

static int analyze(uint16_t *pixels, unsigned width, unsigned height)
{
    return analyze_background(pixels, width, height, 1000);
}

static void small_sources(void)
{
    uint16_t pixels[64 * 64];
    StarRecord saved;
    fill(pixels, 64 * 64, 1000);
    CHECK(analyze(pixels, 64, 64) == 0);

    pixels[32 * 64 + 32] = 1100;
    pixels[32 * 64 + 33] = 1200;
    pixels[33 * 64 + 32] = 1100;
    CHECK(analyze(pixels, 64, 64) == 1);
    CHECK(stars[0].positive_pixel_count == 3 && stars[0].max_pixel == 1200);
    CHECK(stars[0].saturated_pixel_count == 0);
    NEAR(stars[0].x, 32.5, 1e-12);
    NEAR(stars[0].y, 32.25, 1e-12);
    NEAR(stars[0].flux, 400, 1e-12);
    NEAR(stars[0].qxx, 0.25, 1e-12);
    NEAR(stars[0].qyy, 0.1875, 1e-12);
    NEAR(stars[0].qxy, -0.125, 1e-12);
    NEAR(stars[0].hfd, 2 * sqrt(0.3125), 0.125);
    saved = stars[0];
    CHECK(analyze(pixels, 64, 64) == 1);
    CHECK(memcmp(&saved, stars, sizeof(saved)) == 0);
    CHECK(analyze_background(pixels, 64, 64, 1100) == 0);

    pixels[32 * 64 + 33] = 65535;
    CHECK(analyze(pixels, 64, 64) == 0); /* hot pixel with two weak neighbours */

    /* A fixed 16-ADU threshold, minimum three eight-connected pixels. */
    fill(pixels, 64 * 64, 1000);
    pixels[30 * 64 + 30] = 1016;
    pixels[31 * 64 + 31] = 1016;
    pixels[32 * 64 + 32] = 1016;
    CHECK(analyze(pixels, 64, 64) == 0);
    pixels[30 * 64 + 30] = 1017;
    pixels[31 * 64 + 31] = 1017;
    CHECK(analyze(pixels, 64, 64) == 0);
    pixels[32 * 64 + 32] = 1017;
    CHECK(analyze(pixels, 64, 64) == 1);
    NEAR(stars[0].x, 31, 1e-12);
    NEAR(stars[0].qxx, stars[0].qyy, 1e-12);
    CHECK(stars[0].qxy > 0); /* equal diagonals do not imply roundness */

    fill(pixels, 64 * 64, 1000);
    pixels[32 * 64 + 14] = pixels[32 * 64 + 15] = pixels[32 * 64 + 16] = 1100;
    CHECK(analyze(pixels, 64, 64) == 0);
    fill(pixels, 64 * 64, 1000);
    pixels[32 * 64 + 15] = pixels[32 * 64 + 16] = pixels[32 * 64 + 17] = 1100;
    CHECK(analyze(pixels, 64, 64) == 1); /* aperture just touches x=0 */

    fill(pixels, 64 * 64, 65535);
    CHECK(analyze_background(pixels, 64, 64, 65535) == 0);
    fill(pixels, 64 * 64, 0);
    CHECK(analyze_background(pixels, 64, 64, 0) == 0);
    CHECK(analyze(pixels, 1, 1) == 0);
}

static void gaussian(void)
{
    uint16_t pixels[128 * 128];
    unsigned x, y;
    for (y = 0; y < 128; ++y) {
        for (x = 0; x < 128; ++x) {
            double dx = x - 64.25, dy = y - 63.75;
            pixels[y * 128 + x] = (uint16_t)(1000 + 20000 * exp(-(dx * dx + dy * dy) / 8));
        }
    }
    CHECK(analyze(pixels, 128, 128) == 1);
    NEAR(stars[0].x, 64.25, 0.002);
    NEAR(stars[0].y, 63.75, 0.002);
    NEAR(stars[0].qxx, 4, 0.02);
    NEAR(stars[0].qyy, 4, 0.02);
    NEAR(stars[0].qxy, 0, 0.01);
    NEAR(stars[0].hfd, 4 * sqrt(2 * log(2.0)), 0.25);
    NEAR(stars[0].roundness, 1, 0.001);
    CHECK(stars[0].over_exposed_risk == 0);
    CHECK(stars[0].under_exposed_risk == 0);

    /* Exercise growth of the connected-component workspace beyond 1024 pixels. */
    fill(pixels, 128 * 128, 1000);
    for (y = 40; y < 88; ++y)
        for (x = 40; x < 88; ++x)
            pixels[y * 128 + x] = 1100;
    CHECK(analyze(pixels, 128, 128) == 0);
}

static void median_and_mad(void)
{
    uint16_t pixels[64 * 64];
    unsigned i;
    const unsigned indices[] = {32 * 64 + 32, 32 * 64 + 33, 33 * 64 + 32};
    fill(pixels, 64 * 64, 1000);
    for (i = 0; i < 3; ++i)
        pixels[indices[i]] = 1120;
    CHECK(AnalyzeStars(pixels, 64, 64, 1000, 20, stars) == 0);
    for (i = 0; i < 3; ++i)
        pixels[indices[i]] = 1121;
    CHECK(AnalyzeStars(pixels, 64, 64, 1000, 20, stars) == 1);
    NEAR(stars[0].flux, 363, 1e-12);
    CHECK(stars[0].under_exposed_risk > 0.5);
    CHECK(stars[0].exposure_scale > 1);
    CHECK(AnalyzeStars(pixels, 64, 64, 1100, 20, stars) == 0);
    CHECK(AnalyzeStars(pixels, 64, 64, 1000, UINT32_MAX, stars) == 0);
    CHECK(stars[0].positive_pixel_count == 0);
    for (i = 0; i < 3; ++i)
        pixels[indices[i]] = 1016;
    CHECK(AnalyzeStars(pixels, 64, 64, 1000, 2, stars) == 0);
    for (i = 0; i < 3; ++i)
        pixels[indices[i]] = 1017;
    CHECK(AnalyzeStars(pixels, 64, 64, 1000, 2, stars) == 1);
}

static void limit_and_independence(void)
{
    enum { WIDTH = 704 };
    uint16_t *pixels = malloc(WIDTH * WIDTH * sizeof(*pixels));
    StarRecord other[MAX_STARS + 1], guard;
    unsigned x, y;
    CHECK(pixels != NULL);
    fill(pixels, WIDTH * WIDTH, 1000);
    for (y = 24; y <= 664; y += 40) {
        for (x = 24; x <= 664; x += 40) {
            pixels[y * WIDTH + x - 1] = pixels[y * WIDTH + x + 1] = 1200;
            pixels[(y - 1) * WIDTH + x] = pixels[(y + 1) * WIDTH + x] = 1200;
            pixels[y * WIDTH + x] = (uint16_t)(1400 + (y - 24) / 40 * 17 + (x - 24) / 40);
        }
    }
    CHECK(analyze(pixels, WIDTH, WIDTH) == 256);
    memset(&guard, 0xa5, sizeof(guard));
    CHECK(memcmp(stars + MAX_STARS + 1, &guard, sizeof(guard)) == 0);
    NEAR(stars[0].x, 664, 1e-12); /* brightest star is the last discovered */
    NEAR(stars[0].y, 664, 1e-12);
    NEAR(stars[255].x, 24, 1e-12);
    NEAR(stars[255].y, 24, 1e-12);
    for (x = 1; x < MAX_STARS; ++x)
        CHECK(stars[x - 1].flux > stars[x].flux);
    fill(pixels, WIDTH * WIDTH, 2000);
    CHECK(AnalyzeStars(pixels, WIDTH, WIDTH, 2000, 0, other) == 0);
    NEAR(stars[255].y, 24, 1e-12); /* no process-global result storage */
    free(pixels);
}

static void source(uint16_t *pixels, unsigned width, unsigned x, unsigned y, unsigned signal)
{
    pixels[y * width + x - 1] = (uint16_t)(1000 + signal);
    pixels[y * width + x] = (uint16_t)(1000 + 2 * signal);
    pixels[y * width + x + 1] = (uint16_t)(1000 + signal);
    pixels[(y - 1) * width + x] = (uint16_t)(1000 + signal);
    pixels[(y + 1) * width + x] = (uint16_t)(1000 + signal);
}

static void spatial_retention(void)
{
    enum { WIDTH = 801, HEIGHT = 769 };
    uint16_t *pixels = malloc(WIDTH * HEIGHT * sizeof(*pixels));
    unsigned cell, x, y, i, counts[16] = {0};
    CHECK(pixels != NULL);
    fill(pixels, WIDTH * HEIGHT, 1000);
    /* Each sector has 25 sources; later, brighter sources must displace early ones. */
    for (cell = 0; cell < 16; ++cell) {
        for (y = 0; y < 5; ++y) {
            for (x = 0; x < 5; ++x) {
                source(pixels, WIDTH, 24 + cell % 4 * 200 + x * 36,
                    24 + cell / 4 * 192 + y * 36, 100 + cell * 25 + y * 5 + x);
            }
        }
    }
    CHECK(analyze(pixels, WIDTH, HEIGHT) == MAX_STARS);
    for (i = 0; i < MAX_STARS; ++i) {
        cell = (unsigned)(stars[i].y * 4 / HEIGHT) * 4
            + (unsigned)(stars[i].x * 4 / WIDTH);
        ++counts[cell];
        CHECK(stars[i].flux >= 6 * (100 + cell * 25 + 9));
        if (i) CHECK(stars[i - 1].flux > stars[i].flux);
    }
    for (cell = 0; cell < 16; ++cell) CHECK(counts[cell] == 16);

    /* A sparse field does not fill empty sectors from a crowded sector. */
    fill(pixels, WIDTH * HEIGHT, 1000);
    for (y = 0; y < 5; ++y)
        for (x = 0; x < 5; ++x)
            source(pixels, WIDTH, 24 + x * 36, 24 + y * 36, 100);
    source(pixels, WIDTH, 624, 600, 50);
    CHECK(analyze(pixels, WIDTH, HEIGHT) == 17);
    NEAR(stars[16].x, 624, 1e-12);
    NEAR(stars[16].y, 600, 1e-12);
    /* Equal-flux ties still prefer X, then Y, at the per-sector cut. */
    for (i = 0; i < 16; ++i) {
        NEAR(stars[i].x, 24 + i / 5 * 36, 1e-12);
        NEAR(stars[i].y, 24 + i % 5 * 36, 1e-12);
    }

    /* On non-divisible dimensions, x=200 is below the first boundary (200.25). */
    source(pixels, WIDTH, 200, 24, 200);
    CHECK(analyze(pixels, WIDTH, HEIGHT) == 17);
    NEAR(stars[0].x, 200, 1e-12);
    for (i = 0; i < 4; ++i) {
        fill(pixels, WIDTH * HEIGHT, 1000);
        for (y = 0; y < 5; ++y)
            for (x = 0; x < 5; ++x)
                source(pixels, WIDTH, 24 + x * 36, 24 + y * 36, 100);
        source(pixels, WIDTH, i < 2 ? 200 + i : 24,
            i < 2 ? 24 : 192 + i - 2, 200);
        CHECK(analyze(pixels, WIDTH, HEIGHT) == (i % 2 ? 17 : 16));
    }
    free(pixels);
}

static void selection_and_order(void)
{
    enum { WIDTH = 192, HEIGHT = 160 };
    uint16_t pixels[WIDTH * HEIGHT];
    StarRecord guard;
    unsigned x, y;

    fill(pixels, WIDTH * HEIGHT, 1000);
    source(pixels, WIDTH, 32, 32, 100);
    source(pixels, WIDTH, 112, 32, 200);
    source(pixels, WIDTH, 64, 96, 300);
    source(pixels, WIDTH, 8, 96, 1000); /* bright edge candidate is omitted */
    CHECK(analyze(pixels, WIDTH, HEIGHT) == 3);
    NEAR(stars[0].x, 64, 1e-12);
    NEAR(stars[0].y, 96, 1e-12);
    memset(&guard, 0xa5, sizeof(guard));
    CHECK(memcmp(stars + 4, &guard, sizeof(guard)) == 0);
    NEAR(stars[0].flux, 1800, 1e-12);
    NEAR(stars[1].flux, 1200, 1e-12);

    /* Equal discovery/measured flux: X precedes Y, even at the selection cut. */
    fill(pixels, WIDTH * HEIGHT, 1000);
    source(pixels, WIDTH, 112, 32, 100);
    source(pixels, WIDTH, 32, 32, 100);
    source(pixels, WIDTH, 32, 96, 100);
    CHECK(analyze(pixels, WIDTH, HEIGHT) == 3);
    NEAR(stars[0].x, 32, 1e-12);
    NEAR(stars[0].y, 32, 1e-12);
    NEAR(stars[1].x, 32, 1e-12);
    NEAR(stars[1].y, 96, 1e-12);
    NEAR(stars[2].x, 112, 1e-12);

    /* Sub-threshold wings can reverse measured flux, but not candidate selection. */
    fill(pixels, WIDTH * HEIGHT, 1000);
    for (y = 28; y <= 36; ++y)
        for (x = 28; x <= 36; ++x)
            pixels[y * WIDTH + x] = 1010;
    source(pixels, WIDTH, 32, 32, 100);
    source(pixels, WIDTH, 112, 32, 110);
    CHECK(analyze(pixels, WIDTH, HEIGHT) == 2);
    NEAR(stars[0].x, 32, 1e-12);
    NEAR(stars[0].flux, 1360, 1e-12);
    NEAR(stars[1].flux, 660, 1e-12);
}

static void contaminated_candidates(void)
{
    enum { WIDTH = 224, HEIGHT = 192 };
    uint16_t pixels[WIDTH * HEIGHT];
    unsigned x, y;
    fill(pixels, WIDTH * HEIGHT, 1000);
    for (y = 24; y < 72; ++y)
        for (x = 24; x < 72; ++x)
            pixels[y * WIDTH + x] = 6000; /* bright diffuse object */
    source(pixels, WIDTH, 112, 48, 100);
    pixels[48 * WIDTH + 112] = 65535; /* hot pixel plus weak neighbours */
    for (y = 112; y < 176; ++y) {
        for (x = 120; x < 184; ++x) {
            double dx = (double)x - 152, dy = (double)y - 144;
            pixels[y * WIDTH + x] = (uint16_t)(1000 +
                3000 * exp(-(dx * dx + dy * dy) / 32));
        }
    }
    CHECK(analyze(pixels, WIDTH, HEIGHT) == 1);
    NEAR(stars[0].x, 152, 0.01);
    NEAR(stars[0].y, 144, 0.01);
    CHECK(stars[0].hfd > 8 && stars[0].hfd < 11); /* retain defocused stars */

    /* Clipping is reported as risk, not used as a detector rejection cutoff. */
    for (y = 24; y < 72; ++y) {
        for (x = 88; x < 136; ++x) {
            double dx = (double)x - 112, dy = (double)y - 48;
            pixels[y * WIDTH + x] = (uint16_t)fmin(65535, 1000 +
                100000 * exp(-(dx * dx + dy * dy) / 8));
        }
    }
    CHECK(analyze(pixels, WIDTH, HEIGHT) == 2);
    CHECK(stars[0].saturated_pixel_count > 3);
    CHECK(stars[1].saturated_pixel_count == 0);
    CHECK(stars[0].over_exposed_risk == 1);
    CHECK(stars[0].exposure_scale < 1);

    /* Supplied MAD gives a 192-ADU threshold without changing the median. */
    for (y = 0; y < HEIGHT; ++y)
        for (x = 0; x < WIDTH; ++x)
            pixels[y * WIDTH + x] = (uint16_t)(1000 + ((x * 17 + y * 31) % 97) - 48);
    for (y = 112; y < 176; ++y) {
        for (x = 120; x < 184; ++x) {
            double dx = (double)x - 152, dy = (double)y - 144;
            pixels[y * WIDTH + x] += (uint16_t)(1200 *
                exp(-(dx * dx + dy * dy) / 8));
        }
    }
    CHECK(AnalyzeStars(pixels, WIDTH, HEIGHT, 1000, 32, stars) == 1);
    NEAR(stars[0].x, 152, 0.2);
    NEAR(stars[0].y, 144, 0.2);
    CHECK(stars[1].positive_pixel_count == 0);
}

int main(void)
{
    CHECK(sizeof(StarRecord) == 104 && offsetof(StarRecord, x) == 8);
    CHECK(offsetof(StarRecord, max_pixel) == 64);
    CHECK(offsetof(StarRecord, roundness) == 72);
    CHECK(offsetof(StarRecord, exposure_scale) == 96);
    small_sources();
    gaussian();
    median_and_mad();
    limit_and_independence();
    spatial_retention();
    selection_and_order();
    contaminated_candidates();
    CHECK(AnalyzeStars(NULL, 64, 64, 1000, 0, stars) == -1);
    CHECK(stars[0].positive_pixel_count == 0);
    puts("Star analysis native regression passed");
    return 0;
}
