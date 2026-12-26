/* Run with "make test". The first argument is a folder for small files.
 * Expected numbers were worked out by hand and are explained beside them. */

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver_registry.h"
#include "exif.h"
#include "filters.h"

extern const ImageDriver bmp_driver;
#ifdef HAVE_LIBPNG
extern const ImageDriver png_driver;
#endif
#ifdef HAVE_LIBJPEG
extern const ImageDriver jpeg_driver;
#endif

static int  checks, failures;
static char folder[200] = ".";

static void check(int ok, const char *what)
{
    checks++;
    if (!ok) failures++;
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

/* ---- Helpers ---- */

static const char *in_folder(const char *name)
{
    static char path[300];
    snprintf(path, sizeof path, "%s/%s", folder, name);
    return path;
}

static void write_file(const char *path, const uint8_t *bytes, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f || fwrite(bytes, 1, n, f) != n || fclose(f) != 0) {
        printf("cannot write %s\n", path);
        exit(EXIT_FAILURE);
    }
}

static size_t read_file(const char *path, uint8_t *bytes, size_t max)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(bytes, 1, max, f);
    fclose(f);
    return n;
}

static Image make_image(int width, int height, int channels, const uint8_t *pixels)
{
    Image img = {0};
    if (image_alloc(&img, width, height, channels) != 0) exit(EXIT_FAILURE);
    if (pixels) memcpy(img.data, pixels, image_bytes(&img));
    else        memset(img.data, 0, image_bytes(&img));
    return img;
}

static int same(const Image *a, const Image *b)
{
    return a->width == b->width && a->height == b->height &&
           a->channels == b->channels &&
           memcmp(a->data, b->data, image_bytes(a)) == 0;
}

static int save_and_load(const ImageDriver *driver, const Image *img, Image *back)
{
    char path[300];
    snprintf(path, sizeof path, "%s/round%s", folder, driver->extensions[0]);
    return driver->save(path, img) == 0 && driver->load(path, back) == 0;
}

/* Runs a filter on grey numbers (red = green = blue) and compares. */
static int grey_filter_gives(const char *name, int amount, int width, int height,
                             const uint8_t *in, const uint8_t *expected)
{
    Image img = make_image(width, height, 3, NULL);
    for (int i = 0; i < width * height * 3; i++) img.data[i] = in[i / 3];
    int ok = filter_apply(&img, filter_find(name), amount) == 0;
    for (int i = 0; i < width * height * 3; i++)
        if (img.data[i] != expected[i / 3]) {
            if (ok) printf("      place %d: got %d, expected %d\n",
                           i / 3, img.data[i], expected[i / 3]);
            ok = 0;
        }
    image_free(&img);
    return ok;
}

/* Every pixel differs, so a flip or a colour swap shows. A width of 3 makes
 * the BMP code add padding. */
static const uint8_t RGB[] = {
    255, 0, 0,    0, 255, 0,    0, 0, 255,
    10, 20, 30,   40, 50, 60,   70, 80, 90
};
static const uint8_t RGBA[] = {
    255, 0, 0, 255,    0, 255, 0, 128,
    0, 0, 255, 0,      10, 20, 30, 64
};

/* ---- Drivers ---- */

