// SPDX-License-Identifier: Apache-2.0
// The page of the guests, one thing at a time: get a sound, tap tags and send, done
import { phoneCalls } from "./calls.js";
import { phoneChop } from "./chop.js";
import { drawCloud, watch } from "./cloud.js";
import * as kept from "./kept.js";
import { glow, listenLive } from "./live.js";
import { makeWav, prepare } from "./sound.js";

const RATE = 48000;
const IDEAS = ["voice", "shout", "clap", "drum", "bass", "noise"];     // to tap while the room has few tags of its own
const at = (id) => document.getElementById(id);
let state = { open: false, tags: [], waiting: 0, limits: { seconds: 30, tags: 5, tag: 20, name: 40 } };
let sentSound = null, keptId = null;                      // of the recording that is on the form, among those that this phone keeps
let sound = null, chosen = [], playing = null, context = null, busy = false, picks = 0, recording = null;
const HINT = at("hint").textContent;

const getContext = () => (context ??= new AudioContext({ sampleRate: RATE }));
// Felt where nothing can be heard. iPhones can't do it from a web page
const buzz = (...pattern) => navigator.vibrate?.(pattern);

function say(text, kind = "") {
  at("message").textContent = text;
  at("message").className = `message ${kind}`;
  at("message").hidden = !text;
}

function show(step) {
  for (const id of ["start", "trust", "kept", "chop", "chop-who", "form", "sent"]) at(id).hidden = id !== step;
  at("send").hidden = step !== "form";
  scrollTo(0, 0);
}

function refresh() {
  at("send").disabled = !sound || !state.open || busy;
  at("send").classList.toggle("busy", busy);
  at("send").firstElementChild.textContent = busy ? "Sending…" : state.open ? "Send" : "Closed right now";
  // The room's tags first, then this phone's own, then ideas
  const tags = [...state.tags], add = (tag) => tags.some((entry) => entry.tag === tag) || tags.push({ tag, count: 0 });
  chosen.forEach(add);
  for (const idea of IDEAS) if (tags.length < 8) add(idea);
  drawCloud(at("cloud"), tags, { onTag: toggle, chosen });
}

function toggle(tag) {
  say("");
  if (chosen.includes(tag)) chosen = chosen.filter((other) => other !== tag);
  else if (chosen.length < state.limits.tags) { chosen.push(tag); buzz(20); }
  else say(`That's ${state.limits.tags} tags. Tap one to take it off.`);
  refresh();
}

function addTyped() {
  for (const part of at("tag").value.split(",")) {
    const tag = part.toLowerCase().replace(/[^\p{L}\p{N}-]+/gu, " ").trim().slice(0, state.limits.tag).trim();
    if (tag && !chosen.includes(tag)) toggle(tag);
  }
  at("tag").value = "";
}

function stop() {
  if (playing) { playing.onended = null; playing.stop(); }
  playing = null;
  if (sound) drawWave();
}

// The part that has played is bright, so the sound can be followed without hearing it
function drawWave(played = 1) {
  const canvas = at("wave"), pen = canvas.getContext("2d"), data = sound.channels[0], middle = canvas.height / 2;
  pen.clearRect(0, 0, canvas.width, canvas.height);
  pen.fillStyle = "#ffb84d";
  for (let x = 0; x < canvas.width; x += 12) {
    const from = Math.floor(x / canvas.width * data.length), to = Math.max(from + 1, Math.floor((x + 12) / canvas.width * data.length));
    let peak = 0;
    for (let i = from; i < to && i < data.length; i += 1) peak = Math.max(peak, Math.abs(data[i]));
    const height = Math.max(3, peak * middle);
    pen.globalAlpha = x / canvas.width <= played ? 1 : 0.3;
    pen.fillRect(x, middle - height, 8, height * 2);
  }
  at("length").textContent = `${playing ? "■ Stop" : "▶ Listen"} · ${sound.seconds.toFixed(1)} s${sound.cut ? " · cut to fit" : sound.trimmed >= 0.1 ? " · trimmed" : ""}${sound.gain > 1.1 ? " · louder" : ""}`;
  at("play").setAttribute("aria-label", playing ? "Stop" : "Listen");
}

