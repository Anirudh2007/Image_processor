#include "filters.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static uint8_t clamp_byte(int v)
{
    return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

static int clamp_index(int i, int count)
{
    return i < 0 ? 0 : i >= count ? count - 1 : i;
}

/* C division drops the fraction. This one rounds to the nearest number. */
static int divide_rounded(int n, int d)
{
    return n >= 0 ? (n + d / 2) / d : -((-n + d / 2) / d);
}

/* ---- Filters that look at one pixel at a time ---- */

/* A byte has only 256 values, so work out each answer once. */
static void apply_table(Image *img, const uint8_t table[256])
{
    size_t pixels = (size_t)img->width * img->height;
    uint8_t *p = img->data;
    for (size_t i = 0; i < pixels; i++, p += img->channels)
        for (int c = 0; c < 3; c++)
            p[c] = table[p[c]];
}

static int invert(Image *img, int amount)
{
    (void)amount;
    uint8_t table[256];
    for (int v = 0; v < 256; v++) table[v] = (uint8_t)(255 - v);
    apply_table(img, table);
    return 0;
}

static int brightness(Image *img, int amount)
{
    uint8_t table[256];
    for (int v = 0; v < 256; v++) table[v] = clamp_byte(v + amount);
    apply_table(img, table);
    return 0;
}

/* Moves each value away from middle grey (128), or towards it.
 * 100 per cent leaves the picture as it is. */
static int contrast(Image *img, int percent)
{
    uint8_t table[256];
    for (int v = 0; v < 256; v++) {
        int distance = divide_rounded((v - 128) * percent, 100);
        table[v] = clamp_byte(128 + distance);
    }
    apply_table(img, table);
    return 0;
}

/* Eyes see green as brighter than red, and red as brighter than blue.
 * These are the usual weights for that (ITU-R BT.601). */
int grey_of(const uint8_t *p)
{
    int sum = 299 * p[0] + 587 * p[1] + 114 * p[2];
    return (sum + 500) / 1000;
}

static int greyscale(Image *img, int amount)
{
    (void)amount;
    size_t pixels = (size_t)img->width * img->height;
    uint8_t *p = img->data;
    for (size_t i = 0; i < pixels; i++, p += img->channels)
        p[0] = p[1] = p[2] = (uint8_t)grey_of(p);
    return 0;
}

/* ---- Blur ---- */

/* For each x, adds up the pixels from x - radius to x + radius. The window
 * moves one step at a time: add the pixel that enters, take away the one
 * that leaves. So a wide blur takes about as long as a narrow one.
 *
 * Each sum has 4 parts: red, green, blue and total weight. The weight of a
 * pixel is its alpha, so see-through pixels do not smear their colour. */
static void sum_along_row(const uint8_t *row, int width, int channels,
                          int radius, uint32_t *out)
{
    int has_alpha = channels == 4;
    uint32_t sum[4] = {0};

    for (int i = -radius; i <= radius; i++) {
        const uint8_t *p = row + (size_t)clamp_index(i, width) * channels;
        uint32_t weight = has_alpha ? p[3] : 1;
        for (int c = 0; c < 3; c++) sum[c] += p[c] * weight;
        sum[3] += weight;
    }
    for (int x = 0; x < width; x++) {
        memcpy(out + (size_t)x * 4, sum, sizeof sum);

        const uint8_t *in  = row + (size_t)clamp_index(x + radius + 1, width) * channels;
        const uint8_t *old = row + (size_t)clamp_index(x - radius, width) * channels;
        uint32_t in_weight  = has_alpha ? in[3]  : 1;
        uint32_t old_weight = has_alpha ? old[3] : 1;
        for (int c = 0; c < 3; c++)
            sum[c] += in[c] * in_weight - old[c] * old_weight;
        sum[3] += in_weight - old_weight;
    }
}

/* Box blur: each pixel becomes the average of the square around it.
 * It is separable: adding along the rows and then adding those sums down the
 * columns gives the same total as visiting the whole square.
 * Outside the picture, the nearest edge pixel is used again.
 *
 * The largest total is 101 * 101 * 255 * 255, which fits in 32 bits. */
static int blur(Image *img, int radius)
{
    int width = img->width, height = img->height, channels = img->channels;
    int    kept      = 2 * radius + 1;            /* rows inside the window */
    size_t row_cells = (size_t)width * 4;

    /* Row sums are kept because the picture is overwritten as we go down.
     * Row y is stored in slot y % kept. */
    uint32_t *rows  = malloc(row_cells * kept * sizeof *rows);
    uint32_t *total = calloc(row_cells, sizeof *total);
    if (!rows || !total) {
        free(rows);
        free(total);
        set_error("There is not enough memory to blur this picture.");
        return -1;
    }

    size_t row_bytes = (size_t)width * channels;
    for (int y = 0; y <= radius && y < height; y++)
        sum_along_row(img->data + y * row_bytes, width, channels, radius,
                      rows + (y % kept) * row_cells);
    for (int i = -radius; i <= radius; i++) {
        const uint32_t *row = rows + (clamp_index(i, height) % kept) * row_cells;
        for (size_t k = 0; k < row_cells; k++) total[k] += row[k];
    }

    for (int y = 0; y < height; y++) {
        uint8_t *p = img->data + y * row_bytes;
        for (int x = 0; x < width; x++, p += channels) {
            const uint32_t *t = total + (size_t)x * 4;
            if (t[3] == 0) continue;       /* all invisible */
            for (int c = 0; c < 3; c++)
                p[c] = (uint8_t)((t[c] + t[3] / 2) / t[3]);
        }

        /* Move the window down one row. The row that leaves is taken away
         * first, because the new row may be stored in the same slot. */
        const uint32_t *old = rows + (clamp_index(y - radius, height) % kept) * row_cells;
        for (size_t k = 0; k < row_cells; k++) total[k] -= old[k];

        int       next = y + radius + 1;
        uint32_t *in   = rows + (clamp_index(next, height) % kept) * row_cells;
        if (next < height)
            sum_along_row(img->data + next * row_bytes, width, channels, radius, in);
        for (size_t k = 0; k < row_cells; k++) total[k] += in[k];
    }
    free(rows);
    free(total);
    return 0;
}

/* ---- Filters that look at the 8 pixels around each pixel ---- */

/* The value of a pixel's neighbour. An invisible neighbour can hold any
 * colour, so the middle pixel is used in its place. */
static int value_of(const uint8_t *pixel, const uint8_t *middle, int c, int channels)
{
    return channels == 4 && pixel[3] == 0 ? middle[c] : pixel[c];
}

/* Handles one pixel. "around" points at the 3 by 3 pixels, row by row, so
 * around[4] is the middle. The answer goes into out. */
typedef void (*PixelStep)(const uint8_t *const around[9], int channels,
                          int amount, uint8_t *out);

/* Walks the picture from top to bottom. The picture is overwritten on the
 * way, so the old version of the current row and the row above are kept. */
static int for_each_3x3(Image *img, int amount, PixelStep step)
{
    int    width = img->width, height = img->height, channels = img->channels;
    size_t row_bytes = (size_t)width * channels;
    uint8_t *above = malloc(row_bytes);
    uint8_t *here  = malloc(row_bytes);
    if (!above || !here) {
        free(above);
        free(here);
        set_error("There is not enough memory for this filter.");
        return -1;
    }

    memcpy(above, img->data, row_bytes);          /* no row above the first */
    for (int y = 0; y < height; y++) {
        uint8_t *row = img->data + y * row_bytes;
        memcpy(here, row, row_bytes);
        const uint8_t *below = y + 1 < height ? row + row_bytes : here;

        for (int x = 0; x < width; x++) {
            size_t left   = (size_t)clamp_index(x - 1, width) * channels;
            size_t middle = (size_t)x * channels;
            size_t right  = (size_t)clamp_index(x + 1, width) * channels;
            const uint8_t *const around[9] = {
                above + left, above + middle, above + right,
                here  + left, here  + middle, here  + right,
                below + left, below + middle, below + right,
            };
            step(around, channels, amount, row + middle);
        }
        uint8_t *spare = above;                   /* this row is above the next */
        above = here;
        here  = spare;
    }
    free(above);
    free(here);
    return 0;
}

/* Adds back the difference between a pixel and its 4 direct neighbours. */
static void sharpen_pixel(const uint8_t *const around[9], int channels,
                          int percent, uint8_t *out)
{
    const uint8_t *m = around[4];
    for (int c = 0; c < 3; c++) {
        int difference = 4 * m[c]
                       - value_of(around[1], m, c, channels)
                       - value_of(around[3], m, c, channels)
                       - value_of(around[5], m, c, channels)
                       - value_of(around[7], m, c, channels);
        int change = divide_rounded(difference * percent, 100);
        out[c] = clamp_byte(m[c] + change);
    }
}

static int sharpen(Image *img, int percent)
{
    return for_each_3x3(img, percent, sharpen_pixel);
}

/* Sobel: how fast the brightness changes across (gx) and down (gy).
 * Large change means an edge. The picture is already grey here. */
static void edge_pixel(const uint8_t *const around[9], int channels,
                       int amount, uint8_t *out)
{
    (void)amount;
    int v[9];
    for (int i = 0; i < 9; i++)
        v[i] = value_of(around[i], around[4], 0, channels);

    int gx = (v[2] + 2 * v[5] + v[8]) - (v[0] + 2 * v[3] + v[6]);
    int gy = (v[6] + 2 * v[7] + v[8]) - (v[0] + 2 * v[1] + v[2]);
    int strength = (int)(sqrt((double)(gx * gx + gy * gy)) + 0.5);
    out[0] = out[1] = out[2] = clamp_byte(strength);
}

static int edges(Image *img, int amount)
{
    greyscale(img, 0);
    return for_each_3x3(img, amount, edge_pixel);
}

/* ---- The list ---- */

const Filter filters[] = {
    /* name          min   max  start */
    { "invert",        0,    0,    0, invert     },
    { "greyscale",     0,    0,    0, greyscale  },
    { "brightness", -255,  255,   60, brightness },   /* added to each value */
    { "contrast",      0,  300,  160, contrast   },   /* per cent */
    { "blur",          1,   50,    6, blur       },   /* radius in pixels */
    { "sharpen",       0,  300,  100, sharpen    },   /* per cent */
    { "edges",         0,    0,    0, edges      },
};
const int filter_count = sizeof filters / sizeof filters[0];

const Filter *filter_find(const char *name)
{
    for (int i = 0; i < filter_count; i++)
        if (strcmp(filters[i].name, name) == 0) return &filters[i];
    set_error("There is no filter called '%s'.", name);
    return NULL;
}

int filter_apply(Image *img, const Filter *filter, int amount)
{
    if (amount < filter->min || amount > filter->max) {
        if (filter->min == filter->max)
            set_error("The %s filter does not take an amount.", filter->name);
        else
            set_error("The amount for %s must be from %d to %d.",
                      filter->name, filter->min, filter->max);
        return -1;
    }
    return filter->run(img, amount);
}
