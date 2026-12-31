// SPDX-License-Identifier: Apache-2.0
// A QR code of a web address, made in the browser: no library, nothing from the internet, and no work for the Maschine+.
// Byte mode, versions 1 to 5 at level L, which have one block. That is up to 106 letters: the lowest level gives the biggest squares
const DATA = [19, 34, 55, 80, 108], CHECK = [7, 10, 15, 20, 26];        // bytes in each version

// Products in the field of 256 numbers that the check bytes are calculated in
const times = (a, b) => { let sum = 0; for (; b; b >>= 1, a = a << 1 ^ (a & 128 ? 0x11d : 0)) if (b & 1) sum ^= a; return sum; };

function addCheck(data, count) {
  let divisor = [1];
  for (let i = 0, root = 1; i < count; i += 1, root = times(root, 2)) {
    const next = [...divisor, 0];
    divisor.forEach((x, at) => { next[at + 1] ^= times(x, root); });
    divisor = next;
  }
  const rest = [...data, ...Array(count).fill(0)];
  for (let i = 0; i < data.length; i += 1) {
    const lead = rest[i];
    divisor.forEach((x, at) => { rest[i + at] ^= times(x, lead); });
  }
  return [...data, ...rest.slice(data.length)];
}

const MASKS = [(x, y) => (x + y) % 2, (x, y) => y % 2, (x) => x % 3, (x, y) => (x + y) % 3, (x, y) => ((x / 3 | 0) + (y >> 1)) % 2,
  (x, y) => x * y % 2 + x * y % 3, (x, y) => (x * y % 2 + x * y % 3) % 2, (x, y) => ((x + y) % 2 + x * y % 3) % 2];

// How hard a pattern is to read: long runs, plain blocks, what looks like a corner, too dark or too light
function judge(rows) {
  const size = rows.length, columns = rows.map((_, x) => rows.map((row) => row[x]));
  let bad = 0;
  for (const line of [...rows, ...columns]) {
    const text = line.map(Number).join("");
    for (const run of text.match(/0{5,}|1{5,}/g) ?? []) bad += run.length - 2;
    bad += 40 * (text.match(/(?=00001011101|10111010000)/g) ?? []).length;
  }
  for (let y = 1; y < size; y += 1) for (let x = 1; x < size; x += 1) {
    if (rows[y][x] === rows[y - 1][x] && rows[y][x] === rows[y][x - 1] && rows[y][x] === rows[y - 1][x - 1]) bad += 3;
  }
  const dark = rows.flat().filter(Boolean).length / size / size;
  return bad + 10 * Math.floor(Math.abs(dark - 0.5) * 20);
}

/** Rows of true for dark and false for light, or null when the text is too long */
export function makeQr(text) {
  const bytes = [...new TextEncoder().encode(text)], version = DATA.findIndex((room) => bytes.length + 2 <= room);
  if (version < 0) return null;
  // 4 bits for the mode, 8 for the length, the text, 4 for the end: everything is half a byte off
  const half = [4, bytes.length >> 4, bytes.length & 15, ...bytes.flatMap((byte) => [byte >> 4, byte & 15]), 0];
  const data = Array.from({ length: half.length / 2 }, (_, i) => half[2 * i] << 4 | half[2 * i + 1]);
  for (let pad = 0xec; data.length < DATA[version]; pad ^= 0xec ^ 0x11) data.push(pad);
  const all = addCheck(data, CHECK[version]);

  const size = 21 + 4 * version, rows = Array.from({ length: size }, () => Array(size).fill(false)), fixed = rows.map((row) => [...row]);
  const set = (x, y, dark) => { if (x >= 0 && y >= 0 && x < size && y < size) { rows[y][x] = !!dark; fixed[y][x] = true; } };
  for (let i = 0; i < size; i += 1) { set(6, i, i % 2 === 0); set(i, 6, i % 2 === 0); }
  const square = (cx, cy, reach, light) => {
    for (let y = -reach; y <= reach; y += 1) for (let x = -reach; x <= reach; x += 1) set(cx + x, cy + y, !light.includes(Math.max(Math.abs(x), Math.abs(y))));
  };
  for (const [x, y] of [[3, 3], [size - 4, 3], [3, size - 4]]) square(x, y, 4, [2, 4]);
  if (version > 0) square(size - 7, size - 7, 2, [1]);
  // Which mask it has, twice, with check bits of its own
  const setFormat = (mask) => {
    const value = 8 | mask;                             // 8 is level L
    let rest = value;
    for (let i = 0; i < 10; i += 1) rest = rest << 1 ^ (rest >> 9) * 0x537;
    const bits = (value << 10 | rest) ^ 0x5412, bit = (i) => bits >> i & 1;
    for (let i = 0; i < 8; i += 1) {
      set(8, i < 6 ? i : i + 1, bit(i));
      set(size - 1 - i, 8, bit(i));
    }
    for (let i = 8; i < 15; i += 1) {
      set(i === 8 ? 7 : 14 - i, 8, bit(i));
      set(8, size - 15 + i, bit(i));
    }
    set(8, size - 8, true);
  };
  setFormat(0);
  // The bits go up and down in columns of two, from the right, around everything that is fixed
  let at = 0;
  for (let right = size - 1; right > 0; right -= 2) {
    if (right === 6) right = 5;
    const up = (right + 1 & 2) === 0;
    for (let step = 0; step < size; step += 1) for (const x of [right, right - 1]) {
      const y = up ? size - 1 - step : step;
      if (!fixed[y][x]) { rows[y][x] = (all[at >> 3] >> 7 - (at & 7) & 1) === 1; at += 1; }
    }
  }
  const turn = (mask) => rows.forEach((row, y) => row.forEach((dark, x) => { if (!fixed[y][x] && MASKS[mask](x, y) === 0) row[x] = !dark; }));
  let best = 0, least = Infinity;
  for (let mask = 0; mask < 8; mask += 1) {
    turn(mask); setFormat(mask);
    const bad = judge(rows);
    if (bad < least) [best, least] = [mask, bad];
    turn(mask);
  }
  turn(best); setFormat(best);
  return rows;
}

/** Puts the code into an element, dark on white with the white edge that readers need. False when there is none */
export function drawQr(element, text) {
  if (element.dataset.text === text) return element.childElementCount > 0;
  element.dataset.text = text;
  const rows = makeQr(text);
  element.replaceChildren();
  if (!rows) return false;
  const make = (name, values) => {
    const node = document.createElementNS("http://www.w3.org/2000/svg", name);
    for (const [key, value] of Object.entries(values)) node.setAttribute(key, value);
    return node;
  };
  const size = rows.length + 8, image = make("svg", { viewBox: `0 0 ${size} ${size}`, role: "img", "aria-label": `QR code of ${text}`, "shape-rendering": "crispEdges" });
  image.append(make("path", { d: rows.flatMap((row, y) => row.map((dark, x) => dark ? `M${x + 4} ${y + 4}h1v1h-1z` : "")).join("") }));
  element.append(image);
  return true;
}
