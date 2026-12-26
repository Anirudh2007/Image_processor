#ifndef EXIF_H
#define EXIF_H

#include "image.h"

/* Phones often store a photo sideways and add a note, a number from 1 to 8,
 * that says how to turn it. The note is in the EXIF block of the JPEG. */

/* Reads that number from an EXIF block. Gives 1 ("leave it") if the block
 * is missing the number or is damaged. */
int exif_orientation(const uint8_t *block, size_t len);

/* Turns or mirrors the picture so it is upright. Returns 0 if it worked. */
int image_orient(Image *img, int orientation);

#endif