// What this phone has sent, by number, so that it knows its own sounds when they play. It stays here: the server tells
// everyone only the number and the tags of a sound that plays
let mine = { run: "", names: {} }, wake = null, awake = 0;
try { mine = JSON.parse(localStorage.getItem("mine")) ?? mine; } catch { /* a private window: this page only */ }

function remember({ run, id, name }) {
  if (mine.run !== run) mine = { run, names: {} };
  mine.names[id] = name;
  try { localStorage.setItem("mine", JSON.stringify(mine)); } catch { /* as above */ }
  follow();
}

function follow() {
  awake = Date.now() + 20 * 60000;
  stayAwake();
}

// The screen stays on for 20 minutes after the last sound was sent or played. Phones allow it only over HTTPS
async function stayAwake() {
  if (wake || document.hidden || Date.now() > awake) return;
  try {
    wake = await navigator.wakeLock?.request("screen") ?? null;
    wake?.addEventListener("release", () => { wake = null; });
  } catch { wake = null; }
}
document.addEventListener("visibilitychange", stayAwake);
setInterval(() => { if (Date.now() > awake) wake?.release(); }, 30000);

function onPlay({ run, ids }) {
  const id = run === mine.run && ids.findLast((id) => id in mine.names);
  if (!id) return;
  at("you-name").textContent = mine.names[id];
  if (!recording && !at("you").classList.contains("playing")) buzz(200);     // a microphone would hear it
  glow(at("you"));
  awake = Date.now() + 20 * 60000;
  stayAwake();
}

// Where the newest of this phone's sounds is that made it to a pad
function showMine() {
  const id = state.run === mine.run && Object.keys(mine.names).reverse().find((id) => id in state.pads);
  const text = !id ? "" : state.pads[id] ? `“${mine.names[id]}” is in the show` : `“${mine.names[id]}” is on a pad. Listen for it!`;
  if (at("mine").textContent !== text) at("mine").textContent = text;
  at("mine").hidden = !text;
}

function startOver() {
  picks += 1;
  stop();
  sound = keptId = null;
  chosen = [];
  at("name").value = at("tag").value = "";
  say("");
  show("start");
  refresh();
}

// Browsers give the microphone only to a page that came over HTTPS. The server has that at the same port
function record() {
  if (recording) return recording.stop();
  say("");
  if (canRecord()) listen();
}

// Whether there is a microphone. If only the secure page is missing, it goes there
function canRecord(before = () => {}) {
  if (navigator.mediaDevices?.getUserMedia && window.MediaRecorder) return true;
  before();
  if (location.protocol === "https:" || !state.secure) say("This phone can't record here. Pick a sound file instead.", "bad");
  else if (state.secure_name) goSecure();
  else {
    show("trust");
    at("trust-title").focus({ preventScroll: true });
  }
  return false;
}

function goSecure() {
  location.href = `https://${state.secure_name || location.hostname}:${location.port || 80}/`;
}

async function listen() {
  getContext().resume();                // iPhones want this in the tap itself
  let stream;
  try {
    // As it sounds, without what makes calls clearer
    stream = await navigator.mediaDevices.getUserMedia({ audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false } });
  } catch (error) {
    return say(error.name === "NotAllowedError" ? "Allow the microphone for this page, then tap Record again." : "The microphone doesn't answer. Try again.", "bad");
  }
  const end = () => {
    recording = null;
    for (const track of stream.getTracks()) track.stop();
    document.body.classList.remove("recording");
    at("record").firstElementChild.textContent = "Record";
    at("hint").textContent = HINT;
  };
  if (recording) return stream.getTracks().forEach((track) => track.stop());        // tapped twice
  const recorder = recording = new MediaRecorder(stream), parts = [], started = performance.now();
  recorder.ondataavailable = (event) => parts.push(event.data);
  recorder.onerror = () => { recorder.onstop = null; end(); say("The recording stopped. Try again.", "bad"); };
  recorder.onstop = async () => {
    end();
    await read(new Blob(parts, { type: recorder.mimeType }), "", 0.1);
    if (!sound) return;
    const mine = sound, id = await kept.keep({ name: "", seconds: sound.seconds, time: Date.now(), wav: makeWav(sound) });
    if (sound === mine) keptId = id ?? null;
    showKept();
  };
  recorder.start();                     // no buzz here: the microphone would hear it
  document.body.classList.add("recording");
  at("record").firstElementChild.textContent = "Stop";
  let meter = null;
  try {
    meter = context.createAnalyser();
    context.createMediaStreamSource(stream).connect(meter);
  } catch { meter = null; }             // it records without the glow too
  const wave = meter && new Float32Array(meter.fftSize);
  let level = 0;
  (function follow() {
    if (recording !== recorder) return;
    const left = state.limits.seconds - (performance.now() - started) / 1000;
    if (left <= 0) return recorder.stop();
    at("hint").textContent = `${Math.ceil(left)} seconds left`;
    if (meter) {
      meter.getFloatTimeDomainData(wave);
      // Up at once and down slowly, so that it never flickers
      level = Math.max(level * 0.95, Math.min(1, Math.sqrt(wave.reduce((most, x) => Math.max(most, Math.abs(x)), 0))));
      at("record").style.setProperty("--level", level.toFixed(2));
    }
    requestAnimationFrame(follow);
  })();
}

