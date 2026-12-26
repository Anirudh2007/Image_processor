#include "exif.h"

#include <string.h>

#define ORIENTATION_TAG 0x0112
#define TYPE_SHORT      3

/* EXIF numbers can be stored either way round. The block says which. */
static uint32_t read_number(const uint8_t *p, int bytes, int big_endian)
{
    uint32_t value = 0;
    for (int i = 0; i < bytes; i++)
        value = value << 8 | p[big_endian ? i : bytes - 1 - i];
    return value;
}

/* Layout: "Exif\0\0", then a TIFF header (byte order, 42, offset of the
 * list), then the list: a count and 12 bytes for each entry. Every offset
 * comes from the file, so each one is checked before it is used. */
int exif_orientation(const uint8_t *block, size_t len)
{
    if (len < 6 + 8 || memcmp(block, "Exif\0\0", 6) != 0) return 1;
    const uint8_t *tiff = block + 6;
    size_t         size = len - 6;

    int big;
    if (memcmp(tiff, "MM", 2) == 0)      big = 1;
    else if (memcmp(tiff, "II", 2) == 0) big = 0;
    else return 1;
    if (read_number(tiff + 2, 2, big) != 42) return 1;

    size_t list = read_number(tiff + 4, 4, big);
    if (list > size - 2) return 1;                /* size is at least 8 */
    size_t count = read_number(tiff + list, 2, big);
    size_t room  = (size - list - 2) / 12;        /* entries that really fit */
    if (count > room) count = room;

    for (size_t i = 0; i < count; i++) {
        const uint8_t *entry = tiff + list + 2 + i * 12;
        if (read_number(entry, 2, big) != ORIENTATION_TAG) continue;
        if (read_number(entry + 2, 2, big) != TYPE_SHORT) return 1;
        uint32_t value = read_number(entry + 8, 2, big);
        return value >= 1 && value <= 8 ? (int)value : 1;
    }
    return 1;
}

int image_orient(Image *img, int orientation)
{
    if (orientation < 2 || orientation > 8) return 0;

    int w = img->width, h = img->height, channels = img->channels;
    int swap   = orientation >= 5;                /* rows become columns */
    int flip_x = orientation == 2 || orientation == 3 ||
                 orientation == 7 || orientation == 8;
    int flip_y = orientation == 3 || orientation == 4 ||
                 orientation == 6 || orientation == 7;

    Image out = {0};
    if (image_alloc(&out, swap ? h : w, swap ? w : h, channels) != 0) return -1;

    uint8_t *to = out.data;
    for (int y = 0; y < out.height; y++) {
        for (int x = 0; x < out.width; x++) {
            int from_x = swap ? y : x;
            int from_y = swap ? x : y;
            if (flip_x) from_x = w - 1 - from_x;
            if (flip_y) from_y = h - 1 - from_y;
            memcpy(to, img->data + ((size_t)from_y * w + from_x) * channels,
                   (size_t)channels);
            to += channels;
        }
    }
    image_free(img);
    *img = out;
    return 0;
}
