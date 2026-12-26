# Image processor

A command line tool in C that filters BMP, PNG and JPEG pictures. The same C code is also compiled to WebAssembly, so it runs inside a web page.

**Live demo:** https://anirudh2007.github.io/Image_processor/

![The demo page, drawn as a darkroom: a photo of a raccoon in a tray, half of it as white outlines, under a magnifying glass that shows pixel numbers. A strip of film holds the filters.](docs/screenshot.png)

On the page you can open a picture, choose a filter from a strip of film, compare before and after, and save the result. Drag the magnifying glass to see the numbers of any pixel, the sum, and the lines of C that did it. A button hides the glass. The picture is not uploaded: a test counts zero network requests while a picture is opened, filtered and saved.

## Filters

| Filter | What it does | Amount |
| --- | --- | --- |
| `invert` | 255 minus each value | none |
| `greyscale` | 0.299 red + 0.587 green + 0.114 blue | none |
| `brightness` | Adds a number to each value | -255 to 255 |
| `contrast` | Moves values away from middle grey, or towards it | 0 to 300 per cent |
| `blur` | Average of the square around each pixel | 1 to 50 pixels each way |
| `sharpen` | Adds back the difference from the four neighbours | 0 to 300 per cent |
| `edges` | Sobel: how fast the brightness changes | none |

## Run it

On Ubuntu:

```sh
sudo apt install gcc make libpng-dev libjpeg-dev
make
./image_tool info test_images/sample.bmp
./image_tool apply blur docs/sample.jpg blurred.png 12
./image_tool invert test_images/sample.bmp inverted.png
```

`make PNG=0 JPEG=0` builds a version for BMP only, which needs no libraries.

To see the page on your own computer: `python3 -m http.server --directory docs`, then open http://localhost:8000.

## Results

| Check | Result | Command |
| --- | --- | --- |
| C tests | 78 passed, also with memory checks on | `make test`, `make test-memory` |
| Damaged files | 100,000 tried: 74,667 refused, 25,333 opened, no crash or memory error | `make fuzz` |
| Saving | A failed save keeps the old file, and the input is never overwritten | `python3 tests/cli_test.py` |
| Filters against NumPy and SciPy | 0 of 104,047 pixels differ, in 12 filter settings | `python3 tests/compare_references.py` |
| Browser build against command line | Same pixels for all 7 filters, BMP and PNG | `node tests/compare_wasm.js` |
| The page in Chromium | All checks pass, by mouse and keyboard | `python3 tests/page_test.py` |

Time for the filter alone, in the WebAssembly build. Middle value of several runs in Node 22, on one core of a shared 2.1 GHz Xeon server (`node tests/measure.js`). Repeating the test gave times up to about twice as long or short. The first run of a filter on the page is slower: about 12 to 120 ms for `edges` on the smaller picture.

| Filter | 1024 by 768 | 4000 by 3000 |
| --- | --- | --- |
| `invert` | 2 ms | 19 ms |
| `blur`, 6 pixels each way | 12 ms | 197 ms |
| `edges` | 10 ms | 164 ms |
| `sharpen` | 18 ms | 408 ms |

## How it works

1. `src/driver_registry.c` looks at the first bytes of the file and picks a driver.
2. A driver in `src/drivers/` turns the file into rows of red, green and blue bytes, top row first. Every driver gives the same order, so one set of filters works for all formats.
3. `src/exif.c` reads the note that phones leave in a JPEG when the photo is stored sideways, and turns the picture upright.
4. `src/filters.c` changes the bytes. Blur keeps running sums, so a wide blur takes about as long as a narrow one.
5. A driver writes the new file. The command line tool writes to a temporary file first and renames it when all of it is saved.

To add a format, write one driver and add two lines to `src/driver_registry.c`: its declaration and its place in the list.

In the browser, `web/wasm_api.c` gives the page a few functions to call. The C code runs in a Web Worker, so the page does not freeze. `docs/explain.js` works out one pixel again in JavaScript, and a test compares it with the C result. The C lines on the page are copied from `src/filters.c` by `tools/make_code_lines.py`; with `--check` it fails if they are out of date.

`docs/darkroom.js` holds the drawings and their movement. The page works without them. Replace `docs/sample.jpg` to open the page with another picture.

## Tests

`make test` needs only the C libraries. The other checks need Node 22 and these Python packages:

```sh
pip install numpy scipy pillow playwright && playwright install chromium
```

`web/build.sh` builds the browser version again. The files in `docs/` were made with Emscripten 7.0.5. `web/test.sh` runs the C tests as WebAssembly, where `size_t` has 32 bits.

## Limits

- It reads BMP only if the file is uncompressed, with 24 or 32 bits a pixel. It cannot read HEIC, WebP, GIF or CMYK JPEG, and says so by name.
- The largest picture is 64 million pixels. A plain BMP of that size takes about 460 MB of memory in the browser build, and some JPEG files take more, so a phone browser may close the page.
- Only PNG keeps transparency. JPEG and BMP get a white background.
- Colour profiles and photo details (date, place) are not copied to the new file.
- JPEG pictures are not exactly the same in both versions, because they use different JPEG libraries. On the sample picture the mean difference is 0.32 of 255 and the largest is 16, at sharp colour edges.
- On Windows, a hard link to the input is not recognised as the same file. That code has not been run.
- Tested on Linux and in Chromium. Not tested on Windows, macOS, Firefox, Safari or a real phone.

## Files

- `src/`, `include/`: the C code
- `docs/`: the page, and the built WebAssembly
- `web/`: what is needed to build it
- `tests/`: all checks
- `tools/`: makes the test pictures and copies the C lines for the page

## Credits

libpng, zlib and libjpeg read and write PNG and JPEG. This software is based in part on the work of the Independent JPEG Group. The sample photo is by Judy Weggelaar, [CC0](https://pixnio.com/fauna-animals/raccoons/raccoon-procyon-lotor). The fonts are Covered By Your Grace, Hanken Grotesk and Spline Sans Mono, under the SIL Open Font License (`docs/fonts/`). The browser build also contains code from Emscripten and musl. All notices are in `THIRD-PARTY.md`.

## Licence

MIT for the code. See [LICENSE](LICENSE). The libraries, the fonts and the sample photo keep their own terms, listed above.