static void test_bmp(void)
{
    Image img = make_image(3, 2, 3, RGB), back = {0};
    check(save_and_load(&bmp_driver, &img, &back) && same(&img, &back),
          "BMP: save and load gives the same pixels");
    image_free(&back);

    /* A round trip cannot see a mistake made twice, so look at the file.
     * The first pixel stored must be the bottom left one (10, 20, 30) as
     * blue, green, red. 3 pixels = 9 bytes, padded to 12. */
    uint8_t f[200];
    size_t  n = read_file(in_folder("round.bmp"), f, sizeof f);
    check(n == 54 + 2 * 12, "BMP: file length includes the padding");
    check(f[54] == 30 && f[55] == 20 && f[56] == 10,
          "BMP: bottom row first, blue green red");
    check(f[63] == 0 && f[64] == 0 && f[65] == 0, "BMP: padding is zero");
    check(f[2] == 78 && f[10] == 54 && f[18] == 3 && f[22] == 2 && f[28] == 24,
          "BMP: header numbers are in the right places");

    f[22] = 0xFE; f[23] = f[24] = f[25] = 0xFF;              /* height -2 */
    write_file(in_folder("topdown.bmp"), f, n);
    check(bmp_driver.load(in_folder("topdown.bmp"), &back) == 0 &&
          back.height == 2 && back.data[0] == 10,
          "BMP: height below zero means top row first");
    image_free(&back);

    f[22] = f[23] = f[24] = 0; f[25] = 0x80;                 /* INT_MIN */
    write_file(in_folder("bad.bmp"), f, n);
    check(bmp_driver.load(in_folder("bad.bmp"), &back) != 0 && !back.data,
          "BMP: the lowest possible height is refused");

    f[22] = 2; f[25] = 0;
    write_file(in_folder("cut.bmp"), f, n - 1);
    check(bmp_driver.load(in_folder("cut.bmp"), &back) != 0 && !back.data,
          "BMP: a file one byte short is refused");
    write_file(in_folder("cut.bmp"), f, 30);
    check(bmp_driver.load(in_folder("cut.bmp"), &back) != 0,
          "BMP: a file with half a header is refused");
    f[28] = 8;
    write_file(in_folder("bad.bmp"), f, n);
    check(bmp_driver.load(in_folder("bad.bmp"), &back) != 0 &&
          strstr(last_error(), "8-bit"), "BMP: 8-bit is refused by name");
    f[28] = 24; f[10] = 2;
    write_file(in_folder("bad.bmp"), f, n);
    check(bmp_driver.load(in_folder("bad.bmp"), &back) != 0,
          "BMP: pixels that start inside the header are refused");
    image_free(&img);

    /* Half-solid green on white: (0*128 + 255*127 + 127) / 255 = 127. */
    img = make_image(2, 2, 4, RGBA);
    check(save_and_load(&bmp_driver, &img, &back) && back.channels == 3 &&
          back.data[3] == 127 && back.data[4] == 255 && back.data[5] == 127 &&
          back.data[6] == 255 && back.data[7] == 255 && back.data[8] == 255,
          "BMP: transparency becomes white");
    image_free(&img);
    image_free(&back);
}

#ifdef HAVE_LIBPNG
static void test_png(void)
{
    Image img = make_image(3, 2, 3, RGB), back = {0};
    check(save_and_load(&png_driver, &img, &back) && same(&img, &back),
          "PNG: save and load gives the same pixels");
    image_free(&img);
    image_free(&back);

    img = make_image(2, 2, 4, RGBA);
    check(save_and_load(&png_driver, &img, &back) && same(&img, &back),
          "PNG: transparency is kept");
    image_free(&img);
    image_free(&back);

    uint8_t f[4096];
    size_t  n = read_file(in_folder("round.png"), f, sizeof f);
    int refused = 1;
    for (size_t cut = 8; cut < n; cut++) {
        write_file(in_folder("cut.png"), f, cut);
        if (png_driver.load(in_folder("cut.png"), &back) == 0) {
            refused = 0;
            image_free(&back);
        }
    }
    check(refused, "PNG: refused when cut short, at every length");
    f[n / 2] ^= 0x40;
    write_file(in_folder("bad.png"), f, n);
    check(png_driver.load(in_folder("bad.png"), &back) != 0 && !back.data,
          "PNG: a flipped bit is refused");
}
#endif

#ifdef HAVE_LIBJPEG
/* 32 by 16: left half red, right half blue. JPEG changes colours a little,
 * so the tests only ask which colour is clearly the strongest. */
static Image red_blue(void)
{
    Image img = make_image(32, 16, 3, NULL);
    for (int i = 0; i < 32 * 16; i++) img.data[i * 3 + (i % 32 < 16 ? 0 : 2)] = 255;
    return img;
}

static int is_red(const Image *img, int x, int y)
{
    const uint8_t *p = img->data + (y * img->width + x) * 3;
    return p[0] > 200 && p[2] < 50;
}

