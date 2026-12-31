// SPDX-License-Identifier: Apache-2.0
// Crowd chop: guests put the 16 slices of a loop from the show in their own order. Only the order goes back: the server
// cuts the new sound from the full file, so it always has the loop's length
export const SLICES = 16;
const at = (id) => document.getElementById(id);
const plain = Array.from({ length: SLICES }, (_, n) => n);

// Another order in which about half of the steps stay, so that it still sounds like the beat
export function mixUp(order, random = Math.random) {
  for (;;) {
    const mixed = order.map((slice) => random() < 0.5 ? slice : Math.floor(random() * SLICES));
    if (mixed.some((slice, i) => slice !== order[i]) && mixed.some((slice, i) => slice !== i)) return mixed;
  }
}

// A small picture of each slice, of eight bars. The numbers are ours: nothing of a guest gets into the markup
function drawSlices(data) {
  let most = 0.01;
  const bars = Array.from({ length: SLICES * 8 }, (_, n) => {
    let peak = 0;
    const from = Math.floor(n * data.length / SLICES / 8), to = Math.floor((n + 1) * data.length / SLICES / 8);
    for (let i = from; i < to; i += 4) peak = Math.max(peak, Math.abs(data[i]));
    most = Math.max(most, peak);
    return peak;
  });
  return plain.map((slice) => `<svg viewBox="0 0 80 100" preserveAspectRatio="none" aria-hidden="true">${bars.slice(slice * 8, slice * 8 + 8).map((peak, i) => {
    const height = Math.max(4, peak / most * 100);
    return `<rect x="${i * 10 + 1.5}" y="${(50 - height / 2).toFixed(1)}" width="7" height="${height.toFixed(1)}"/>`;
  }).join("")}</svg>`);
}

