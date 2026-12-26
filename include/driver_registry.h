#ifndef DRIVER_REGISTRY_H
#define DRIVER_REGISTRY_H

#include "image.h"

/* Picks the driver from the first bytes of the file, not from its name.
 * Returns NULL and sets the error if no driver can read it. */
const ImageDriver *driver_for_reading(const char *path);

/* Picks the driver from the end of the file name. */
const ImageDriver *driver_for_writing(const char *path);

#endif