/* Writes round.jpg again as turned.jpg with an EXIF block after its first
 * 2 bytes. That is where cameras put it. */
static void add_orientation(int orientation)
{
    uint8_t exif[] = {
        0xFF, 0xE1, 0, 34, 'E', 'x', 'i', 'f', 0, 0,
        'M', 'M', 0, 42, 0, 0, 0, 8,  0, 1,
        0x01, 0x12, 0, 3, 0, 0, 0, 1, 0, 0, 0, 0,  0, 0, 0, 0
    };
    exif[29] = (uint8_t)orientation;
    uint8_t in[8000], out[8100];
    size_t n = read_file(in_folder("round.jpg"), in, sizeof in);
    memcpy(out, in, 2);
    memcpy(out + 2, exif, sizeof exif);
    memcpy(out + 2 + sizeof exif, in + 2, n - 2);
    write_file(in_folder("turned.jpg"), out, n + sizeof exif);
}

static void test_jpeg(void)
{
    Image img = red_blue(), back = {0};
    check(save_and_load(&jpeg_driver, &img, &back) && back.width == 32 &&
          back.height == 16 && is_red(&back, 4, 8) && !is_red(&back, 28, 8),
          "JPEG: save and load keeps size and colours");
    image_free(&back);

    /* Where the red half must end up for each EXIF number. */
    static const char *place[9] =
        { "", "left", "right", "right", "left", "top", "top", "bottom", "bottom" };
    for (int o = 1; o <= 8; o++) {
        add_orientation(o);
        int ok = jpeg_driver.load(in_folder("turned.jpg"), &back) == 0;
        if (ok && o < 5)
            ok = back.width == 32 && back.height == 16 &&
                 is_red(&back, 4, 8)  == (strcmp(place[o], "left") == 0) &&
                 is_red(&back, 28, 8) == (strcmp(place[o], "right") == 0);
        else if (ok)
            ok = back.width == 16 && back.height == 32 &&
                 is_red(&back, 8, 4)  == (strcmp(place[o], "top") == 0) &&
                 is_red(&back, 8, 28) == (strcmp(place[o], "bottom") == 0);
        char text[80];
        snprintf(text, sizeof text, "JPEG: EXIF number %d puts red at the %s",
                 o, place[o]);
        check(ok, text);
        image_free(&back);
    }

    uint8_t f[8000];
    size_t  n = read_file(in_folder("round.jpg"), f, sizeof f);
    int refused = 1;
    for (size_t cut = 3; cut < n; cut++) {
        write_file(in_folder("cut.jpg"), f, cut);
        if (jpeg_driver.load(in_folder("cut.jpg"), &back) == 0) {
            refused = 0;
            image_free(&back);
        }
    }
    check(refused, "JPEG: refused when cut short, at every length");
    image_free(&img);

    img = make_image(2, 2, 4, RGBA);
    check(save_and_load(&jpeg_driver, &img, &back),
          "JPEG: a picture with transparency can be saved");
    image_free(&img);
    image_free(&back);
}
#endif

static void test_registry(void)
{
    static const struct { const char *start; const char *name; } others[] = {
        { "GIF89a__________", "GIF" },
        { "RIFF____WEBPVP8 ", "WebP" },
        { "____ftypheic____", "HEIC" },
        { "____ftypavif____", "AVIF" },
    };
    int ok = 1;
    for (size_t i = 0; i < sizeof others / sizeof others[0]; i++) {
        write_file(in_folder("other"), (const uint8_t *)others[i].start, 16);
        if (driver_for_reading(in_folder("other")) ||
            !strstr(last_error(), others[i].name)) ok = 0;
    }
    check(ok, "Files of other kinds are refused by name");

    write_file(in_folder("empty.png"), RGB, 0);
    check(!driver_for_reading(in_folder("empty.png")) &&
          strstr(last_error(), "empty"), "An empty file is refused");
    write_file(in_folder("liar.png"), (const uint8_t *)"BM______________", 16);
    check(driver_for_reading(in_folder("liar.png")) == &bmp_driver,
          "The first bytes decide the format, not the name");
    check(driver_for_writing("a.b/PHOTO.BMP") == &bmp_driver,
          "Capitals in the file name are fine");
    check(!driver_for_writing("photo") && !driver_for_writing("photo.bmpx"),
          "Unknown output names are refused");
#ifdef HAVE_LIBJPEG
    check(driver_for_writing("photo.jpeg") == &jpeg_driver, ".jpeg works like .jpg");
#endif
}

