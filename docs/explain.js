// Works out one pixel step by step from the numbers the C code gives.
// tests/compare_wasm.js checks that "result" is always what C wrote.

const greyOf = (r, g, b) => Math.floor((299 * r + 587 * g + 114 * b + 500) / 1000);
const limit = (v) => Math.min(255, Math.max(0, v));
const divideRounded = (n, d) => Math.sign(n) * Math.floor((Math.abs(n) + Math.floor(d / 2)) / d);
const show = (n) => n.toLocaleString('en').replace('-', '\u2212');
const capped = (v) => (v === limit(v) ? '' : `, capped at ${limit(v)}`);

// numbers: the 44 numbers from api_explain. channel: 0 red, 1 green, 2 blue.
// Returns:
//   cells    the text for the 9 squares, empty where a pixel does not count
//   colours  the colour of each square, as [red, green, blue]
//   kind     what the numbers are, if they are not one colour
//   steps    the sum, one line for each step
//   result   the answer
function explainPixel(filter, amount, numbers, channel) {
  const pixels = [];
  for (let i = 0; i < 9; i++) pixels.push(numbers.slice(i * 4, i * 4 + 4));

  // Sharpen and edges use the middle pixel in place of an invisible one.
  const useMiddle = filter === 'sharpen' || filter === 'edges';
  const seen = pixels.map((p) => (useMiddle && p[3] === 0 ? pixels[4] : p));
  const c = seen.map((p) => (filter === 'edges' ? greyOf(p[0], p[1], p[2]) : p[channel]));
  const v = c[4];

  const answer = {
    cells: c.map(String),
    colours: filter === 'edges' ? c.map((g) => [g, g, g]) : seen.map((p) => p.slice(0, 3)),
    kind: '',
    steps: [],
    result: v,
  };
  // Leaves out the numbers of the pixels that this filter does not use.
  const keep = (...used) => {
    answer.cells = answer.cells.map((text, i) => (used.includes(i) ? text : ''));
  };

  switch (filter) {
    case 'original':
      answer.steps = ['Not changed'];
      break;

    case 'invert':
      keep(4);
      answer.result = 255 - v;
      answer.steps = [`255 \u2212 ${v} = ${255 - v}`];
      break;

    case 'greyscale': {
      const [r, g, b] = pixels[4];
      keep(4);
      answer.kind = 'Red, green and blue';
      answer.cells[4] = `${r}\n${g}\n${b}`;
      answer.result = greyOf(r, g, b);
      answer.steps = [`0.299 \u00d7 ${r} + 0.587 \u00d7 ${g} + 0.114 \u00d7 ${b} \u2248 ${answer.result}`];
      break;
    }

    case 'brightness': {
      const sum = v + amount;
      keep(4);
      answer.result = limit(sum);
      answer.steps = [`${v} ${amount < 0 ? '\u2212' : '+'} ${Math.abs(amount)} = ${show(sum)}${capped(sum)}`];
      break;
    }

    case 'contrast': {
      const sum = 128 + divideRounded((v - 128) * amount, 100);
      keep(4);
      answer.result = limit(sum);
      answer.steps = [`128 + (${v} \u2212 128) \u00d7 ${amount}% \u2248 ${show(sum)}${capped(sum)}`];
      break;
    }

    case 'blur': {
      const side = 2 * amount + 1;
      const total = numbers[40 + channel];
      const weight = numbers[43];
      if (weight === 0) {
        answer.steps = ['All invisible, so not changed'];
        break;
      }
      answer.result = Math.floor((total + Math.floor(weight / 2)) / weight);
      const sum = `${show(total)} \u00f7 ${show(weight)} \u2248 ${answer.result}`;
      answer.steps = weight === side * side
        ? [`Average of ${side} \u00d7 ${side} pixels`, sum]
        : [`Average of ${side} \u00d7 ${side} pixels, each times its alpha`, sum];
      break;
    }

    case 'sharpen': {
      const difference = 4 * v - c[1] - c[3] - c[5] - c[7];
      const sum = v + divideRounded(difference * amount, 100);
      keep(1, 3, 4, 5, 7);
      answer.result = limit(sum);
      answer.steps = [
        `4 \u00d7 ${v} \u2212 ${c[1]} \u2212 ${c[3]} \u2212 ${c[5]} \u2212 ${c[7]} = ${show(difference)}`,
        `${v} + ${amount}% of ${show(difference)} ${amount % 100 ? '\u2248' : '='} ${show(sum)}${capped(sum)}`,
      ];
      break;
    }

    case 'edges': {
      const across = (c[2] + 2 * c[5] + c[8]) - (c[0] + 2 * c[3] + c[6]);
      const down = (c[6] + 2 * c[7] + c[8]) - (c[0] + 2 * c[1] + c[2]);
      const strength = Math.floor(Math.sqrt(across * across + down * down) + 0.5);
      keep(0, 1, 2, 3, 5, 6, 7, 8);
      answer.kind = 'Grey values, middle not used';
      answer.result = limit(strength);
      answer.steps = [
        `(${c[2]} + 2\u00d7${c[5]} + ${c[8]}) \u2212 (${c[0]} + 2\u00d7${c[3]} + ${c[6]}) =\u00a0${show(across)}\u00a0across`,
        `(${c[6]} + 2\u00d7${c[7]} + ${c[8]}) \u2212 (${c[0]} + 2\u00d7${c[1]} + ${c[2]}) =\u00a0${show(down)}\u00a0down`,
        `\u221a(${Math.abs(across)}\u00b2 + ${Math.abs(down)}\u00b2) \u2248 ${strength}${capped(strength)}`,
      ];
      break;
    }
  }
  if (useMiddle && pixels.some((p) => p[3] === 0)) {
    answer.steps.push('Invisible neighbours count as the middle pixel');
  }
  return answer;
}

if (typeof module !== 'undefined') module.exports = { explainPixel };
