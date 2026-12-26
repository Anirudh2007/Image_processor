"""Opens docs/ in Chromium and uses the page like a person would.

Run "make" first, then: python3 tests/page_test.py
To test another copy of the page, add its folder at the end.
Needs playwright (and once: playwright install chromium).
"""

import base64
import functools
import http.server
import re
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

from playwright.sync_api import sync_playwright

REPO = Path(__file__).resolve().parent.parent
SAMPLE = REPO / "test_images/sample.bmp"
DOCS = Path(sys.argv[1]) if len(sys.argv) > 1 else REPO / "docs"
CLEAR = REPO / "test_images/transparent.png"
# As strict as the page allows: no eval, no inline code, no other host.
POLICY = ("default-src 'none'; script-src 'self' 'wasm-unsafe-eval'; style-src 'self'; "
          "img-src 'self' data:; font-src 'self'; connect-src 'self'; worker-src 'self'; "
          "form-action 'none'")
failures = 0


def report(ok, text):
    global failures
    failures += not ok
    print("ok  " if ok else "FAIL", text)


class Server(http.server.SimpleHTTPRequestHandler):
    """Serves docs/ at /Image_processor/, the way GitHub Pages does."""

    hits = 0
    wasm_delay = 0

    def do_GET(self):
        Server.hits += 1
        if self.path.endswith(".wasm"):
            time.sleep(Server.wasm_delay)
        if self.path == "/frame":
            body = b'<iframe sandbox="allow-scripts" src="/Image_processor/" width=900 height=900></iframe>'
            self.send_response(200)
            self.send_header("Content-Type", "text/html")
            self.end_headers()
            self.wfile.write(body)
            return
        self.path = self.path.replace("/Image_processor", "", 1)
        super().do_GET()

    def end_headers(self):
        if self.path != "/frame":
            self.send_header("Content-Security-Policy", POLICY)
        self.send_header("Access-Control-Allow-Origin", "*")   # Pages sends this too
        super().end_headers()

    def log_message(self, *args):
        pass


def native(filter_name, source, folder, extension, amount=None):
    """The same work done by the command line tool."""
    out = Path(folder) / f"native{extension}"
    command = [REPO / "image_tool", "apply", filter_name, source, out]
    subprocess.run(command + ([str(amount)] if amount is not None else []),
                   check=True, stdout=subprocess.DEVNULL)
    return out.read_bytes()


def wait_ready(page):
    page.locator("#timing", has_text="in C").wait_for(timeout=20000)


def choose(page, name):
    page.get_by_role("button", name=name, exact=True).click()
    page.locator("#announce", has_text=f"{name.lower()} done").wait_for(timeout=20000,
                                                                       state="attached")


def open_file(page, file):
    page.evaluate("document.getElementById('announce').textContent = ''")
    page.set_input_files("#file", file)
    page.locator("#announce", has_text="done").wait_for(timeout=60000, state="attached")


def download(page, extension):
    page.select_option("#format", extension)
    with page.expect_download() as info:
        page.click("#download")
    return info.value.suggested_filename, Path(info.value.path()).read_bytes()


def number(page, selector):
    return int(page.inner_text(selector))


