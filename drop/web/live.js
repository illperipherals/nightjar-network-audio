// SPDX-License-Identifier: Apache-2.0
// Hears from the server at once when a sound plays or a crowd call is on, for the phones and for the big screen
export const GLOW = 4000;               // it stays lit this long after the last start, so a loop that goes on is one calm light and never a strobe

// Calls onNews with { run, ids, tags } for sounds that play, or { run, call }. The browser comes back by itself after a lost connection, except when it was refused
export function listenLive(onNews) {
  const source = new EventSource("api/live");
  source.onmessage = (event) => onNews(JSON.parse(event.data));
  source.onerror = () => {
    if (source.readyState === EventSource.CLOSED) setTimeout(listenLive, 20000 + 20000 * Math.random(), onNews);
  };
}

// Lights an element up, and keeps it lit while more comes
const timers = new Map();
export function glow(element) {
  clearTimeout(timers.get(element));
  element.classList.add("playing");
  timers.set(element, setTimeout(() => { element.classList.remove("playing"); timers.delete(element); }, GLOW));
}
