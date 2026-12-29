// SPDX-License-Identifier: Apache-2.0
// Turns whatever the browser can play into a WAV that Maschine takes. No page here, so it can be tested without one

const FLOOR = 0.003;        // -50 dB: what is below it at either end is silence
const PEAK = 0.89;          // -1 dB
const MOST_GAIN = 8;        // 18 dB: more would bring up the noise of a phone

// Mono or stereo channels without the silence around them, at most so many seconds, and loud enough to play
export function prepare(channels, rate, seconds) {
  let list = channels.slice(0, 2);
  if (list.length === 2 && list[0].every((x, i) => Math.abs(x - list[1][i]) < 1e-5)) list = [list[0]];
  const length = list[0].length;
  const loud = (i) => list.some((channel) => Math.abs(channel[i]) > FLOOR);
  let start = 0;
  while (start < length && !loud(start)) start += 1;
  if (start === length) return null;
  let end = length;
  while (end > start && !loud(end - 1)) end -= 1;
  start = Math.max(0, start - Math.round(rate * 0.002));
  end = Math.min(length, end + Math.round(rate * 0.05));
  const cut = end - start > rate * seconds;
  if (cut) end = start + Math.floor(rate * seconds);
  list = list.map((channel) => channel.slice(start, end));
  let peak = 0;
  for (const channel of list) for (const x of channel) peak = Math.max(peak, Math.abs(x));
  const gain = Math.min(MOST_GAIN, PEAK / peak);
  const fade = cut ? Math.round(rate * 0.02) : 0;       // no click where a long sound was cut
  for (const channel of list) {
    for (let i = 0; i < channel.length; i += 1) channel[i] *= gain * Math.min(1, fade ? (channel.length - i) / fade : 1);
  }
  return { channels: list, rate, seconds: (end - start) / rate, cut };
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