/* /dev/full is a Linux file that behaves like a full disk. */
static void test_disk_full(void)
{
    FILE *f = fopen("/dev/full", "wb");
    int available = f && fputc('x', f) != EOF && fflush(f) != 0;
    if (f) fclose(f);
    if (!available) {
        printf("skip  full disk (this system has no /dev/full)\n");
        return;
    }
    Image img = make_image(3, 2, 3, RGB);
    check(bmp_driver.save("/dev/full", &img) != 0, "BMP: a full disk is reported");
#ifdef HAVE_LIBPNG
    check(png_driver.save("/dev/full", &img) != 0, "PNG: a full disk is reported");
#endif
#ifdef HAVE_LIBJPEG
    check(jpeg_driver.save("/dev/full", &img) != 0, "JPEG: a full disk is reported");
#endif
    image_free(&img);
}

static void test_sizes(void)
{
    Image img = {0};
    check(image_alloc(&img, 0, 5, 3) != 0 && image_alloc(&img, 5, -1, 3) != 0,
          "Sizes below 1 are refused");
    check(image_alloc(&img, IMAGE_MAX_SIDE + 1, 1, 3) != 0,
          "One side too long is refused");
    /* 32768 * 32768 * 4 is exactly 2 to the power 32, which is 0 in a
     * 32-bit size_t. Without the check, malloc(0) would "work". */
    check(image_alloc(&img, 32768, 32768, 4) != 0 && !img.data,
          "A size that wraps round to 0 in 32 bits is refused");
    check(image_alloc(&img, INT64_C(4294967297), 1, 3) != 0,
          "A width above 32 bits is refused");
}

/* ---- EXIF ---- */

static void test_exif(void)
{
    /* Little-endian, two entries. The second one is the orientation, 6. */
    uint8_t b[] = {
        'E', 'x', 'i', 'f', 0, 0,  'I', 'I', 42, 0, 8, 0, 0, 0,  2, 0,
        0x0F, 0x01, 2, 0, 1, 0, 0, 0, 0, 0, 0, 0,
        0x12, 0x01, 3, 0, 1, 0, 0, 0, 6, 0, 0, 0
    };
    check(exif_orientation(b, sizeof b) == 6, "EXIF: found in the second entry");

    /* Copy each shorter length into its own block of memory, so the memory
     * checks (make test-memory) catch any read past the end. */
    int ok = 1;
    for (size_t n = 0; n < sizeof b; n++) {
        uint8_t *part = malloc(n ? n : 1);
        memcpy(part, b, n);
        if (exif_orientation(part, n) != 1) ok = 0;
        free(part);
    }
    check(ok, "EXIF: cut short at any length means leave it alone");

    b[10] = b[11] = b[12] = b[13] = 0xFF;
    check(exif_orientation(b, sizeof b) == 1, "EXIF: a wild offset is ignored");
    b[10] = 8; b[11] = b[12] = b[13] = 0;
    b[14] = b[15] = 0xFF;
    check(exif_orientation(b, sizeof b) == 6, "EXIF: a wild entry count is safe");
    b[36] = 9;
    check(exif_orientation(b, sizeof b) == 1, "EXIF: number 9 is ignored");

    /* A 3 by 2 picture whose pixels are a b c / d e f, for each number. */
    static const char *expected[9] = { "", "abcdef", "cbafed", "fedcba", "defabc",
                                       "adbecf", "daebfc", "fcebda", "cfbead" };
    for (int o = 1; o <= 8; o++) {
        Image img = make_image(3, 2, 3, NULL);
        for (int i = 0; i < 6; i++) img.data[i * 3] = (uint8_t)('a' + i);
        int good = image_orient(&img, o) == 0 && img.width == (o < 5 ? 3 : 2);
        for (int i = 0; i < 6; i++)
            if (img.data[i * 3] != expected[o][i]) good = 0;
        char text[60];
        snprintf(text, sizeof text, "EXIF: number %d turns the picture right", o);
        check(good, text);
        image_free(&img);
    }
}

