# SPDX-License-Identifier: Apache-2.0
"""The script for Live against a stand-in for Live: python3 live/test/nightjar_test.py"""
import os, re, socket, sys, tempfile, time
from pathlib import Path
from types import SimpleNamespace as Thing
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import Nightjar as nj

here = tempfile.mkdtemp()
nj.__file__ = os.path.join(here, "__init__.py")

# each of Maschine's colors has one of its own in Live, and the list is that of the mixer
palette = Path(__file__).resolve().parents[2].joinpath("panel/mixer/SoundColors.lua").read_text(encoding="utf-8")
palette = [int(c, 16) for c in re.findall(r'"([0-9A-F]{6})"', palette)]
assert len(palette) == 16 and set(palette) == set(nj.IN_LIVE) and len(set(nj.IN_LIVE.values())) == 16

# messages: only well-formed ones count
assert nj.parse("NIGHTJAR1 FF2D29 Drums[98] ANT 1 Slice 1".encode()) == ("Drums[98] ANT 1 Slice 1", 0xFF2D29)
assert nj.parse("NIGHTJAR1 0000FF Bäss 2".encode()) == ("Bäss 2", 255)
for bad in (b"", b"NIGHTJAR1 ", b"NIGHTJAR1 FF2D29", b"NIGHTJAR1 FF2D29 ", b"NIGHTJAR1 ff2d29 x", b"NIGHTJAR1 FF2D2 xx",
            b"NIGHTJAR2 FF2D29 x", b"NIGHTJAR1 FF2D29 \xff", b"NIGHTJAR1 FF2D29 a\nb", b"NIGHTJAR1 FF2D29 " + b"x" * 200):
    assert nj.parse(bad) is None, bad


class Track:
    def __init__(self, ptr, name, kind, channel, audio=True):
        self._live_ptr, self.name, self.has_audio_input, self.sets = ptr, name, audio, []
        self.input_routing_type, self.input_routing_channel = Thing(display_name=kind), Thing(display_name=channel)

    @property
    def color(self):
        return self.sets[-1]

    @color.setter
    def color(self, value):
        self.sets.append(value)


kick = Track(1, "1-Audio", "Maschine+", "Kick")
other = Track(2, "Kick", "Ext. In", "1/2")
bass = Track(3, "Bass", "Maschine+", "Bass")
midi = Track(4, "MIDI", "", "", audio=False)
tracks, log = [kick, other, bass, midi], []
live = nj.create_instance(Thing(song=lambda: Thing(tracks=tracks), log_message=log.append))
assert "listens" in log[0], log
out = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)


def tell(*messages):
    for m in messages:
        out.sendto(m.encode(), ("127.0.0.1", nj.PORT))
    time.sleep(.05)
    for _ in range(nj.TICKS):
        live.update_display()


tell()
assert not kick.sets
tell("NIGHTJAR1 FF2D29 Kick", "rubbish")
assert kick.sets == [0xFF3636] and not other.sets and not bass.sets and not midi.sets
tell("NIGHTJAR1 FF2D29 Kick")                       # the same again: a color picked by hand stays
assert len(kick.sets) == 1
tell("NIGHTJAR1 123456 Kick")                       # not one of Maschine's: as it is
assert kick.sets.pop() == 0x123456
tell("NIGHTJAR1 00E899 Kick", "NIGHTJAR1 FFFF00 Bass")
assert kick.sets[-1] == 0x25FFA8 and bass.sets == [0xFFF034]
kick.input_routing_channel = Thing(display_name="Bass")     # it listens to another one
tell()
assert kick.sets[-1] == 0xFFF034
kick.input_routing_channel = Thing(display_name="No Input")
tell()
kick.input_routing_channel = Thing(display_name="Bass")     # and back
tell()
assert len(kick.sets) == 4
report = Path(here, nj.REPORT).read_text(encoding="utf-8")
assert 'channel "Kick": 00E899' in report and 'track "Kick": input "Ext. In", channel "1/2"\n' in report, report
for n in range(400):                                # a flood neither blocks nor fills the memory
    out.sendto(b"NIGHTJAR1 000000 n%d" % n, ("127.0.0.1", nj.PORT))
    if n % 20 == 0:                                 # in portions: the system drops what doesn't fit in its buffer
        live.update_display()
for _ in range(20):
    live.update_display()
assert len(live._colors) == nj.MOST_CHANNELS
tracks.append(None)                                 # an error is logged once and stops nothing
tell(); tell()
assert sum("error" in line for line in log) == 1, log
tracks.pop()
live.disconnect()
live.update_display()
second = nj.create_instance(Thing(song=lambda: Thing(tracks=[]), log_message=log.append))
assert "listens" in log[-1]
second.disconnect()
print("live script ok")
