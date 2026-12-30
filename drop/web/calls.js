// SPDX-License-Identifier: Apache-2.0
// Crowd calls: the performer asks for something, everyone does it at once, and the phones that joined record it
import { makeWav } from "./sound.js";

const at = (id) => document.getElementById(id);
const wait = (time) => new Promise((done) => setTimeout(done, time));

// Follows the server's news about the call that is on. draw(call, left) runs many times a second with the seconds that are
// left, below 0 from the moment on, and draw(null) when it is over
export function countdown(draw) {
  let call = null, start = 0, timer = null;
  const tick = () => draw(call, (start - performance.now()) / 1000);
  return (news) => {
    if (!news) {
      if (call) { clearInterval(timer); call = null; draw(null); }
      return;
    }
    // The news that travelled fastest is the one that is right
    const moment = performance.now() + news.in, same = call?.id === news.id;
    start = same ? Math.min(start, moment) : moment;
    call = news;
    if (!same) { clearInterval(timer); timer = setInterval(tick, 50); }
    tick();
  };
}

export const people = (count) => count === 1 ? "1 phone is in" : `${count} phones are in`;

// The call on a phone. getContext gives the page's AudioContext, isBusy tells whether the guest is recording or sending
// something, canRecord sends them to the secure page if that is what is missing, and sent gets the number of the sound
export function phoneCalls({ getContext, isBusy, canRecord, sent }) {
  let id = 0, step = "", stream = null;      // step: "" (closed), "ask", "wait" (for the microphone), "in", "end"

  function close() {
    step = "";
    at("call").hidden = true;
    document.body.classList.remove("now");
    release();
  }
  function release() {
    for (const track of stream?.getTracks() ?? []) track.stop();
    stream = null;
  }
  function end(text) {
    step = "end";
    release();
    document.body.classList.remove("now");
    at("call-count").textContent = "";
    at("call-note").textContent = text;
    at("call-in").hidden = at("call-no").hidden = true;
    const mine = id;
    setTimeout(() => { if (step === "end" && id === mine) close(); }, 4500);
  }

  const news = countdown((call, left) => {
    if (!call) {
      if (step === "ask" || step === "wait" || step === "in" && !document.body.classList.contains("now")) close();     // called off
      return;
    }
    if (call.id !== id) {
      if (left < 0.5 || isBusy()) return;
      if (step) close();
      id = call.id;
      step = "ask";
      at("call-text").textContent = call.text;
      at("call-in").hidden = at("call-no").hidden = false;
      at("call").hidden = false;
      at("call-text").focus({ preventScroll: true });
      if (navigator.userActivation?.hasBeenActive) navigator.vibrate?.([80, 60, 80]);
    }
    if (!step || step === "end") return;
    const now = left <= 0 && left > -call.seconds;
    document.body.classList.toggle("now", now);
    at("call-count").textContent = left > 0 ? Math.ceil(left) : now ? "NOW!" : "";
    if (left < 1) at("call-in").hidden = at("call-no").hidden = true;       // too late to join
    if (left <= -call.seconds && step !== "in") return close();
    at("call-note").textContent = now ? "" : left <= 0 ? "Sending…" : step === "in" ? `You’re in. Hold your phone up! ${people(call.joined)}`
      : step === "wait" ? "Allow the microphone" : call.joined ? people(call.joined) : "Your phone records it for the show";
  });

  async function join() {
    if (step !== "ask" || !canRecord(close)) return;
    step = "wait";
    at("call-in").hidden = true;
    const mine = id, context = getContext();
    context.resume();                   // iPhones want this in the tap itself
    try {
      stream = await navigator.mediaDevices.getUserMedia({ audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false } });
    } catch {
      return mine === id && step === "wait" ? end("No microphone. Join in out loud!") : undefined;
    }
    if (mine !== id || step !== "wait") return release();
    try {
      const answer = await fetch("api/call/join", { method: "POST", body: "in" }), said = await answer.json();
      if (!answer.ok) throw new Error(said.error);
      if (mine !== id || step !== "wait") return release();
      step = "in";
      at("call-no").hidden = false;
      await record(said, performance.now() + said.in, mine);
    } catch (error) {
      if (mine === id && step) end(error instanceof TypeError ? "Didn’t get through. Join in out loud!" : error.message);
    }
  }

  // A little before the moment and after it: phones don't start at the same instant. The receiver lines the takes up
  async function record({ token, seconds }, moment, mine) {
    const recorder = new MediaRecorder(stream), parts = [];
    recorder.ondataavailable = (event) => parts.push(event.data);
    const over = new Promise((done) => { recorder.onstop = done; });
    await wait(moment - performance.now() - 300);
    if (mine !== id || step !== "in") return;
    recorder.start();
    await wait(moment - performance.now() + seconds * 1000 + 300);
    recorder.stop();
    await over;
    release();
    const audio = await getContext().decodeAudioData(await new Blob(parts, { type: recorder.mimeType }).arrayBuffer());
    const list = Array.from({ length: audio.numberOfChannels }, (_, i) => audio.getChannelData(i));
    const mono = list[0].map((x, i) => list.reduce((sum, channel) => sum + channel[i], 0) / list.length);
    const body = makeWav({ channels: [mono], rate: audio.sampleRate });
    for (let go = 1; ; go += 1) {
      await wait(1500 * Math.random());             // not the whole room at once
      try {
        const answer = await fetch(`api/call/take?token=${token}`, { method: "POST", body, headers: { "Content-Type": "audio/wav" } });
        const said = await answer.json();
        if (!answer.ok) throw new Error(said.error);
        sent(said);
        if (mine === id) end("Got it! Your phone lights up when the crowd plays.");
        return;
      } catch (error) {
        if (go === 3 || !(error instanceof TypeError)) throw error;
      }
    }
  }

  at("call-in").addEventListener("click", join);
  at("call-no").addEventListener("click", close);
  return news;
}
