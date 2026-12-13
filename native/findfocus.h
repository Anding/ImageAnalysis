#ifndef FINDFOCUS_H
#define FINDFOCUS_H

#include "image_analysis.h"

#ifdef __cplusplus
extern "C" {
#endif

/* One active sweep, independent of focus_curve. Start resets all prior evidence.
 * Limits are the original configured search limits, not the current sweep bounds.
 * Positions and increments are integer focuser steps; lower <= upper, increment > 0.
 * All calls return 0 on success or -1 for invalid input/state or no finish candidate.
 */
EXPORT int CALL start_findfocus(int32_t lower_limit, int32_t upper_limit,
    int32_t increment);

/* Consume a zero-terminated StarRecord list synchronously, up to MAX_STARS.
 * Score = valid count * median(roundness / hfd^2); only finite positive HFD,
 * roundness in (0,1], and finite positive contributions are usable.
 * Other fields, including saturation, do not affect scoring. No pointers survive.
 * Empty/all-invalid frames succeed without a candidate. Out-of-limit positions
 * fail without changing the winner. Equal scores keep the first measured position.
 */
EXPORT int CALL add_findfocus_point(const StarRecord *stars, int32_t position);

/* End the sweep, even on failure. On success return the best measured position,
 * bounds best +/- floor(old increment/2), clipped to the original limits,
 * and next increment max(1, floor(old increment/5)). Outputs are untouched on error.
 * The caller owns sampling both endpoints, motion, stopping and persistence.
 */
EXPORT int CALL finish_findfocus(int32_t *best, int32_t *start,
    int32_t *end, int32_t *increment);

#ifdef __cplusplus
}
#endif
#endif