def test_main(browser, url, folder):
    page = browser.new_page(viewport={"width": 1440, "height": 900})
    problems, requests = [], []
    page.on("console", lambda m: problems.append(m.text) if m.type == "error" else None)
    page.on("pageerror", lambda e: problems.append(str(e)))
    page.on("request", lambda r: requests.append((r.method, r.url)))
    page.goto(url)
    wait_ready(page)
    report(len(page.workers) == 1, "the C code runs in a worker")
    report(all(u.startswith((url, "data:", "blob:")) and m == "GET" for m, u in requests),
           f"loading makes {len(requests)} requests, all to the page's own folder")

    print("      first run on the page:", page.inner_text("#timing"))
    requests.clear()
    hits = Server.hits
    open_file(page, SAMPLE)
    for name in ("Invert", "Greyscale", "Brightness", "Contrast", "Blur", "Sharpen", "Edges"):
        choose(page, name)
        got_name, got = download(page, ".bmp")
        report(got_name == f"sample-{name.lower()}.bmp"
               and got == native(name.lower(), SAMPLE, folder, ".bmp"),
               f"{name}: the downloaded BMP has the same bytes as the command line tool")
    for extension, start in ((".jpg", b"\xff\xd8\xff"), (".png", b"\x89PNG")):
        report(download(page, extension)[1].startswith(start), f"download as {extension}")
    sent = [u for m, u in requests if not u.startswith("blob:")]
    report(not sent and Server.hits == hits, f"opening, filtering and saving a picture makes {len(sent)} network requests")

    # Keyboard only.
    page.focus('[data-filter="brightness"]')
    page.keyboard.press("Enter")
    page.locator("#announce", has_text="brightness done").wait_for(state="attached")
    page.focus("#amount")
    for _ in range(10):
        page.keyboard.press("ArrowRight")
    page.wait_for_timeout(300)
    report(page.inner_text("#amount-text") == "+70", "keyboard: arrows move the amount")
    report(download(page, ".bmp")[1] == native("brightness", SAMPLE, folder, ".bmp", 70),
           "after moving the amount, the file matches the last amount")
    page.focus("#split")
    page.keyboard.press("End")
    report(page.evaluate("getComputedStyle(document.getElementById('stage')).getPropertyValue('--split')")
           == "100%", "keyboard: the divider moves")

    # The close-up. In this picture the page and the file must agree.
    choose(page, "Invert")
    page.fill("#px", "3")
    page.fill("#py", "5")
    page.wait_for_timeout(200)
    pixels = native("invert", SAMPLE, folder, ".bmp")
    red = pixels[54 + (80 - 1 - 5) * 360 + 3 * 3 + 2]       # bottom row first, 360 bytes a row
    report(number(page, "#result") == red, f"loupe: the number out is the one in the file ({red})")
    box = page.locator("#stage").bounding_box()
    page.mouse.click(box["x"] + box["width"] * 0.25, box["y"] + box["height"] * 0.75)
    report((page.input_value("#px"), page.input_value("#py")) == ("30", "60"),
           "a click on the picture chooses the pixel under it")
    page.evaluate("scrollTo(0, 0)")
    box = page.locator("#stage").bounding_box()
    page.mouse.move(box["x"] + 300, box["y"] + 100)
    page.mouse.down()
    page.mouse.move(box["x"] + box["width"] * 0.2, box["y"] + 100, steps=5)
    page.mouse.up()
    report(abs(float(page.input_value("#split")) - 20) <= 1 and page.input_value("#px") == "30",
           "a drag moves the divider and leaves the pixel alone")

    # Dropping and pasting a file.
    for event, holder in (("drop", "dataTransfer"), ("paste", "clipboardData")):
        page.evaluate("document.getElementById('announce').textContent = ''")
        page.evaluate("""async ([event, holder]) => {
            const blob = await (await fetch('sample.jpg')).blob();
            const data = new DataTransfer();
            data.items.add(new File([blob], event + '.jpg'));
            const type = event === 'drop' ? DragEvent : ClipboardEvent;
            document.body.dispatchEvent(new type(event, { [holder]: data, bubbles: true }));
        }""", [event, holder])
        page.locator("#announce", has_text="1024\u00a0by\u00a0768").wait_for(timeout=20000, state="attached")
        report(download(page, ".jpg")[0].startswith(event), f"a file arrives by {event}")
    open_file(page, SAMPLE)

    # The contact strip, the loupe by drag, and the original.
    page.focus('[data-filter="invert"]')
    page.keyboard.press("ArrowRight")
    report(page.evaluate("document.activeElement.dataset.filter") == "greyscale",
           "keyboard: arrows move along the contact strip")
    page.evaluate("scrollTo(0, 0)")
    mark = page.locator("#loupe-mark").bounding_box()
    split = page.input_value("#split")
    page.mouse.move(mark["x"] + mark["width"] / 2, mark["y"] + mark["height"] / 2)
    page.mouse.down()
    page.mouse.move(box["x"] + box["width"] * 0.5, box["y"] + box["height"] * 0.5, steps=8)
    page.mouse.up()
    report((page.input_value("#px"), page.input_value("#py")) == ("60", "40")
           and page.input_value("#split") == split, "a drag of the loupe moves the loupe only")
    page.click("#magnifier")
    report(not page.is_visible("#loupe-mark") and page.inner_text("#magnifier") == "Show magnifier",
           "the magnifier can be hidden")
    page.click("#magnifier")
    report(page.is_visible("#loupe-mark") and page.input_value("#px") == "60",
           "it comes back on the same pixel")
    choose(page, "Original")
    name, got = download(page, ".bmp")
    report(name == "sample-copy.bmp" and got == SAMPLE.read_bytes(),
           "Original: the saved BMP is the opened file, byte for byte")
    report(not page.is_visible("#divider"), "Original: there is no divider")

    # Swap pictures while the slider is moving. The last file must win.
    choose(page, "Blur")
    for file in (REPO / "docs/sample.jpg", CLEAR, SAMPLE):
        page.set_input_files("#file", file)
        page.evaluate("""() => { const a = document.getElementById('amount');
            for (let i = 1; i <= 50; i++) { a.value = i; a.dispatchEvent(new Event('input')); } }""")
    page.evaluate("() => lastJob.then(() => lastJob)")
    ok = "120\u00a0by\u00a080" in page.inner_text("#timing") and page.inner_text("#error") == ""
    report(ok and download(page, ".bmp")[1] == native("blur", SAMPLE, folder, ".bmp", 50),
           "fast changes end in the right file")

    # Files that must be refused, with a message that helps.
    bad = Path(folder)
    (bad / "a.webp").write_bytes(b"RIFF\0\0\0\0WEBPVP8 ")
    (bad / "a.heic").write_bytes(b"\0\0\0\x18ftypheic\0\0\0\0")
    (bad / "half.jpg").write_bytes((REPO / "docs/sample.jpg").read_bytes()[:60000])
    (bad / "huge.bmp").write_bytes(SAMPLE.read_bytes()[:18] + (30000).to_bytes(4, "little") * 2
                                   + SAMPLE.read_bytes()[26:])
    for file, words in (("a.webp", "WebP"), ("a.heic", "HEIC"), ("half.jpg", "cut short"),
                        ("huge.bmp", "too large")):
        page.set_input_files("#file", bad / file)
        page.locator("#error", has_text=words).wait_for(timeout=5000)
        report(True, f"{file}: {page.inner_text('#error')}")
    choose(page, "Invert")
    report(download(page, ".bmp")[1] == pixels, "after bad files, the open picture still works")

    open_file(page, CLEAR)
    report(page.input_value("#format") == ".png", "a picture with transparency is saved as PNG")
    report(not problems, f"no errors in the console {problems or ''}")
    page.close()


