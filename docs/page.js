// The page: controls, before and after, the film strip and the loupe.
// All picture work happens in C. See engine.js for how it is called, and
// darkroom.js for the drawings and their movement.

const $ = (id) => document.getElementById(id);
const PREVIEW_SIDE = 1600;            // longest side of the copy on the screen
const REPLAY_MS = 2400;
const SOURCE = 'https://github.com/Anirudh2007/Image_processor/blob/main/src/';
const DRIVER = { JPEG: 'jpeg_driver.c', PNG: 'png_driver.c', BMP: 'bmp_driver.c' };
const FORMAT = { '.jpg': 'JPEG', '.png': 'PNG', '.bmp': 'BMP' };
const calm = matchMedia('(prefers-reduced-motion: reduce)');

let ask;                              // ask(name, ...values) runs engine[name]
let filters = [];
let picture = null;                   // { name, width, height, transparent, viewWidth, viewHeight }
let filter = 'edges';                 // what the person has chosen, or 'original'
let amount = 0;
let shown = null;                     // { filter, amount } of the result C holds now

// ---- Reaching the C code ----

function loadScript(src) {
  return new Promise((done, failed) => {
    const script = document.createElement('script');
    script.src = src;
    script.onload = done;
    script.onerror = () => failed(new Error(`Could not load ${src}.`));
    document.head.append(script);
  });
}

function startWorker() {
  return new Promise((done, failed) => {
    const worker = new Worker('worker.js');
    const waiting = new Map();
    let lastId = 0;
    worker.onerror = () => failed(new Error('The worker did not start.'));
    worker.onmessage = ({ data }) => {
      const { answered, refused } = waiting.get(data.id);
      waiting.delete(data.id);
      if (data.error) refused(new Error(data.error));
      else answered(data.answer);
    };
    const send = (name, ...values) => new Promise((answered, refused) => {
      waiting.set(++lastId, { answered, refused });
      worker.postMessage({ id: lastId, name, values });
    });
    // The first answer shows that the worker and the C code both started.
    send('filters').then(() => done(send), failed);
  });
}

async function connect() {
  try {
    return await startWorker();
  } catch {
    // Some browsers and sandboxes block workers. Then run the C code here:
    // the results are the same, but the page stops while a filter runs.
    await loadScript('image_tool.js');
    await loadScript('engine.js');
    const engine = await createEngine();
    return async (name, ...values) => engine[name](...values);
  }
}

// ---- Before and after ----

function setSplit(percent) {
  $('split').value = percent;
  $('stage').style.setProperty('--split', `${percent}%`);
}

function paintCanvas(canvas, bytes, w, h) {
  canvas.width = w;
  canvas.height = h;
  canvas.getContext('2d').putImageData(
    new ImageData(new Uint8ClampedArray(bytes.buffer), w, h), 0, 0);
}

async function draw(which) {
  const { viewWidth: w, viewHeight: h } = picture;
  paintCanvas($(which), await ask('preview', which, w, h), w, h);
}

// Pulls the print out of the liquid from the top row down, the way the C code
// goes. What is out shows the result, what is still under shows the original.
let endReplay = () => {};
let timing = '';                      // the line to put back after the replay
function replay() {
  endReplay();
  const stage = $('stage');
  stage.classList.add('replaying');
  endReplay = animate(REPLAY_MS, (share) => {
    stage.style.setProperty('--todo', `${100 - share * 100}%`);
    drawWater($('water'), share);
    $('hand').setAttribute('transform', `rotate(${share * 360} 91 104)`);
    $('print').style.transform = share === 1 ? '' : `translateY(${-14 * Math.sin(share * Math.PI)}px)`;
    $('timing').textContent = share === 1 ? timing
      : `Row ${Math.ceil(share * picture.height)} of ${picture.height}, slowed down`;
    if (share === 1) stage.classList.remove('replaying');
  });
}

// A new picture develops on the paper, once. Any press or key ends it, and the
// tool works all the time.
let endDevelop = () => {};
for (const event of ['pointerdown', 'keydown']) {
  document.addEventListener(event, () => endDevelop(), true);
}

// ---- Running a filter ----

// Jobs run one after another. Otherwise a new picture could arrive in the C
// code while the page is still drawing the old one.
let lastJob = Promise.resolve();
function inOrder(job) {
  lastJob = lastJob.then(job).catch(showError);
  return lastJob;
}

// A run that has not started yet takes over the newest choice. So dragging
// the slider never builds up a queue.
let nextRun = null;

