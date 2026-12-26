#ifndef IMAGE_H
#define IMAGE_H

#include <stddef.h>
#include <stdint.h>

/* A decoded picture. Pixel (x, y) starts at data[(y * width + x) * channels].
 *
 * Every driver must give the top row first and colours in the order red,
 * green, blue (then alpha). Without one shared rule, saving a BMP as a PNG
 * would turn the picture upside down and swap red with blue. */
typedef struct {
    uint8_t *data;
    int      width;
    int      height;
    int      channels;   /* 3 = RGB, 4 = RGB and alpha (how solid it is) */
} Image;

/* One file format. Each file in src/drivers/ fills in one of these. */
typedef struct {
    const char    *name;
    const char    *extensions[2];      /* the second one may be NULL */
    const uint8_t *magic;              /* first bytes of every such file */
    size_t         magic_len;
    int  (*load)(const char *path, Image *img);         /* 0 = worked */
    int  (*save)(const char *path, const Image *img);   /* 0 = worked */
    void (*print_details)(const char *path);            /* may be NULL */
} ImageDriver;

/* Sizes above these are refused. WebAssembly has a 32-bit size_t, so
 * width * height * channels could wrap round to a small number there, and
 * the code would then write past the end of a buffer that is too short.
 * 64 million was measured: the hardest file of that size (a progressive
 * JPEG) needs 1.2 GB in the browser, where the build allows 2 GB. */
#define IMAGE_MAX_SIDE   32768
#define IMAGE_MAX_PIXELS 64000000

/* Checks the size, then allocates img->data. Returns 0 if it worked. */
int  image_alloc(Image *img, int64_t width, int64_t height, int channels);
void image_free(Image *img);
size_t image_bytes(const Image *img);

/* Copies one row as RGB. See-through pixels are blended onto white, because
 * BMP (as written here) and JPEG cannot store transparency. */
void image_row_on_white(const Image *img, int y, uint8_t *rgb);

/* The reason for the last failure, in words for the person using the tool.
 * The command line prints it and the web page shows it. */
void        set_error(const char *format, ...);
const char *last_error(void);

#endif