// "My sounds": what this phone has recorded
async function showKept() {
  const list = await kept.all();
  at("open-kept").hidden = !list.length;
  at("open-kept").textContent = `My sounds (${list.length})`;
  at("kept-list").replaceChildren(...list.map((entry) => {
    const row = document.createElement("li"), name = document.createElement("strong"), when = document.createElement("span");
    name.textContent = entry.name || "Recording";
    when.textContent = `${new Date(entry.time).toLocaleTimeString([], { hour: "numeric", minute: "2-digit" })} · ${entry.seconds.toFixed(1)} s`;
    row.append(name, when);
    const button = (text, act) => {
      const made = document.createElement("button");
      made.type = "button";
      made.textContent = text;
      made.setAttribute("aria-label", `${text}: ${name.textContent}, ${when.textContent}`);
      made.addEventListener("click", () => act(made));
      row.append(made);
    };
    button("Use", async () => {
      await read(new Blob([entry.wav]), entry.name);
      if (sound) keptId = entry.id;
    });
    button("Save", () => kept.save(entry));
    button("Delete", async (made) => {
      if (made.textContent === "Delete") {            // no way back, so it asks once
        made.textContent = "Sure?";
        setTimeout(() => { made.textContent = "Delete"; }, 3000);
        return;
      }
      await kept.remove(entry.id);
      await showKept();
      if (at("open-kept").hidden) show("start");
    });
    return row;
  }));
  return list;
}

at("open-kept").addEventListener("click", async () => {
  say("");
  await showKept();
  show("kept");
  at("kept-title").focus({ preventScroll: true });
});
at("kept-back").addEventListener("click", () => { say(""); show("start"); });
at("save-sent").addEventListener("click", () => { if (sentSound) kept.save(sentSound); });

at("record").addEventListener("click", record);
at("go").addEventListener("click", goSecure);
at("no").addEventListener("click", () => show("start"));
at("file").addEventListener("change", () => {
  const file = at("file").files[0];
  if (file) read(file, file.name.replace(/\.[^.]*$/, "").replace(/[_]+/g, " ").slice(0, state.limits.name));
  at("file").value = "";                // the same file can be picked again
});

async function read(file, name, taps = 0) {
  const pick = (picks += 1);
  if (file.size > 200e6) return say("Too big. Try a shorter one.", "bad");
  say("Reading…");
  try {
    const audio = await getContext().decodeAudioData(await file.arrayBuffer());
    if (pick !== picks) return;
    const channels = Array.from({ length: audio.numberOfChannels }, (_, i) => audio.getChannelData(i));
    sound = prepare(channels, audio.sampleRate, state.limits.seconds, taps);
    if (!sound) return say("No sound in there. Try again.", "bad");
  } catch {
    if (pick === picks) say("Your phone can't read this one. Try another.", "bad");
    return;
  }
  say("");
  at("name").value = name;
  buzz(40);
  show("form");
  drawWave();
  refresh();
  at("cloud-title").focus({ preventScroll: true });
}

