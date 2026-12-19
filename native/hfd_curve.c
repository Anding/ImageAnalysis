#include "hfd_curve.h"
#include "analysis_parameters.h"
#include <float.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static double clamp_double(double value, double low, double high)
{
    return value < low ? low : (value > high ? high : value);
}

static double model_value(double h, double slope, double focus, double x)
{
    double offset = slope * (x - focus);
    return hypot(h, offset);
}

static int solve3(double matrix[3][3], double rhs[3], double result[3])
{
    double augmented[3][4], scale = 0.0;
    int row, column, pivot;
    for (row = 0; row < 3; ++row) {
        for (column = 0; column < 3; ++column) {
            augmented[row][column] = matrix[row][column];
            if (fabs(matrix[row][column]) > scale)
                scale = fabs(matrix[row][column]);
        }
        augmented[row][3] = rhs[row];
    }
    if (!(scale > 0.0) || !isfinite(scale))
        return 0;
    for (column = 0; column < 3; ++column) {
        double largest = fabs(augmented[column][column]);
        pivot = column;
        for (row = column + 1; row < 3; ++row) {
            if (fabs(augmented[row][column]) > largest) {
                largest = fabs(augmented[row][column]);
                pivot = row;
            }
        }
        if (largest <= scale * 1e-14)
            return 0;
        if (pivot != column) {
            int j;
            for (j = column; j < 4; ++j) {
                double swap = augmented[column][j];
                augmented[column][j] = augmented[pivot][j];
                augmented[pivot][j] = swap;
            }
        }
        {
            double divisor = augmented[column][column];
            int j;
            for (j = column; j < 4; ++j)
                augmented[column][j] /= divisor;
        }
        for (row = 0; row < 3; ++row) {
            double factor;
            int j;
            if (row == column)
                continue;
            factor = augmented[row][column];
            for (j = column; j < 4; ++j)
                augmented[row][j] -= factor * augmented[column][j];
        }
    }
    for (row = 0; row < 3; ++row)
        result[row] = augmented[row][3];
    return 1;
}

static int normal_equations(const double *x, const double *y, size_t count,
    const double parameters[3], double normal[3][3], double gradient[3],
    double *sse)
{
    size_t i;
    int row, column;
    memset(normal, 0, 9 * sizeof(double));
    memset(gradient, 0, 3 * sizeof(double));
    *sse = 0.0;
    for (i = 0; i < count; ++i) {
        double h = parameters[0], slope = parameters[1], focus = parameters[2];
        double offset = x[i] - focus, model = model_value(h, slope, focus, x[i]);
        double residual = y[i] - model;
        double jacobian[3];
        if (!(model > 0.0) || !isfinite(model) || !isfinite(residual))
            return 0;
        jacobian[0] = h / model;
        jacobian[1] = slope * offset * offset / model;
        jacobian[2] = -slope * slope * offset / model;
        *sse += residual * residual;
        for (row = 0; row < 3; ++row) {
            gradient[row] += jacobian[row] * residual;
            for (column = 0; column < 3; ++column)
                normal[row][column] += jacobian[row] * jacobian[column];
        }
    }
    return isfinite(*sse);
}

static int nonlinear_fit(const double *x, const double *y, size_t count,
    double minimum_x, double maximum_x, double initial_focus,
    double parameters[3], double *sse)
{
    double normal[3][3], gradient[3], damping = FIT_INITIAL_DAMPING;
    int iteration;
    parameters[2] = clamp_double(initial_focus, minimum_x, maximum_x);
    if (!normal_equations(x, y, count, parameters, normal, gradient, sse))
        return 0;
    for (iteration = 0; iteration < FIT_MAX_ITERATIONS; ++iteration) {
        double damped[3][3], step[3], candidate[3], candidate_sse;
        double candidate_normal[3][3], candidate_gradient[3];
        double relative_step = 0.0;
        int i, j;
        memcpy(damped, normal, sizeof(damped));
        for (i = 0; i < 3; ++i)
            damped[i][i] += damping * fmax(normal[i][i], 1e-12);
        if (!solve3(damped, gradient, step))
            return 0;
        for (i = 0; i < 3; ++i) {
            candidate[i] = parameters[i] + step[i];
            relative_step = fmax(relative_step,
                fabs(step[i]) / fmax(1.0, fabs(parameters[i])));
        }
        if (!(candidate[0] > 0.0) || !(candidate[1] > 0.0) ||
            !isfinite(candidate[0]) || !isfinite(candidate[1]))
            candidate_sse = HUGE_VAL;
        else {
            candidate[2] = clamp_double(candidate[2], minimum_x, maximum_x);
            if (!normal_equations(x, y, count, candidate, candidate_normal,
                candidate_gradient, &candidate_sse))
                candidate_sse = HUGE_VAL;
        }
        if (candidate_sse < *sse) {
            double improvement = *sse - candidate_sse;
            memcpy(parameters, candidate, 3 * sizeof(double));
            *sse = candidate_sse;
            memcpy(normal, candidate_normal, sizeof(normal));
            memcpy(gradient, candidate_gradient, sizeof(gradient));
            damping = fmax(damping / 3.0, 1e-12);
            if (relative_step <= FIT_RELATIVE_TOLERANCE ||
                improvement <= FIT_RELATIVE_TOLERANCE * fmax(1.0, *sse))
                break;
        } else {
            damping *= 10.0;
            if (damping > 1e16)
                break;
        }
        for (j = 0; j < 3; ++j)
            if (!isfinite(gradient[j]))
                return 0;
    }
    return isfinite(*sse);
}

