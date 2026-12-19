#ifndef HFD_CURVE_H
#define HFD_CURVE_H

#include <stddef.h>

/* HFD = hypot(minimum_hfd, slope * (position - focus)).
 * Sorted, distinct positions and positive finite HFDs are caller-owned.
 * The minimum must lie strictly within the observations; no extrapolation.
 */
typedef struct HfdCurve {
    double focus, uncertainty, minimum_hfd, slope;
    double lower, upper;
} HfdCurve;

int fit_hfd_curve(const double *x, const double *y, size_t count,
    size_t minimum_positions, double minimum_r_squared, HfdCurve *result);

#endif