// getContext gives the page's AudioContext, isFree tells whether an invitation may come up now, show changes the step of the
// page, say shows a message, and sent gets the server's answer. The result follows the server's news, and tells whether it plays
export function phoneChop({ getContext, isFree, show, say, sent, buzz }) {
  let news = null, open = false, asked = "", loop = null, pictures = [], buffer = null, busy = false;
  let order = [...plain], next = 0, past = [];
  let voice = null, timer = null, due = [], lit = -1;

  const own = () => order.some((slice, i) => slice !== i);
  const name = () => at("chop-by").value.trim();
  const here = (id) => !at(id).hidden;

  function draw() {
    [...at("chop-mix").children].forEach((cell, i) => {
      cell.className = `c${order[i] >> 2}${i === next ? " next" : ""}`;
      cell.innerHTML = pictures[order[i]] ?? "";
      cell.setAttribute("aria-label", `Step ${i + 1}: slice ${order[i] + 1}${i === next ? ", next to fill" : ""}`);
    });
    [...at("chop-pads").children].forEach((pad, i) => { pad.lastElementChild.innerHTML = pictures[i] ?? ""; });
    light();
    at("chop-undo").disabled = !past.length;
    controls();
  }
  function light() {
    [...at("chop-mix").children].forEach((cell, i) => cell.classList.toggle("on", i === lit));
    [...at("chop-pads").children].forEach((pad, i) => pad.classList.toggle("on", lit >= 0 && order[lit] === i));
  }
  function controls() {
    at("chop-next").disabled = !own();
    at("chop-next").firstElementChild.textContent = own() ? "Send my beat" : "Tap a pad first";
    at("chop-send").disabled = busy || !open;
    at("chop-send").firstElementChild.textContent = busy ? "Sending…" : !open ? "Closed right now" : name() ? "Send" : "Send without a name";
    at("open-chop").hidden = !news || !open;
  }

  function sound(slice, when) {
    const context = getContext(), source = context.createBufferSource(), gain = context.createGain(), long = buffer.duration / SLICES;
    source.buffer = buffer;
    source.connect(gain).connect(context.destination);
    gain.gain.setValueAtTime(0, when);
    gain.gain.linearRampToValueAtTime(1, when + 0.001);
    gain.gain.setValueAtTime(1, when + long - 0.004);
    gain.gain.linearRampToValueAtTime(0, when + long);
    source.start(when, slice * long, long);
    return source;
  }
  const hush = (source) => { try { source?.stop(); } catch { /* it has ended */ } };

  // The slices are planned a moment ahead, so a tap is heard when the loop comes to that step again
  function play() {
    const context = getContext(), long = buffer.duration / SLICES;
    let step = 0, time = context.currentTime + 0.06;
    context.resume();
    const fill = () => {
      while (time < context.currentTime + 0.15) {
        due.push({ step, time, source: sound(order[step], time) });
        time += long;
        step = (step + 1) % SLICES;
      }
      while (due.length > 1 && due[1].time < context.currentTime - 0.1) due.shift();
      const now = due.filter((entry) => entry.time <= context.currentTime).pop();
      if (now && now.step !== lit) { lit = now.step; light(); }
    };
    timer = setInterval(fill, 25);
    fill();
    at("chop-listen").textContent = "■ Stop";
  }
  function stop() {
    clearInterval(timer);
    timer = null;
    for (const entry of due) hush(entry.source);
    due = [];
    lit = -1;
    at("chop-listen").textContent = "▶ Listen";
    light();
  }

  const remember = () => past.push([[...order], next]);
  function fresh() {
    [order, next, past] = [[...plain], 0, []];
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
      pictures = drawSlices(buffer.getChannelData(0));
      fresh();
      say("");
      if (!isFree()) return;            // they went on to something else meanwhile
    }
    show("chop");
    at("chop-title").focus({ preventScroll: true });
    if (!timer) play();
  }

  async function send() {
    if (busy || !open) return;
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

  at("chop-mix").innerHTML = plain.map(() => `<button type="button"></button>`).join("");
  at("chop-pads").innerHTML = plain.map((n) => `<button type="button" class="c${n >> 2}" aria-label="Slice ${n + 1}"><span>${n + 1}</span><b></b></button>`).join("");
  try { at("chop-by").value = localStorage.getItem("chop-name") ?? ""; } catch { /* as above */ }

  at("chop-pads").addEventListener("click", (event) => {
    const slice = [...at("chop-pads").children].indexOf(event.target.closest("button"));
    if (slice < 0) return;
    remember();
    order[next] = slice;
    next = (next + 1) % SLICES;
    buzz(20);
    if (!timer) {                       // while the loop runs, the slice is heard in its place
      getContext().resume();
      hush(voice);
      voice = sound(slice, getContext().currentTime + 0.005);
    }
    draw();
  });
  at("chop-mix").addEventListener("click", (event) => {
    const cell = [...at("chop-mix").children].indexOf(event.target.closest("button"));
    if (cell >= 0) { next = cell; draw(); }
  });
  at("chop-listen").addEventListener("click", () => timer ? stop() : play());
  at("chop-shuffle").addEventListener("click", () => {
    remember();
    order = mixUp(order);
    next = 0;
    draw();
    if (!timer) play();
  });
  at("chop-undo").addEventListener("click", () => {
    if (past.length) [order, next] = past.pop();
    draw();
  });
  at("chop-next").addEventListener("click", () => {
    stop();
    show("chop-who");
    at("chop-who-title").focus({ preventScroll: true });
  });
  at("chop-back").addEventListener("click", () => { say(""); show("chop"); });
  at("chop-leave").addEventListener("click", () => { stop(); say(""); show("start"); });
  at("chop-by").addEventListener("input", controls);
  at("chop-form").addEventListener("submit", (event) => { event.preventDefault(); send(); });
  at("open-chop").addEventListener("click", begin);
  at("chop-in").addEventListener("click", begin);
  at("chop-no").addEventListener("click", () => { asked = news?.key ?? asked; at("chop-ask").hidden = true; });
  document.addEventListener("visibilitychange", () => { if (document.hidden && timer) stop(); });
  controls();

  return {
    isPlaying: () => timer !== null,
    follow(state) {
      open = state.open;
      news = state.chop ? { ...state.chop, key: `${state.run}-${state.chop.id}` } : null;
      // Once for each loop. "Chop the beat" on the first page stays while the loop is there
      if (!news || !open) at("chop-ask").hidden = true;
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