/* ---- Filters ---- */

static void test_filters(void)
{
    const uint8_t in[]     = { 0, 1, 100, 128, 200, 255 };
    const uint8_t inv[]    = { 255, 254, 155, 127, 55, 0 };
    const uint8_t plus[]   = { 60, 61, 160, 188, 255, 255 };
    const uint8_t minus[]  = { 0, 0, 40, 68, 140, 195 };
    /* 150%: 100 -> 128 - 42 = 86. 200 -> 128 + 108 = 236. */
    const uint8_t strong[] = { 0, 0, 86, 128, 236, 255 };
    /* 50%: 1 -> 128 - 63.5, rounded to 64 = 64. 255 -> 128 + 64 = 192. */
    const uint8_t weak[]   = { 64, 64, 114, 128, 164, 192 };
    check(grey_filter_gives("invert", 0, 6, 1, in, inv), "invert");
    check(grey_filter_gives("brightness", 60, 6, 1, in, plus), "brightness up");
    check(grey_filter_gives("brightness", -60, 6, 1, in, minus), "brightness down");
    check(grey_filter_gives("contrast", 150, 6, 1, in, strong), "contrast up");
    check(grey_filter_gives("contrast", 50, 6, 1, in, weak), "contrast down");
    check(grey_filter_gives("contrast", 100, 6, 1, in, in), "contrast 100 changes nothing");

    Image img = make_image(3, 1, 3, RGB);          /* pure red, green, blue */
    filter_apply(&img, filter_find("greyscale"), 0);
    check(img.data[0] == 76 && img.data[3] == 150 && img.data[6] == 29 &&
          img.data[0] == img.data[1] && img.data[1] == img.data[2],
          "greyscale: red 76, green 150, blue 29");
    image_free(&img);

    const uint8_t dot[]  = { 0, 0, 0,  0, 90, 0,  0, 0, 0 };
    /* One 90 in the window everywhere: 90 / 9 = 10. */
    const uint8_t even[] = { 10, 10, 10, 10, 10, 10, 10, 10, 10 };
    check(grey_filter_gives("blur", 1, 3, 3, dot, even), "blur: one dot spreads evenly");
    /* The edge pixel counts again outside the picture:
     * (90+90+0)/3 = 60, (90+0+0)/3 = 30, (0+0+9)/3 = 3, (0+9+9)/3 = 6. */
    const uint8_t line[]  = { 90, 0, 0, 9 };
    const uint8_t lineb[] = { 60, 30, 3, 6 };
    check(grey_filter_gives("blur", 1, 4, 1, line, lineb), "blur: edges of a row");
    check(grey_filter_gives("blur", 1, 1, 4, line, lineb), "blur: edges of a column");
    /* Radius 2 on a row: (270+0+0)/5 = 54, (180+0+0+9)/5 = 37.8,
     * (90+0+0+9+9)/5 = 21.6, (0+0+9+9+9)/5 = 5.4. */
    const uint8_t lineb2[] = { 54, 38, 22, 5 };
    check(grey_filter_gives("blur", 2, 4, 1, line, lineb2), "blur: radius 2 on a row");
    check(grey_filter_gives("blur", 2, 1, 4, line, lineb2), "blur: radius 2 on a column");
    const uint8_t one[] = { 77 };
    check(grey_filter_gives("blur", 50, 1, 1, one, one),
          "blur: wider than the whole picture is safe");

    const uint8_t bump[]  = { 10, 10, 10,  10, 20, 10,  10, 10, 10 };
    /* Middle: 20 + (80 - 40) = 60. Beside it: 10 + (40 - 50) = 0. */
    const uint8_t sharp[] = { 10, 0, 10,  0, 60, 0,  10, 0, 10 };
    check(grey_filter_gives("sharpen", 100, 3, 3, bump, sharp), "sharpen");
    check(grey_filter_gives("sharpen", 0, 3, 3, bump, bump), "sharpen 0 changes nothing");

    /* A step of 10: gx = 10 + 20 + 10 = 40 beside the step, 0 away from it. */
    const uint8_t step[]   = { 0, 0, 10, 10,  0, 0, 10, 10 };
    const uint8_t stepped[] = { 0, 40, 40, 0,  0, 40, 40, 0 };
    check(grey_filter_gives("edges", 0, 4, 2, step, stepped), "edges: a step from left to right");
    /* Middle pixel: gx = (0 + 30 + 0) - (0 + 0 + 10) = 20 and
     * gy = (10 + 30 + 0) - 0 = 40, so sqrt(400 + 1600) = 44.7. */
    const uint8_t corner[] = { 0, 0, 0,  0, 0, 15,  10, 15, 0 };
    img = make_image(3, 3, 3, NULL);
    for (int i = 0; i < 27; i++) img.data[i] = corner[i / 3];
    filter_apply(&img, filter_find("edges"), 0);
    check(img.data[4 * 3] == 45, "edges: across and down are combined");
    image_free(&img);
    const uint8_t flat[] = { 9, 9, 9, 9 }, none[] = { 0, 0, 0, 0 };
    check(grey_filter_gives("edges", 0, 2, 2, flat, none), "edges: a flat area gives 0");
}