static int inverse3(const double matrix[3][3], double inverse[3][3])
{
    int column, row;
    for (column = 0; column < 3; ++column) {
        double copy[3][3], rhs[3] = {0.0, 0.0, 0.0}, result[3];
        memcpy(copy, matrix, sizeof(copy));
        rhs[column] = 1.0;
        if (!solve3(copy, rhs, result))
            return 0;
        for (row = 0; row < 3; ++row)
            inverse[row][column] = result[row];
    }
    return 1;
}

int fit_hfd_curve(const double *observed_x, const double *observed_y,
    size_t count, size_t minimum_positions, double minimum_r_squared, HfdCurve *result)
{
    double *storage, *x, *y, parameters[3], best_parameters[3];
    double minx, maxx, span, origin, miny = HUGE_VAL, maxy = 0.0;
    double best_sse = HUGE_VAL, variance, total = 0.0, mean = 0.0;
    double normal[3][3], gradient[3], inverse[3][3], residual_sse;
    size_t i, minimum_index = 0;
    int guess, fitted = 0, success = 0;

    if (count < minimum_positions)
        return 0;
    if (count > SIZE_MAX / (2 * sizeof(*storage)))
        return 0;
    storage = (double *)malloc(2 * count * sizeof(*storage));
    if (!storage)
        return 0;
    x = storage;
    y = storage + count;
    minx = observed_x[0];
    maxx = observed_x[count - 1];
    if (!(maxx > minx))
        goto done;
    origin = minx / 2.0 + maxx / 2.0;
    span = (maxx - minx) / 2.0;
    if (!(span > 0.0) || !isfinite(span))
        goto done;
    for (i = 0; i < count; ++i) {
        x[i] = (observed_x[i] - origin) / span;
        y[i] = observed_y[i];
        mean += y[i];
        if (y[i] < miny) {
            miny = y[i];
            minimum_index = i;
        }
        if (y[i] > maxy)
            maxy = y[i];
    }
    mean /= count;
    for (i = 0; i < count; ++i) {
        double delta = y[i] - mean;
        total += delta * delta;
    }
    if (!(total > 0.0) || !isfinite(total))
        goto done;
    for (guess = 0; guess < 2; ++guess) {
        double focus0 = guess == 0 ? x[minimum_index] : 0.0;
        double distance = fmax(fabs(x[0] - focus0), fabs(x[count - 1] - focus0));
        double h = fmax(miny * 0.9, DBL_MIN);
        double slope = sqrt(fmax(maxy * maxy - h * h, 0.0)) /
            fmax(distance, 0.1);
        double sse;
        parameters[0] = h;
        parameters[1] = fmax(slope, h * 1e-3);
        if (nonlinear_fit(x, y, count, x[0], x[count - 1], focus0,
            parameters, &sse) && sse < best_sse) {
            memcpy(best_parameters, parameters, sizeof(best_parameters));
            best_sse = sse;
            fitted = 1;
        }
    }
    if (!fitted || !(best_parameters[0] > 0.0) ||
        !(best_parameters[1] > 0.0) ||
        best_parameters[2] <= x[0] || best_parameters[2] >= x[count - 1] ||
        !isfinite(best_sse) || 1.0 - best_sse / total < minimum_r_squared)
        goto done;
    if (!normal_equations(x, y, count, best_parameters, normal, gradient,
        &residual_sse) || !inverse3(normal, inverse))
        goto done;
    variance = residual_sse / (count - 3) * inverse[2][2];
    if (!(variance >= 0.0) || !isfinite(variance))
        goto done;
    result->minimum_hfd = best_parameters[0];
    result->slope = best_parameters[1] / span;
    result->lower = minx; result->upper = maxx;
    result->focus = origin + best_parameters[2] * span;
    result->uncertainty = sqrt(variance) * span;
    success = isfinite(result->focus) && isfinite(result->uncertainty);
done:
    free(storage);
    return success;
}
