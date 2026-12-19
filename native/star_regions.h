/* Stateless live-calibration measurements; caller owns both star tables. */
#ifndef STAR_REGIONS_H
#define STAR_REGIONS_H

#include "image_analysis.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Nine equal bitmap regions, row-major, image top to bottom.
 * counts/medians describe all usable current stars in their current regions.
 * matched/deltas use mutual-nearest pairs assigned to their baseline regions;
 * deltas are median(current HFD - baseline HFD), not a change of populations.
 * Negative delta means sharper. Values are pixels; NaN means fewer than
 * SENSOR_REGION_MIN_STARS measurements. baseline may be NULL (first image).
 * Both lists have MAX_STARS+1 readable entries and a zero-count terminator.
 * Geometry must be identical for both images; caller also keeps filter/ROI/
 * exposure unchanged. All inputs are consumed synchronously, never retained.
 * Return 0 on measurement (including empty regions), -1 on invalid inputs.
 */
EXPORT int CALL measure_star_regions(const StarRecord *current,
    const StarRecord *baseline, uint32_t width, uint32_t height,
    uint32_t *counts, uint32_t *matched, double *medians, double *deltas);

#ifdef __cplusplus
}
#endif
#endif
