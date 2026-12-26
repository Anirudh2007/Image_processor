// Checks that the browser version gives the same files as the command line
// version, and that the page's worked example always matches the C code.
//
// Run "make" first, then: node tests/compare_wasm.js

const { execFileSync } = require('child_process');
const fs = require('fs');
const os = require('os');
const path = require('path');
const zlib = require('zlib');

const repo = path.join(__dirname, '..');
globalThis.createImageTool = require('../docs/image_tool.js');
const { createEngine } = require('../docs/engine.js');
const { explainPixel } = require('../docs/explain.js');

const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'compare-'));
const at = (name) => path.join(folder, name);
let failures = 0;
function report(ok, text) {
  if (!ok) failures++;
  console.log(ok ? 'ok  ' : 'FAIL', text);
}

function native(filter, input, output, amount) {
  execFileSync(path.join(repo, 'image_tool'), ['apply', filter, input, output, String(amount)]);
  return fs.readFileSync(output);
}

// The header and the unpacked pixel data of a PNG. The packed bytes depend on
// the zlib version (1.4 in the browser build, another one on this system).
function pngContents(bytes) {
  const file = Buffer.from(bytes);
  let header, packed = [];
  for (let i = 8; i < file.length; i += 12 + file.readUInt32BE(i)) {
    const body = file.subarray(i + 8, i + 8 + file.readUInt32BE(i));
    const type = file.toString('latin1', i + 4, i + 8);
    if (type === 'IHDR') header = body;
    if (type === 'IDAT') packed.push(body);
  }
  return Buffer.concat([header, zlib.inflateSync(Buffer.concat(packed))]);
}

// The pixels of a 24-bit BMP, without its header.
const bmpPixels = (bytes) => bytes.subarray(54);

function difference(a, b) {
  let largest = 0, sum = 0;
  for (let i = 0; i < a.length; i++) {
    const d = Math.abs(a[i] - b[i]);
    largest = Math.max(largest, d);
    sum += d;
  }
  return { largest, mean: sum / a.length };
}

