# SPDX-License-Identifier: Apache-2.0
"""Nightjar for Live: a track that listens to a Nightjar Send takes the color of its sound on the Maschine+, and a
button in the network mixer makes a track for each Send of a group.

Live runs this as a control surface, though it has no MIDI. Link Audio carries only names, so each Send also tells the
local network the color of its channel, every two seconds (plugins/linksend/SoundColor.h). A track gets a color when it
starts to listen to a channel, or when that color changes. Between those, a color that you pick yourself stays.

The button's wish for a track comes the same way, in place of the color: 01, the place in the group and the color's
number (panel/mixer/SoundColors.lua). It is repeated for a while and granted once. A channel that a track listens to
already gets no second one.
"""
import os
import socket

PORT = 47852
MAGIC = b"NIGHTJAR1 "
LONGEST = 200               # bytes of a message
MOST_CHANNELS = 256
MOST_MESSAGES = 64          # in one go: others on the network must not be able to hold Live up
TICKS = 10                  # Live calls ten times a second; the tracks are looked at once in this many
PEER = "Maschine+"          # the Sends' name on Link Audio: the input type of a track
QUIET_TICKS = 30            # after the last new wish, so that the tracks come in the order of the sounds
MOST_WAIT = 50              # ticks for a new track to offer its inputs
PEER_WAIT = 200             # ticks for the Maschine+ to show up among the inputs, such as after Link came on
MONITOR_IN = 0              # Live's number for Monitor In
REPORT = "last-seen.txt"    # beside this file: what the script sees, for when it doesn't work

# Maschine's 16 colors, as the mixer names them (panel/mixer/SoundColors.lua), and one of Live's 70 for each: the closest
# to what the Maschine+ shows on its displays, but no color twice. Left to itself Live gives two sounds the same one.
IN_LIVE = {
    0xFF2D29: 0xFF3636, 0xFF652E: 0xE2675A, 0xFC8D0D: 0xF66C03, 0xFFD900: 0xFFA529,
    0xFFFF00: 0xFFF034, 0x99FF00: 0xBFFB00, 0x40FF40: 0x1AFF2F, 0x00E899: 0x25FFA8,
    0x00E8E9: 0x10A4EE, 0x00C9FF: 0x5480E4, 0x3A88FF: 0x2F52A2, 0x7763FF: 0x886CE4,
    0xAE5EFF: 0xA34BAD, 0xDB4EFF: 0xFF39D4, 0xFF40EF: 0xE553A0, 0xFF3372: 0xCC2E6E,
}
COLORS = list(IN_LIVE)


def parse(message):
    """(channel, 0xRRGGBB) from "NIGHTJAR1 RRGGBB name", or None for anything else."""
    if len(message) > LONGEST or not message.startswith(MAGIC):
        return None
    color, space, name = message[len(MAGIC):].partition(b" ")
    if len(color) != 6 or not space or not all(c in b"0123456789ABCDEF" for c in color):
        return None
    try:
        name = name.decode("utf-8")
    except UnicodeDecodeError:
        return None
    return (name, int(color, 16)) if name and name.isprintable() else None


def parse_wish(color):
    """(place, color) when a color is a wish for a track, or None."""
    number = color & 0xFF
    return (color >> 8 & 0xFF, COLORS[number]) if color >> 16 == 1 and number < len(COLORS) else None


def pick(routings, name):
    return next((r for r in routings if display_name(r) == name), None)


def display_name(routing):
    return str(getattr(routing, "display_name", "") or "")


