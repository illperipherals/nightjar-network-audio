# SPDX-License-Identifier: Apache-2.0
"""Nightjar for Live: a track that listens to a Nightjar Send takes the color of its sound on the Maschine+.

Live runs this as a control surface, though it has no MIDI. Link Audio carries only names, so each Send also tells the
local network the color of its channel, every two seconds (plugins/linksend/SoundColor.h). A track gets a color when it
starts to listen to a channel, or when that color changes. Between those, a color that you pick yourself stays.
"""
import os
import socket

PORT = 47852
MAGIC = b"NIGHTJAR1 "
LONGEST = 200               # bytes of a message
MOST_CHANNELS = 256
MOST_MESSAGES = 64          # in one go: others on the network must not be able to hold Live up
TICKS = 10                  # Live calls ten times a second; the tracks are looked at once in this many
REPORT = "last-seen.txt"    # beside this file: what the script sees, for when it doesn't work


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


def display_name(routing):
    return str(getattr(routing, "display_name", "") or "")


class Nightjar:
    def __init__(self, c_instance):
        self._c = c_instance
        self._colors = {}       # channel: color
        self._given = {}        # track: the channel and color it got last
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
                self._colors[found[0]] = found[1]

    def _look(self):
        given, lines = {}, []
        for track in self._c.song().tracks:
            if not track.has_audio_input:
                continue
            kind = display_name(track.input_routing_type)
            channel = display_name(track.input_routing_channel)
            color = self._colors.get(channel)
            lines.append('track "%s": input "%s", channel "%s"%s'
                         % (track.name, kind, channel, "" if color is None else ", color %06X" % color))
            if color is None:
                continue
            key = track._live_ptr
            given[key] = (channel, color)
            if self._given.get(key) != given[key]:
                track.color = color     # Live takes the nearest one that it has
        self._given = given
        self._write(["channel \"%s\": %06X" % item for item in sorted(self._colors.items())] + lines)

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