def test_start(browser, url, folder):
    """Files that arrive while the page is still starting."""
    sample = base64.b64encode(SAMPLE.read_bytes()).decode()

    # Drop a file at the moment the sample picture is being opened.
    page = browser.new_page()
    page.add_init_script("""
        const realFetch = window.fetch;
        window.fetch = async (...args) => {
            const answer = await realFetch(...args);
            if (String(args[0]).includes('sample.jpg')) setTimeout(() => {
                const bytes = Uint8Array.from(atob('%s'), (c) => c.charCodeAt(0));
                const data = new DataTransfer();
                data.items.add(new File([bytes], 'mine.bmp'));
                document.body.dispatchEvent(new DragEvent('drop', { dataTransfer: data, bubbles: true }));
            }, 5);
            return answer;
        };""" % sample)
    page.goto(url)
    wait_ready(page)
    page.wait_for_timeout(1500)
    error = page.inner_text("#error")
    report(error == "" and "120\u00a0by\u00a080" in page.inner_text("#timing"),
           f"a file dropped while the sample opens: it is shown, error text '{error}'")
    page.close()

    # Choose a file before the C code has loaded.
    Server.wasm_delay = 1
    page = browser.new_page()
    page.goto(url, wait_until="commit")
    page.locator("#announce").wait_for(state="attached")
    page.wait_for_timeout(300)
    page.set_input_files("#file", SAMPLE)
    wait_ready(page)
    page.wait_for_timeout(1500)
    Server.wasm_delay = 0
    report("120\u00a0by\u00a080" in page.inner_text("#timing"),
           f"a file chosen before the C code is ready is opened: {page.inner_text('#timing')}")
    page.close()


