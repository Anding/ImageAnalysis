# ImageAnalysis

`NEED ImageAnalysis` loads the complete repository through `Library.f`:
pixel/statistics, display functions, stateless stars, focus curves and coarse
focus sweeps. It depends on Formats, not on the application. These remain separate source
files, not independently loadable packages.

## Coarse focus sweeps

The [findfocus technical essay](https://github.com/Anding/AstroImagingInForth/blob/main/docs/findfocus.md) explains the observing strategy, configurable equation and refinement, saved-autofocus replay evidence, and remaining limits of the method.

`FindFocus.f` binds the independent singleton in `native\findfocus.h`:
`configure_findfocus(radius, divisor, count_weight, roundness_weight, size_weight)`,
`start_findfocus(lower_limit, upper_limit, increment)`,
`add_findfocus_point(stars, position)`, and
`finish_findfocus(&best, &start, &end, &increment)`. All coordinates use signed
32-bit integer focuser steps and all functions return 0 on success or -1 on
invalid inputs/state (also no candidate at finish).

Start each sweep with the **original** configured limits and current increment.
Each frame scores `N^(count_weight/100) × median(roundness^(roundness_weight/100) / HFD^(2 × size_weight/100))`, using all available records up to `MAX_STARS`. Each integer weight is 0–100; weights are independent, need not sum to 100, and at least one must be nonzero. Defaults are all 100, preserving valid star count times median(roundness/HFD-squared). Zero disables a scoring component, not valid-star eligibility. Only finite positive HFD, roundness
in (0,1], and finite positive contributions count; saturation is not excluded.
Even-count medians average the central pair. Empty/all-invalid frames succeed
but cannot win, out-of-limit positions fail, and score ties keep the first
measured position. Input lists are consumed synchronously, never retained.

Configure before a run, between sweeps only. The radius is a positive integer percentage of the old increment on each side of the winner (default 50); the increment divisor is an integer at least two (default 5). Invalid configuration leaves settings unchanged.

Finish returns the best measured position, next bounds at best plus/minus
floor(old increment*radius/100) clipped to the original limits, and next increment
max(1,floor(old increment/divisor)). Finish deactivates the sweep even on failure;
outputs are untouched on failure. No scores/samples carry into another sweep.
The Forth caller includes both endpoints in each sweep and owns stopping,
equipment, acquisition, cancellation and optional FITS retention. There is no
native fitting, persistence or automatic autofocus.

Hardware-free validation: compile `native\findfocus.c` with
`native\test_findfocus.c` using `/W4 /WX` and run the resulting executable.
The Visual Studio project builds the exported ABI into `ImageAnalysisNative.dll`
for Win32 (VFX) and x64, alongside the existing native features.
`FindFocus_test1.f` is a hardware-free executable Forth ABI example; load it in
a fresh interpreter using the matching Win32 DLL.

## Live regional HFD

`StarRegions.f` binds `measure_star_regions(current, baseline, width, height, counts, matched, medians, deltas)`. Inputs are caller-owned, zero-terminated `StarRecord` tables; baseline may be null for the first image. Outputs are nine row-major current counts, matched counts, median current HFDs and median individual matched-star HFD changes, in bitmap pixels. Negative change means sharper. Fewer than `SENSOR_REGION_MIN_STARS` usable measurements produces NaN rather than a misleading value. Absolute measurements use current regions; pairs use baseline regions. Keep geometry, ROI, filter and exposure consistent. There is no native run state, persistence, autofocus or equipment operation.

`native\star_matching.c` supplies the same mutual-nearest centroid matcher to autofocus, sensor metrology and live comparison. Ties are rejected and radius remains in `analysis_parameters.h`. Validate with `native\test_star_regions.c` plus the existing `native\test_focus_curve.c`, compiling their respective source sets with `/W4 /WX`.

## Tracked-star sensor metrology

`SensorMetrology.f`, loaded by `Library.f`, binds separate tilt/backfocus numerical contexts. `native\sensor_metrology.h` defines the Win32 `__cdecl` ABI, status and schema:

```c
int start_tilt_computation(const char *directory, uint32_t width, uint32_t height);
int add_tilt_point(const StarRecord *stars, int32_t axis, const int32_t *offsets, const char *observation_json);
int get_tilt_result(double *turns, uint32_t *counts, double *optima);
int finish_tilt_computation(const char *completion_json);
int start_backfocus_computation(const char *directory, uint32_t width, uint32_t height);
int add_backfocus_point(const StarRecord *stars, int32_t axis, const int32_t *offsets, const char *observation_json);
int get_backfocus_result(double *turns, uint32_t *counts, double *optima);
int finish_backfocus_computation(const char *completion_json);
```

Forth creates the UUID directory and owns events, images, equipment and independent autofocus. C consumes stars synchronously, retains numerical HFD samples and receives confirmed cumulative offsets as signed hundredths of a turn, separately from opaque image/metadata JSON. Axis is 0 horizontal tilt, 1 vertical tilt or 2 backfocus. Only pure `(-s,+s,-s,+s)`, `(-s,-s,+s,+s)` or `(s,s,s)` positions enter fitting; uneven partial movements remain logged. Repeated coordinates replace numerical samples, not images/events. The shared mutual-nearest matcher advances centroid positions while preserving entry 3×3 regions; ties are skipped.

`native\hfd_curve.c` is the shared autofocus/metrology fitter: `HFD=hypot(h,slope*(position-best))`. Metrology separately tunes `SENSOR_MIN_POSITIONS` (5) and `SENSOR_MIN_FIT_R_SQUARED` (0.8), requires an interior optimum and at least `SENSOR_REGION_MIN_STARS` (5) fitted stars in each relevant region. Tilt takes three opposite-edge regional-optimum midpoints per mode and their median, then combines independent H/V into `(-H-V,H-V,-H+V,H+V)`. Backfocus minimises the mean predicted HFD of eight equally weighted outer regions over their common fitted travel; the centre is excluded. The convex fitted objective is solved by bounded derivative bisection. No extrapolation, screw movement or centre-weighted autofocus aggregation is used.

Get-result queries do not consume state. Outputs are four tilt or three backfocus double screw turns from entry zero, positive clockwise; regional counts are uint32 and optima are doubles. Tilt returns 18 regions (H then V); backfocus returns nine. Missing optima/corrections are NaN. Status `-5` means insufficient fitted coverage/bracketing, not capture failure; other statuses are 0 success, -1 invalid, -2 lifecycle, -3 I/O, -4 allocation. Geometry and the fixed physical capture view must stay unchanged; no preview rotation/flip is applied.

Schema 2 writes `run.json` (including actual analysis parameters), flushed `observations.jsonl` (image association, detection count and fit-included flag), and `completion.json` with numerical validity, screw turns, regional best positions and fitted counts. No star table is serialized. Empty lists are valid observations but cannot produce an optical solution. Finish persists completion and releases state independently of optical sufficiency; unavailable numerical values are JSON null. Existing datasets are never overwritten. After I/O failure a valid finish still releases the context and reports failure; partial files remain.

Hardware-free validation: compile `native\sensor_metrology.c`, `native\hfd_curve.c`, `native\star_matching.c` and `native\test_sensor_metrology.c` with `/W4 /WX` into `bld\test_sensor_metrology.exe`, then run `PowerShell\Test-SensorMetrology.ps1` for independent JSON/result checks and owned-dataset cleanup. Tests cover known optima, retakes, drift across region boundaries, equal regional weighting, insufficient distinct samples/coverage, non-bracketing and uneven movements. Build Win32/x64 through the project; deploy matching bindings/DLL together and restart owned Forth interpreters.

`ImageAnalysis.f` contains the Forth histogram, pixel-statistics and image
combination code. `compute-imageStats` writes only the existing pixel FITS
keywords `MEAN`, `MEDIAN`, `MEDIANAD` and `SATPIX` (plus their section marker).
It does not invoke star analysis.

`StarAnalysis.f` is the separate native star-analysis binding and caller.
Pass a caller-owned `frame` explicitly; no global `image` is defined:

```forth
need ImageAnalysis
frame compute-imageStats
frame analyze-stars
frame FRAME_STARS @  \ Address of the headerless, zero-terminated StarRecord list.
```

`analyze-stars ( frame -- )` reads `MEDIAN` from the frame metadata,
converts it to an unsigned 16-bit integer, and supplies that background to C.
Missing, malformed or out-of-range metadata supplies zero. It neither passes
nor scans the histogram. The caller owns consistent stage selection.
It allocates no result/statistics storage and writes **no FITS
metadata**. Native failures leave an empty list and are logged without aborting.
See `StarAnalysis_test1.f` for an executable synthetic-frame tutorial.
`DisplayFunction.f` remains the histogram-based display stretch.

## Native contract

`AnalyzeStars(pixels, width, height, median, mad, stars)` receives a
contiguous unsigned 16-bit bitmap, its logical dimensions, the already
calculated image-wide median and raw MAD in ADU, and the output address.
There is no detector limit argument or `starAnalysis.star-limit`: every call
returns up to 256 measured candidates. Negative results are -1 for invalid input
and -2 for allocation failure.
There is no native background calculation, calibrated SNR, frame summary, equipment
context or run state.

The Forth binding reads both values directly from `FRAME_STATISTICS`, without
reading FITS metadata or recalculating a histogram. C calculates
`max(MIN_SIGNAL_INCREMENT_ADU, MAD_MULTIPLIER * mad)` above the median.
This is a coordinated ABI change: six arguments and 104-byte records.
Update the DLL, ImageAnalysis bindings and ForthAstroFormats frame layout together,
and restart Forth after deployment. Old bindings or record allocations are unsafe.

`native\analysis_parameters.h` contains the compile-time detection, measurement,
tracking, curve-quality and exposure-guidance settings, with units and comments.
Rebuild the DLL after changing them; Forth and the C implementation do not duplicate
the tuning values. Mathematical constants and ABI capacities are not tuning
parameters. The following description uses the header's default values.

Detection uses eight-connected pixels **greater than median + max(16, 6 * MAD) ADU**, at
least three pixels per component. Each component supplies one candidate;
there is no deblending. Discovery scans the **whole bitmap**, accumulating
background-subtracted flux over each component's above-threshold pixels.
After measurement rejects invalid apertures and HFD outside 1..16 pixels,
the bitmap is divided into a fixed **4 x 4 grid**, retaining up to **16 candidates per sector** by this **discovery flux**. Sectors are equal fractions of the bitmap width and height, assigned by measured centroid; unused slots are not reassigned to other sectors. Equal-flux ties break by increasing X, then increasing Y. Candidates whose
discovery-centred aperture crosses the edge are excluded before selection.

Measurement precedes selection so invalid bright objects cannot consume slots.
A positive-flux centroid
refinement sets the circular 16-pixel measurement aperture. Candidates whose
aperture crosses an image edge are omitted. Nearby candidates can contaminate
each other's apertures; these initial rules do not classify blends.

Return at most **256** records, ordered by **measured aperture flux
descending, X ascending, Y ascending**, then a zero record. Saturation is not a
detection cutoff. Discovery flux is an overflow proxy: this does
not guarantee the globally brightest stars by aperture flux. Sub-threshold
wings can change the measured order.

The caller always
provides **257 records**, including the terminator; there is no buffer header
or separate capacity argument. Scratch storage is private to each call and freed before
return. On error the list starts with a zero record.

Brightness selection helps retain useful stars across focus frames, but list
rank is not identity: the independent focus curve matches stars by position.

The 104-byte, eight-byte-aligned `StarRecord` layout is declared in
`native\image_analysis.h` and in `ForthAstroFormats\Frame.f`:

| Offset | Field | Representation |
| --- | --- | --- |
| 0 | `positive_pixel_count` | `uint32_t`; zero terminates the list |
| 4 | `saturated_pixel_count` | `uint32_t`; raw samples equal to 65535 |
| 8, 16 | `x`, `y` | `double`; positive-flux centroid, zero-based bitmap pixel centres |
| 24 | `flux` | `double`; sum of positive background-subtracted ADU |
| 32 | `hfd` | `double`; half-flux diameter in bitmap pixels |
| 40, 48, 56 | `qxx`, `qyy`, `qxy` | `double`; positive-flux central second moments in pixels squared |
| 64 | `max_pixel` | `uint16_t`; maximum raw aperture sample; six tail-padding bytes |
| 72 | `roundness` | `double`; minor/major moment-axis width, 0..1 |
| 80 | `over_exposed_risk` | `double`; soft raw-peak headroom risk, 0..1 |
| 88 | `under_exposed_risk` | `double`; soft peak-significance risk, 0..1 |
| 96 | `exposure_scale` | `double`; calculated exposure multiplier |

Use `DF@` for C doubles in VFX Forth, **not `F@`** (80-bit extended).
Qxx=Qyy alone does not imply roundness: Qxy must also vanish. HFD comes from
positive pixel flux accumulated in 1/16-pixel radial bins about the returned
centroid, with linear interpolation in the half-flux bin, not from Q.
The flux centroid and central moments describe the pixels selected by the
refined aperture; the centroid can move slightly as its boundary changes.

Every frame always allocates its own zeroed statistics block and initially
empty star list, and frees both with `free-frame`. `compute-imageStats` reuses
that statistics block rather than reallocating it.
`FRAME_STARS` never refers to shared native result memory;
a later analysis of another frame does not overwrite it. ROI dimensions do
not change the frame's bitmap allocation capacity or its star-list allocation.

Build `ImageAnalysis_project\ImageAnalysis_project.vcxproj` as `Release|Win32`
and deploy `ImageAnalysisNative.dll` to MPE's Bin directory. Compile
`native\image_analysis.c` with `native\test_image_analysis.c` to run the
dependency-free numerical regression.

## Independent native focus curve

The same DLL exports the API in `native\focus_curve.h`, bound directly by
`FocusCurve.f`. `FocusCurve_test1.f` is a hardware-free executable example of a centre-weighted sweep:

```c
int start_computation(uint32_t width, uint32_t height);
int select_focus_stars(const StarRecord *stars, uint32_t *exposure);
int add_focus_point(const StarRecord *stars, int32_t focus_position,
                    uint32_t *exposure);
int finish_focus_point(void);
int finish_computation(int32_t *best_focus, uint32_t *error);
```

There is one active computation, not thread-safe. `start_computation` discards the previous run and accepts the bitmap width and height, both at least two pixels. Keep these dimensions and ROI/binning fixed throughout the run. There is no final survivor limit: every valid curve contributes. This changes the focus-run ABI; deploy the DLL and `FocusCurve.f` together and restart Forth.
`select_focus_stars` uses the entry-focus frame only for selection, not curve
samples. It ranks all candidates by equal default weights of roundness and
`min(1, flux / (2 * median_candidate_flux))`; coincident centroids are suppressed.
It freezes up to 256 identities and recommends the run's baseline exposure.
Selection also freezes a spatial weight `1 / (1 + u*u + v*v)` per identity. For bitmap coordinates, `u = (x - (width-1)/2) / ((width-1)/2)` and likewise for `v` and height. The centre has weight 1, an edge midpoint 1/2, and a corner 1/3. Tracking updates the matching coordinates but never these entry-frame weights. Brightness and roundness rank exposure guidance, not the final focus combination.

Later frames never populate new slots. Mutual nearest matching within eight
pixels skips ambiguous or competing detections. Keep ROI/binning fixed.

`add_focus_point` copies the best trial's complete matched HFD set at the current
position. Trial quality uses exposure risks in the top 32 selected identities,
including a penalty for missing detections. No clipping/roundness gate discards
curve samples. `finish_focus_point` commits the best available trial after
bounded retries, even when exposure targets could not be met. The input list
may immediately be reused or freed. Exposure is unsigned microseconds.
`add_focus_point` return values are:

| Return | Meaning |
| --- | --- |
| 0 | Desired low-risk coverage met, or no useful exposure change |
| 1 | Calculated exposure written; retake locally at the same focus |
| -1 | No measurement evidence or invalid input/allocation failure |

Exposure risks are heuristics, not calibrated probabilities: overexposure uses
raw ADC headroom; underexposure uses peak signal divided by `max(1, 1.4826*MAD)`.
Positive-only aperture flux is not treated as a calibrated SNR. The target peak
significance is 20 and peak headroom begins at 75% of 65535. Recommendations
use approximately linear raw-level scaling and squared significance scaling
for sky-dominated noise. Fixed camera bias, read noise and clipping weaken these
approximations: clipping gives only a shorter trial, not recovered true flux.
Exposure is bounded to 0.1..60 seconds. Forth accepts the selection recommendation
as the baseline and resets to it at every bracket position; local trials do not
change that baseline. These defaults require validation under the actual sky.

Exposure guidance retains its existing default coverage target of seven low-risk measurements (`AF_EXPOSURE_TARGET_STARS`) and candidate window of 32 (`AF_EXPOSURE_TOP_STARS`). These exposure-only settings no longer depend on a final survivor limit; spatial weights do not affect exposure recommendations or trial retention.

`finish_computation` commits pending samples, ends and frees the run. Each star
needs five distinct positions and whole-fit R² >= 0.8. The direct-HFD model is
`sqrt(h² + [s*(position-f)]²)`, with positive h/s and f inside the sampled bracket.
Repeated positions are averaged before fitting. No exposure-risk, saturation,
roundness or empirical contrast filter enters this stage. Combine all valid stellar focus estimates using their frozen spatial weights and a weighted median. At an exact half-weight split, use the midpoint of the two bounding values. No quality-ranked prefix or seven-star limit remains.

E is the ceiling of the largest of one step, the spatially weighted median individual focus standard error, and `1.4826` times the spatially weighted median absolute deviation of stellar focus estimates from the weighted focus. Use the same entry-frame weights for all three combinations. Individual errors use
the nonlinear-fit Jacobian covariance and residual variance with three fitted
parameters. E is a local diagnostic, not a calibrated confidence interval or
guarantee against systematic/model bias. A mathematically unavailable estimate
returns -1, leaves focus unchanged and reports E=`UINT32_MAX`; Forth retains
entry focus and continues. Only Forth gates an estimate by E (default <=50 steps).

Numerical background: [NIST least squares](https://www.itl.nist.gov/div898/handbook/pmd/section4/pmd431.htm)
and [Hocus Focus hyperbolic fitting](https://ghilios.github.io/hocus-focus/overview/hyperbola-fitting/).
The agreed three-parameter symmetric model is simpler than Hocus Focus's
four/five-parameter families; asymmetry can bias it. We do not adopt their
extra robust weighting/outlier gates, preserving the sample-count/R² boundary.

The curve module consumes only star records: it never invokes bitmap analysis,
controls equipment, writes FITS metadata or decides whether to apply focus.
Compile `native\focus_curve.c`, `native\hfd_curve.c` and `native\star_matching.c` with `native\test_focus_curve.c` for its
synthetic regression. `AstroImagingInForth\capabilities\Autofocus.f` is the
Forth caller: acquire through the existing pipeline, submit `FRAME_STARS`,
select once, retain best bounded trials at each position, and finish/apply or
retain entry focus according to E.

This is a replacement API, not an adapter. The previous `IA_*` analysis and
autofocus exports are removed. The legacy application autofocus script is no
longer automatically loaded.