class Nightjar:
    def __init__(self, c_instance):
        self._c = c_instance
        self._colors = {}       # channel: color
        self._given = {}        # track: the channel and color it got last
        self._asked = set()     # channels whose wish was heard, until their plain color comes again
        self._wanted = {}       # channel: its place, for the tracks that are still to be made
        self._new = None        # (track, channel) that has no input yet
        self._wait = 0
        self._patience = 0
        self._note = ""         # how the last wishes ended
        self._ticks = 0
        self._report = None
        self._error = None
        self._socket = None
        self._listen()

    def _listen(self):
        try:
            s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            if hasattr(socket, "SO_REUSEPORT"):
                s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEPORT, 1)
            s.setblocking(False)
            s.bind(("", PORT))
            self._socket = s
            self._log("listens on port %d" % PORT)
        except OSError as error:
            self._log("can't listen: %s" % error)

    def _log(self, text):
        self._c.log_message("Nightjar: " + text)

    def _receive(self):
        for _ in range(MOST_MESSAGES if self._socket else 0):
            try:
                message = self._socket.recv(LONGEST + 1)
            except OSError:         # nothing there
                return
            found = parse(message)
            if found and (found[0] in self._colors or len(self._colors) < MOST_CHANNELS):
                self._take(*found)

    def _take(self, channel, color):
        wish = parse_wish(color)
        if not wish:
            self._colors[channel] = color
            self._asked.discard(channel)
            return
        self._colors[channel] = wish[1]
        if channel not in self._asked:
            self._asked.add(channel)
            self._wanted[channel] = wish[0]
            self._wait, self._patience = QUIET_TICKS, PEER_WAIT

    def _make(self):
        """One step towards the tracks that are wanted: a new track, its input type or its input channel."""
        if self._wait > 0 and not self._new:
            self._wait -= 1
        elif self._new:
            try:
                self._connect(*self._new)
            except Exception as error:      # such as a track that was deleted meanwhile: no next one, or it never ends
                self._new = None
                self._give_up("could not connect a track: %r" % error)
        elif self._wanted:
            song = self._c.song()
            if not song.is_ableton_link_enabled:        # Link Audio needs it
                song.is_ableton_link_enabled = True
                self._log("turned on Link")
            tracks = [t for t in song.tracks if t.has_audio_input and not getattr(t, "is_foldable", False)]
            if any(not display_name(t.input_routing_type) for t in tracks):
                return      # a Set that was just opened: Live doesn't know its inputs yet
            if tracks and not pick(tracks[0].available_input_routing_types, PEER):
                self._patience -= 1
                if self._patience <= 0:
                    self._give_up("Live has no input \"%s\": is Link Audio on in its settings?" % PEER)
                return
            channel = min(self._wanted, key=lambda c: (self._wanted[c], c))
            if any(display_name(t.input_routing_type) == PEER and display_name(t.input_routing_channel) == channel
                   for t in tracks):
                del self._wanted[channel]
                return
            try:
                track = song.create_audio_track(-1)
            except Exception as error:      # Live Lite has only a few tracks
                self._give_up("Live made no more tracks: %s" % error)
                return
            self._new, self._wait = (track, channel), MOST_WAIT
            track.name = channel

    def _connect(self, track, channel):
        self._wait -= 1
        kind = pick(track.available_input_routing_types, PEER)
        if display_name(track.input_routing_type) != PEER:
            if kind:
                track.input_routing_type = kind
                return
        else:
            source = pick(track.available_input_routing_channels, channel)
            if source:
                track.input_routing_channel = source
                track.current_monitoring_state = MONITOR_IN
                if track.can_be_armed:
                    track.arm = True        # ready to record; the tracks that were there stay as they are
                self._new, self._wait = None, 0
                self._wanted.pop(channel, None)
                self._note = "made a track for \"%s\"" % channel
                return
        if self._wait <= 0:
            self._remove(track)
            self._new = None
            self._wanted.pop(channel, None)
            if kind:
                self._note = "no input \"%s\"" % channel
                self._log(self._note)
            else:
                self._give_up("Live has no input \"%s\": is Link Audio on in its settings?" % PEER)

    def _remove(self, track):
        """Takes away a track that this script has just made and couldn't connect."""
        song = self._c.song()
        for index, other in enumerate(song.tracks):
            if other._live_ptr == track._live_ptr:
                song.delete_track(index)
                return

    def _give_up(self, why):
        self._wanted.clear()
        self._note = why
        self._log(why)

    def _look(self):
        given, lines = {}, []
        for track in self._c.song().tracks:
            if not track.has_audio_input:
                continue
            kind = display_name(track.input_routing_type)
            channel = display_name(track.input_routing_channel)
            color = self._colors.get(channel)
            if color is not None:
                key = track._live_ptr
                given[key] = (channel, color)
                if self._given.get(key) != given[key]:
                    track.color = IN_LIVE.get(color, color)     # any other: Live takes the nearest one that it has
            lines.append('track "%s": input "%s", channel "%s"%s' % (track.name, kind, channel,
                         "" if color is None else ", color %06X, in Live %06X" % (color, track.color)))
        self._given = given
        self._write(["channel \"%s\": %06X" % item for item in sorted(self._colors.items())] + lines
                    + (["tracks: " + self._note] if self._note else []))

    def _write(self, lines):
        """Only when something changed, and without it if the folder can't be written."""
        report = "\n".join(lines) + "\n"
        if report != self._report:
            self._report = report
            try:
                with open(os.path.join(os.path.dirname(__file__), REPORT), "w", encoding="utf-8") as file:
                    file.write(report)
            except OSError:
                pass

    # What Live calls
    def update_display(self):
        self._ticks += 1
        try:
            self._receive()
            self._make()
            if self._ticks % TICKS == 0:
                self._look()
        except Exception as error:      # each one once: this runs all the time
            if repr(error) != self._error:
                self._error = repr(error)
                self._log("error: " + self._error)

    def disconnect(self):
        if self._socket:
            self._socket.close()
            self._socket = None

    def build_midi_map(self, midi_map_handle):
        pass

    def receive_midi(self, midi_bytes):
        pass

    def refresh_state(self):
        pass

    def connect_script_instances(self, instanciated_scripts):
        pass

    def can_lock_to_devices(self):
        return False

    def suggest_input_port(self):
        return ""

    def suggest_output_port(self):
        return ""

    def suggest_map_mode(self, cc_no, channel):
        return -1

    def suggest_needs_takeover(self, cc_no, channel):
        return True

    def port_settings_changed(self):
        pass


def create_instance(c_instance):
    return Nightjar(c_instance)
