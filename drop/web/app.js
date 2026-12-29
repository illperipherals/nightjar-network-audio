// SPDX-License-Identifier: Apache-2.0
// The page of the guests: choose a sound, tag it, send it
import { drawCloud, watch } from "./cloud.js";
import { makeWav, prepare } from "./sound.js";

const RATE = 48000;
const at = (id) => document.getElementById(id);
let state = { open: false, tags: [], limits: { seconds: 30, tags: 5, tag: 20, name: 40 } };
let sound = null, chosen = [], playing = null, context = null, busy = false, picks = 0;

const getContext = () => (context ??= new AudioContext({ sampleRate: RATE }));

function say(text, kind = "") {
  at("message").textContent = text;
  at("message").className = `message ${kind}`;
  at("message").hidden = !text;
}

function refresh() {
  at("send").disabled = !sound || !state.open || busy;
  at("send").textContent = busy ? "Sending…" : state.open ? "Send" : "Uploads are closed";
  drawCloud(at("cloud"), state.tags, { onTag: toggle, chosen, empty: "No tags yet. Add the first one." });
  at("chosen").replaceChildren(...chosen.map((tag) => {
    const item = document.createElement("li"), button = document.createElement("button");
    button.type = "button";
    button.textContent = `${tag} ×`;
    button.setAttribute("aria-label", `Remove the tag ${tag}`);
    button.addEventListener("click", () => toggle(tag));
    item.append(button);
    return item;
  }));
}

function toggle(tag) {
  if (chosen.includes(tag)) chosen = chosen.filter((other) => other !== tag);
  else if (chosen.length < state.limits.tags) chosen.push(tag);
  else say(`Up to ${state.limits.tags} tags. Remove one first.`);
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
  at("play").textContent = "Listen";
}

function drawWave() {
  const canvas = at("wave"), pen = canvas.getContext("2d"), data = sound.channels[0], middle = canvas.height / 2;
  pen.clearRect(0, 0, canvas.width, canvas.height);
  pen.fillStyle = "#ffb84d";
  for (let x = 0; x < canvas.width; x += 4) {
    const from = Math.floor(x / canvas.width * data.length), to = Math.max(from + 1, Math.floor((x + 4) / canvas.width * data.length));
    let peak = 0;
    for (let i = from; i < to && i < data.length; i += 1) peak = Math.max(peak, Math.abs(data[i]));
    const height = Math.max(1, peak * middle);
    pen.fillRect(x, middle - height, 3, height * 2);
  }
}

function forget() {
  stop();
  sound = null;
  at("file").value = "";
  at("wave").hidden = at("heard").hidden = true;
  at("pick").firstElementChild.textContent = "Choose a sound";
}

at("file").addEventListener("change", async () => {
  const file = at("file").files[0], pick = (picks += 1);
  if (!file) return;
  forget();
  refresh();
  if (file.size > 200e6) return say("This file is too big. Pick a shorter one.", "bad");
  say("Reading…");
  try {
    const audio = await getContext().decodeAudioData(await file.arrayBuffer());
    if (pick !== picks) return;
    const channels = Array.from({ length: audio.numberOfChannels }, (_, i) => audio.getChannelData(i));
    sound = prepare(channels, audio.sampleRate, state.limits.seconds);
    if (!sound) return say("This sound is silent. Pick another one.", "bad");
  } catch {
    if (pick === picks) say("Your browser can't read this file. Try an MP3, M4A or WAV.", "bad");
    return;
  }
  say("");
  at("wave").hidden = at("heard").hidden = false;
  at("pick").firstElementChild.textContent = "Choose another";
  at("length").textContent = `${sound.seconds.toFixed(1)} seconds${sound.cut ? ", cut to the limit" : ""}`;
  if (!at("name").value) at("name").value = file.name.replace(/\.[^.]*$/, "").replace(/[_]+/g, " ").slice(0, state.limits.name);
  drawWave();
  refresh();
});

at("play").addEventListener("click", async () => {
  if (playing) return stop();
  await getContext().resume();
  const buffer = context.createBuffer(sound.channels.length, sound.channels[0].length, sound.rate);
  sound.channels.forEach((channel, i) => buffer.copyToChannel(channel, i));
  playing = context.createBufferSource();
  playing.buffer = buffer;
  playing.connect(context.destination);
  playing.onended = stop;
  playing.start();
  at("play").textContent = "Stop";
});

at("add").addEventListener("click", addTyped);
at("tag").addEventListener("keydown", (event) => {
  if (event.key === "Enter" || event.key === ",") { event.preventDefault(); addTyped(); }
});

at("form").addEventListener("submit", async (event) => {
  event.preventDefault();
  if (!sound || busy || !state.open) return;
  addTyped();
  stop();
  busy = true;
  say("");
  refresh();
  const query = new URLSearchParams({ name: at("name").value, from: at("by").value, tags: chosen.join(",") });
  try {
    const answer = await fetch(`api/samples?${query}`, { method: "POST", headers: { "Content-Type": "audio/wav" }, body: makeWav(sound) });
    const said = await answer.json();
    if (!answer.ok) throw Object.assign(new Error(said.error), { said: true });
    forget();
    at("name").value = "";
    chosen = [];
    say(`“${said.name}” is in the queue. Listen out for it!`, "good");
  } catch (error) {
    say(error.said ? error.message : "It didn't get through. Check that you're on the show's Wi-Fi and try again.", "bad");
  }
  busy = false;
  refresh();
});

watch((news) => {
  state = news;
  at("name").maxLength = at("by").maxLength = state.limits.name;
  at("doors").textContent = state.open ? (state.waiting === 1 ? "Open. 1 sound is waiting." : `Open. ${state.waiting} sounds are waiting.`)
    : "Uploads are closed right now.";
  at("doors").classList.toggle("open", state.open);
  refresh();
}, () => {
  state.open = false;
  at("doors").textContent = "No connection to the Maschine+.";
  at("doors").classList.remove("open");
  refresh();
});
refresh();