static void test_transparency(void)
{
    int alpha_kept = 1;
    for (int i = 0; i < filter_count; i++) {
        Image img = make_image(2, 2, 4, RGBA);
        filter_apply(&img, &filters[i], filters[i].start);
        for (int p = 3; p < 16; p += 4)
            if (img.data[p] != RGBA[p]) alpha_kept = 0;
        image_free(&img);
    }
    check(alpha_kept, "No filter changes the alpha byte");

    /* A solid grey pixel beside an invisible bright red one. */
    const uint8_t pair[] = { 50, 50, 50, 255,   255, 0, 0, 0 };
    const char *names[] = { "blur", "sharpen", "edges" };
    const int amounts[] = { 1, 100, 0 }, expected[] = { 50, 50, 0 };
    for (int i = 0; i < 3; i++) {
        Image img = make_image(2, 1, 4, pair);
        filter_apply(&img, filter_find(names[i]), amounts[i]);
        char text[80];
        snprintf(text, sizeof text, "%s: invisible pixels do not leak colour", names[i]);
        check(img.data[0] == expected[i] && img.data[1] == expected[i] &&
              img.data[2] == expected[i], text);
        image_free(&img);
    }

    /* Weights 255, 255 and 85 (the edge pixel counts twice):
     * red = (30*255*2 + 200*85) / 595 = 54.3. */
    const uint8_t half[] = { 30, 0, 0, 255,   200, 0, 0, 85 };
    Image img = make_image(2, 1, 4, half);
    filter_apply(&img, filter_find("blur"), 1);
    check(img.data[0] == 54, "blur: a see-through pixel counts for less");
    image_free(&img);
}

static void test_amounts(void)
{
    Image img = make_image(3, 2, 3, RGB);
    check(filter_apply(&img, filter_find("blur"), 0) != 0 &&
          filter_apply(&img, filter_find("blur"), 51) != 0 &&
          filter_apply(&img, filter_find("invert"), 5) != 0 &&
          filter_apply(&img, filter_find("brightness"), INT_MIN) != 0 &&
          memcmp(img.data, RGB, sizeof RGB) == 0,
          "Amounts outside the range are refused");
    check(filter_find("nothing") == NULL, "An unknown filter is refused");
    image_free(&img);
}

int main(int argc, char *argv[])
{
    if (argc > 1) snprintf(folder, sizeof folder, "%s", argv[1]);

    test_bmp();
#ifdef HAVE_LIBPNG
    test_png();
#endif
#ifdef HAVE_LIBJPEG
    test_jpeg();
#endif
    test_registry();
    test_disk_full();
    test_sizes();
    test_exif();
    test_filters();
    test_transparency();
    test_amounts();

    printf("\n%d checks, %d failed\n", checks, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
