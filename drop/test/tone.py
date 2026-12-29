# SPDX-License-Identifier: Apache-2.0
"""Half a second of a tone as a WAV: python3 tone.py <file> [seconds]"""
import math
import struct
import sys
import wave

with wave.open(sys.argv[1], "wb") as file:
    file.setparams((1, 2, 48000, 0, "NONE", ""))
    count = int(48000 * float(sys.argv[2] if len(sys.argv) > 2 else 0.5))
    file.writeframes(b"".join(struct.pack("<h", int(12000 * math.sin(i * 0.0576))) for i in range(count)))
