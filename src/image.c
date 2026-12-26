#include "image.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

/* The largest allowed picture must fit in size_t, also when that is 32-bit. */
_Static_assert((uint64_t)IMAGE_MAX_PIXELS * 4 < SIZE_MAX / 4,
               "IMAGE_MAX_PIXELS is too large for this machine");

static char error_text[256];

void set_error(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(error_text, sizeof error_text, format, args);
    va_end(args);
}

const char *last_error(void)
{
    return error_text;
}

int image_alloc(Image *img, int64_t width, int64_t height, int channels)
{
    if (width < 1 || height < 1 || (channels != 3 && channels != 4)) {
        set_error("The file gives an impossible picture size.");
        return -1;
    }
    if (width > IMAGE_MAX_SIDE || height > IMAGE_MAX_SIDE ||
        width * height > IMAGE_MAX_PIXELS) {
        set_error("The picture is too large: %lld by %lld pixels. The limit is "
                  "%d million pixels, and %d on one side.",
                  (long long)width, (long long)height,
                  IMAGE_MAX_PIXELS / 1000000, IMAGE_MAX_SIDE);
        return -1;
    }

    uint8_t *data = malloc((size_t)width * (size_t)height * (size_t)channels);
    if (!data) {
        set_error("There is not enough memory for this picture.");
        return -1;
    }
    img->data     = data;
    img->width    = (int)width;
    img->height   = (int)height;
    img->channels = channels;
    return 0;
}

void image_free(Image *img)
{
    free(img->data);
    img->data = NULL;
}

size_t image_bytes(const Image *img)
{
    return (size_t)img->width * (size_t)img->height * (size_t)img->channels;
}

void image_row_on_white(const Image *img, int y, uint8_t *rgb)
{
    const uint8_t *in = img->data + (size_t)y * img->width * img->channels;

    for (int x = 0; x < img->width; x++) {
        int alpha = img->channels == 4 ? in[3] : 255;
        for (int c = 0; c < 3; c++)
            rgb[c] = (uint8_t)((in[c] * alpha + 255 * (255 - alpha) + 127) / 255);
        in  += img->channels;
        rgb += 3;
    }
}
