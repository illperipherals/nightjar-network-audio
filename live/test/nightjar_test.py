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

# wishes for tracks: 01, the place, the number of the color
assert nj.parse_wish(0x010502) == (5, 0xFC8D0D) and nj.parse_wish(0xFF2D29) is None and nj.parse_wish(0x010510) is None
assert not any(nj.parse_wish(c) for c in nj.IN_LIVE)


class New(Track):
    """A track as Live makes it: it hears the input on the Mac, and offers a type's channels only once it has the type."""
    is_foldable, can_be_armed, arm = False, True, False

    def __init__(self, ptr, types=("Ext. In", "Maschine+"), channels=("Hat", "Kick", "Snare")):
        super().__init__(ptr, "%d-Audio" % ptr, "Ext. In", "1/2")
        self.available_input_routing_types, self._channels = [Thing(display_name=t) for t in types], channels

    @property
    def available_input_routing_channels(self):
        names = self._channels if self.input_routing_type.display_name == "Maschine+" else ("1/2", "Kick")
        return [Thing(display_name=n) for n in names]


class Song:
    def __init__(self, *tracks, most=99, **new):
        self.tracks, self.most, self.new, self.made = list(tracks), most, new, 0
        self.is_ableton_link_enabled = True

    def create_audio_track(self, index):
        assert index == -1
        if len(self.tracks) >= self.most:
            raise RuntimeError("limit")
        self.made += 1
        self.tracks.append(New(100 + self.made, **self.new))
        return self.tracks[-1]

    def delete_track(self, index):
        del self.tracks[index]


def wish(song, *messages, seconds=20):
    log.clear()
    script = nj.create_instance(Thing(song=lambda: song, log_message=log.append))
    for _ in range(seconds):
        for m in messages:
            out.sendto(("NIGHTJAR1 " + m).encode(), ("127.0.0.1", nj.PORT))
        time.sleep(.005)
        for _ in range(10):
            script.update_display()
    return script


def heard(song):
    return [(t.name, t.input_routing_channel.display_name) for t in song.tracks if t.input_routing_type.display_name == "Maschine+"]


# in the order of the sounds, once each, in color, and none for a channel that has a track
mine = New(1); mine.name, mine.input_routing_type, mine.input_routing_channel = "Mine", Thing(display_name="Maschine+"), Thing(display_name="Snare")
song = Song(mine, midi)
script = wish(song, "010300 Hat", "010101 Kick", "010202 Snare")
assert heard(song) == [("Mine", "Snare"), ("Kick", "Kick"), ("Hat", "Hat")], heard(song)
assert all(t.current_monitoring_state == 0 and t.arm for t in song.tracks[2:]) and not mine.arm and song.tracks[2].sets == [0xE2675A] and song.made == 2
del song.tracks[2]                                  # a track that you delete stays away while the wish is repeated
out.sendto(b"NIGHTJAR1 010101 Kick", ("127.0.0.1", nj.PORT)); time.sleep(.05)
for _ in range(100): script.update_display()
assert song.made == 2
for text in (b"FF652E", b"010101"):                 # and comes back with the next press
    out.sendto(b"NIGHTJAR1 " + text + b" Kick", ("127.0.0.1", nj.PORT)); time.sleep(.05)
    for _ in range(100): script.update_display()
assert song.made == 3 and heard(song)[-1] == ("Kick", "Kick")
script.disconnect()
# a Set that was just opened: Live has no names for its inputs yet, and Kick may have a track
song = Song(Track(1, "Kick", "", ""))
script = wish(song, "010101 Kick")
assert song.made == 0
song.tracks[0].available_input_routing_types = [Thing(display_name="Maschine+")]
song.tracks[0].input_routing_type, song.tracks[0].input_routing_channel = Thing(display_name="Maschine+"), Thing(display_name="Kick")
for _ in range(50): script.update_display()
assert song.made == 0 and not script._wanted
script.disconnect()
# no such channel: only that track goes again. No Maschine+, no more tracks, or a track that is gone: it ends
song = Song(); wish(song, "010000 Gone", "010101 Kick").disconnect()
assert heard(song) == [("Kick", "Kick")] and len(song.tracks) == 1 and song.made == 2
song = Song(types=("Ext. In",)); wish(song, "010000 Hat", "010101 Kick").disconnect()
assert not song.tracks and song.made == 1 and "is Link Audio on" in log[-1]
# Link is off: the script turns it on and waits for the Maschine+. If it doesn't come, no track is touched
song = Song(New(1, types=("Ext. In",))); song.is_ableton_link_enabled = False
script = wish(song, "010101 Kick", seconds=8)
assert song.is_ableton_link_enabled and song.made == 0 and script._wanted
song.tracks[0].available_input_routing_types.append(Thing(display_name="Maschine+"))
for _ in range(30): script.update_display()
assert heard(song) == [("Kick", "Kick")]
script.disconnect()
song = Song(New(1, types=("Ext. In",))); wish(song, "010101 Kick", seconds=30).disconnect()
assert song.made == 0 and "is Link Audio on" in log[-1] and len(song.tracks) == 1
song = Song(most=1); wish(song, "010000 Hat", "010101 Kick").disconnect()
assert heard(song) == [("Hat", "Hat")] and "limit" in log[-1]
song = Song(); New.input_routing_type = property(lambda t: 1 / 0, lambda t, v: None)
wish(song, "010000 Hat", "010101 Kick").disconnect(); del New.input_routing_type
assert song.made == 1 and "could not connect" in " ".join(log), log
live.update_display()
second = nj.create_instance(Thing(song=lambda: Thing(tracks=[]), log_message=log.append))
assert "listens" in log[-1]
second.disconnect()
print("live script ok")