function run({ announce = false } = {}) {
  $('error').textContent = '';
  if (nextRun) {
    Object.assign(nextRun, { filter, amount, announce: announce || nextRun.announce });
    return;
  }
  const wish = nextRun = { filter, amount, announce };
  inOrder(async () => {
    if (nextRun === wish) nextRun = null;
    const plain = wish.filter === 'original';
    const ms = await (plain ? ask('reset') : ask('run', wish.filter, wish.amount));
    shown = wish;
    await draw('after');
    if (picture.isNew) {
      picture.isNew = false;
      endDevelop = develop([$('before'), $('after')], $('print'));
    }
    $('stage').classList.toggle('plain', plain);
    const size = `${picture.width}\u00a0by\u00a0${picture.height}`;
    timing = plain ? size : `${ms < 0.1 ? 'Under 0.1' : ms.toFixed(1)} ms in C, ${size}`;
    if (picture.stretched) timing += '. Shown stretched, because it is so thin';
    endReplay();
    $('timing').textContent = timing;
    $('replay').hidden = plain;
    showRoute();
    await explain();
    if (wish.announce) $('announce').textContent = `${wish.filter} done. ${timing}`;
    if (!picture.hasStrip) {
      picture.hasStrip = true;
      drawStrip();
    }
  });
}

function showAmount() {
  const text = {
    brightness: (amount > 0 ? '+' : '') + String(amount).replace('-', '\u2212'),
    blur: `${amount} px`,
  }[filter] ?? `${amount}%`;
  $('amount-text').textContent = text;
  $('amount').setAttribute('aria-valuetext', text);
}

function chooseFilter(name) {
  filter = name;
  const { min, max, start } = filters.find((f) => f.name === name) ?? { min: 0, max: 0, start: 0 };
  amount = start;
  Object.assign($('amount'), { min, max, value: start });
  $('amount').disabled = min === max;
  $('amount-line').classList.toggle('unused', min === max);
  $('amount-name').textContent = name === 'blur' ? 'Radius' : 'Amount';
  showAmount();
  for (const button of $('filters').children) {
    const chosen = button.dataset.filter === name;
    button.setAttribute('aria-pressed', chosen);
    if (chosen) {
      if (!button.querySelector('.ring')) button.append(pencilRing());
      showInStrip(button);
    } else button.querySelector('.ring')?.remove();
  }
}

// ---- The film strip ----

const THUMB = 200;                    // longest side, enough for sharp screens

function makeStrip() {
  ['original', ...filters.map((f) => f.name)].forEach((name, i) => {
    const button = document.createElement('button');
    button.type = 'button';
    button.dataset.filter = name;
    const canvas = document.createElement('canvas');
    canvas.setAttribute('aria-hidden', 'true');
    const number = document.createElement('small');
    number.setAttribute('aria-hidden', 'true');
    number.textContent = `${i}A`;
    button.append(canvas, number, name[0].toUpperCase() + name.slice(1));
    $('filters').append(button);
  });
}

// On a phone the film is wider than the screen. Wind it to the chosen frame.
function showInStrip(button) {
  const film = $('filters');
  film.scrollTo({
    left: button.offsetLeft - (film.clientWidth - button.offsetWidth) / 2,
    behavior: calm.matches ? 'auto' : 'smooth',
  });
}

// Each small picture is the real result, shrunk. That takes a moment for a large
// photo, so it comes after the main result. Only one is ever in the queue, so a
// click never waits for more than one of them.
async function drawStrip() {
  const current = picture;
  const scale = Math.min(1, THUMB / Math.max(picture.width, picture.height));
  const w = Math.max(1, Math.round(picture.width * scale));
  const h = Math.max(1, Math.round(picture.height * scale));
  for (const button of $('filters').children) {
    const name = button.dataset.filter;
    const start = filters.find((f) => f.name === name)?.start;
    await inOrder(async () => {
      if (picture !== current) return;        // another picture was opened
      paintCanvas(button.firstChild, name === 'original'
        ? await ask('preview', 'before', w, h)
        : await ask('thumbnail', name, start, w, h), w, h);
    });
  }
}

// ---- Opening and saving ----

const showError = (error) => { $('error').textContent = error.message; };

