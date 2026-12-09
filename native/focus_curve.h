/* One active computation; bitmap geometry and star records, never equipment handles. */
#ifndef FOCUS_CURVE_H
#define FOCUS_CURVE_H

#include "image_analysis.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Reset the previous run with bitmap dimensions (both >=2). All valid curves
 * contribute; there is no final survivor limit. Keep ROI and binning fixed.
 */
EXPORT int CALL start_computation(uint32_t width, uint32_t height);

/*
 * Freeze the ranked identity pool from the first frame and set its exposure
 * baseline. Freeze each identity's weight as 1/(1+u*u+v*v), with coordinates
 * normalized about the bitmap centre to +/-1 at its outermost pixel centres.
 * Saturation is not an admission gate. Returns 0 on selection and -1 for
 * invalid inputs or an empty selection. Called once per run.
 */
EXPORT int CALL select_focus_stars(const StarRecord *stars, uint32_t *exposure);

/*
 * Stage this exposure trial for a focus position. High-risk positive finite
 * HFDs remain eligible samples; risks only guide exposure and trial choice.
 * 0: no useful exposure change; 1: wrote a recommended exposure; -1: invalid
 * input or no matched sample. Better trials replace worse trials until the
 * point is finished. Exposure is bounded by the configured minimum/maximum.
 * Inputs may be reused immediately. Keep ROI and binning fixed.
 */
EXPORT int CALL add_focus_point(const StarRecord *stars, int32_t focus_position,
    uint32_t *exposure);

/* Commit the best staged trial and clear its state; -1 if no trial has evidence. */
EXPORT int CALL finish_focus_point(void);

/*
 * End the run and release its samples, on success or failure.
 * Commits a pending trial. 0 writes the best_focus and fit uncertainty in
 * integer focuser steps. Best focus is the centre-weighted median of all valid
 * stellar fits. Error is ceil(max(1, weighted median fit standard error,
 * 1.4826 * weighted median absolute deviation from best focus)).
 * -1 leaves best_focus unchanged and writes UINT32_MAX
 * to error when available. Error is not a calibrated real-world guarantee.
 */
EXPORT int CALL finish_computation(int32_t *best_focus, uint32_t *error);

#ifdef __cplusplus
}
#endif
#endif