async function main() {
  const engine = await createEngine();
  const inputs = ['test_images/sample.bmp', 'test_images/transparent.png'];

  // BMP and PNG lose nothing, so the output must match exactly.
  for (const input of inputs) {
    const file = path.join(repo, input);
    engine.open(fs.readFileSync(file));
    for (const { name, start } of engine.filters()) {
      engine.run(name, start);
      const bmp = native(name, file, at('out.bmp'), start);
      report(bmp.equals(Buffer.from(engine.save('.bmp'))),
        `${input} ${name} to BMP: same ${bmp.length} bytes`);
      const png = pngContents(native(name, file, at('out.png'), start));
      report(png.equals(pngContents(engine.save('.png'))),
        `${input} ${name} to PNG: same ${png.length} bytes after unpacking`);
    }
  }

  // JPEG: the command line uses the system's library (libjpeg-turbo on
  // Ubuntu) and the browser uses libjpeg 9f. With colours stored at full
  // size they agree within rounding. Most photos store colours at half size,
  // and the two libraries enlarge them again in different ways, so single
  // pixels at sharp colour edges can differ a lot more.
  for (const [input, most] of [['test_images/full_colour.jpg', 2], ['docs/sample.jpg', 255]]) {
    const file = path.join(repo, input);
    engine.open(fs.readFileSync(file));
    engine.run('brightness', 0);
    const d = difference(bmpPixels(engine.save('.bmp')),
      bmpPixels(native('brightness', file, at('read.bmp'), 0)));
    report(d.largest <= most && d.mean < 1, `reading ${input}: mean difference ` +
      `${d.mean.toFixed(3)}, largest ${d.largest} of 255`);
  }

  engine.open(fs.readFileSync(path.join(repo, 'test_images/sample.bmp')));
  engine.run('brightness', 0);
  fs.writeFileSync(at('wasm.jpg'), engine.save('.jpg'));
  native('brightness', path.join(repo, 'test_images/sample.bmp'), at('native.jpg'), 0);
  const written = difference(
    bmpPixels(native('brightness', at('wasm.jpg'), at('a.bmp'), 0)),
    bmpPixels(native('brightness', at('native.jpg'), at('b.bmp'), 0)));
  report(written.mean < 1, `writing a JPEG: mean difference ` +
    `${written.mean.toFixed(3)}, largest ${written.largest} of 255`);

  // The worked example on the page must end at the number C wrote.
  let checked = 0, wrong = 0;
  for (const input of [...inputs, 'docs/sample.jpg']) {
    const { width, height } = engine.open(fs.readFileSync(path.join(repo, input)));
    for (const { name, min, max, start } of engine.filters()) {
      for (const amount of new Set([min, start, max])) {
        engine.run(name, amount);
        const radius = name === 'blur' ? amount : 1;
        for (let i = 0; i < 150; i++) {
          // Corners first, then places spread over the picture.
          const x = i < 4 ? (i % 2) * (width - 1) : (i * 7919) % width;
          const y = i < 4 ? (i >> 1) * (height - 1) : (i * 104729) % height;
          const numbers = engine.explain(x, y, radius);
          for (let channel = 0; channel < 3; channel++) {
            checked++;
            const { result } = explainPixel(name, amount, numbers, channel);
            if (result !== numbers[36 + channel]) wrong++;
          }
        }
      }
    }
  }
  report(wrong === 0, `worked example: ${wrong} of ${checked} answers differ from C`);

  // The contact strip must show the real result, shrunk.
  const strip = engine.open(fs.readFileSync(path.join(repo, 'docs/sample.jpg')));
  for (const { name, start } of engine.filters()) {
    const small = Buffer.from(engine.thumbnail(name, start, 200, 150));
    engine.run(name, start);
    report(small.equals(Buffer.from(engine.preview('after', 200, 150))),
      `contact strip, ${name}: same pixels as the real result, shrunk`);
  }
  // The 25 pixels in the loupe, inside the picture and over its corner.
  const whole = engine.preview('before', strip.width, strip.height);
  let loupeWrong = 0;
  for (const [x, y] of [[500, 300], [0, 0], [strip.width - 1, strip.height - 1]]) {
    const seen = engine.around(x, y);
    for (let i = 0; i < 25; i++) {
      const px = Math.min(strip.width - 1, Math.max(0, x + (i % 5) - 2));
      const py = Math.min(strip.height - 1, Math.max(0, y + Math.floor(i / 5) - 2));
      const at = (py * strip.width + px) * 4;
      for (let c = 0; c < 4; c++) if (seen[i * 4 + c] !== whole[at + c]) loupeWrong++;
    }
  }
  report(loupeWrong === 0, 'loupe: shows the 25 pixels of the picture');
  engine.reset();
  report(Buffer.from(engine.preview('after', strip.width, strip.height))
    .equals(Buffer.from(engine.preview('before', strip.width, strip.height))),
    'reset gives the original back');

  // A bad file gives a message, and the picture that was open stays open.
  let message = '';
  try { engine.open(Buffer.from('RIFF____WEBPVP8 ')); } catch (e) { message = e.message; }
  report(message.includes('WebP') && engine.run('invert', 0) >= 0, `bad file: "${message}"`);
  const good = fs.readFileSync(path.join(repo, 'docs/sample.jpg'));
  message = '';
  try { engine.open(good.subarray(0, good.length / 2)); } catch (e) { message = e.message; }
  report(message.includes('cut short') && engine.run('invert', 0) >= 0,
    `half a JPEG: "${message}"`);

  // Opening pictures again and again must not use more and more memory.
  engine.open(good);
  const before = engine.memoryBytes();
  for (let i = 0; i < 40; i++) {
    engine.open(good);
    engine.run('edges', 0);
    engine.preview('after', 720, 540);
    engine.save('.jpg');
  }
  report(engine.memoryBytes() <= before * 1.5,
    `40 more pictures: memory from ${before} to ${engine.memoryBytes()} bytes`);

  fs.rmSync(folder, { recursive: true });
  console.log(`\n${failures} failed`);
  process.exit(failures ? 1 : 0);
}

main();
