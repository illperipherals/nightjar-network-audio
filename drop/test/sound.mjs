// SPDX-License-Identifier: Apache-2.0
import assert from "node:assert/strict";
import { makeWav, prepare } from "../web/sound.js";
import { weigh } from "../web/cloud.js";
import { lengthName, mixUp, owners, shape } from "../web/chop.js";
import { makeQr } from "../web/qr.js";
import { createHash } from "node:crypto";

const rate = 48000, tone = (n, level) => Float32Array.from({ length: n }, (_, i) => level * Math.sin(i * 0.1));
const pad = (data, before, after) => { const all = new Float32Array(before + data.length + after); all.set(data, before); return all; };
let out = prepare([pad(tone(4800, 0.1), 48000, 48000)], rate, 30);
assert(out.seconds > 0.1 && out.seconds < 0.33 && !out.cut);            // the silence is gone
assert(Math.abs(out.gain - 8) < 0.01 && Math.max(...out.channels[0]) > 0.75);            // and it is louder, by 18 dB at most
out = prepare([tone(rate * 40, 0.5), tone(rate * 40, 0.4)], rate, 30);
assert.equal(out.channels.length, 2); assert.equal(out.seconds, 30); assert(out.cut); assert(Math.abs(out.channels[0].at(-1)) < 0.01);
assert.equal(prepare([tone(1000, 0.5), tone(1000, 0.5)], rate, 30).channels.length, 1);     // the same twice is mono
assert.equal(prepare([new Float32Array(1000)], rate, 30), null);
// A shout in a loud room: noise all the time, and the sound from second 2 to 3
let seed = 1;
const noise = (n, level) => Float32Array.from({ length: n }, () => level * ((seed = seed * 16807 % 2147483647) / 1073741823.5 - 1));
const room = noise(rate * 5, 0.1);
tone(rate, 0.5).forEach((x, i) => { room[rate * 2 + i] += x; });
out = prepare([room], rate, 30);
assert(out.seconds > 1 && out.seconds < 1.3 && Math.abs(out.trimmed - (5 - out.seconds)) < 0.001, `${out.seconds}`);
assert(Math.abs(out.channels[0].reduce((most, x) => Math.max(most, Math.abs(x)), 0) - 0.89) < 0.001);
assert(Math.abs(out.channels[0][0]) + Math.abs(out.channels[0].at(-1)) < 1e-6);
// Taps at both ends of a recording don't count as the sound; a drone and a hit that rings on stay whole
const tapped = pad(tone(rate, 0.3), rate, rate);
tapped[1000] = tapped[tapped.length - 1000] = 1;
assert(prepare([tapped], rate, 30, 0.1).seconds < 1.3 && prepare([tapped], rate, 30).seconds > 2.9);
assert.equal(prepare([noise(rate * 3, 0.2)], rate, 30).seconds, 3);
assert(prepare([tone(rate * 2, 0.8).map((x, i) => x * Math.exp(-i / rate * 3))], rate, 30).seconds > 1.6);
const wav = new DataView(makeWav({ channels: [Float32Array.of(0, 1, -1, 2)], rate }));
assert.equal(wav.byteLength, 52); assert.deepEqual([44, 46, 48, 50].map((at) => wav.getInt16(at, true)), [0, 32767, -32767, 32767]);
assert.equal(weigh(1, 1), 0.35); assert.equal(weigh(1, 9), 0); assert.equal(weigh(9, 9), 1);
// QR codes: these two were read back by two readers, jsQR and ZBar, and so were 200 others of every length
const code = (text) => createHash("sha256").update(makeQr(text).map((row) => row.map(Number).join("")).join("\n")).digest("hex").slice(0, 16);
assert.equal(code("http://192.168.8.50:3030"), "8c75a843a2c302e2"); assert.equal(code(`https://drop.example.com:3030/${"x".repeat(70)}`), "722fb4078350a217");
assert.equal(makeQr("x".repeat(106)).length, 37); assert.equal(makeQr("x".repeat(107)), null);
// A mixed beat is never the one before, nor the loop as it was
const loop = Array.from({ length: 16 }, (_, i) => i), dice = () => (seed = seed * 16807 % 2147483647) / 2147483647;
for (let mixed = loop, i = 0; i < 500; i += 1) {
  const before = mixed;
  mixed = mixUp(mixed, dice);
  assert(mixed.length === 16 && mixed.every((x) => loop.includes(x % 16) && (x < 16 || x >= 48 && x < 64)) && mixed.join() !== before.join() && mixed.join() !== loop.join());
}
// The lengths of a box: their names follow the loop, and a long one fills the next box too
const names = (note) => [0, 1, 2, 3, 4, 5].map((length) => lengthName(length, note).join("|")).join(" ");
assert.equal(names(16), "1/16|| 1/8||1/8 1/16|triplet|1/16T 1/32||1/32 1/32|triplet|1/32T 1/64||1/64");
assert.equal(names(8), "1/8|| 1/4||1/4 1/8|triplet|1/8T 1/16||1/16 1/16|triplet|1/16T 1/32||1/32");
assert.equal(lengthName(1, 1)[0], "2/1"); assert.equal(lengthName(4, 0).join(), "3 hits,,×3");
assert.deepEqual(owners([0, 17, 18, 35, 4, 53]), [0, 1, 1, 3, 3, 5]);
// Effects of a box, as the server makes them: backwards, half as fast, crushed, a tape that stops, silent. The end goes on with the start
const ramp = Float32Array.from({ length: 8 }, (_, i) => i / 8), eighths = (effect, from, size) => Array.from(shape(ramp, from, size, effect, 11000), (x) => x * 8);
assert.deepEqual(eighths(1, 6, 4), [1, 0, 7, 6]); assert.deepEqual(eighths(2, 2, 4), [2, 2.5, 3, 3.5]);
assert.deepEqual(eighths(4, 0, 4), [0, 0.875, 1.5, 1.875]); assert.deepEqual(eighths(5, 0, 3), [0, 0, 0]);
assert.deepEqual(eighths(3, 1, 6).map((x) => Math.round(x)), [1, 1, 3, 3, 5, 5]);
console.log("sound: all good");
