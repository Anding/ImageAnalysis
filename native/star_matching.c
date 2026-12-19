#include "star_matching.h"
#include "analysis_parameters.h"

#include <math.h>

int match_star(const StarRecord *stars, int count,
    const StarPosition *positions, int identities, int identity)
{
    double best = MATCH_RADIUS_PIXELS * MATCH_RADIUS_PIXELS;
    int selected = -1, tie = 0, nearest = -1, i;
    for (i = 0; i < count; ++i) {
        double dx, dy, distance;
        if (!isfinite(stars[i].x) || !isfinite(stars[i].y))
            continue;
        dx = stars[i].x - positions[identity].x;
        dy = stars[i].y - positions[identity].y;
        distance = dx * dx + dy * dy;
        if (distance < best || (selected < 0 && distance == best)) {
            best = distance;
            selected = i;
            tie = 0;
        } else if (distance == best && selected >= 0) {
            tie = 1;
        }
    }
    if (selected < 0 || tie)
        return -1;
    best = MATCH_RADIUS_PIXELS * MATCH_RADIUS_PIXELS;
    tie = 0;
    for (i = 0; i < identities; ++i) {
        double dx = stars[selected].x - positions[i].x;
        double dy = stars[selected].y - positions[i].y;
        double distance = dx * dx + dy * dy;
        if (distance < best || (nearest < 0 && distance == best)) {
            best = distance;
            nearest = i;
            tie = 0;
        } else if (distance == best && nearest >= 0) {
            tie = 1;
        }
    }
    return !tie && nearest == identity ? selected : -1;
}