// Returns false if the file cannot be used. The old picture then stays.
async function openPicture(blob, name) {
  $('error').textContent = '';
  let opened;
  try {
    // The largest BMP allowed is about 256 MB. Do not read anything bigger.
    if (blob.size > 260e6) throw new Error('This file is too large. The limit is 260 MB.');
    opened = await ask('open', new Uint8Array(await blob.arrayBuffer()));
  } catch (error) {
    showError(error);
    return false;
  }
  const scale = Math.min(1, PREVIEW_SIDE / Math.max(opened.width, opened.height));
  picture = {
    ...opened,
    name,
    viewWidth: Math.max(1, Math.round(opened.width * scale)),
    viewHeight: Math.max(1, Math.round(opened.height * scale)),
  };
  // A strip 300 wide and 1 high would be too thin to see or touch.
  const ratio = picture.width / picture.height;
  const shape = Math.min(8, Math.max(1 / 3, ratio));
  picture.stretched = shape !== ratio;
  const desk = $('desk');
  document.documentElement.style.setProperty('--shape', shape);
  desk.classList.toggle('wide', shape > 1.9);
  const stage = $('stage');
  stage.classList.remove('empty');
  stage.classList.toggle('transparent', picture.transparent);
  stage.classList.toggle('enlarged', picture.width < stage.clientWidth);
  $('format').value = picture.format === 'JPEG' ? '.jpg' : '.png';
  $('px').max = picture.width - 1;
  $('py').max = picture.height - 1;
  $('px').value = Math.floor(picture.width / 2);
  $('py').value = Math.floor(picture.height / 2);
  endDevelop();
  await draw('before');
  for (const button of $('filters').children) button.firstChild.width = 0;
  $('download').disabled = false;
  picture.isNew = true;
  return true;
}

// A file can arrive before the C code is ready. It then waits its turn.
function openChosen(file) {
  if (!file) return;
  if (!ask) $('timing').textContent = 'Loading… Your picture opens next';
  inOrder(async () => {
    if (!ask) return;                 // the start failed, and the page says so
    if (await openPicture(file, file.name || 'picture')) {
      $('hint').textContent = 'Drag me';   // there may be no eye in this one
      run({ announce: true });
    }
  });
}

const newName = (extension) => {
  const base = picture.name.replace(/\.[^.]*$/, '');
  return `${base}${shown.filter === 'original' ? '-copy' : `-${shown.filter}`}${extension}`;
};

// The files the open picture passes through, for "Which files run".
function showRoute() {
  const extension = $('format').value;
  $('route-in').textContent = picture.name;
  $('route-out').textContent = newName(extension);
  for (const [id, format] of [['route-reader', picture.format], ['route-writer', FORMAT[extension]]]) {
    $(id).textContent = DRIVER[format];
    $(id).href = `${SOURCE}drivers/${DRIVER[format]}`;
  }
}

function download() {
  const button = $('download');
  if (button.getAttribute('aria-disabled') === 'true') return;
  // Not "disabled": that would take the keyboard focus away.
  button.setAttribute('aria-disabled', 'true');
  button.textContent = 'Saving…';
  $('error').textContent = '';
  const extension = $('format').value;
  nextRun = null;                     // a later choice must not change this file

  inOrder(async () => {
    try {
      const bytes = await ask('save', extension);
      const type = { '.jpg': 'image/jpeg', '.png': 'image/png', '.bmp': 'image/bmp' }[extension];
      const name = newName(extension);
      await saveFile(name, new Blob([bytes], { type }));
      hangPrint($('dried'), $('after'), name);
      $('announce').textContent = $('timing').textContent = `${name} sent to your browser\u2019s downloads`;
    } finally {
      button.textContent = 'Save';
      button.removeAttribute('aria-disabled');
    }
  });
}

// ---- The loupe ----

const inRange = (input) =>
  Math.min(Number(input.max), Math.max(0, Math.floor(Number(input.value)) || 0));

// Black or white text, whichever is easier to read on the colour (WCAG formula).
function paint(element, rgb) {
  const [r, g, b] = rgb.map((v) => (v / 255 <= 0.04045
    ? v / 255 / 12.92 : ((v / 255 + 0.055) / 1.055) ** 2.4));
  element.style.background = `rgb(${rgb.join(' ')})`;
  element.style.color = 0.2126 * r + 0.7152 * g + 0.0722 * b > 0.179 ? '#000' : '#fff';
}