def test_failed_loads(browser, url, folder):
    """A file that does not arrive: the page says what to do next."""
    page = browser.new_page()
    page.route("**/image_tool.wasm", lambda route: route.abort())
    page.goto(url)
    page.locator("#error:not(:empty)").wait_for(timeout=15000)
    report("reload the page" in page.inner_text("#error") and page.inner_text("#blank") == "No picture yet",
           f"the C code does not load: {page.inner_text('#error')}")
    page.close()

    page = browser.new_page()
    page.route("**/sample.jpg", lambda route: route.abort())
    page.goto(url)
    page.get_by_text("The sample photo did not load").wait_for(timeout=15000)
    page.set_input_files("#file", SAMPLE)
    wait_ready(page)
    report(not page.locator("#blank").is_visible() and page.inner_text("#error") == "",
           "the sample photo does not load: a picture of your own still opens")
    page.close()


def test_download_name(browser, url, folder):
    """Blur, Download, and at once another filter. The file must stay blurred."""
    page = browser.new_page()
    page.goto(url)
    wait_ready(page)
    open_file(page, SAMPLE)
    page.select_option("#format", ".bmp")
    with page.expect_download() as info:
        page.evaluate("""() => { for (const s of ['[data-filter=blur]', '#download', '[data-filter=invert]'])
            document.querySelector(s).click(); }""")
    name = info.value.suggested_filename
    same = Path(info.value.path()).read_bytes() == native("blur", SAMPLE, folder, ".bmp")
    report(name == "sample-blur.bmp" and same,
           f"blur, download, invert at once: {name}, holds the blur = {same}")
    page.close()


def test_details(browser, url, folder):
    page = browser.new_page(viewport={"width": 1440, "height": 900})
    page.goto(url)
    wait_ready(page)
    report(not page.is_visible("#channel") and page.inner_text("#grey-note") == "Grey values, middle not used",
           "loupe on edges: says grey values, no colour to choose")
    choose(page, "Contrast")
    report(page.is_visible("#channel") and not page.is_visible("#grey-note"),
           "loupe on contrast: red, green and blue to choose")
    report(page.locator("#cells td").all_inner_texts().count("") == 8,
           "loupe on contrast: neighbours that do not count show no number")

    order = page.evaluate("""[...document.querySelectorAll('#file, #download, #split')]
        .map(e => e.id).join(' ')""")
    report(order == "file download split", "wide screen: Tab reaches Save after Open")
    page.focus("#download")
    with page.expect_download():
        page.keyboard.press("Enter")
    page.locator("#announce", has_text="sent to your browser").wait_for(state="attached")
    report(page.evaluate("document.activeElement.id") == "download",
           "keyboard: the focus stays on Save")

    (Path(folder) / "text.png").write_text("not a picture")
    page.set_input_files("#file", Path(folder) / "text.png")
    page.locator("#error", has_text="not a picture").wait_for()
    choose(page, "Blur")
    report(page.inner_text("#error") == "", "choosing a filter clears an old error")

    off = []
    for percent in (0, 25, 50, 100):
        page.evaluate("(p) => { const s = document.getElementById('split'); s.value = p;"
                      "s.dispatchEvent(new Event('input')); }", percent)
        line = page.locator("#divider").bounding_box()
        track = page.locator("#split").bounding_box()
        thumb = track["x"] + 9 + (track["width"] - 18) * percent / 100
        off.append(abs(line["x"] + line["width"] / 2 - thumb))
    report(max(off) < 1, f"slider and divider line up (at most {max(off):.2f} px apart)")

    strip = Path(folder) / "strip.bmp"
    pixels = bytes(range(225)) * 4                  # 300 by 1, 3 bytes a pixel
    header = bytearray(SAMPLE.read_bytes()[:54])
    header[18:26] = (300).to_bytes(4, "little") + (1).to_bytes(4, "little")
    strip.write_bytes(header + pixels)
    open_file(page, strip)
    report(page.locator("#stage").bounding_box()["height"] > 100
           and "stretched" in page.inner_text("#timing"), "a 300 by 1 picture is tall enough to see")
    page.close()


