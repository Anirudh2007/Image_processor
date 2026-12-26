#ifdef HAVE_LIBJPEG

#include "exif.h"
#include "image.h"

#include <setjmp.h>
#include <stdio.h>      /* jpeglib.h needs FILE to be known already */
#include <stdlib.h>
#include <jpeglib.h>
#include <jerror.h>

#define SAVE_QUALITY 85   /* 0 to 100 */
#define EXIF_MARKER  (JPEG_APP0 + 1)

static const uint8_t JPEG_MAGIC[] = { 0xFF, 0xD8, 0xFF };

/* On a damaged file, libjpeg normally prints a message and calls exit().
 * That would end the whole program, and on the web page the whole tool. So
 * errors jump back to our own function instead. */
typedef struct {
    struct jpeg_error_mgr base;     /* must be first: libjpeg only sees this */
    jmp_buf               jump;
} ErrorHandler;

static void on_error(j_common_ptr cinfo)
{
    char text[JMSG_LENGTH_MAX];
    cinfo->err->format_message(cinfo, text);
    set_error("JPEG problem: %s.", text);
    longjmp(((ErrorHandler *)cinfo->err)->jump, 1);
}

/* libjpeg fills the missing part of a cut-off file with grey and only warns.
 * A half-grey picture is not what anyone wants, so that is an error here.
 * Other warnings are ignored: many working photos cause them. */
static void on_message(j_common_ptr cinfo, int level)
{
    if (level < 0 && cinfo->err->msg_code == JWRN_JPEG_EOF) {
        set_error("The JPEG file is cut short.");
        longjmp(((ErrorHandler *)cinfo->err)->jump, 1);
    }
}

static struct jpeg_error_mgr *use_handler(ErrorHandler *handler)
{
    jpeg_std_error(&handler->base);
    handler->base.error_exit   = on_error;
    handler->base.emit_message = on_message;
    return &handler->base;
}

static int jpeg_load(const char *path, Image *img)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        set_error("Cannot open '%s'.", path);
        return -1;
    }

    struct jpeg_decompress_struct cinfo = {0};
    ErrorHandler handler;
    cinfo.err = use_handler(&handler);
    if (setjmp(handler.jump)) {                   /* errors jump to here */
        jpeg_destroy_decompress(&cinfo);
        fclose(f);
        image_free(img);
        return -1;
    }

    jpeg_create_decompress(&cinfo);
    jpeg_stdio_src(&cinfo, f);
    jpeg_save_markers(&cinfo, EXIF_MARKER, 0xFFFF);
    jpeg_read_header(&cinfo, TRUE);

    if (cinfo.jpeg_color_space == JCS_CMYK || cinfo.jpeg_color_space == JCS_YCCK) {
        set_error("This JPEG uses print colours (CMYK). Only RGB and grey JPEG "
                  "files work here.");
        longjmp(handler.jump, 1);
    }
    if (image_alloc(img, cinfo.image_width, cinfo.image_height, 3) != 0)
        longjmp(handler.jump, 1);

    int orientation = 1;
    for (jpeg_saved_marker_ptr m = cinfo.marker_list; m; m = m->next)
        if (m->marker == EXIF_MARKER && orientation == 1)
            orientation = exif_orientation(m->data, m->data_length);

    cinfo.out_color_space = JCS_RGB;
    jpeg_start_decompress(&cinfo);
    while (cinfo.output_scanline < cinfo.output_height) {
        JSAMPROW row = img->data + (size_t)cinfo.output_scanline * img->width * 3;
        jpeg_read_scanlines(&cinfo, &row, 1);
    }
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    fclose(f);

    if (image_orient(img, orientation) != 0) {
        image_free(img);
        return -1;
    }
    return 0;
}

static int jpeg_save(const char *path, const Image *img)
{
    uint8_t *rgb = malloc((size_t)img->width * 3);
    if (!rgb) {
        set_error("There is not enough memory to save this picture.");
        return -1;
    }
    FILE *f = fopen(path, "wb");
    if (!f) {
        set_error("Cannot write to '%s'.", path);
        free(rgb);
        return -1;
    }

    struct jpeg_compress_struct cinfo = {0};
    ErrorHandler handler;
    cinfo.err = use_handler(&handler);
    if (setjmp(handler.jump)) {
        jpeg_destroy_compress(&cinfo);
        fclose(f);
        free(rgb);
        return -1;
    }

    jpeg_create_compress(&cinfo);
    jpeg_stdio_dest(&cinfo, f);
    cinfo.image_width      = (JDIMENSION)img->width;
    cinfo.image_height     = (JDIMENSION)img->height;
    cinfo.input_components = 3;
    cinfo.in_color_space   = JCS_RGB;
    jpeg_set_defaults(&cinfo);
    jpeg_set_quality(&cinfo, SAVE_QUALITY, TRUE);

    jpeg_start_compress(&cinfo, TRUE);
    for (int y = 0; y < img->height; y++) {
        image_row_on_white(img, y, rgb);
        JSAMPROW row = rgb;
        jpeg_write_scanlines(&cinfo, &row, 1);
    }
    jpeg_finish_compress(&cinfo);
    jpeg_destroy_compress(&cinfo);
    free(rgb);

    if (fclose(f) != 0) {
        set_error("Could not write all of '%s'. Is the disk full?", path);
        return -1;
    }
    return 0;
}

const ImageDriver jpeg_driver = {
    .name       = "JPEG",
    .extensions = { ".jpg", ".jpeg" },
    .magic      = JPEG_MAGIC,
    .magic_len  = sizeof JPEG_MAGIC,
    .load       = jpeg_load,
    .save       = jpeg_save,
};

#else
typedef int jpeg_is_switched_off;   /* a C file must not be empty */
#endif
