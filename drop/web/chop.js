// SPDX-License-Identifier: Apache-2.0
// Crowd chop: guests put the 16 slices of a loop from the show in their own order. Only the order goes back: the server
// cuts the new sound from the full file, so it always has the loop's length
export const SLICES = 16;
// How long the sound in a box is: how often it plays, and over how many boxes. As LENGTHS in server.py
const LENGTHS = [[1, 1], [1, 2], [3, 2], [2, 1], [3, 1], [4, 1]];
// What can be done to it, as in server.py. A box of the beat is one number: its slice, 16 more for each place in LENGTHS, and
// 96 more for each place here: [name, icon]
const EFFECTS = [["", ""], ["Reverse", "reverse"], ["Low", "low"], ["Crush", "crush"], ["Tape", "tape"], ["Silent", "silent"]];
const REVERSE = 1, LOW = 2, CRUSH = 3, SILENT = 5, CRUSH_RATE = 5500;
const MENU = [1, 0, 2, 3, 4, 5], TWICE = 3;
const HOLD = 350;                       // milliseconds until a held box opens its menu
const COLORS = ["#ff3030", "#ffd500", "#2b80ff", "#00bf50"];           // as .c0 to .c3
const at = (id) => document.getElementById(id);
const plain = Array.from({ length: SLICES }, (_, n) => n);
const sliceOf = (box) => box % SLICES;
const placeOf = (box) => Math.floor(box / SLICES) % LENGTHS.length;
const lengthOf = (box) => LENGTHS[placeOf(box)];
const effectOf = (box) => Math.floor(box / SLICES / LENGTHS.length);
const makeBox = (slice, place, effect) => slice + SLICES * (place + LENGTHS.length * effect);

// One hit with its effect: size samples of data, which goes round, from a place on. The server makes the same, see change there
export function shape(data, from, size, effect, rate) {
  const made = new Float32Array(size), sample = (i) => data[(from + i) % data.length];
  if (effect === SILENT) return made;
  const between = (i) => { const low = Math.floor(i); return sample(low) + (sample(low + 1) - sample(low)) * (i - low); };
  const hold = Math.round(rate / CRUSH_RATE);
  let peak = 0;
  if (effect === CRUSH) for (let i = 0; i < size; i += 1) peak = Math.max(peak, Math.abs(sample(i)));
  const grain = peak / 6 || 1;          // 13 steps from the lowest level to the highest
  for (let i = 0; i < size; i += 1) {
    made[i] = effect === REVERSE ? sample(size - 1 - i)
      : effect === LOW ? between(i / 2)
      : effect === CRUSH ? Math.round(sample(i - i % hold) / grain) * grain
      : between(i - i * i / (2 * size));               // a tape that stops
  }
  return made;
}

// The names of the lengths, where a box is a 1/note. Without a note they are told by what they do: [name, second line, badge]
export function lengthName(length, note) {
  const [hits, boxes] = LENGTHS[length];
  if (!note) return [["1 hit", "", ""], ["1 hit", "2 boxes", "long"], ["3 hits", "2 boxes", "3 in 2"], ["2 hits", "", "×2"], ["3 hits", "", "×3"], ["4 hits", "", "×4"]][length];
  // Triplets are three in the time of two: two boxes of 1/16 hold three 1/16 triplets, and one holds three 1/32 triplets
  const each = note * (hits === 3 ? 2 : hits) / boxes, name = each < 1 ? "2/1" : `1/${each}`;
  return [name, hits === 3 ? "triplet" : "", length ? name + (hits === 3 ? "T" : "") : ""];
}

// For each box the one whose sound fills it: itself, or the one before if that sound takes two boxes
export function owners(order) {
  const all = [];
  while (all.length < order.length) {
    const box = all.length;
    for (let n = 0; n < lengthOf(order[box])[1] && all.length < order.length; n += 1) all.push(box);
  }
  return all;
}

// Another order in which about half of the boxes stay, so that it still sounds like the beat. Now and then a slice plays twice
export function mixUp(order, random = Math.random) {
  for (;;) {
    const mixed = order.map((box) => random() < 0.5 ? box : Math.floor(random() * SLICES) + (random() < 0.15 ? TWICE * SLICES : 0));
    if (mixed.some((box, i) => box !== order[i]) && mixed.some((box, i) => box !== i)) return mixed;
  }
}

