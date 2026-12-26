#include "image.h"

#include <stdio.h>
#include <stdlib.h>

#define HEADER_BYTES 54   /* 14 for the file header, 40 for the picture header */

static const uint8_t BMP_MAGIC[] = { 'B', 'M' };

/* The header fields this driver uses. */
typedef struct {
    uint32_t pixel_offset;
    uint32_t header_size;
    int32_t  width;
    int32_t  height;        /* below zero: the top row comes first */
    uint16_t bits_per_pixel;
    uint32_t compression;   /* 0 = none */
} BmpHeader;

/* BMP stores the lowest byte first. Building the number byte by byte works
 * on every machine, which copying the bytes into a struct does not. */
static uint32_t read_number(const uint8_t *p, int bytes)
{
    uint32_t value = 0;
    for (int i = bytes - 1; i >= 0; i--) value = value << 8 | p[i];
    return value;
}

static void write_number(uint8_t *p, uint32_t value, int bytes)
{
    for (int i = 0; i < bytes; i++) p[i] = (uint8_t)(value >> (8 * i));
}

/* Each row in the file is filled up to a multiple of 4 bytes. */
static size_t padded_row_bytes(int width, int bytes_per_pixel)
{
    return ((size_t)width * bytes_per_pixel + 3) / 4 * 4;
}

static int read_header(FILE *f, BmpHeader *h)
{
    uint8_t b[HEADER_BYTES];
    if (fread(b, 1, sizeof b, f) != sizeof b) {
        set_error("The BMP file is cut short.");
        return -1;
    }
    h->pixel_offset   = read_number(b + 10, 4);
    h->header_size    = read_number(b + 14, 4);
    h->width          = (int32_t)read_number(b + 18, 4);
    h->height         = (int32_t)read_number(b + 22, 4);
    h->bits_per_pixel = (uint16_t)read_number(b + 28, 2);
    h->compression    = read_number(b + 30, 4);
    return 0;
}

static int load_pixels(FILE *f, Image *img)
{
    BmpHeader h;
    if (read_header(f, &h) != 0) return -1;

    if (h.header_size < 40 || h.compression != 0 ||
        (h.bits_per_pixel != 24 && h.bits_per_pixel != 32)) {
        set_error("Only plain 24-bit and 32-bit BMP files work. This one is "
                  "%d-bit, or it is compressed or an older kind.",
                  h.bits_per_pixel);
        return -1;
    }

    int     top_first = h.height < 0;
    int64_t height    = top_first ? -(int64_t)h.height : h.height;
    if (image_alloc(img, h.width, height, 3) != 0) return -1;

    int      file_bytes = h.bits_per_pixel / 8;
    size_t   row_bytes  = padded_row_bytes(img->width, file_bytes);
    uint8_t *row        = malloc(row_bytes);
    if (!row) {
        set_error("There is not enough memory for this picture.");
        return -1;
    }

    int ok = h.pixel_offset >= HEADER_BYTES && h.pixel_offset <= INT32_MAX &&
             fseek(f, (long)h.pixel_offset, SEEK_SET) == 0;
    for (int i = 0; ok && i < img->height; i++) {
        if (fread(row, 1, row_bytes, f) != row_bytes) {
            ok = 0;
            break;
        }
        int      y   = top_first ? i : img->height - 1 - i;
        uint8_t *out = img->data + (size_t)y * img->width * 3;
        for (int x = 0; x < img->width; x++) {
            const uint8_t *in = row + (size_t)x * file_bytes;
            out[x * 3 + 0] = in[2];   /* the file stores blue, green, red */
            out[x * 3 + 1] = in[1];
            out[x * 3 + 2] = in[0];
        }
    }
    free(row);
    if (!ok) set_error("The BMP file is damaged or cut short.");
    return ok ? 0 : -1;
}

static int bmp_load(const char *path, Image *img)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        set_error("Cannot open '%s'.", path);
        return -1;
    }
    int result = load_pixels(f, img);
    fclose(f);
    if (result != 0) image_free(img);
    return result;
}

static int bmp_save(const char *path, const Image *img)
{
    size_t   row_bytes = padded_row_bytes(img->width, 3);
    uint32_t pixels    = (uint32_t)(row_bytes * img->height);

    /* calloc fills the row with zeros, so the padding is already right. */
    uint8_t *row = calloc(1, row_bytes);
    if (!row) {
        set_error("There is not enough memory to save this picture.");
        return -1;
    }
    FILE *f = fopen(path, "wb");
    if (!f) {
        set_error("Cannot write to '%s'.", path);
        free(row);
        return -1;
    }

    uint8_t header[HEADER_BYTES] = { 'B', 'M' };
    write_number(header +  2, HEADER_BYTES + pixels, 4);   /* file size */
    write_number(header + 10, HEADER_BYTES, 4);            /* where pixels start */
    write_number(header + 14, 40, 4);                      /* picture header size */
    write_number(header + 18, (uint32_t)img->width, 4);
    write_number(header + 22, (uint32_t)img->height, 4);
    write_number(header + 26, 1, 2);                       /* colour planes */
    write_number(header + 28, 24, 2);                      /* bits per pixel */
    write_number(header + 34, pixels, 4);
    int ok = fwrite(header, 1, sizeof header, f) == sizeof header;

    for (int y = img->height - 1; ok && y >= 0; y--) {     /* bottom row first */
        image_row_on_white(img, y, row);
        for (int x = 0; x < img->width; x++) {             /* RGB to BGR */
            uint8_t red    = row[x * 3];
            row[x * 3]     = row[x * 3 + 2];
            row[x * 3 + 2] = red;
        }
        ok = fwrite(row, 1, row_bytes, f) == row_bytes;
    }
    free(row);

    /* The last bytes reach the disk in fclose, so it can fail as well. */
    if (fclose(f) != 0) ok = 0;
    if (!ok) set_error("Could not write all of '%s'. Is the disk full?", path);
    return ok ? 0 : -1;
}

static void bmp_print_details(const char *path)
{
    BmpHeader h;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    if (read_header(f, &h) == 0) {
        printf("Row order:     %s\n", h.height < 0 ? "top row first"
                                                   : "bottom row first");
        printf("Bits a pixel:  %d\n", h.bits_per_pixel);
        printf("Pixels start:  byte %u\n", h.pixel_offset);
    }
    fclose(f);
}

const ImageDriver bmp_driver = {
    .name          = "BMP",
    .extensions    = { ".bmp", NULL },
    .magic         = BMP_MAGIC,
    .magic_len     = sizeof BMP_MAGIC,
    .load          = bmp_load,
    .save          = bmp_save,
    .print_details = bmp_print_details,
};
