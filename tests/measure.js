// Prints the times and memory use quoted in the README. Run it with nothing
// else going on: node tests/measure.js

const fs = require('fs');
const path = require('path');

globalThis.createImageTool = require('../docs/image_tool.js');
const { createEngine } = require('../docs/engine.js');

const median = (list) => list.sort((a, b) => a - b)[Math.floor(list.length / 2)];

// A BMP file of random pixels.
function randomBmp(width, height) {
  const row = Math.ceil(width * 3 / 4) * 4;
  const file = Buffer.alloc(54 + row * height);
  file.write('BM');
  file.writeUInt32LE(54, 10);
  file.writeUInt32LE(40, 14);
  file.writeInt32LE(width, 18);
  file.writeInt32LE(height, 22);
  file.writeUInt16LE(24, 28);
  let n = 1;
  for (let i = 54; i < file.length; i++) {
    n = (n * 16807) % 2147483647;
    file[i] = n;
  }
  return file;
}

async function measure(label, bytes, rounds) {
  const engine = await createEngine();
  const { width, height } = engine.open(bytes);
  console.log(`\n${label}: ${width} by ${height}`);
  for (const { name, start } of engine.filters()) {
    const times = [];
    for (let i = 0; i < rounds; i++) times.push(engine.run(name, start));
    console.log(`  ${name.padEnd(11)} ${median(times).toFixed(1)} ms`);
  }
  console.log(`  memory of the C code: ${Math.round(engine.memoryBytes() / 1e6)} MB`);
}

async function main() {
  await measure('Sample picture', fs.readFileSync(path.join(__dirname, '../docs/sample.jpg')), 21);
  await measure('Phone photo size', randomBmp(4000, 3000), 5);
  await measure('Largest allowed', randomBmp(8000, 8000), 3);
}
main();
