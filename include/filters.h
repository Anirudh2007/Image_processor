#ifndef FILTERS_H
#define FILTERS_H

#include "image.h"

/* Filters change img->data in place and never touch the alpha byte. */
typedef struct {
    const char *name;
    int min, max, start;   /* range of "amount"; min == max means unused */
    int (*run)(Image *img, int amount);
} Filter;

extern const Filter filters[];
extern const int    filter_count;

const Filter *filter_find(const char *name);   /* NULL if there is none */

/* Checks the amount, then runs the filter. Returns 0 if it worked. */
int filter_apply(Image *img, const Filter *filter, int amount);

/* How bright a colour looks, 0 to 255. Used by greyscale and edges. */
int grey_of(const uint8_t *pixel);

#endif