at("play").addEventListener("click", async () => {
  if (playing) return stop();
  await getContext().resume();
  const buffer = context.createBuffer(sound.channels.length, sound.channels[0].length, sound.rate);
  sound.channels.forEach((channel, i) => buffer.copyToChannel(channel, i));
  const source = playing = context.createBufferSource(), started = context.currentTime;
  source.buffer = buffer;
  source.connect(context.destination);
  source.onended = stop;
  source.start();
  (function follow() {
    if (playing !== source) return;
    drawWave((context.currentTime - started) / sound.seconds);
    requestAnimationFrame(follow);
  })();
});

at("add").addEventListener("click", addTyped);
at("tag").addEventListener("keydown", (event) => {
  if (event.key === "Enter" || event.key === ",") { event.preventDefault(); addTyped(); }
});
at("back").addEventListener("click", () => { if (!busy) startOver(); });
at("again").addEventListener("click", startOver);

// Not fetch(), which can't tell how much has gone: a full room's Wi-Fi is slow
function upload(query, body) {
  return new Promise((done, fail) => {
    const request = new XMLHttpRequest();
    request.open("POST", `api/samples?${query}`);
    request.setRequestHeader("Content-Type", "audio/wav");
    request.responseType = "json";
    request.timeout = 120000;
    request.upload.onprogress = (event) => at("send").style.setProperty("--sent", event.loaded / event.total);
    request.onload = () => request.status < 300 && request.response ? done(request.response)
      : fail(Object.assign(new Error(request.response?.error), { said: !!request.response?.error }));
    request.onerror = request.ontimeout = () => fail(new Error("no connection"));
    request.send(body);
  });
}

at("form").addEventListener("submit", async (event) => {
  event.preventDefault();
  if (!sound || busy || !state.open) return;
  addTyped();
  stop();
  busy = true;
  say("");
  at("send").style.setProperty("--sent", 0);
  refresh();
  const wav = makeWav(sound), id = keptId;
  const name = at("name").value.trim() || chosen.join(" ").slice(0, state.limits.name);
  try {
    const said = await upload(new URLSearchParams({ name, from: at("by").value, tags: chosen.join(",") }), wav);
    busy = false;
    startOver();
    remember(said);
    sentSound = id ? { name: said.name, wav } : null;       // a file that was picked is on the phone already
    at("save-sent").hidden = !sentSound;
    if (id) kept.rename(id, said.name).then(showKept);
    showSent(said);
  } catch (error) {
    buzz(300);
    say(error.said ? error.message : "Didn't get through. Are you on the show's Wi-Fi? Tap Send again.", "bad");
  }
  busy = false;
  refresh();
});

function showSent({ name }) {
  at("sent-text").textContent = `“${name}” is in the queue.`;
  show("sent");
  buzz(80, 60, 160);
  at("sent-title").focus({ preventScroll: true });
}

function doors(text) {
  at("doors").textContent = text;
  at("doors").classList.toggle("open", state.open);
  document.body.classList.toggle("closed", !state.open);
  refresh();
}
const isStep = (...steps) => steps.some((id) => !at(id).hidden);
const chop = phoneChop({
  getContext, show, say, buzz,
  isFree: () => !recording && !busy && isStep("start", "sent", "kept") && !isStep("call"),
  sent(said) {
    remember(said);
    sentSound = null;
    at("save-sent").hidden = true;
    showSent(said);
  },
});
const callNews = phoneCalls({ getContext, isBusy: () => recording || busy || playing || chop.isPlaying(), canRecord, sent: remember });
listenLive((news) => news.ids ? onPlay(news) : callNews(news.call));
watch((news) => {
  state = news;
  showMine();
  callNews(state.call);
  chop.follow(state);
  if (!awake && state.run === mine.run) follow();        // opened again
  at("name").maxLength = at("by").maxLength = state.limits.name;
  doors(!state.open ? state.chop ? "Chop the beat" : "Closed right now" : state.waiting ? `Open · ${state.waiting} waiting` : "Open");
}, () => {
  state.open = false;
  chop.follow(state);
  doors("No connection");
});
refresh();
showKept();
