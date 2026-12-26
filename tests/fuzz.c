/* Changes random bytes in good files and loads them. Nothing may crash or
 * touch memory it does not own. Build with "make fuzz", which switches the
 * memory checks on. The files come from tests.c, so run that first.
 *
 * Usage: fuzz <folder> <rounds> */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver_registry.h"
#include "filters.h"

int main(int argc, char *argv[])
{
    if (argc != 3) return EXIT_FAILURE;
    static const char *names[] = { "round.bmp", "topdown.bmp", "round.png",
                                   "round.jpg", "turned.jpg" };
    int  rounds = atoi(argv[2]), files = 0, loaded = 0, refused = 0;
    char path[300], out_path[300];
    snprintf(out_path, sizeof out_path, "%s/fuzzed", argv[1]);
    srand(1);                       /* the same files every time */

    for (int n = 0; n < 5; n++) {
        static uint8_t good[8192], bad[8192];
        snprintf(path, sizeof path, "%s/%s", argv[1], names[n]);
        FILE *f = fopen(path, "rb");
        if (!f) continue;           /* this format is switched off */
        size_t size = fread(good, 1, sizeof good, f);
        fclose(f);
        files++;

        for (int i = 0; i < rounds; i++) {
            memcpy(bad, good, size);
            size_t length = size;
            for (int k = 1 + rand() % 6; k > 0; k--)
                bad[(size_t)rand() % size] = (uint8_t)rand();
            if (rand() % 4 == 0) length = (size_t)rand() % size;

            f = fopen(out_path, "wb");
            if (!f || fwrite(bad, 1, length, f) != length || fclose(f) != 0)
                return EXIT_FAILURE;

            Image img = {0};
            const ImageDriver *driver = driver_for_reading(out_path);
            if (driver && driver->load(out_path, &img) == 0) {
                loaded++;
                /* Large pictures only cost time here. */
                if (image_bytes(&img) < 100000) {
                    const Filter *filter = &filters[i % filter_count];
                    if (filter_apply(&img, filter, filter->start) != 0)
                        return EXIT_FAILURE;
                }
                image_free(&img);
            } else {
                refused++;
                if (img.data) {
                    printf("FAIL: memory left after a refused file\n");
                    return EXIT_FAILURE;
                }
            }
        }
    }
    printf("%d kinds of file, %d damaged copies: %d refused, %d still loaded, "
           "no crash\n", files, refused + loaded, refused, loaded);
    return files ? EXIT_SUCCESS : EXIT_FAILURE;
}