async function explain() {
  const x = inRange($('px')), y = inRange($('py'));
  const channel = Number(document.querySelector('[name=channel]:checked').value);
  const { filter, amount } = shown;
  const numbers = await ask('explain', x, y, filter === 'blur' ? amount : 1);
  const { cells, colours, kind, steps } = explainPixel(filter, amount, numbers, channel);

  // Greyscale and edges do not work on one colour, so there is none to choose.
  $('channel').hidden = kind !== '';
  $('grey-note').hidden = kind === '';
  $('grey-note').textContent = kind;
  $('cells').caption.textContent = `${kind || ['Red', 'Green', 'Blue'][channel]}, 3 by 3 pixels`;

  // The pixels further out fill the round glass. They have no numbers.
  const around = await ask('around', x, y);
  if (filter === 'edges') {
    for (let i = 0; i < 100; i += 4) {
      around.fill(greyOf(around[i], around[i + 1], around[i + 2]), i, i + 3);
    }
  }
  paintCanvas($('around'), around, 5, 5);

  const body = $('cells').tBodies[0];
  body.replaceChildren();
  cells.forEach((text, i) => {
    const row = i % 3 === 0 ? body.insertRow() : body.lastElementChild;
    const cell = row.insertCell();
    cell.textContent = text;
    paint(cell, colours[i]);
    if (i === 4) cell.className = filter === 'greyscale' ? 'middle three' : 'middle';
  });
  $('steps').replaceChildren(...steps.map((text) => {
    const p = document.createElement('p');
    p.textContent = text;
    return p;
  }));
  // This number comes from the C code, not from explain.js.
  $('result').textContent = numbers[36 + channel];
  paint($('result'), numbers.slice(36, 39));
  $('loupe-mark').style.left = `${((x + 0.5) / picture.width) * 100}%`;
  $('loupe-mark').style.top = `${((y + 0.5) / picture.height) * 100}%`;
  // The handle turns away from the right edge of the screen.
  const box = $('stage').getBoundingClientRect();
  const reach = $('loupe-mark').offsetWidth * 1.35;
  $('loupe-mark').classList.toggle('flip',
    box.left + (x / picture.width) * box.width + reach > document.documentElement.clientWidth);
  showCode(filter);
}

// The lines come from docs/code.js, which is made from src/filters.c.
function showCode(filter) {
  const part = FILTER_CODE[filter];
  $('code').hidden = !part;
  if (!part) return;
  $('code').querySelector('pre').replaceChildren(...part.code.map((line) => {
    const span = document.createElement('span');
    span.textContent = line.trimStart();
    span.style.setProperty('--indent', line.length - line.trimStart().length);
    return span;
  }));
  const last = part.line + part.code.length - 1;
  const link = $('code').querySelector('a');
  link.textContent = `src/filters.c, lines ${part.line} to ${last}`;
  link.href = `${SOURCE}filters.c#L${part.line}-L${last}`;
}

// While the loupe is dragged, one waiting job is enough: it reads the newest place.
let loupeWaiting = false;
function moveLoupe() {
  if (!shown || loupeWaiting) return;
  loupeWaiting = true;
  inOrder(() => {
    loupeWaiting = false;
    return explain();
  });
}

// Takes the magnifier off the print, so the whole picture can be seen.
function toggleMagnifier() {
  const hide = !$('stage').classList.contains('no-loupe');
  $('stage').classList.toggle('no-loupe', hide);
  $('magnifier').textContent = hide ? 'Show magnifier' : 'Hide magnifier';
  if (!hide) moveLoupe();             // the handle may need to turn the other way
}

// ---- Controls ----

// A press picks a pixel. A drag moves the divider, or the loupe if it starts there.
function listenToStage() {
  const stage = $('stage'), loupe = $('loupe-mark');
  let startX = null, dragging = '';
  let grip = [0, 0];                  // from the middle of the loupe to the pointer
  const share = (x, y) => {
    const box = stage.getBoundingClientRect();
    return [(x - box.left) / box.width, (y - box.top) / box.height]
      .map((n) => Math.min(1, Math.max(0, n)));
  };
  const pick = (clientX, clientY) => {
    const [x, y] = share(clientX, clientY);
    $('px').value = Math.min(picture.width - 1, Math.floor(x * picture.width));
    $('py').value = Math.min(picture.height - 1, Math.floor(y * picture.height));
    moveLoupe();
  };
  stage.addEventListener('pointerdown', (event) => {
    if (event.button !== 0 || event.target === $('split') || !shown) return;
    startX = event.clientX;
    dragging = '';
    if (loupe.contains(event.target)) {
      dragging = 'loupe';
      const box = loupe.getBoundingClientRect();
      grip = [event.clientX - box.left - box.width / 2, event.clientY - box.top - box.height / 2];
      loupe.classList.add('held');
    }
    stage.setPointerCapture(event.pointerId);
  });
  stage.addEventListener('pointermove', (event) => {
    if (startX === null) return;
    if (!dragging && Math.abs(event.clientX - startX) > 6) dragging = 'divider';
    if (dragging === 'loupe') {
      $('hint').hidden = true;
      pick(event.clientX - grip[0], event.clientY - grip[1]);
    }
    if (dragging === 'divider' && shown.filter !== 'original') {
      setSplit(share(event.clientX, event.clientY)[0] * 100);
    }
  });
  stage.addEventListener('pointerup', (event) => {
    if (startX !== null && !dragging) pick(event.clientX, event.clientY);
    startX = null;
    loupe.classList.remove('held');
  });
  stage.addEventListener('pointercancel', () => {
    startX = null;
    loupe.classList.remove('held');
  });
}

