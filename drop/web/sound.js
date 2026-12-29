// SPDX-License-Identifier: Apache-2.0
// Turns whatever the browser can play into a WAV that Maschine takes. No page here, so it can be tested without one

const FLOOR = 0.002;        // -54 dB: what is below it at either end is silence, in any room
const OVER_ROOM = 2.5;      // 8 dB: how much louder than the room a sound has to be to count
const PEAK = 0.89;          // -1 dB
const MOST_GAIN = 8;        // 18 dB: more would bring up the noise of a phone

// Where the sound itself starts and ends. A club is never silent, so the quietest tenth of the recording tells how loud the
// room is. A sound that is the same all the way, such as a drone, stays whole
function findSound(list, rate) {
  const length = list[0].length, step = Math.max(1, Math.round(rate / 100)), levels = [];
  for (let from = 0; from < length; from += step) {
    const to = Math.min(length, from + step);
    let sum = 0;
    for (const channel of list) for (let i = from; i < to; i += 1) sum += channel[i] * channel[i];
    levels.push(Math.sqrt(sum / (to - from) / list.length));
  }
  const top = levels.reduce((most, x) => Math.max(most, x), 0), room = [...levels].sort((a, b) => a - b)[Math.floor(levels.length / 10)];
  const enough = Math.max(FLOOR, Math.min(room * OVER_ROOM, top / 4));
  const first = levels.findIndex((x) => x > enough), last = levels.findLastIndex((x) => x > enough);
  // A little room for the attack, and more for what rings on
  return first < 0 ? null : [Math.max(0, first * step - Math.round(rate * 0.01)), Math.min(length, (last + 1) * step + Math.round(rate * 0.2))];
}

// Mono or stereo channels without what is around the sound, at most so many seconds, and loud enough to play. edge is how
// much to leave out at both ends first: the taps on Record and Stop
export function prepare(channels, rate, seconds, edge = 0) {
  let list = channels.slice(0, 2);
  if (list.length === 2 && list[0].every((x, i) => Math.abs(x - list[1][i]) < 1e-5)) list = [list[0]];
  const taps = list[0].length > rate * edge * 6 ? Math.round(rate * edge) : 0;
  if (taps) list = list.map((channel) => channel.subarray(taps, -taps));
  const found = findSound(list, rate);
  if (!found) return null;
  const [start, stop] = found, cut = stop - start > rate * seconds, end = cut ? start + Math.floor(rate * seconds) : stop;
  const trimmed = (list[0].length - (stop - start)) / rate, ends = [start > 0 || taps, end < list[0].length || taps];
  list = list.map((channel) => channel.slice(start, end));
  let peak = 0;
  for (const channel of list) for (const x of channel) peak = Math.max(peak, Math.abs(x));
  const gain = Math.min(MOST_GAIN, PEAK / peak);
  // No click where something was cut off
  const fadeIn = ends[0] ? rate * 0.003 : 0, fadeOut = ends[1] ? rate * 0.1 : 0;
  for (const channel of list) {
    for (let i = 0; i < channel.length; i += 1) {
      channel[i] *= gain * Math.min(1, fadeIn ? i / fadeIn : 1, fadeOut ? (channel.length - 1 - i) / fadeOut : 1);
    }
  }
  return { channels: list, rate, seconds: (end - start) / rate, cut, trimmed, gain };
}

export function makeWav({ channels, rate }) {
  const count = channels.length, length = channels[0].length, view = new DataView(new ArrayBuffer(44 + length * count * 2));
  const word = (at, text) => [...text].forEach((c, i) => view.setUint8(at + i, c.charCodeAt(0)));
  word(0, "RIFF"); view.setUint32(4, 36 + length * count * 2, true); word(8, "WAVEfmt ");
  view.setUint32(16, 16, true); view.setUint16(20, 1, true); view.setUint16(22, count, true);
  view.setUint32(24, rate, true); view.setUint32(28, rate * count * 2, true); view.setUint16(32, count * 2, true);
  view.setUint16(34, 16, true); word(36, "data"); view.setUint32(40, length * count * 2, true);
  let at = 44;
  for (let i = 0; i < length; i += 1) {
    for (const channel of channels) {
      view.setInt16(at, Math.round(Math.max(-1, Math.min(1, channel[i])) * 32767), true);
      at += 2;
    }
  }
  return view.buffer;
}
