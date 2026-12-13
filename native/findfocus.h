#ifndef FINDFOCUS_H
#define FINDFOCUS_H

#include "image_analysis.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Configure between sweeps; defaults are radius 50%, divisor 5 and weights 100.
 * Radius must be positive, divisor >=2 and each weight in 0..100, with at least
 * one nonzero weight. Invalid calls leave settings unchanged; active sweeps
 * cannot be reconfigured. Forth supplies fixed integer settings before a run.
 */
EXPORT int CALL configure_findfocus(int32_t radius, int32_t divisor,
    int32_t count_weight, int32_t roundness_weight, int32_t size_weight);

/* One active sweep, independent of focus_curve. Start resets all prior evidence.
 * Limits are the original configured search limits, not the current sweep bounds.
 * Positions and increments are integer focuser steps; lower <= upper, increment > 0.
 * All calls return 0 on success or -1 for invalid input/state or no finish candidate.
 */
EXPORT int CALL start_findfocus(int32_t lower_limit, int32_t upper_limit,
    int32_t increment);

/* Consume a zero-terminated StarRecord list synchronously, up to MAX_STARS.
 * Score = count^(count_weight/100) *
 * median(roundness^(roundness_weight/100) / hfd^(2*size_weight/100)).
 * Weights are independent strengths, not percentages that must sum to 100.
 * Only finite positive HFD,
 * roundness in (0,1], and finite positive contributions are usable.
 * Other fields, including saturation, do not affect scoring. No pointers survive.
 * Empty/all-invalid frames succeed without a candidate. Out-of-limit positions
 * fail without changing the winner. Equal scores keep the first measured position.
 */
EXPORT int CALL add_findfocus_point(const StarRecord *stars, int32_t position);

/* End the sweep, even on failure. On success return the best measured position,
 * bounds best +/- floor(old increment*radius/100), clipped to the original limits,
 * and next increment max(1, floor(old increment/divisor)). Outputs are untouched on error.
 * The caller owns sampling both endpoints, motion, stopping and persistence.
 */
EXPORT int CALL finish_findfocus(int32_t *best, int32_t *start,
    int32_t *end, int32_t *increment);

#ifdef __cplusplus
}
#endif
#endif
