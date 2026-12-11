/* Capture-only sensor metrology ABI, schema and status authority.
 *
 * Win32 __cdecl; int is 32 bits. All strings are caller-owned NUL-terminated
 * strings, consumed synchronously. Directory uses the Windows CRT path encoding
 * and must already exist. Geometry is bitmap-local, in pixels, and nonzero.
 * There is one independent context per family; calls are not thread-safe.
 * Start never replaces an active run or overwrites an existing dataset.
 *
 * stars addresses MAX_STARS+1 readable StarRecords. positive_pixel_count == 0
 * terminates within those 257 entries; an empty list is an explicit observation.
 * JSON inputs are valid UTF-8 JSON objects supplied by the caller. C checks the
 * object envelope, not the JSON grammar or equipment-specific contents. The
 * caller supplies event, image UUID/authoritative path, four tilt or three
 * backfocus cumulative offsets (turns), acquisition metadata and, for backfocus,
 * autofocus UUID/acceptance/resulting focus. C preserves these opaque objects.
 *
 * Schema 1 files, owned only by C (events/images remain caller-owned):
 * run.json: schema, type, run UUID (directory basename), geometry, coordinate
 *   convention, family screw_labels (tilt TL/TR/BL/BR; backfocus B1/B2/B3),
 *   positive_rotation (clockwise viewed at adjustment screw head),
 *   star_retention (actual fixed grid_columns/grid_rows, stars_per_sector,
 *   max_stars and unused_slots_reassigned=false), actual analysis_parameters.h
 *   values and implementation/build identity.
 * observations.jsonl: {"schema":1,"observation":<caller object>,
 *   "star_count":N,"stars_file":"stars-NNNNNNNN.tsv"}. Whitespace outside JSON
 *   strings is removed to keep one observation per line; values are unchanged.
 * stars-NNNNNNNN.tsv: header then every StarRecord field, no terminator/padding.
 *   Doubles use C-locale %.17g; integer fields are decimal. Units are those in
 *   image_analysis.h. Filenames are unique even at repeated offsets/empty lists.
 * completion.json: {"schema":1,"completion":<caller object>}; caller supplies
 *   completed/interrupted status and final confirmed offsets.
 *
 * Each successful add flushes/closes its TSV then flushes the observation log.
 * Finish writes completion, flushes/closes, and releases that family's context.
 * Invalid input leaves an active context available. A write failure poisons the
 * context: further adds report IO; valid finish always releases it and reports
 * IO. Partial/orphan files may remain, never automatically recovered/deleted.
 * Flush means CRT visibility, not a guarantee against power loss. No algorithms,
 * hardware, autofocus state or retained caller pointers are involved.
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
    SENSOR_METROLOGY_MEMORY = -4
};

EXPORT int CALL start_tilt_computation(const char *directory,
    uint32_t width, uint32_t height);
EXPORT int CALL add_tilt_point(const StarRecord *stars,
    const char *observation_json);
EXPORT int CALL finish_tilt_computation(const char *completion_json);
EXPORT int CALL start_backfocus_computation(const char *directory,
    uint32_t width, uint32_t height);
EXPORT int CALL add_backfocus_point(const StarRecord *stars,
    const char *observation_json);
EXPORT int CALL finish_backfocus_computation(const char *completion_json);

#ifdef __cplusplus
}
#endif
#endif