function listen() {
  listenToStage();
  $('split').addEventListener('input', () => setSplit($('split').value));
  $('filters').addEventListener('click', (event) => {
    const name = event.target.closest('button')?.dataset.filter;
    if (!name || !picture) return;
    chooseFilter(name);
    run({ announce: true });
  });
  $('filters').addEventListener('keydown', (event) => {
    const step = { ArrowRight: 'nextElementSibling', ArrowLeft: 'previousElementSibling' }[event.key];
    const next = step && event.target.closest('button')?.[step];
    if (next) {
      event.preventDefault();
      next.focus();
    }
  });
  $('format').addEventListener('change', () => { if (shown) showRoute(); });
  $('amount').addEventListener('input', () => {
    amount = Number($('amount').value);
    showAmount();
    if (picture) run();
  });
  $('amount').addEventListener('change', () => { if (picture) run({ announce: true }); });
  $('replay').addEventListener('click', replay);
  $('magnifier').addEventListener('click', toggleMagnifier);
  for (const id of ['px', 'py']) {
    $(id).addEventListener('input', moveLoupe);
    $(id).addEventListener('change', () => { $(id).value = inRange($(id)); });
  }
  $('channel').addEventListener('change', moveLoupe);
  $('download').addEventListener('click', download);

  $('file').addEventListener('change', () => {
    openChosen($('file').files[0]);
    $('file').value = '';             // so the same file can be chosen again
  });
  document.addEventListener('paste', (event) => openChosen(event.clipboardData.files[0]));
  document.addEventListener('dragover', (event) => {
    event.preventDefault();
    document.body.classList.add('dropping');
  });
  document.addEventListener('dragleave', (event) => {
    if (!event.relatedTarget) document.body.classList.remove('dropping');
  });
  document.addEventListener('drop', (event) => {
    event.preventDefault();
    document.body.classList.remove('dropping');
    openChosen(event.dataTransfer.files[0]);
  });
}

async function start() {
  try {
    ask = await connect();
    filters = await ask('filters');
    makeStrip();
    chooseFilter(filter);
  } catch (error) {
    ask = null;
    console.error(error);
    $('blank').textContent = 'No picture yet';
    $('timing').textContent = '';
    throw new Error('The filters did not load. Check your connection and reload the page.');
  }
  const sample = await fetch('sample.jpg').catch(() => null);
  if (!sample?.ok) {
    $('blank').textContent = 'No picture yet. Open one, or drop it here.';
    $('timing').textContent = 'The sample photo did not load. Your own pictures still work.';
    return;
  }
  if (await openPicture(await sample.blob(), 'raccoon.jpg')) {
    $('px').value = 230;              // the edge of a leaf
    $('py').value = 476;
    run();
  }
}

// Save and the saved prints are at the top on a wide screen and below the amount
// on a narrow one. Moving them in the page keeps the Tab order right.
const narrow = matchMedia('(max-width: 899px)');
function placeSave() {
  const save = document.querySelector('.save');
  document.querySelector(narrow.matches ? '.settings' : 'header').after(save);
  if (narrow.matches) save.after($('dried'));
  else save.prepend($('dried'));
}
narrow.addEventListener('change', placeSave);

// The tray is drawn to fit the print.
let glints;
new ResizeObserver(() => {
  const { offsetWidth: w, offsetHeight: h } = $('photo');
  glints = drawTray($('tray'), w, h, parseFloat(getComputedStyle($('photo')).getPropertyValue('--rim')));
  // The tongs are only there when they do not cover a button.
  const right = $('photo').getBoundingClientRect().right;
  const edge = (query) => document.querySelector(query).getBoundingClientRect();
  $('tongs').style.visibility =
    right - 110 > edge('header').right && right < edge('.save').left ? 'visible' : 'hidden';
}).observe($('photo'));
shimmer($('photo'), () => glints);

placeSave();
setSplit(60);
listen();
inOrder(start);                       // first in the queue: chosen files come after it
