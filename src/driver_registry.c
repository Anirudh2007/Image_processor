#include "driver_registry.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

extern const ImageDriver bmp_driver;
extern const ImageDriver png_driver;
extern const ImageDriver jpeg_driver;

/* To add a format: write its driver in src/drivers/ and add it here. */
static const ImageDriver *const drivers[] = {
    &bmp_driver,
#ifdef HAVE_LIBPNG
    &png_driver,
#endif
#ifdef HAVE_LIBJPEG
    &jpeg_driver,
#endif
};
#define DRIVER_COUNT (sizeof drivers / sizeof drivers[0])

/* Formats people often try. Knowing their names makes the error useful. */
static const char *name_of_unsupported(const uint8_t *b, size_t n)
{
    if (n >= 4 && memcmp(b, "GIF8", 4) == 0) return "GIF";
    if (n >= 12 && memcmp(b, "RIFF", 4) == 0 && memcmp(b + 8, "WEBP", 4) == 0)
        return "WebP";
    if (n >= 12 && memcmp(b + 4, "ftyp", 4) == 0) {
        if (memcmp(b + 8, "avif", 4) == 0) return "AVIF";
        if (memcmp(b + 8, "hei", 3) == 0 || memcmp(b + 8, "mif1", 4) == 0)
            return "HEIC";
    }
    if (n >= 4 && (memcmp(b, "II*\0", 4) == 0 || memcmp(b, "MM\0*", 4) == 0))
        return "TIFF";
    return NULL;
}

const ImageDriver *driver_for_reading(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        set_error("Cannot open '%s'.", path);
        return NULL;
    }
    uint8_t start[16];
    size_t  n = fread(start, 1, sizeof start, f);
    fclose(f);

    for (size_t i = 0; i < DRIVER_COUNT; i++) {
        const ImageDriver *d = drivers[i];
        if (n >= d->magic_len && memcmp(start, d->magic, d->magic_len) == 0)
            return d;
    }

    const char *name = name_of_unsupported(start, n);
    if (n == 0)
        set_error("The file is empty.");
    else if (name)
        set_error("This is a %s file. Only JPEG, PNG and BMP files work here.",
                  name);
    else
        set_error("This is not a picture this tool knows. Only JPEG, PNG and "
                  "BMP files work here.");
    return NULL;
}

static int same_ignoring_case(const char *a, const char *b)
{
    while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
        a++;
        b++;
    }
    return *a == *b;
}

const ImageDriver *driver_for_writing(const char *path)
{
    const char *dot = strrchr(path, '.');

    for (size_t i = 0; dot && i < DRIVER_COUNT; i++)
        for (int k = 0; k < 2; k++) {
            const char *ext = drivers[i]->extensions[k];
            if (ext && same_ignoring_case(dot, ext))
                return drivers[i];
        }
    set_error("The output name must end in .png, .jpg or .bmp: '%s'.", path);
    return NULL;
}
