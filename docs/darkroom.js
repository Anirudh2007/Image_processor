// The darkroom around the tool: the tray, the liquid, the film and the line.
// Nothing here changes a picture. page.js calls these functions and works the
// same without them. Every animation uses the clock, not the number of frames.

const stillness = matchMedia('(prefers-reduced-motion: reduce)');
const easeOut = (t) => 1 - (1 - t) ** 3;

// Calls step(share) with 0 to 1 over the given time. Returns a function that
// ends it early, at its final state.
function animate(ms, step) {
  let frame = 0, over = false;
  const start = performance.now();
  const finish = () => {
    if (over) return;
    over = true;
    cancelAnimationFrame(frame);
    step(1);
  };
  const tick = (now) => {
    const share = Math.min(1, Math.max(0, (now - start) / ms));
    if (share === 1) return finish();
    step(share);
    frame = requestAnimationFrame(tick);
  };
  if (stillness.matches) finish();
  else tick(start);
  return finish;
}

function svg(name, attributes) {
  const element = document.createElementNS('http://www.w3.org/2000/svg', name);
  for (const [key, value] of Object.entries(attributes)) element.setAttribute(key, value);
  return element;
}

// ---- The tray ----

// A rounded box with very slightly bowed sides, like pressed steel.
function box(x, y, w, h, r) {
  const right = x + w, low = y + h;
  return `M${x + r} ${y}Q${x + w / 2} ${y - 1.5} ${right - r} ${y}Q${right} ${y} ${right} ${y + r}` +
    `Q${right + 1.5} ${y + h / 2} ${right} ${low - r}Q${right} ${low} ${right - r} ${low}` +
    `Q${x + w / 2} ${low + 1.5} ${x + r} ${low}Q${x} ${low} ${x} ${low - r}` +
    `Q${x - 1.5} ${y + h / 2} ${x} ${y + r}Q${x} ${y} ${x + r} ${y}Z`;
}

// The tray fits the print, so it is drawn again for each size. rim is the
// width of the steel edge.
function drawTray(tray, w, h, rim) {
  const r = rim * 1.35;
  const inner = [rim, rim, w - 2 * rim, h - 2 * rim];
  // The outside edge, with a lip for pouring at the lower right corner.
  const s = rim * 0.38;               // how far the lip sticks out
  const edge = `M${r} 0Q${w / 2} -1.5 ${w - r} 0Q${w} 0 ${w} ${r}Q${w + 1.5} ${h / 2} ${w} ${h - r * 2}` +
    `C${w} ${h - r * 1.2} ${w + s} ${h - r} ${w + s} ${h - r * 0.45}` +
    `Q${w + s} ${h + s} ${w - r * 0.45} ${h + s}C${w - r} ${h + s} ${w - r * 1.2} ${h} ${w - r * 2} ${h}` +
    `Q${w / 2} ${h + 1.5} ${r} ${h}Q0 ${h} 0 ${h - r}Q-1.5 ${h / 2} 0 ${r}Q0 0 ${r} 0Z`;

  const ridges = [];                  // the raised bars in the floor of the tray
  for (let y = rim * 2.1; y < h - rim * 2; y += rim * 1.5) {
    ridges.push(`M${rim * 1.35} ${y}L${rim * 2.9} ${y + 1}M${w - rim * 2.9} ${y + 1}L${w - rim * 1.35} ${y}`);
  }
  const g = svg('g', { class: 'glints' });
  const wave = (x, y, length, bend) =>
    `M${x} ${y}q${length * 0.25} ${-bend} ${length * 0.5} 0t${length * 0.5} 0`;
  g.append(svg('path', {
    d: [
      wave(w * 0.16, rim * 1.5, w * 0.13, 4), wave(w * 0.33, rim * 1.7, w * 0.05, 3),
      wave(w * 0.62, rim * 1.45, w * 0.1, 4), wave(w * 0.12, h - rim * 1.5, w * 0.08, 3),
      wave(w * 0.44, h - rim * 1.6, w * 0.15, 4), wave(w * 0.78, h - rim * 1.45, w * 0.06, 3),
    ].join(''),
  }));

  tray.setAttribute('viewBox', `0 0 ${w} ${h}`);
  tray.replaceChildren(
    svg('path', { class: 'cast', d: edge, transform: 'translate(12 16)' }),
    svg('path', { class: 'steel', d: edge }),
    svg('path', { class: 'rim-light', d: box(rim * 0.36, rim * 0.36, w - rim * 0.72, h - rim * 0.72, r * 0.8) }),
    svg('path', { class: 'wall', d: box(...inner, r * 0.7) }),
    svg('path', { class: 'liquid', d: box(inner[0] + 5, inner[1] + 9, inner[2] - 10, inner[3] - 14, r * 0.55) }),
    svg('path', { class: 'ridges', d: ridges.join('') }),
    g,
  );
  return g;
}

