// SPDX-License-Identifier: Apache-2.0
// Hears from the server at once when a sound plays, for the phone that sent it and for the big screen
export const GLOW = 1600;               // it stays lit this long: one calm glow, never a strobe, however fast the pad is hit

// Calls onPlay({ run, ids, tags }). The browser comes back by itself after a lost connection, except when it was refused
export function listenLive(onPlay) {
  const source = new EventSource("api/live");
  source.onmessage = (event) => onPlay(JSON.parse(event.data));
  source.onerror = () => {
    if (source.readyState === EventSource.CLOSED) setTimeout(listenLive, 20000 + 20000 * Math.random(), onPlay);
  };
}

// Lights an element up, and keeps it lit while more comes
const timers = new Map();
export function glow(element) {
  clearTimeout(timers.get(element));
  element.classList.add("playing");
  timers.set(element, setTimeout(() => { element.classList.remove("playing"); timers.delete(element); }, GLOW));
}
