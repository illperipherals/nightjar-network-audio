# SPDX-License-Identifier: GPL-2.0-or-later
"""Collects what the emulated receiver would send to its DAC (UDP port 5005), saves it, and looks for flaws.

The sender plays 1000 Hz left at -6 dBFS and 1500 Hz right at -12 dBFS. check.py <seconds> <wav file>
"""
import socket
import sys
import time
import wave

import numpy as np

seconds, path = float(sys.argv[1]), sys.argv[2]
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 22)
sock.bind(("10.77.0.1", 5005))
sock.settimeout(0.5)
end, blocks = time.time() + seconds, []
while time.time() < end:
    try:
        blocks.append(sock.recv(2048))
    except socket.timeout:
        pass
if not blocks:
    sys.exit("FAIL: nothing came from the receiver")
with wave.open(path, "wb") as out:
    out.setnchannels(2)
    out.setsampwidth(2)
    out.setframerate(48000)
    out.writeframes(b"".join(blocks))
audio = np.frombuffer(b"".join(blocks), "<i2").reshape(-1, 2) / 32768
sounding = np.flatnonzero(np.abs(audio).max(axis=1) > 0.01)
if len(sounding) < 48000:
    sys.exit("FAIL: silence")
start = sounding[0]
audio = audio[start + 4800:]   # joining is not a flaw
print(f"sound after {start / 48000:.1f} s of output, then {len(audio) / 48000:.1f} s")
ok = True
for name, x, expected, level in (("left", audio[:, 0], 1000, 0.5), ("right", audio[:, 1], 1500, 0.25)):
    size = 4800
    x = x[: len(x) // size * size].reshape(-1, size)
    t = np.arange(size) / 48000
    bad, tones = 0, []
    for part in x:
        spectrum = np.abs(np.fft.rfft(part * np.hanning(size), 48000 * 4))
        f = spectrum.argmax() / 4
        tones.append(f)
        # The best sine, then what is left besides it
        best = 1.0
        for g in np.arange(f - 0.5, f + 0.51, 0.05):
            base = np.stack([np.sin(2 * np.pi * g * t), np.cos(2 * np.pi * g * t)], axis=1)
            fit = np.linalg.lstsq(base, part, rcond=None)[0]
            best = min(best, np.abs(part - base @ fit).max())
        bad += best > 0.01 * level or abs(f - expected) > 0.003 * expected + 0.5
    rms = np.sqrt((x**2).mean())
    print(f"{name}: {np.median(tones):.2f} Hz, level {20 * np.log10(rms * np.sqrt(2)):.2f} dBFS, "
          f"{bad} of {len(x)} tenths of a second with a flaw")
    ok &= bad == 0 and abs(rms * np.sqrt(2) / level - 1) < 0.01
print("PASS" if ok else "FLAWS")
