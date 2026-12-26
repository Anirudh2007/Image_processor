/* The functions the web page calls. They use the same drivers and filters
 * as the command line tool. Files arrive through Emscripten's in-memory
 * file system, so the drivers still use fopen as normal. */

#include <emscripten.h>
#include <stdlib.h>
#include <string.h>

#include "driver_registry.h"
#include "filters.h"

static Image   original;   /* the opened picture, never changed */
static Image   result;     /* the picture after the filter */
static uint8_t *preview;
static const char *format_name = "";

/* Opens the file. Returns 0 if it worked. If not, the picture that was open
 * before stays open. */
EMSCRIPTEN_KEEPALIVE int api_open(const char *path)
{
    Image next = {0}, next_result = {0};
    const ImageDriver *driver = driver_for_reading(path);
    if (!driver || driver->load(path, &next) != 0) return -1;
    if (image_alloc(&next_result, next.width, next.height, next.channels) != 0) {
        image_free(&next);
        return -1;
    }
    image_free(&original);
    image_free(&result);
    original    = next;
    result      = next_result;
    format_name = driver->name;
    return 0;
}

EMSCRIPTEN_KEEPALIVE int         api_width(void)    { return original.width; }
EMSCRIPTEN_KEEPALIVE int         api_height(void)   { return original.height; }
EMSCRIPTEN_KEEPALIVE int         api_channels(void) { return original.channels; }
EMSCRIPTEN_KEEPALIVE const char *api_format(void)   { return format_name; }
EMSCRIPTEN_KEEPALIVE const char *api_error(void)    { return last_error(); }
EMSCRIPTEN_KEEPALIVE int         api_max_pixels(void) { return IMAGE_MAX_PIXELS; }

/* The filter list, so the page does not keep its own copy of the ranges. */
EMSCRIPTEN_KEEPALIVE int         api_filter_count(void)  { return filter_count; }
EMSCRIPTEN_KEEPALIVE const char *api_filter_name(int i)  { return filters[i].name; }
EMSCRIPTEN_KEEPALIVE int         api_filter_min(int i)   { return filters[i].min; }
EMSCRIPTEN_KEEPALIVE int         api_filter_max(int i)   { return filters[i].max; }
EMSCRIPTEN_KEEPALIVE int         api_filter_start(int i) { return filters[i].start; }

/* Runs a filter on a fresh copy of the picture. Returns the time the filter
 * itself took in milliseconds, or -1 if it failed. */
EMSCRIPTEN_KEEPALIVE double api_run(const char *name, int amount)
{
    const Filter *filter = filter_find(name);
    if (!filter || !original.data) return -1;
    memcpy(result.data, original.data, image_bytes(&original));

    double start = emscripten_get_now();
    if (filter_apply(&result, filter, amount) != 0) return -1;
    return emscripten_get_now() - start;
}

/* Saves the result. The end of the name decides the format. */
EMSCRIPTEN_KEEPALIVE int api_save(const char *path)
{
    const ImageDriver *driver = driver_for_writing(path);
    return driver && result.data ? driver->save(path, &result) : -1;
}

/* Makes a small RGBA copy for the screen in "preview". Each new pixel is the
 * average of the pixels it covers. The new size must not be larger. */
static int shrink(const Image *img, int width, int height)
{
    if (!img->data || width < 1 || height < 1 ||
        width > img->width || height > img->height) return -1;

    free(preview);
    preview = malloc((size_t)width * height * 4);
    if (!preview) return -1;

    uint8_t *out = preview;
    for (int y = 0; y < height; y++) {
        int top    = (int)((int64_t)y * img->height / height);
        int bottom = (int)((int64_t)(y + 1) * img->height / height);
        for (int x = 0; x < width; x++, out += 4) {
            int left  = (int)((int64_t)x * img->width / width);
            int right = (int)((int64_t)(x + 1) * img->width / width);
            uint64_t sum[4] = {0};
            for (int py = top; py < bottom; py++) {
                const uint8_t *p = img->data +
                    ((size_t)py * img->width + left) * img->channels;
                for (int px = left; px < right; px++, p += img->channels) {
                    unsigned alpha = img->channels == 4 ? p[3] : 255;
                    for (int c = 0; c < 3; c++) sum[c] += p[c] * alpha;
                    sum[3] += alpha;
                }
            }
            uint64_t count = (uint64_t)(bottom - top) * (right - left);
            for (int c = 0; c < 3; c++)
                out[c] = sum[3] ? (uint8_t)((sum[c] + sum[3] / 2) / sum[3]) : 0;
            out[3] = (uint8_t)((sum[3] + count / 2) / count);
        }
    }
    return 0;
}