// getContext gives the page's AudioContext, isFree tells whether an invitation may come up now, show changes the step of the
// page, say shows a message, and sent gets the server's answer. The result follows the server's news, and tells whether it plays
export function phoneChop({ getContext, isFree, show, say, sent, buzz }) {
  let news = null, asked = "", loop = null, buffer = null, data = null, most = 1, pictures = new Map(), shaped = new Map(), busy = false;
  // look is what the large waveform shows, and open the box whose lengths are shown. -1 is the whole loop, or none
  let order = [...plain], past = [], picked = -1, look = -1, open = -1, hint = false;
  let mixer = null, timer = null, due = [], lit = -1, solo = null, drawn = "";

  const own = () => order.some((box, i) => box !== i) && order.some((box) => effectOf(box) !== SILENT);
  const name = () => at("chop-by").value.trim();
  const here = (id) => !at(id).hidden;
  const long = () => buffer.duration / SLICES;
  const lengthWords = (box) => { const [first, second] = lengthName(placeOf(box), loop?.note); return second ? `${first} ${second}` : first; };
  const boxWords = (box) => lengthWords(box) + (effectOf(box) ? `, ${EFFECTS[effectOf(box)][0].toLowerCase()}` : "");
  const indexIn = (id, event) => [...at(id).children].indexOf(event.target.closest("button"));

  // Where the samples of one hit are: [samples, first one, how many]. A changed sound is made once
  function hitOf(box) {
    const [hits, boxes] = lengthOf(box), slice = data.length / SLICES, from = sliceOf(box) * slice, size = slice * boxes / hits;
    if (!effectOf(box)) return [data, from, size];
    if (!shaped.has(box)) {
      const made = getContext().createBuffer(1, Math.ceil(size), buffer.sampleRate);
      made.getChannelData(0).set(shape(data, Math.round(from), made.length, effectOf(box), buffer.sampleRate));
      shaped.set(box, made);
    }
    return [shaped.get(box).getChannelData(0), 0, size];
  }

  // ---- Pictures. The numbers are ours: nothing of a guest gets into the markup

  // Eight bars for each box, or as many as fit its hits
  function bars(box) {
    if (!data || effectOf(box) === SILENT) return "";
    if (!pictures.has(box)) {
      const [hits, boxes] = lengthOf(box), each = Math.round(8 * boxes / hits), width = 80 * boxes / hits / each;
      const [samples, from, all] = hitOf(box), size = all / each;
      const heights = Array.from({ length: each }, (_, n) => {
        let peak = 0;
        for (let i = 0; i < size; i += 4) peak = Math.max(peak, Math.abs(samples[Math.floor(from + n * size + i) % samples.length]));
        return Math.max(4, peak / most * 100);
      });
      pictures.set(box, Array.from({ length: hits * each }, (_, n) => {
        const height = heights[n % each];
        return `<rect x="${((n + 0.15) * width).toFixed(1)}" y="${(50 - height / 2).toFixed(1)}" width="${(width * 0.7).toFixed(1)}" height="${height.toFixed(1)}"/>`;
      }).join(""));
    }
    return pictures.get(box);
  }
  const picture = (box, from = 0, width = 80) => `<svg viewBox="${from} 0 ${width} 100" preserveAspectRatio="none" aria-hidden="true">${bars(box)}</svg>`;

  // The large waveform: every column of the screen from its lowest to its highest sample, as tall as the box allows
  const still = document.createElement("canvas");
  function paint() {
    const canvas = at("chop-detail"), sharp = window.devicePixelRatio || 1;
    const w = Math.round(canvas.clientWidth * sharp), h = Math.round(canvas.clientHeight * sharp);
    if (!w || !h || !data) return;
    if (drawn !== `${look} ${w} ${h}`) {
      drawn = `${look} ${w} ${h}`;
      canvas.width = still.width = w;
      canvas.height = still.height = h;
      const pen = still.getContext("2d"), slice = data.length / SLICES, hits = look < 0 ? 1 : lengthOf(look)[0];
      const [samples, from, size] = look < 0 ? [data, 0, data.length] : hitOf(look), lines = look < 0 ? SLICES : hits > 1 ? hits : 4;
      pen.fillStyle = "#4a4a4a";
      for (let n = 1; n < lines; n += 1) pen.fillRect(Math.round(w * n / lines), 0, sharp, h);
      let peak = 0.01;
      const columns = Array.from({ length: w }, (_, x) => {
        const first = Math.floor(from + x / w * hits % 1 * size), last = Math.max(first + 1, Math.floor(first + size * hits / w));
        let low = 1, high = -1;
        for (let i = first; i < last; i += 1) { const level = samples[i % samples.length]; low = Math.min(low, level); high = Math.max(high, level); }
        peak = Math.max(peak, high, -low);
        return [first, low, high];
      });
      columns.forEach(([first, low, high], x) => {
        pen.fillStyle = COLORS[(samples === data ? Math.floor(first / slice) % SLICES : sliceOf(look)) >> 2];
        const top = (0.46 - 0.42 * high / peak) * h, bottom = (0.46 - 0.42 * low / peak) * h;
        pen.fillRect(x, top, 1, Math.max(2.5 * sharp, bottom - top));
      });
    }
    const pen = canvas.getContext("2d");
    pen.clearRect(0, 0, w, h);
    pen.drawImage(still, 0, 0);
    if (!solo) return;
    pen.fillStyle = "#fff";
    pen.fillRect(Math.min(1, Math.max(0, (getContext().currentTime - solo.start) / solo.long)) * w - 1.5 * sharp, 0, 3 * sharp, h);
  }
  const iconOf = (effect) => `<svg class="icon" aria-hidden="true"><use href="#i-${EFFECTS[effect][1]}"/></svg>`;
  function icon(id, picture, words) {
    at(id).querySelector("use").setAttribute("href", `#i-${picture}`);
    at(id).setAttribute("aria-label", words);
  }
  function label() {
    const what = look < 0 ? "The whole loop" : `Slice ${sliceOf(look) + 1}`, more = look < 0 ? `${(buffer?.duration ?? 0).toFixed(1)} s` : boxWords(look);
    at("chop-look-text").textContent = `${what} · ${more}`;
    icon("chop-look", solo ? "stop" : "play", `${solo ? "Stop" : "Play"} ${what.toLowerCase()}, ${more}`);
  }
  function draw() {
    const from = owners(order);
    [...at("chop-mix").children].forEach((cell, i) => {
      const box = order[from[i]], second = from[i] !== i, badge = second ? "" : lengthName(placeOf(box), loop?.note)[2], effect = second ? 0 : effectOf(box);
      cell.className = [`c${sliceOf(box) >> 2}`, from[i + 1] === i && i % 8 < 7 && "joins", second && i % 8 && "joined", from[i] === open && "chosen"].filter(Boolean).join(" ");
      cell.innerHTML = picture(box, second ? 80 : 0) + (badge && `<em>${badge}</em>`) + (effect ? `<i>${iconOf(effect)}</i>` : "");
      cell.setAttribute("aria-label", `Box ${i + 1}: slice ${sliceOf(box) + 1}, ${boxWords(box)}${second ? `, goes on from box ${i}` : ""}. ${picked < 0 ? "Listen to it" : `Put slice ${picked + 1} here`}. Hold to change it`);
    });
    [...at("chop-pads").children].forEach((pad, i) => {
      pad.classList.toggle("picked", i === picked);
      pad.setAttribute("aria-pressed", String(i === picked));
    });
    at("chop").classList.toggle("placing", picked >= 0);
    at("chop-title").textContent = open >= 0 ? `Box ${open + 1}` : picked < 0 ? "Tap a pad to hear it" : hint ? "Hold a box to change it" : `Tap a box for slice ${picked + 1}`;
    at("chop-undo").disabled = !past.length;
    at("chop-whole").disabled = look < 0 && picked < 0;
    light();
    paint();
    label();
    controls();
  }
  function light() {
    const from = owners(order);
    [...at("chop-mix").children].forEach((cell, i) => cell.classList.toggle("on", !solo && lit >= 0 && from[i] === lit));
    [...at("chop-pads").children].forEach((pad, i) => pad.classList.toggle("on", !solo && picked < 0 && lit >= 0 && sliceOf(order[lit]) === i));
  }
  function controls() {
    at("chop-next").disabled = !own();
    at("chop-send").disabled = busy;
    at("chop-send").querySelector("b").textContent = busy ? "Sending…" : name() ? "Send" : "Send without a name";
    at("open-chop").hidden = !news;
  }

  // ---- Sound

  // Everything of the beat goes through one gain, so that it can be silent while a slice is heard by itself
  function output() {
    if (!mixer) {
      mixer = getContext().createGain();
      mixer.connect(getContext().destination);
    }
    return mixer;
  }
  function sound(box, when, out) {
    const context = getContext(), [hits, boxes] = lengthOf(box), each = long() * boxes / hits;
    const made = effectOf(box) && hitOf(box) && shaped.get(box);
    const sources = Array.from({ length: hits }, (_, n) => {
      const source = context.createBufferSource(), gain = context.createGain(), start = when + n * each;
      source.buffer = effectOf(box) ? made : buffer;
      source.loop = !effectOf(box);     // a long sound from the last slice goes on with the first
      source.connect(gain).connect(out);
      gain.gain.setValueAtTime(0, start);
      gain.gain.linearRampToValueAtTime(1, start + 0.001);
      gain.gain.setValueAtTime(1, start + each - 0.004);
      gain.gain.linearRampToValueAtTime(0, start + each);
      source.start(start, effectOf(box) ? 0 : sliceOf(box) * long(), each);
      return source;
    });
    return { last: sources[hits - 1], stop: () => sources.forEach((source) => source.stop()) };
  }

  // The boxes are planned a moment ahead, so a change is heard when the loop comes to that box again
  function play() {
    const context = getContext();
    let step = 0, time = context.currentTime + 0.06;
    context.resume();
    const fill = () => {
      while (time < context.currentTime + 0.15) {
        const boxes = lengthOf(order[step])[1];
        due.push({ step, time, sound: sound(order[step], time, output()) });
        time += boxes * long();
        step = (step + boxes) % SLICES;
      }
      while (due.length > 1 && due[1].time < context.currentTime - 0.1) due.shift();
      const now = due.filter((entry) => entry.time <= context.currentTime).pop();
      if (now && now.step !== lit) { lit = now.step; light(); }
    };
    timer = setInterval(fill, 25);
    fill();
    icon("chop-listen", "stop", "Stop my beat");
  }
  function stop() {
    clearInterval(timer);
    timer = null;
    for (const entry of due) entry.sound.stop();
    due = [];
    lit = -1;
    icon("chop-listen", "play", "Play my beat");
    light();
  }

  // One sound by itself, or the whole loop for -1. A beat that plays goes on in time but silent, so nothing covers it
  function hear(box) {
    const context = getContext();
    context.resume();
    hush();
    look = box;
    const start = context.currentTime + 0.005, length = box < 0 ? buffer.duration : lengthOf(box)[1] * long();
    let voice;
    if (box < 0) {
      const source = context.createBufferSource();
      source.buffer = buffer;
      source.connect(context.destination);
      source.start(start);
      voice = { last: source, stop: () => source.stop() };
    } else voice = sound(box, start, context.destination);
    output().gain.cancelScheduledValues(0);
    mixer.gain.setValueAtTime(0, start);
    mixer.gain.setValueAtTime(1, start + length);
    const mine = solo = { voice, start, long: length };
    voice.last.onended = () => { if (solo === mine) { solo = null; paint(); label(); light(); } };
    light();
    label();
    (function follow() {
      if (solo !== mine) return;
      paint();
      requestAnimationFrame(follow);
    })();
  }
  function hush() {
    if (!solo) return;
    solo.voice.last.onended = null;
    solo.voice.stop();
    solo = null;
    mixer.gain.cancelScheduledValues(0);
    mixer.gain.setValueAtTime(1, getContext().currentTime);
    paint();
    label();
    light();
  }
  function quiet() {
    closeLengths();
    stop();
    hush();
  }

  // ---- Coming and going

  const remember = () => past.push([...order]);
  function fresh() {
    [order, past, picked, look, hint, drawn] = [[...plain], [], -1, -1, false, ""];
    draw();
  }

  async function begin() {
    if (busy || !news) return;
    getContext().resume();              // iPhones want this in the tap itself
    at("chop-ask").hidden = true;
    asked = news.key;
    say("");
    if (loop?.key !== news.key) {
      const wanted = news;
      busy = true;
      say("Getting the loop…");
      try {
        const answer = await fetch(`api/loop/${wanted.id}`);
        if (!answer.ok) throw new Error(String(answer.status));
        buffer = await getContext().decodeAudioData(await answer.arrayBuffer());
      } catch {
        say("The loop didn't get through. Try again.", "bad");
        return;
      } finally { busy = false; }
      loop = wanted;
      data = buffer.getChannelData(0);
      most = 0.01;
      for (let i = 0; i < data.length; i += 4) most = Math.max(most, Math.abs(data[i]));
      pictures = new Map();
      shaped = new Map();
      [...at("chop-pads").children].forEach((pad, i) => { pad.lastElementChild.innerHTML = picture(i); });
      fresh();
      say("");
      if (!isFree()) return;            // they went on to something else meanwhile
    }
    show("chop");
    draw();
    at("chop-title").focus({ preventScroll: true });
    if (!timer) play();
  }

  async function send() {
    if (busy) return;
    busy = true;
    say("");
    controls();
    try { localStorage.setItem("chop-name", name()); } catch { /* a private window */ }
    try {
      const answer = await fetch(`api/chop?${new URLSearchParams({ loop: loop.id, order: order.join(","), from: name() })}`,
                                 { method: "POST", body: "chop", signal: AbortSignal.timeout?.(30000) });
      const said = await answer.json();
      if (!answer.ok) throw Object.assign(new Error(said.error), { said: true });
      fresh();
      sent(said);
    } catch (error) {
      buzz(300);
      say(error.said ? error.message : "Didn't get through. Are you on the show's Wi-Fi? Tap Send again.", "bad");
    }
    busy = false;
    controls();
  }

  // ---- Pads: a tap plays the slice and picks it. It sounds at the touch, not at the release

  function pick(slice, box = slice) {
    picked = slice;
    hint = false;
    hear(box);
    draw();
  }
  at("chop-pads").innerHTML = plain.map((n) => `<button type="button" class="c${n >> 2}" aria-label="Slice ${n + 1}"><span>${n + 1}</span><b></b></button>`).join("");
  at("chop-pads").addEventListener("pointerdown", (event) => {
    const slice = indexIn("chop-pads", event);
    if (slice >= 0 && !event.button) pick(slice);
  });
  at("chop-pads").addEventListener("click", (event) => {
    const slice = indexIn("chop-pads", event);
    getContext().resume();              // some phones allow sound only now
    if (slice >= 0 && !event.detail) pick(slice);              // from a keyboard
  });

  // ---- Boxes: a tap puts the picked slice there. Held, a box opens its lengths and effects: the finger slides onto one
  // and lets go, or lets go first and taps them

  let held = false, holding = null, down = null;
  at("chop-mix").innerHTML = plain.map(() => `<button type="button"></button>`).join("");
  at("chop-mix").addEventListener("click", (event) => {
    const cell = indexIn("chop-mix", event);
    if (cell < 0) return;
    if (held && event.detail) { held = false; return; }
    const mine = owners(order)[cell];
    if (picked < 0) return pick(sliceOf(order[mine]), order[mine]);              // nothing to place yet
    if (mine === cell && sliceOf(order[cell]) === picked) return hear(order[cell]);
    remember();
    if (mine !== cell) { order[mine] = makeBox(sliceOf(order[mine]), 0, effectOf(order[mine])); order[cell] = picked; }           // the long sound before it makes room
    else order[cell] += picked - sliceOf(order[cell]);                           // the box keeps its length and effect
    hint = order.every((box) => box < SLICES);
    buzz(20);
    draw();
  });
  function openLengths(cell) {
    if (open >= 0) return;
    open = owners(order)[cell];
    fillMenu();
    const menu = at("chop-lengths"), mix = at("chop-mix");
    at("chop-shade").hidden = menu.hidden = false;
    menu.style.top = `${mix.offsetTop + mix.offsetHeight + 8}px`;
    draw();
  }
  function fillMenu() {
    const now = order[open], slice = sliceOf(now), effect = effectOf(now);
    const option = (box, kind, on, name, content, off) => `<button type="button" role="menuitemcheckbox" aria-checked="${on}" aria-label="${name}" data-${kind} data-box="${box}"${off ? " disabled" : ""}>${content}</button>`;
    at("chop-lengths").innerHTML = MENU.map((place) => {
      const plainBox = makeBox(slice, place, 0), [first, second] = lengthName(place, loop?.note), boxes = LENGTHS[place][1];
      return option(makeBox(slice, place, effect), `length="${place}"`, place === placeOf(now), lengthWords(plainBox),
                    `${picture(plainBox, 0, 80 * boxes)}<b>${first}</b><small>${second}</small>`, boxes > 1 && open === SLICES - 1);
    }).join("") + `<div>${EFFECTS.slice(1).map(([name], i) => option(makeBox(slice, placeOf(now), effect === i + 1 ? 0 : i + 1), `effect="${i + 1}"`,
                    effect === i + 1, name, `${iconOf(i + 1)}<small>${name}</small>`)).join("")}</div>`;
  }
  function closeLengths() {
    if (open < 0) return;
    open = -1;
    at("chop-shade").hidden = at("chop-lengths").hidden = true;
    draw();
  }
  // A tap leaves the menu open, to hear the next one or to add an effect to a length. A finger that slid there is done
  function choose(button, done) {
    if (!button || button.disabled) return;
    const cell = open, box = Number(button.dataset.box), same = [...options()].indexOf(button);
    if (box !== order[cell]) { remember(); order[cell] = box; }
    hint = false;
    hush();
    look = box;
    buzz(20);
    if (done) {
      closeLengths();
      at("chop-mix").children[cell].focus({ preventScroll: true });
    } else {
      fillMenu();
      options()[same].focus({ preventScroll: true });
      draw();
    }
    if (!timer) hear(box);              // a beat that plays lets it be heard in its place
  }
  const options = () => at("chop-lengths").querySelectorAll("button");
  const under = (event) => document.elementFromPoint(event.clientX, event.clientY)?.closest("#chop-lengths button");
  at("chop-mix").addEventListener("pointerdown", (event) => {
    const cell = indexIn("chop-mix", event);
    if (cell < 0 || event.button) return;
    held = false;
    down = event;
    clearTimeout(holding);
    holding = setTimeout(() => { held = true; buzz(30); openLengths(cell); }, HOLD);
  });
  addEventListener("pointermove", (event) => {
    if (!down) return;
    if (!held) {
      if (Math.hypot(event.clientX - down.clientX, event.clientY - down.clientY) > 14) clearTimeout(holding);
      return;
    }
    const over = under(event);
    for (const button of options()) button.classList.toggle("over", button === over);
  });
  addEventListener("pointerup", (event) => {
    clearTimeout(holding);
    if (down && held && open >= 0) choose(under(event), true);
    down = null;
  });
  addEventListener("pointercancel", () => { clearTimeout(holding); down = null; });
  at("chop-mix").addEventListener("contextmenu", (event) => {                    // the right button, or the menu key
    event.preventDefault();
    const cell = indexIn("chop-mix", event);
    if (cell < 0 || down) return;
    openLengths(cell);
    at("chop-lengths").querySelector("[aria-checked=true]").focus();
  });
  at("chop-lengths").addEventListener("click", (event) => choose(event.target.closest("button"), false));
  at("chop-shade").addEventListener("click", closeLengths);
  addEventListener("keydown", (event) => { if (event.key === "Escape") closeLengths(); });

  // ---- The other buttons

  at("chop-look").addEventListener("click", () => solo ? hush() : hear(look));
  at("chop-whole").addEventListener("click", () => { hush(); picked = look = -1; draw(); });
  at("chop-listen").addEventListener("click", () => { hush(); if (timer) stop(); else play(); });
  at("chop-shuffle").addEventListener("click", () => {
    remember();
    order = mixUp(order);
    hush();
    draw();
    if (!timer) play();
  });
  at("chop-undo").addEventListener("click", () => { order = past.pop() ?? order; draw(); });
  at("chop-next").addEventListener("click", () => {
    quiet();
    show("chop-who");
    at("chop-who-title").focus({ preventScroll: true });
  });
  at("chop-back").addEventListener("click", () => { say(""); show("chop"); draw(); });
  at("chop-leave").addEventListener("click", () => { quiet(); say(""); show("start"); });
  try { at("chop-by").value = localStorage.getItem("chop-name") ?? ""; } catch { /* as above */ }
  at("chop-by").addEventListener("input", controls);
  at("chop-form").addEventListener("submit", (event) => { event.preventDefault(); send(); });
  at("open-chop").addEventListener("click", begin);
  at("chop-in").addEventListener("click", begin);
  at("chop-no").addEventListener("click", () => { asked = news?.key ?? asked; at("chop-ask").hidden = true; });
  document.addEventListener("visibilitychange", () => { if (document.hidden) quiet(); });
  addEventListener("resize", () => { closeLengths(); paint(); });
  controls();

  return {
    isPlaying: () => timer !== null || solo !== null,
    follow(state) {
      news = state.chop ? { ...state.chop, key: `${state.run}-${state.chop.id}` } : null;
      // Once for each loop. "Chop the beat" on the first page stays while the loop is there
      if (!news) at("chop-ask").hidden = true;
      else if (asked !== news.key && loop?.key !== news.key && !busy && !here("chop-ask") && isFree()) {
        asked = news.key;
        at("chop-ask").hidden = false;
        at("chop-ask-title").focus({ preventScroll: true });
        if (navigator.userActivation?.hasBeenActive) buzz(80, 60, 80);
      }
      controls();
    },
  };
}