def test_darkroom(browser, url, folder):
    """The drawings must never hold up the tool."""
    page = browser.new_page(viewport={"width": 1440, "height": 900})
    page.goto(url)
    wait_ready(page)
    developing = "document.getElementById('after').style.filter !== ''"
    report(page.evaluate(developing), "the first picture develops on the paper")
    choose(page, "Invert")
    report(not page.evaluate(developing), "a click ends the developing at once")
    choose(page, "Blur")
    report(not page.evaluate(developing), "a filter does not start it again")
    page.wait_for_timeout(300)

    started = page.evaluate("performance.now()")
    page.set_input_files("#file", SAMPLE)
    page.locator("#timing", has_text="120\u00a0by\u00a080").wait_for()
    page.focus("#format")
    name, got = download(page, ".bmp")
    taken = page.evaluate("performance.now()") - started
    report(got == native("blur", SAMPLE, folder, ".bmp") and taken < 1500,
           f"open and save work while it develops ({taken:.0f} ms for both)")
    for _ in range(4):
        download(page, ".bmp")
    report(page.locator("#dried li").count() == 4, "the last four saved pictures hang on the line")

    # Nothing drawn may cover a control.
    hidden = []
    for width, height in ((1440, 900), (1280, 720), (1024, 768), (820, 1180), (390, 844)):
        page.set_viewport_size({"width": width, "height": height})
        page.wait_for_timeout(200)
        hidden += page.evaluate("""() => { scrollTo(0, 0);
            return ['label.button', '#format', '#download', '#replay'].filter((q) => {
              const e = document.querySelector(q), b = e.getBoundingClientRect();
              const top = document.elementFromPoint(b.x + b.width / 2, b.y + b.height / 2);
              return b.bottom < innerHeight && !(top && (e.contains(top) || top.contains(e)));
            }).map((q) => innerWidth + ' ' + q); }""")
        for part in ("header", "#dried"):
            box = page.locator(part).bounding_box()
            if box and box["x"] + box["width"] > width:
                hidden.append(f"{width} {part}")
    report(not hidden, f"no button is covered at 5 screen sizes {hidden or ''}")
    page.close()


def test_code(browser, url):
    """The C lines and the numbers beside them, for every filter."""
    source = (REPO / "src/filters.c").read_text().splitlines()
    page = browser.new_page()
    page.goto(url)
    wait_ready(page)
    wrong = []
    for name in ("Invert", "Greyscale", "Brightness", "Contrast", "Blur", "Sharpen", "Edges"):
        choose(page, name)
        shown = page.locator("#code pre span").all_inner_texts()
        first, last = map(int, re.findall(r"[0-9]+", page.inner_text("#code a")))
        if [line.strip() for line in source[first - 1:last]] != [line.strip() for line in shown]:
            wrong.append(name)
    report(not wrong, f"the C lines shown are the lines in src/filters.c {wrong or ''}")
    page.close()


def test_fallback(browser, url, folder):
    page = browser.new_page()
    page.add_init_script("window.Worker = class { constructor() { throw new Error('blocked') } }")
    page.goto(url)
    wait_ready(page)
    open_file(page, SAMPLE)
    choose(page, "Blur")
    report(download(page, ".bmp")[1] == native("blur", SAMPLE, folder, ".bmp"),
           "without a worker, the result is the same")
    page.close()