/* which: 0 = original, 1 = result. Returns NULL if it failed. */
EMSCRIPTEN_KEEPALIVE uint8_t *api_preview(int which, int width, int height)
{
    return shrink(which ? &result : &original, width, height) == 0 ? preview : NULL;
}

/* A small copy of what a filter would give, for the contact strip. The filter
 * runs on a full-size copy, which is then shrunk. Filtering a small copy would
 * be quicker, but edges and sharpen would look much stronger than they are. */
EMSCRIPTEN_KEEPALIVE uint8_t *api_thumbnail(const char *name, int amount,
                                            int width, int height)
{
    const Filter *filter = filter_find(name);
    Image copy = {0};
    if (!filter || image_alloc(&copy, original.width, original.height,
                               original.channels) != 0) return NULL;
    memcpy(copy.data, original.data, image_bytes(&original));
    int failed = filter_apply(&copy, filter, amount) != 0 ||
                 shrink(&copy, width, height) != 0;
    image_free(&copy);
    return failed ? NULL : preview;
}

/* Makes the result the same as the original again. */
EMSCRIPTEN_KEEPALIVE void api_reset(void)
{
    if (original.data) memcpy(result.data, original.data, image_bytes(&original));
}

static int inside(int i, int count)
{
    return i < 0 ? 0 : i >= count ? count - 1 : i;
}

/* The 5 by 5 pixels around (x, y) before the filter, as RGBA. The loupe on
 * the page draws them. Outside the picture, the edge pixel is used again. */
EMSCRIPTEN_KEEPALIVE uint8_t *api_around(int x, int y)
{
    static uint8_t around[5 * 5 * 4];
    if (!original.data) return NULL;
    uint8_t *out = around;
    for (int dy = -2; dy <= 2; dy++) {
        for (int dx = -2; dx <= 2; dx++, out += 4) {
            const uint8_t *p = original.data +
                ((size_t)inside(y + dy, original.height) * original.width +
                 inside(x + dx, original.width)) * original.channels;
            memcpy(out, p, 3);
            out[3] = original.channels == 4 ? p[3] : 255;
        }
    }
    return around;
}

/* The numbers behind one pixel, for the "how it works" part of the page:
 *   [0..35]  the 3 by 3 pixels around (x, y) before the filter, RGBA
 *   [36..39] the pixel after the filter, RGBA
 *   [40..43] for blur: the whole window added up (R, G, B, weight)
 * The window is added up here the slow and simple way. The filter uses
 * running sums, so this is also a check on the filter. */
EMSCRIPTEN_KEEPALIVE uint32_t *api_explain(int x, int y, int radius)
{
    static uint32_t numbers[44];
    if (!result.data) return NULL;
    x = inside(x, original.width);
    y = inside(y, original.height);
    memset(numbers, 0, sizeof numbers);

    int channels = original.channels;
    for (int dy = -radius; dy <= radius; dy++) {
        for (int dx = -radius; dx <= radius; dx++) {
            const uint8_t *p = original.data +
                ((size_t)inside(y + dy, original.height) * original.width +
                 inside(x + dx, original.width)) * channels;
            uint32_t alpha  = channels == 4 ? p[3] : 255;
            uint32_t weight = channels == 4 ? p[3] : 1;
            for (int c = 0; c < 3; c++) numbers[40 + c] += p[c] * weight;
            numbers[43] += weight;

            if (dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1) {
                uint32_t *cell = numbers + ((dy + 1) * 3 + dx + 1) * 4;
                for (int c = 0; c < 3; c++) cell[c] = p[c];
                cell[3] = alpha;
            }
        }
    }
    const uint8_t *after = result.data + ((size_t)y * original.width + x) * channels;
    for (int c = 0; c < 3; c++) numbers[36 + c] = after[c];
    numbers[39] = channels == 4 ? after[3] : 255;
    return numbers;
}
