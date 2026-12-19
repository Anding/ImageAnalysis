/* Tracked-star sensor metrology ABI, schema and status authority.
 *
 * Win32 __cdecl; int is 32 bits. All strings are caller-owned NUL-terminated
 * strings, consumed synchronously. Directory uses the Windows CRT path encoding
 * and must already exist. Geometry is bitmap-local, in pixels, and nonzero.
 * There is one independent context per family; calls are not thread-safe.
 * Start never replaces an active run or overwrites an existing dataset.
 *
 * stars addresses MAX_STARS+1 readable StarRecords. positive_pixel_count == 0
 * terminates within those 257 entries; an empty list is an explicit observation.
 * add consumes numerical cumulative offsets in signed hundredths of a turn,
 * independently of the opaque observation JSON. axis is 0 horizontal, 1 vertical,
 * or 2 backfocus. Only pure (-s,+s,-s,+s), (-s,-s,+s,+s), or (s,s,s) positions
 * enter fits; uneven partial movements are logged but excluded. Repeated
 * coordinates replace the numerical sample (retake), not the saved image/log.
 * Identities and row-major 3x3 regions are selected at the first usable frame of
 * each axis. Mutual-nearest matches stay within MATCH_RADIUS_PIXELS of their
 * latest matched centroids; entry regions stay fixed as stars drift.
 * No flipped/rotated preview coordinates are used.
 *
 * Schema 2 files, owned only by C (events/images remain caller-owned):
 * run.json: schema, type, run UUID (directory basename), geometry, coordinate
 *   convention, family screw_labels (tilt TL/TR/BL/BR; backfocus B1/B2/B3),
 *   positive_rotation (clockwise viewed at adjustment screw head),
 *   star_retention (actual fixed grid_columns/grid_rows, stars_per_sector,
 *   max_stars and unused_slots_reassigned=false), actual analysis_parameters.h
 *   values and implementation/build identity.
 * observations.jsonl: opaque observation, star_count and fit_included.
 * completion.json: opaque completion and numerical result, with null for
 *   unavailable values. No StarRecord table is serialized.
 *
 * Each successful add flushes the observation log.
 * Finish writes completion, flushes/closes, and releases that family's context.
 * Invalid input leaves an active context available. A write failure poisons the
 * context: further adds report IO; valid finish always releases it and reports
 * IO. Partial/orphan files may remain, never automatically recovered/deleted.
 * Flush means CRT visibility, not a guarantee against power loss. No
 * hardware, autofocus state or retained caller pointers are involved.
 *
 * get returns current fits without consuming state: four tilt or three
 * backfocus screw turns, 18 tilt or nine backfocus regional fitted-star counts
 * and best-position medians. Values are relative to calibration-entry zero,
 * positive clockwise. Unavailable turns/medians are NaN. Fit thresholds are
 * SENSOR_MIN_POSITIONS / SENSOR_MIN_FIT_R_SQUARED; each relevant zone needs
 * SENSOR_REGION_MIN_STARS. Tilt takes the median of three opposite-edge
 * midpoint optima per independent mode within the relevant curves' common
 * fitted travel, then combines H/V into four screws.
 * Backfocus minimizes equal-weighted outer-zone mean fitted HFD over the
 * intersection of fitted travel. No extrapolation or automatic movement.
 * get reports INSUFFICIENT while coverage/bracketing is incomplete. Finish
 * reports persistence status independently of optical sufficiency and always
 * releases a validly finished context; inspect result.valid for a solution.
 */
#ifndef SENSOR_METROLOGY_H
#define SENSOR_METROLOGY_H

#include "image_analysis.h"

#ifdef __cplusplus
extern "C" {
#endif

enum SensorMetrologyStatus {
    SENSOR_METROLOGY_OK = 0,
    SENSOR_METROLOGY_INVALID = -1,
    SENSOR_METROLOGY_STATE = -2, /* Already active on start; inactive on add/finish. */
    SENSOR_METROLOGY_IO = -3,
    SENSOR_METROLOGY_MEMORY = -4,
    SENSOR_METROLOGY_INSUFFICIENT = -5
};

EXPORT int CALL start_tilt_computation(const char *directory,
    uint32_t width, uint32_t height);
EXPORT int CALL add_tilt_point(const StarRecord *stars, int32_t axis,
    const int32_t *offsets, const char *observation_json);
EXPORT int CALL get_tilt_result(double *turns, uint32_t *counts, double *optima);
EXPORT int CALL finish_tilt_computation(const char *completion_json);
EXPORT int CALL start_backfocus_computation(const char *directory,
    uint32_t width, uint32_t height);
EXPORT int CALL add_backfocus_point(const StarRecord *stars, int32_t axis,
    const int32_t *offsets, const char *observation_json);
EXPORT int CALL get_backfocus_result(double *turns, uint32_t *counts, double *optima);
EXPORT int CALL finish_backfocus_computation(const char *completion_json);

#ifdef __cplusplus
}
#endif
#endif