// The one thing that moves by itself: light on the liquid. It stops when the
// tray is off the screen, and browsers stop it when the tab is hidden.
function shimmer(tray, glints) {
  let frame = 0;
  const move = (now) => {
    const t = now / 1000;
    glints()?.setAttribute('transform',
      `translate(${Math.sin(t * 0.7) * 7} ${Math.sin(t * 1.1 + 1) * 1.5})`);
    frame = requestAnimationFrame(move);
  };
  new IntersectionObserver(([entry]) => {
    cancelAnimationFrame(frame);
    if (entry.isIntersecting && !stillness.matches) frame = requestAnimationFrame(move);
  }).observe(tray);
}

// ---- Developing and pulling the print ----

// The picture comes up on white paper, the dark parts first, as in a real tray.
function develop(canvases, print) {
  return animate(1500, (t) => {
    const light = 1 + 5 * (1 - t) ** 2;
    for (const canvas of canvases) {
      canvas.style.opacity = Math.min(1, t * 1.8);
      canvas.style.filter = t === 1 ? '' : `brightness(${light}) saturate(${t})`;
    }
    print.style.transform = t === 1 ? ''
      : `translate(${Math.sin(t * 13) * 3 * (1 - t)}px, ${Math.sin(t * 9) * 3 * (1 - t)}px)`;
  });
}

// Draws the surface of the liquid over the print. share: how much is out.
function drawWater(water, share) {
  water.style.visibility = share < 1 ? 'visible' : 'hidden';
  if (share >= 1) return;
  const y = share * 300;
  const roll = share * 40;
  let line = `M-20 ${y}`;
  for (let x = -20; x < 420; x += 40) {
    line += `q10 ${Math.sin(x + roll) * 2.5} 20 0t20 0`;
  }
  water.children[0].setAttribute('d', `${line}V320H-20Z`);
  water.children[1].setAttribute('d', line);
}

// ---- The film ----

// A ring in grease pencil round the chosen frame, drawn in one go by hand.
function pencilRing() {
  const ring = svg('svg', { class: 'ring', viewBox: '0 0 160 110', preserveAspectRatio: 'none', 'aria-hidden': 'true' });
  ring.append(
    svg('path', { pathLength: 1, d: 'M30 9C70 2 120 3 146 9 157 13 156 38 155 58 154 84 155 99 143 103 112 109 48 108 17 103 5 99 5 78 5 53 5 28 6 13 21 8 47 1 92 4 125 13' }),
    svg('path', { pathLength: 1, class: 'thin', d: 'M27 13C68 5 122 6 143 12 153 17 152 40 151 59 150 82 151 95 140 99 110 105 50 104 20 99 9 95 9 76 9 54 9 31 10 17 24 11' }),
  );
  return ring;
}

// ---- The line ----

const PEG = 'M4 0H12L13 15 11 19 14 42H9L8 25 7 42H2L5 19 3 15Z';

// Hangs a small copy of the picture on the line. Only the last four stay.
function hangPrint(list, picture, name) {
  const scale = 48 / Math.max(picture.width, picture.height);
  const small = document.createElement('canvas');
  small.width = Math.max(8, Math.round(picture.width * scale * 2));
  small.height = Math.max(8, Math.round(picture.height * scale * 2));
  small.getContext('2d').drawImage(picture, 0, 0, small.width, small.height);
  small.style.width = `${small.width / 2}px`;
  small.setAttribute('role', 'img');
  small.setAttribute('aria-label', name);

  const item = document.createElement('li');
  item.title = name;
  const peg = svg('svg', { class: 'peg', viewBox: '0 0 16 44', 'aria-hidden': 'true' });
  peg.append(svg('path', { d: PEG }), svg('path', { class: 'spring', d: 'M2 16C6 13 11 13 14 16M2 19C6 17 11 17 14 19' }));
  item.append(peg, small);
  list.append(item);
  while (list.children.length > 4) list.firstChild.remove();

  // It swings from the peg and comes to rest.
  const lean = (list.children.length % 2 ? -1 : 1) * 1.5;
  animate(1600, (t) => {
    item.style.transform = `rotate(${lean + Math.cos(t * 16) * 11 * (1 - t) ** 2 * (t < 1)}deg)`;
  });
}
