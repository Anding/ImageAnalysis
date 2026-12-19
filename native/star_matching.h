/* Shared mutual-nearest centroid matching; no run state or input mutation. */
#ifndef STAR_MATCHING_H
#define STAR_MATCHING_H

#include "image_analysis.h"

typedef struct StarPosition {
    double x, y;
} StarPosition;

/* Match one identity within MATCH_RADIUS_PIXELS in both directions.
 * Equal-distance ties and non-finite centroids never produce a match.
 */
int match_star(const StarRecord *stars, int count,
    const StarPosition *positions, int identities, int identity);

#endif
