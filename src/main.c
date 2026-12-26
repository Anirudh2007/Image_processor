/* The command line tool. */

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "driver_registry.h"
#include "filters.h"

static int fail(void)
{
    fprintf(stderr, "Error: %s\n", last_error());
    return EXIT_FAILURE;
}

static int print_info(const char *path)
{
    const ImageDriver *driver = driver_for_reading(path);
    Image img = {0};
    if (!driver || driver->load(path, &img) != 0) return fail();

    printf("File:          %s\n", path);
    printf("Format:        %s\n", driver->name);
    printf("Size:          %d by %d pixels\n", img.width, img.height);
    printf("Transparency:  %s\n", img.channels == 4 ? "yes" : "no");
    if (driver->print_details) driver->print_details(path);
    image_free(&img);
    return EXIT_SUCCESS;
}

/* Two names can lead to one file: "a.png", "./a.png" or a link to it. */
static int same_file(const char *a, const char *b)
{
#ifdef _WIN32
    /* No file numbers here, so compare the full paths. A hard link is missed,
     * but saving through a new file (below) leaves the other name alone. */
    char full_a[_MAX_PATH], full_b[_MAX_PATH];
    return _fullpath(full_a, a, _MAX_PATH) && _fullpath(full_b, b, _MAX_PATH) &&
           _stricmp(full_a, full_b) == 0;
#else
    struct stat x, y;
    return stat(a, &x) == 0 && stat(b, &y) == 0 &&
           x.st_dev == y.st_dev && x.st_ino == y.st_ino;
#endif
}

/* Saves to "<name>.part" first and renames it when all of it is written. So
 * if saving fails, a file that already had the name is still there. */
static int save_safely(const ImageDriver *driver, const char *path, const Image *img)
{
    size_t size = strlen(path) + sizeof ".part";
    char  *part = malloc(size);
    if (!part) {
        set_error("There is not enough memory to save this picture.");
        return -1;
    }
    snprintf(part, size, "%s.part", path);

    FILE *f = fopen(part, "wbx");                 /* x: never open an old file */
    if (!f) {
        set_error("Cannot create '%s'. Is the folder there, or is this file "
                  "left from an earlier run?", part);
        free(part);
        return -1;
    }
    fclose(f);

    int result = driver->save(part, img);
    if (result == 0) {
#ifdef _WIN32
        remove(path);                             /* rename cannot replace here */
#endif
        result = rename(part, path);
        if (result != 0) set_error("Cannot write to '%s'.", path);
    }
    if (result != 0) remove(part);
    free(part);
    return result;
}

/* amount_text is NULL when the person gave no amount. */
static int apply(const char *name, const char *in_path, const char *out_path,
                 const char *amount_text)
{
    const Filter *filter = filter_find(name);
    if (!filter) return fail();

    int amount = filter->start;
    if (amount_text) {
        char *end;
        errno = 0;
        long value = strtol(amount_text, &end, 10);
        if (end == amount_text || *end != '\0' || errno != 0 ||
            value < INT_MIN || value > INT_MAX) {
            set_error("The amount must be a whole number, not '%s'.", amount_text);
            return fail();
        }
        amount = (int)value;
    }

    if (same_file(in_path, out_path)) {
        set_error("The input and the output are the same file. Choose another "
                  "output name.");
        return fail();
    }

    /* Look at both names before doing any work. */
    const ImageDriver *in_driver  = driver_for_reading(in_path);
    const ImageDriver *out_driver = in_driver ? driver_for_writing(out_path) : NULL;
    if (!in_driver || !out_driver) return fail();

    Image img = {0};
    if (in_driver->load(in_path, &img) != 0) return fail();
    if (filter_apply(&img, filter, amount) != 0 ||
        save_safely(out_driver, out_path, &img) != 0) {
        image_free(&img);
        return fail();
    }
    image_free(&img);
    printf("Saved %s\n", out_path);
    return EXIT_SUCCESS;
}

static void print_usage(const char *program)
{
    fprintf(stderr,
            "Usage:\n"
            "  %s info <file>\n"
            "  %s apply <filter> <in> <out> [amount]\n"
            "  %s invert <in> <out>\n"
            "\n"
            "Filters:\n", program, program, program);
    for (int i = 0; i < filter_count; i++) {
        const Filter *f = &filters[i];
        fprintf(stderr, "  %-11s", f->name);
        if (f->min != f->max)
            fprintf(stderr, " amount %d to %d, normally %d", f->min, f->max, f->start);
        fprintf(stderr, "\n");
    }
}

int main(int argc, char *argv[])
{
    if (argc == 3 && strcmp(argv[1], "info") == 0)
        return print_info(argv[2]);
    if (argc == 4 && strcmp(argv[1], "invert") == 0)
        return apply("invert", argv[2], argv[3], NULL);
    if ((argc == 5 || argc == 6) && strcmp(argv[1], "apply") == 0)
        return apply(argv[2], argv[3], argv[4], argc == 6 ? argv[5] : NULL);

    print_usage(argc > 0 ? argv[0] : "image_tool");
    return EXIT_FAILURE;
}
