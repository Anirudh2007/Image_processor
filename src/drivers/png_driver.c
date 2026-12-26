#ifdef HAVE_LIBPNG

#include "image.h"

#include <png.h>
#include <stdio.h>
#include <stdlib.h>

static const uint8_t PNG_MAGIC[] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };

/* libpng calls this when something is wrong. It must not return, so it jumps
 * back to the setjmp line of the function that was running. */
static void on_error(png_structp png, png_const_charp message)
{
    set_error("PNG problem: %s.", message);
    png_longjmp(png, 1);
}

static void on_warning(png_structp png, png_const_charp message)
{
    (void)png;
    (void)message;
}

static int png_load(const char *path, Image *img)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        set_error("Cannot open '%s'.", path);
        return -1;
    }
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL,
                                             on_error, on_warning);
    png_infop info = png ? png_create_info_struct(png) : NULL;
    if (!info) {
        set_error("There is not enough memory for this picture.");
        png_destroy_read_struct(&png, NULL, NULL);
        fclose(f);
        return -1;
    }

    if (setjmp(png_jmpbuf(png))) {                /* libpng jumps to here */
        image_free(img);
        png_destroy_read_struct(&png, &info, NULL);
        fclose(f);
        return -1;
    }

    png_init_io(png, f);
    png_read_info(png, info);

    /* Ask for 8-bit RGB or RGBA, whatever kind of PNG the file is. */
    png_set_expand(png);                          /* palette, 1 to 4 bits, tRNS */
    png_set_scale_16(png);
    png_set_gray_to_rgb(png);
    int passes = png_set_interlace_handling(png);
    png_read_update_info(png, info);

    if (image_alloc(img, png_get_image_width(png, info),
                    png_get_image_height(png, info),
                    png_get_channels(png, info)) != 0)
        png_longjmp(png, 1);                      /* the error is already set */

    for (int pass = 0; pass < passes; pass++)
        for (int y = 0; y < img->height; y++)
            png_read_row(png, img->data + (size_t)y * img->width * img->channels,
                         NULL);
    png_read_end(png, NULL);

    png_destroy_read_struct(&png, &info, NULL);
    fclose(f);
    return 0;
}

static int png_save(const char *path, const Image *img)
{
    FILE *f = fopen(path, "wb");
    if (!f) {
        set_error("Cannot write to '%s'.", path);
        return -1;
    }
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL,
                                              on_error, on_warning);
    png_infop info = png ? png_create_info_struct(png) : NULL;
    if (!info) {
        set_error("There is not enough memory to save this picture.");
        png_destroy_write_struct(&png, NULL);
        fclose(f);
        return -1;
    }

    if (setjmp(png_jmpbuf(png))) {
        png_destroy_write_struct(&png, &info);
        fclose(f);
        return -1;
    }

    png_init_io(png, f);
    png_set_IHDR(png, info, (png_uint_32)img->width, (png_uint_32)img->height, 8,
                 img->channels == 4 ? PNG_COLOR_TYPE_RGB_ALPHA : PNG_COLOR_TYPE_RGB,
                 PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT,
                 PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png, info);
    for (int y = 0; y < img->height; y++)
        png_write_row(png, img->data + (size_t)y * img->width * img->channels);
    png_write_end(png, NULL);
    png_destroy_write_struct(&png, &info);

    if (fclose(f) != 0) {
        set_error("Could not write all of '%s'. Is the disk full?", path);
        return -1;
    }
    return 0;
}

const ImageDriver png_driver = {
    .name       = "PNG",
    .extensions = { ".png", NULL },
    .magic      = PNG_MAGIC,
    .magic_len  = sizeof PNG_MAGIC,
    .load       = png_load,
    .save       = png_save,
};

#else
typedef int png_is_switched_off;   /* a C file must not be empty */
#endif