def test_frame(browser, url):
    page = browser.new_page()
    page.goto(url.replace("Image_processor/", "frame"))
    frame = page.frame_locator("iframe")
    frame.locator("#timing", has_text="in C").wait_for(timeout=20000)
    report(True, "works inside a sandboxed frame")
    page.close()


def test_small_and_calm(browser, url):
    for width in (360, 390):
        page = browser.new_page(viewport={"width": width, "height": 800}, has_touch=True)
        page.goto(url)
        wait_ready(page)
        for name in ("Edges", "Blur"):
            choose(page, name)
            report(page.evaluate("document.documentElement.scrollWidth") <= width,
                   f"{width} px wide, {name}: no sideways scroll")
        small = page.evaluate("""[...document.querySelectorAll('button, select, input, label.button, footer a')]
            .filter(e => e.offsetParent && !e.classList.contains('unseen') && e.type !== 'radio')
            .filter(e => e.getBoundingClientRect().height < 44).map(e => e.id || e.textContent)""")
        report(not small, f"{width} px wide: every control is at least 44 px high {small or ''}")
        order = page.evaluate("""[...document.querySelectorAll('#amount, #download, #px')]
            .map(e => e.id).join(' ')""")
        report(order == "amount download px", f"{width} px wide: Tab reaches Save after the amount")
        page.close()

    # Move the loupe up with a finger. The page must not scroll instead.
    page = browser.new_context(viewport={"width": 390, "height": 844}, has_touch=True,
                               is_mobile=True).new_page()
    page.goto(url)
    wait_ready(page)
    page.wait_for_timeout(500)
    mark = page.locator("#loupe-mark").bounding_box()
    x, y, before = mark["x"] + mark["width"] / 2, mark["y"] + mark["height"] / 2, int(page.input_value("#py"))
    touch = page.context.new_cdp_session(page)
    touch.send("Input.dispatchTouchEvent", {"type": "touchStart", "touchPoints": [{"x": x, "y": y}]})
    for step in range(1, 11):
        touch.send("Input.dispatchTouchEvent",
                   {"type": "touchMove", "touchPoints": [{"x": x, "y": y - step * 10}]})
    touch.send("Input.dispatchTouchEvent", {"type": "touchEnd", "touchPoints": []})
    page.wait_for_timeout(300)
    moved = before - int(page.input_value("#py"))
    expected = 100 * 768 / page.locator("#stage").bounding_box()["height"]
    report(abs(moved - expected) < 6 and page.evaluate("scrollY") == 0,
           f"touch: 100 px up moves the loupe {moved} rows")
    page.close()

    for motion in ("no-preference", "reduce"):
        page = browser.new_page(reduced_motion=motion)
        page.goto(url)
        wait_ready(page)
        choose(page, "Invert")
        report(page.locator("#stage.replaying").count() == 0,
               f"motion '{motion}': a filter shows its result at once")
        if motion == "reduce":
            report(not page.is_visible("#replay"), f"motion '{motion}': no Play row by row button")
        else:
            page.click("#replay")
            report(page.locator("#stage.replaying").count() == 1,
                   "Play row by row starts the slow view")
            page.wait_for_timeout(2900)
            report(page.locator("#stage.replaying").count() == 0, "the slow view ends")
        page.close()


with tempfile.TemporaryDirectory() as folder, sync_playwright() as p:
    server = http.server.ThreadingHTTPServer(
        ("127.0.0.1", 0), functools.partial(Server, directory=DOCS))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    url = f"http://127.0.0.1:{server.server_port}/Image_processor/"
    browser = p.chromium.launch()
    test_main(browser, url, folder)
    test_start(browser, url, folder)
    test_failed_loads(browser, url, folder)
    test_download_name(browser, url, folder)
    test_details(browser, url, folder)
    test_darkroom(browser, url, folder)
    test_code(browser, url)
    test_fallback(browser, url, folder)
    test_frame(browser, url)
    test_small_and_calm(browser, url)
    browser.close()
    server.shutdown()
print(f"\n{failures} failed")
sys.exit(1 if failures else 0)
