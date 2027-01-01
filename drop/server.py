#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Nightjar Drop's receiver: a small web server on the Maschine+ that takes audio samples into a queue.

    python3 server.py <web folder> <samples folder> <state folder> [port]

The mod's page (NightjarDropPage.lua) starts it. The two talk through files in the state folder, because a script of
Maschine has no sockets: the page writes cmd-<number> files, and this server writes queue.tsv. Guests get a page to send
sounds from (GET /), and programs an address to send them to (POST /api/samples, see docs/DROP.md).

Python's standard library only. Everything a guest sends is untrusted: names and tags are cleaned, and a sample is read as
PCM and written again as a new WAV file under a name made here.
"""
import array
import base64
import collections
import functools
import hashlib
import http.client
import http.server
import json
import math
import operator
import os
import re
import secrets
import shutil
import socket
import struct
import sys
import threading
import time
import unicodedata
import urllib.parse

VERSION = "0.17.0"                   # as in NightjarDropPage.lua, which ends a server of another version
PORT = 3030
MAX_SECONDS = 30
MAX_BYTES = 12 * 1024 * 1024        # 30 s of 96 kHz, 16 bit, stereo
MAX_WAITING = 64
MAX_WAITING_PER_GUEST = 5
MAX_AT_ONCE = 24                    # connections; the others wait in the system's own queue
MAX_LIVE = 400                      # phones and screens that hear at once when a sound plays
MAX_UPLOADS = 3                     # that are read and written at the same time
MIN_FREE = 200 * 1024 * 1024        # on the card
MAX_TAGS = 5
MAX_TAG = 20
MAX_NAME = 40
CLOUD_SIZE = 40
MAX_SAVED = 500                     # sounds in the list of saved ones, the newest
CALL_LEAD = 20                      # seconds of countdown before everyone does it
CALL_SECONDS = 4                    # that the phones then record
CALL_WAIT = 25                      # for the takes of slow phones
MAX_TAKES = 150
MAX_JOINS_PER_GUEST = 4             # a page that was loaded again joins again
SLICES = 16                         # of a loop that the crowd chops
LENGTHS = ((1, 1), (1, 2), (3, 2), (2, 1), (3, 1), (4, 1))         # how often a slice plays, in how many boxes: as in chop.js
CRUSH_RATE = 5500                   # how many times a second the crushed sound changes
REVERSE, LOW, CRUSH, TAPE, SILENT = range(1, 6)         # what can be done to the sound in a box, after 0 for nothing: as in chop.js
MIN_LOOP = 1                        # seconds
LOOP_GRACE = 120                    # seconds in which chops still count after the loop was taken back


class Refused(Exception):
    """What a guest did can't be done: a status and a sentence for them"""

    def __init__(self, status, text):
        super().__init__(text)
        self.status, self.text = status, text


# ----------------------------------------------------------------------------------------------------------------------
# Cleaning what guests send

def clean_text(text, most):
    """One line of letters, digits and plain punctuation. Emoji and the like go: Maschine's displays can't show them"""
    text = unicodedata.normalize("NFC", str(text or ""))
    text = "".join(c if unicodedata.category(c)[0] in "LNPM" and ord(c) < 0x10000 else " " for c in text)
    return re.sub(r"\s+", " ", text).strip()[:most].strip()


def clean_tags(text, hidden=()):
    """'Vocal, #Door slam' to ['vocal', 'door slam']: no doubles, at most MAX_TAGS"""
    tags = []
    for tag in str(text or "").split(","):
        tag = "".join(c if c.isalnum() or c == "-" else " " for c in clean_text(tag, 100).lower())
        tag = " ".join(tag.split())[:MAX_TAG].strip(" -")
        if tag and tag not in tags and not any(word in hidden for word in [tag, *tag.split()]):
            tags.append(tag)
    return tags[:MAX_TAGS]


def file_name(text):
    """The part of a file name that comes from a guest: nothing that a file system or a shell cares about"""
    plain = unicodedata.normalize("NFKD", text).encode("ascii", "ignore").decode()
    return re.sub(r"[^A-Za-z0-9 _-]+", "", plain).strip(" -_")[:MAX_NAME].strip() or "Sound"


# ----------------------------------------------------------------------------------------------------------------------
# WAV

def read_wav(data):
    """Channels, rate, bits and the PCM data of a WAV file. 32 bit float becomes 16 bit"""
    if len(data) < 44 or data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise Refused(415, "This isn't a WAV file. The page at this address converts other sounds before it sends them.")
    form = pcm = None
    at = 12
    while at + 8 <= len(data) and pcm is None:
        name, size = data[at:at + 4], struct.unpack_from("<I", data, at + 4)[0]
        if name == b"fmt " and size >= 16 and at + 24 <= len(data):
            form = struct.unpack_from("<HHIIHH", data, at + 8)
            if form[0] == 0xFFFE and size >= 40 and at + 34 <= len(data):       # extensible: the format is in the first bytes of an id
                form = (struct.unpack_from("<H", data, at + 32)[0],) + form[1:]
        elif name == b"data":
            pcm = data[at + 8:at + 8 + size]
        at += 8 + size + size % 2
    if not form or pcm is None:
        raise Refused(415, "This WAV file is damaged.")
    kind, channels, rate, _, _, bits = form
    if (kind, bits) not in ((1, 16), (1, 24), (3, 32)) or channels not in (1, 2) or not 8000 <= rate <= 96000:
        raise Refused(415, "Send a mono or stereo WAV with 16 or 24 bit, or 32 bit float, up to 96 kHz.")
    frame = channels * bits // 8
    pcm = pcm[:len(pcm) - len(pcm) % frame]
    seconds = len(pcm) / frame / rate
    if seconds < 0.01:
        raise Refused(422, "This sound is empty.")
    if seconds > MAX_SECONDS + 0.5:
        raise Refused(413, f"This sound is longer than {MAX_SECONDS} seconds.")
    if kind == 3:
        floats = array.array("f", pcm)
        pcm = array.array("h", (int(max(-1.0, min(1.0, x)) * 32767) if math.isfinite(x) else 0 for x in floats)).tobytes()
        bits = 16
    return channels, rate, bits, pcm, seconds


def make_wav(channels, rate, bits, pcm):
    frame = channels * bits // 8
    pad = b"\0" * (len(pcm) % 2)
    return (b"RIFF" + struct.pack("<I", 36 + len(pcm) + len(pad)) + b"WAVEfmt "
            + struct.pack("<IHHIIHH", 16, 1, channels, rate, rate * frame, frame, bits)
            + b"data" + struct.pack("<I", len(pcm)) + pcm + pad)


# ----------------------------------------------------------------------------------------------------------------------
# Every sound stays on the card, in a folder for each night, with a list beside it: who sent it, and its name and tags

LIST = "Sounds.txt"
LOOPS = "Kept loops"                # where Nightjar Receive puts the loops that it caught
NEWS = "New"                        # the file there that says that one came


def make_plain(path):
    """A loop as Drop before 0.14.1 left it: with what Receive wrote after the audio. Maschine called it a missing sample"""
    with open(path, "rb") as file:
        size = struct.unpack_from("<I", file.read(44), 40)[0]
        if os.path.getsize(path) <= 44 + size + size % 2:
            return
        file.seek(0)
        data = file.read(MAX_BYTES)
    write(path, make_wav(*read_wav(data)[:4]))


def read_saved(samples):
    """The sounds of all nights, newest first. One that the list doesn't have goes by its file name"""
    found = []
    try:
        nights = sorted((name for name in os.listdir(samples) if re.fullmatch(r"\d{4}-\d\d-\d\d", name)), reverse=True)
    except OSError:
        return []
    for night in nights:
        folder, about = os.path.join(samples, night), {}
        try:
            with open(os.path.join(folder, LIST), encoding="utf-8-sig", errors="replace") as file:
                for line in file:
                    parts = line.rstrip("\r\n").split("\t")
                    if len(parts) >= 4:
                        about[parts[0]] = [clean_text(parts[1], MAX_NAME), clean_text(parts[2], MAX_NAME), clean_tags(parts[3]),
                                           clean_loop(*parts[4:6])]
        except OSError:
            pass
        try:
            files = sorted((name for name in os.listdir(folder) if name.lower().endswith(".wav") and name[0] != "."), reverse=True)
        except OSError:
            continue
        for name in files:
            path = os.path.join(folder, name)
            title, by, tags, loop = about.get(name) or [clean_text(re.sub(r"^\d{6}-\d+ ", "", name[:-4]), MAX_NAME), "", [], None]
            try:
                if loop or "loop" in tags:
                    make_plain(path)
            except (OSError, struct.error, Refused):
                pass                    # it stays as it is
            try:
                with open(path, "rb") as file:
                    speed = struct.unpack_from("<I", file.read(32), 28)[0]      # bytes a second, in the files made here
                seconds = (os.path.getsize(path) - 44) / speed
            except (OSError, struct.error, ZeroDivisionError):
                continue
            if "\t" in path or "\n" in path or not 0 < seconds < 3600:
                continue
            found.append({"id": f"s{len(found) + 1}", "seconds": seconds, "name": title or "Sound", "by": by, "tags": tags,
                          "path": path, "night": night, "loop": loop})
            if len(found) >= MAX_SAVED:
                return found
    return found


# ----------------------------------------------------------------------------------------------------------------------
# Loops: Nightjar Receive catches some bars and keeps them for Drop. A loop has its length in bars and its tempo with it

def clean_loop(bars="", tempo=""):
    """(bars, BPM) of a loop, or None for any other sound"""
    try:
        bars, tempo = int(bars), float(tempo)
    except ValueError:
        return None
    return (bars, tempo) if 0 < bars <= 64 and 10 <= tempo < 1000 else None


def loop_fields(item):
    """The two last fields of a line about a sound, empty when it isn't a loop"""
    return [str(item["loop"][0]), f"{item['loop'][1]:.2f}"] if item.get("loop") else ["", ""]


def read_loop(data):
    """What Receive wrote beside the audio (LoopFile.h): its name, where it is from, and the loop"""
    name = by = ""
    loop, at = None, 12
    while at + 8 <= len(data):
        kind, size = data[at:at + 4], struct.unpack_from("<I", data, at + 4)[0]
        body = data[at + 8:at + 8 + size] if kind in (b"acid", b"LIST") else b""
        if kind == b"acid" and len(body) >= 24:
            beats, below, above, tempo = struct.unpack_from("<IHHf", body, 12)
            loop = clean_loop(beats // max(1, above), tempo)
        elif body[:4] == b"INFO":
            part = 4
            while part + 8 <= len(body):
                field, length = body[part:part + 4], struct.unpack_from("<I", body, part + 4)[0]
                text = clean_text(body[part + 8:part + 8 + length].split(b"\0")[0].decode("utf-8", "replace"), MAX_NAME)
                name, by = text if field == b"INAM" else name, text if field == b"IART" else by
                part += 8 + length + length % 2
        at += 8 + size + size % 2
    return name, by, loop


# ----------------------------------------------------------------------------------------------------------------------
# Crowd calls: everyone does the same thing at once, their phones record it, and all takes become one sound

def levels(samples, hop):
    """How loud it is, hop by hop"""
    return [math.sqrt(sum(map(operator.mul, part, part)) / len(part))
            for part in (samples[at:at + hop] for at in range(0, len(samples), hop))]


class Crowd:
    """The sum of all takes. Each is lined up with those before it as it comes, and is then forgotten"""
    RATE = 48000
    HOP = RATE // 100
    MOST_SHIFT = 90                     # hops that a phone may have started early or late
    LENGTH = (CALL_SECONDS + 4) * 100   # hops

    def __init__(self):
        self.lock = threading.Lock()
        self.takes = 0
        self.sides = [array.array("q", bytes(8 * self.LENGTH * self.HOP)) for _ in range(2)]
        self.shape = [0.0] * self.LENGTH

    def add(self, data):
        channels, rate, bits, pcm, _ = read_wav(data)
        if (channels, rate, bits) != (1, self.RATE, 16):
            raise Refused(415, "A take has to be mono, 48 kHz and 16 bit.")
        samples = array.array("h", pcm[:2 * self.HOP * (self.LENGTH - 2 * self.MOST_SHIFT)])
        loud = levels(samples, self.HOP)
        top = max(loud)
        if top < 30:                    # -60 dB: a microphone that heard nothing
            return False
        middle = sum(loud) / len(loud)
        shape = [(x - middle) / top for x in loud]
        with self.lock:
            start = self.MOST_SHIFT + (self.find_shift(shape) if self.takes else 0)
            for at, x in enumerate(shape, start):
                self.shape[at] += x
            # Every phone counts the same, but one that heard next to nothing isn't brought up all the way
            gain = 4000 / max(top, 400)
            place = 0.15 + 0.7 * (self.takes * 0.618034 % 1)        # spread from left to right
            for side, part in zip(self.sides, (math.cos(place * math.pi / 2), math.sin(place * math.pi / 2))):
                first, factor = start * self.HOP, max(1, round(64 * gain * part))
                side[first:first + len(samples)] = array.array("q", map(operator.add, side[first:first + len(samples)],
                                                                        map(factor.__mul__, samples)))
            self.takes += 1
        return True

    def find_shift(self, shape):
        """The shift in hops at which a take looks most like the crowd so far, or 0 when it looks like none of it"""
        own = math.sqrt(sum(map(operator.mul, shape, shape))) or 1
        best, found = 0.3, 0
        for shift in sorted(range(-self.MOST_SHIFT, self.MOST_SHIFT + 1), key=abs):
            there = self.shape[self.MOST_SHIFT + shift:self.MOST_SHIFT + shift + len(shape)]
            size = own * math.sqrt(sum(map(operator.mul, there, there)))
            alike = sum(map(operator.mul, shape, there)) / size if size else 0
            if alike > best + 0.001:
                best, found = alike, shift
        return found

    def finish(self):
        """The crowd as a WAV without what is around it, at -1 dB, and its length in seconds"""
        with self.lock:
            loud = levels(array.array("d", map(operator.add, *self.sides)), self.HOP)
            room = sorted(x for x in loud if x)[len([x for x in loud if x]) // 10]
            enough = room + 0.12 * (max(loud) - room)
            heard = [at for at, x in enumerate(loud) if x >= enough]
            first, last = max(0, heard[0] - 2) * self.HOP, min(self.LENGTH, heard[-1] + 25) * self.HOP
            left, right = (side[first:last] for side in self.sides)
        factor = 0.89 * 32767 / max(1, max(map(abs, left)), max(map(abs, right)))
        size, ring = len(left), 20 * self.HOP
        pcm = array.array("h", bytes(4 * size))
        for channel, side in enumerate((left, right)):
            tail = size - ring
            pcm[channel::2] = array.array("h", [int(x * factor * (1 if at < tail else (size - at) / ring)) for at, x in enumerate(side)])
        return make_wav(2, self.RATE, 16, pcm.tobytes()), size / self.RATE


class Call:
    """One crowd call, from the countdown to the sound"""

    def __init__(self, number, text):
        self.number, self.text = number, text
        self.start = time.monotonic() + CALL_LEAD
        self.crowd = Crowd()
        self.guests = collections.Counter()
        self.tokens = set()             # of phones that joined and have not sent their take
        self.joined, self.coming = 0, 0
        self.phase = "call"             # then "mix", and at the end "done" or "none"

    def left(self):
        return self.start - time.monotonic()

    def is_over(self):
        """Nothing more will come"""
        late = -self.left() - CALL_SECONDS
        return late > 0 and not self.coming and (late > CALL_WAIT or late > 1 and not self.tokens)


# ----------------------------------------------------------------------------------------------------------------------
# Crowd chop: a sound goes out to the phones, and they send back only the order of its slices. The new sound is cut here from
# the full file, so it has the loop's quality and exactly its length, whatever the phone

class Loop:
    PHONE_RATE = 24000

    def __init__(self, number, item):
        with open(item["path"], "rb") as file:
            self.channels, self.rate, bits, pcm, self.seconds = read_wav(file.read())
        if self.seconds < MIN_LOOP:
            raise Refused(422, "This sound is too short to chop.")
        if bits == 24:                  # the two upper bytes of each
            short = bytearray(len(pcm) // 3 * 2)
            short[::2], short[1::2] = pcm[1::3], pcm[2::3]
            pcm = bytes(short)
        self.number, self.name = number, item["name"]
        self.note = box_note(self.seconds, item.get("loop"))
        self.pcm = array.array("h", pcm)
        self.count = 0                  # of chops that came back
        self.ended = None               # when it was taken back
        self.light = self.make_light()

    def is_open(self):
        return self.ended is None or time.monotonic() - self.ended < LOOP_GRACE

    def make_light(self):
        """What the phones get: mono and a lower rate, because a whole room fetches it over one Wi-Fi"""
        mono = self.pcm
        if self.channels == 2:
            mono = array.array("h", ((a + b) // 2 for a, b in zip(mono[::2], mono[1::2])))
        step = max(1, round(self.rate / self.PHONE_RATE))
        if step > 1:
            parts = [mono[at::step] for at in range(step)]
            mono = array.array("h", (sum(together) // step for together in zip(*parts)))
        # The rate in the file is the nearest whole one. The phone goes by sixteenths, so nothing drifts
        return make_wav(1, round(self.rate / step), 16, mono.tobytes())

    def chop(self, order):
        """The loop with its slices in another order, as a WAV"""
        size, frames = self.channels, len(self.pcm) // self.channels
        edges = [round(frames * at / SLICES) for at in range(SLICES + 1)]
        fade_in, fade_out = max(1, self.rate // 1000), max(1, self.rate // 250)
        # Every sound in the new loop: its slice, where it ends in the old loop, counted in slices, its frames and its effect.
        # A changed sound ends nowhere in the old loop
        sounds, at = [], 0
        while at < SLICES:
            piece, (hits, boxes), effect = read_box(order[at])
            room = edges[at + boxes] - edges[at]
            cuts = [room * hit // hits for hit in range(hits + 1)]
            end = None if effect else (piece + boxes / hits) % SLICES
            sounds += [(piece, end, after - before, effect) for before, after in zip(cuts, cuts[1:])]
            at += boxes
        pcm = array.array("h")
        for at, (piece, end, length, effect) in enumerate(sounds):
            part = self.pcm[edges[piece] * size:(edges[piece] + length + 1) * size]
            part.extend(self.pcm[:(length + 1) * size - len(part)])         # after the loop's end comes its start
            part = change(part, size, self.rate, effect)
            # No click where sounds meet that were not neighbours. The end of the loop meets its start
            if effect or sounds[at - 1][1] != piece:
                for i in range(fade_in * size):
                    part[i] = part[i] * (i // size) // fade_in
            following = sounds[(at + 1) % len(sounds)]
            if following[3] or end != following[0]:
                for i in range(1, fade_out * size + 1):
                    part[-i] = part[-i] * ((i - 1) // size) // fade_out
            pcm.extend(part)
        return make_wav(size, self.rate, 16, pcm.tobytes())


def read_box(box):
    """The slice of a box, its length as in LENGTHS, and its effect"""
    return box % SLICES, LENGTHS[box // SLICES % len(LENGTHS)], box // SLICES // len(LENGTHS)


def change(part, channels, rate, effect):
    """A sound with its effect, as shape in chop.js. It comes with one frame more than it has, to read between two frames"""
    length = len(part) // channels - 1
    if effect == SILENT:
        return array.array("h", bytes(2 * channels * length))
    made = part[:length * channels]
    # Whole lists at once where that works: the Maschine+ is slow at going through them one by one
    grain = max(1, max(map(abs, made)) / 6) if effect == CRUSH else 0           # 13 steps from the lowest level to the highest
    for channel in range(channels if effect else 0):
        side = part[channel::channels]
        if effect == REVERSE:
            side = side[length - 1::-1]
        elif effect == LOW:             # half as fast: every other frame is between two of the old ones
            new = array.array("h", bytes(2 * length))
            new[::2] = side[:(length + 1) // 2]
            new[1::2] = array.array("h", ((a + b) // 2 for a, b in zip(side[:length // 2], side[1:])))
            side = new
        elif effect == CRUSH:           # few levels, each held for a while
            hold = round(rate / CRUSH_RATE)
            held = [min(32767, max(-32768, round(round(x / grain) * grain))) for x in side[:length:hold]]
            side = array.array("h", bytes(2 * length))
            for at in range(hold):
                side[at::hold] = array.array("h", held[:len(range(at, length, hold))])
        else:                           # slower and slower, until it stands still
            side = array.array("h", [side[at >> 8] * (256 - (at & 255)) + side[(at >> 8) + 1] * (at & 255) >> 8 for at in slow_down(length)])
        made[channel::channels] = side
    return made


@functools.lru_cache(4)
def slow_down(length):
    """Where a tape that stops is at each frame, in 256ths of a frame"""
    return array.array("q", [256 * at - 128 * at * at // length for at in range(length)])


def box_note(seconds, loop):
    """16 if each of a loop's 16 slices is a sixteenth note, 8 for an eighth and so on. 0 if it isn't such a note, or not known"""
    beats = seconds * loop[1] / 60 if loop else 0
    return next((note for note in (1, 2, 4, 8, 16, 32) if abs(beats * note / 64 - 1) < 0.01), 0)


def read_order(text):
    """'0,5,53,...' as a list: for each box its slice, 16 more for each place of its length in LENGTHS, and 96 more for each effect"""
    parts = str(text or "").split(",")
    if len(parts) != SLICES or not all(re.fullmatch(r"[0-9]{1,3}", part) and int(part) < SLICES * len(LENGTHS) * (SILENT + 1) for part in parts):
        raise Refused(422, "This order can't be read.")
    order = [int(part) for part in parts]
    if read_box(order[-1])[1][1] > 1:
        raise Refused(422, "The last box has no box after it.")
    if order == list(range(SLICES)):
        raise Refused(422, "That's the loop as it was. Change something first.")
    if all(read_box(box)[2] == SILENT for box in order):
        raise Refused(422, "Every box is silent. Leave at least one sound.")
    return order


# ----------------------------------------------------------------------------------------------------------------------
# The QR code on the displays of the Maschine+, as web/qr.js makes it for the big screen: byte mode, level L, one block

QR_ROOM = ((19, 7), (34, 10), (55, 15))         # bytes for data and for checks in versions 1 to 3. Bigger ones don't fit there
QR_MASKS = (lambda x, y: (x + y) % 2, lambda x, y: y % 2, lambda x, y: x % 3, lambda x, y: (x + y) % 3, lambda x, y: (x // 3 + y // 2) % 2,
            lambda x, y: x * y % 2 + x * y % 3, lambda x, y: (x * y % 2 + x * y % 3) % 2, lambda x, y: ((x + y) % 2 + x * y % 3) % 2)


def qr_times(a, b):
    """A product in the field of 256 numbers that the check bytes are calculated in"""
    total = 0
    while b:
        if b & 1:
            total ^= a
        a, b = a << 1 ^ (0x11d if a & 128 else 0), b >> 1
    return total


def qr_checks(data, count):
    divisor, root = [1], 1
    for _ in range(count):
        divisor = [a ^ qr_times(b, root) for a, b in zip(divisor + [0], [0] + divisor)]
        root = qr_times(root, 2)
    rest = list(data) + [0] * count
    for at in range(len(data)):
        lead = rest[at]
        for i, x in enumerate(divisor):
            rest[at + i] ^= qr_times(x, lead)
    return rest[len(data):]


def qr_judge(rows):
    """How hard a pattern is to read: long runs, plain blocks, what looks like a corner, too dark or too light"""
    bad, size = 0, len(rows)
    for line in [*rows, *zip(*rows)]:
        text = "".join("1" if dark else "0" for dark in line)
        bad += sum(len(run) - 2 for run in re.findall("0{5,}|1{5,}", text))
        bad += 40 * len(re.findall("(?=00001011101|10111010000)", text))
    bad += 3 * sum(rows[y][x] == rows[y - 1][x] == rows[y][x - 1] == rows[y - 1][x - 1] for y in range(1, size) for x in range(1, size))
    return bad + 10 * int(abs(sum(map(sum, rows)) / size / size - 0.5) * 20)


def make_qr(text):
    """Rows of "1" for dark and "0" for light, or [] when the text is too long"""
    data = text.encode()
    version = next((at for at, room in enumerate(QR_ROOM) if len(data) + 2 <= room[0]), None)
    if version is None:
        return []
    room, checks = QR_ROOM[version]
    whole = int.from_bytes(bytes([0x40 | len(data) >> 4, (len(data) & 15) << 4]) + bytes(len(data)), "big") | int.from_bytes(data, "big") << 4
    data = whole.to_bytes(len(data) + 2, "big")         # four bits for the mode, eight for the length, the text, four for the end
    data += (b"\xec\x11" * room)[:room - len(data)]
    data += bytes(qr_checks(data, checks))

    size = 21 + 4 * version
    rows, fixed = [[False] * size for _ in range(size)], [[False] * size for _ in range(size)]

    def put(x, y, dark):
        if 0 <= x < size and 0 <= y < size:
            rows[y][x], fixed[y][x] = bool(dark), True

    def put_format(mask):
        """Which mask it has, twice, with check bits of its own"""
        rest = value = 8 | mask                         # 8 is level L
        for _ in range(10):
            rest = rest << 1 ^ (rest >> 9) * 0x537
        bits = (value << 10 | rest) ^ 0x5412
        for i in range(15):
            bit = bits >> i & 1
            put(*((8, i + (i > 5)) if i < 8 else (7 if i == 8 else 14 - i, 8)), bit)
            put(*((size - 1 - i, 8) if i < 8 else (8, size - 15 + i)), bit)
        put(8, size - 8, True)

    for i in range(size):
        put(6, i, i % 2 == 0)
        put(i, 6, i % 2 == 0)
    squares = [(3, 3, 4, (2, 4)), (size - 4, 3, 4, (2, 4)), (3, size - 4, 4, (2, 4))] + [(size - 7, size - 7, 2, (1,))] * (version > 0)
    for cx, cy, reach, light in squares:
        for y in range(-reach, reach + 1):
            for x in range(-reach, reach + 1):
                put(cx + x, cy + y, max(abs(x), abs(y)) not in light)
    put_format(0)
    # The bits go up and down in columns of two, from the right, around everything that is fixed
    bits = (byte >> shift & 1 for byte in data for shift in range(7, -1, -1))
    up = True
    for right in [*range(size - 1, 6, -2), 5, 3, 1]:
        for y in range(size - 1, -1, -1) if up else range(size):
            for x in (right, right - 1):
                if not fixed[y][x]:
                    rows[y][x] = bool(next(bits, 0))
        up = not up

    def turn(mask):
        for y in range(size):
            for x in range(size):
                if not fixed[y][x] and QR_MASKS[mask](x, y) == 0:
                    rows[y][x] = not rows[y][x]

    tries = []
    for mask in range(8):
        turn(mask)
        put_format(mask)
        tries.append((qr_judge(rows), mask))
        turn(mask)
    best = min(tries)[1]
    turn(best)
    put_format(best)
    return ["".join("1" if dark else "0" for dark in row) for row in rows]


# Width, height, and how many labels Maschine's page has of each, as in NightjarDropPage.lua. Squares that are left get one each
QR_SHAPES = ((7, 1, 12), (1, 7, 12), (3, 3, 6), (4, 1, 20), (1, 4, 16), (3, 1, 28), (1, 3, 20), (2, 1, 20), (1, 2, 14))


def qr_shapes(rows):
    """The dark squares of a code as a few bigger shapes, "7x1:0,0" and so on: Maschine's page has a widget for each of them"""
    dark = {(x, y) for y, row in enumerate(rows) for x, square in enumerate(row) if square == "1"}
    left, shapes = set(dark), []
    for width, height, room in QR_SHAPES:
        for new in range(width * height, max(1, width * height // 2), -1):      # first where it covers the most
            for x, y in sorted(dark):
                squares = {(x + i, y + j) for i in range(width) for j in range(height)}
                if room and squares <= dark and len(squares & left) >= new:
                    room -= 1
                    left -= squares
                    shapes.append(f"{width}x{height}:{x},{y}")
    return shapes + [f"1x1:{x},{y}" for x, y in sorted(left)]


# ----------------------------------------------------------------------------------------------------------------------
# The queue

class Queue:
    """What waits, with its files. Every change writes queue.tsv for Maschine's page and a new state for the guests"""

    def __init__(self, samples, state, port=3030):
        self.samples, self.state, self.port = samples, state, port
        self.code = ("", "")            # the address in the QR code, and its line in queue.tsv
        self.lock = threading.RLock()
        self.address = get_address()
        self.items = []                 # oldest first; "waiting", "loaded", or "off" when it left its pad
        self.open = False
        self.secure, self.secure_name = False, ""       # HTTPS, for the microphone of the phones
        self.number = 0
        self.run = secrets.token_hex(4)         # the numbers start anew with every server
        self.live = Live()
        self.call = None                        # the crowd call that is on, or the last one
        self.told = 0
        self.loops = []                         # that chops may still come back for, the newest last
        self.loop_count = 0
        self.revision = 0
        self.coming = collections.Counter()     # uploads that are being received, by guest
        self.night = os.path.join(samples, time.strftime("%Y-%m-%d"))
        os.makedirs(state, exist_ok=True)
        self.hidden = self.read_hidden()
        self.earlier = read_saved(samples)      # from before this server
        self.saved_count = 0
        self.log(f"started, {len(self.earlier)} saved sounds")
        self.write_saved()
        self.changed()

    def log(self, text):
        path = os.path.join(self.state, "server-log.txt")
        try:
            if os.path.exists(path) and os.path.getsize(path) > 200_000:
                os.replace(path, path + ".old")
            with open(path, "a", encoding="utf-8") as file:
                file.write(time.strftime("%H:%M:%S ") + text + "\n")
        except OSError:
            pass

    def read_hidden(self):
        """Words that never become a tag, one a line in 'Hidden tags.txt' next to the samples"""
        try:
            with open(os.path.join(self.samples, "Hidden tags.txt"), encoding="utf-8-sig", errors="replace") as file:
                return {line.strip().lower() for line in file if line.strip()}
        except OSError:
            return set()

    def waiting(self):
        return [item for item in self.items if item["status"] == "waiting"]

    def crowded(self):
        """What waits, without the performer's own loops: they take no place from the guests"""
        return [item for item in self.waiting() if not item.get("loop")]

    def cloud(self):
        """The most used tags with their counts. What was skipped is not in it, nor are the performer's own loops"""
        count = collections.Counter(tag for item in self.items if not item.get("loop") for tag in item["tags"])
        return sorted(sorted(count.items(), key=lambda pair: (-pair[1], pair[0]))[:CLOUD_SIZE])

    def keep(self, item):
        """Takes a new sound in, and writes down what is known about it"""
        with self.lock:
            self.items.append(item)
            try:
                with open(os.path.join(self.night, LIST), "a", encoding="utf-8") as file:
                    file.write("\t".join([os.path.basename(item["path"]), item["name"], item["by"], ", ".join(item["tags"]),
                                          *(loop_fields(item) if item.get("loop") else [])]) + "\n")
            except OSError as error:        # the sound itself is safe
                self.log(f"{LIST}: {error!r}")
            self.write_saved()

    def write_saved(self):
        """saved.tsv for Maschine's page: every sound on the card but the skipped ones, newest first"""
        with self.lock:
            now = [item | {"night": os.path.basename(self.night)} for item in reversed(self.items)]
            saved = (now + self.earlier)[:MAX_SAVED]
            self.saved_count += 1
            lines = ["\t".join(["item", str(item["id"]), item["night"], f"{item['seconds']:.1f}", item["name"], item["by"],
                                ", ".join(item["tags"]), item["path"], *loop_fields(item)]) for item in saved]
            write(os.path.join(self.state, "saved.tsv"), "\n".join([*lines, "end"]).encode() + b"\n")

    def code_line(self):
        """The QR code for Maschine's page, or nothing without a network. Like the big screen's: the performer's own name if there is
        a certificate for it and it isn't too long, or a number, because some phones can't find maschine-plus.local"""
        urls = [f"https://{self.secure_name}:{self.port}"] if self.secure_name else []
        urls += [f"http://{self.address}:{self.port}"] if self.address else []
        for url in urls:
            if url == self.code[0]:
                return self.code[1]
            rows = make_qr(url)
            if rows:
                self.code = url, "\t".join(["code", url, str(len(rows)), " ".join(qr_shapes(rows))])
                return self.code[1]
        return ""

    def changed(self):
        with self.lock:
            self.revision += 1
            lines = ["\t".join(["drop", VERSION, str(self.revision), "open" if self.open else "closed", self.address,
                                str(self.saved_count)])]
            if self.code_line():
                lines.append(self.code_line())
            lines += ["\t".join(["tag", tag, str(count)]) for tag, count in self.cloud()]
            lines += ["\t".join(["item", str(item["id"]), item["status"], f"{item['seconds']:.1f}", item["name"], item["by"],
                                 ", ".join(item["tags"]), item["path"], *loop_fields(item)]) for item in self.waiting()]
            if self.call:
                call = self.call
                lines.append("\t".join(["call", call.phase, str(call.number), str(math.ceil(call.left())), str(call.joined),
                                        str(call.crowd.takes), call.text]))
            loop = self.shared()
            if loop:
                lines.append("\t".join(["chop", str(loop.number), str(loop.count), loop.name]))
            lines.append("end")
            write(os.path.join(self.state, "queue.tsv"), "\n".join(lines).encode() + b"\n")

    def public(self):
        """What every guest may see: no addresses but this device's own, no paths"""
        with self.lock:
            return {"open": self.open, "waiting": len(self.crowded()), "sent": self.number,
                    "tags": [{"tag": tag, "count": count} for tag, count in self.cloud()],
                    "run": self.run, "pads": {item["id"]: item["played"] for item in self.items if item["status"] == "loaded"},
                    "call": self.public_call(), "chop": self.public_loop(),
                    "secure": self.secure, "secure_name": self.secure_name, "address": self.address,
                    "limits": {"seconds": MAX_SECONDS, "tags": MAX_TAGS, "tag": MAX_TAG, "name": MAX_NAME}}

    def reserve(self, guest, chop=False):
        """Refuses an upload before its data is read. A chop needs no open doors, only a loop that is offered"""
        with self.lock:
            if not self.open and not chop:
                raise Refused(403, "Uploads are closed right now.")
            if len(self.crowded()) + sum(self.coming.values()) >= MAX_WAITING:
                raise Refused(429, "The queue is full. Try again in a while.")
            if sum(item["guest"] == guest for item in self.waiting()) + self.coming[guest] >= MAX_WAITING_PER_GUEST:
                raise Refused(429, f"You have {MAX_WAITING_PER_GUEST} sounds waiting. Send more when some were picked.")
            self.coming[guest] += 1

    def release(self, guest):
        with self.lock:
            self.coming[guest] -= 1
            if self.coming[guest] <= 0:
                del self.coming[guest]

    def add(self, guest, data, name, by, tags, chop=False):
        channels, rate, bits, pcm, seconds = read_wav(data)
        name, by = clean_text(name, MAX_NAME) or "Sound", clean_text(by, MAX_NAME)
        tags = clean_tags(tags, self.hidden)
        os.makedirs(self.night, exist_ok=True)
        if shutil.disk_usage(self.night).free < MIN_FREE:
            raise Refused(507, "The card is full.")
        with self.lock:
            self.number += 1
            number = self.number
        path = os.path.join(self.night, f"{time.strftime('%H%M%S')}-{number:03d} {file_name(name)}.wav")
        write(path, make_wav(channels, rate, bits, pcm))
        with self.lock:
            if not self.open and not chop:      # closed while it was on its way
                os.remove(path)
                raise Refused(403, "Uploads are closed right now.")
            self.keep({"id": number, "status": "waiting", "seconds": seconds, "name": name, "by": by, "tags": tags,
                       "path": path, "guest": guest, "played": False})
            self.changed()
            self.release(guest)         # in the same step: it must not count as waiting and on its way
        self.log(f"sample {number}: {seconds:.1f} s, {rate} Hz, {channels} channels")
        return {"id": number, "run": self.run, "name": name, "tags": tags, "seconds": round(seconds, 2)}

    def shared(self):
        """The loop that the phones are offered, or None"""
        return self.loops[-1] if self.loops and self.loops[-1].ended is None else None

    def public_loop(self):
        loop = self.shared()
        return loop and {"id": loop.number, "name": loop.name, "seconds": round(loop.seconds, 2), "note": loop.note}

    def get_loop(self, number):
        with self.lock:
            return next((loop for loop in self.loops if str(loop.number) == number and loop.is_open()), None)

    def unshare(self):
        for loop in self.loops:
            loop.ended = loop.ended or time.monotonic()
        self.loops = [loop for loop in self.loops if loop.is_open()][-2:]       # they are big

    def share(self, item):
        """Offers a sound to the phones. In a thread: it takes a moment on the Maschine+"""
        try:
            with self.lock:
                self.loop_count += 1
                number = self.loop_count
            loop = Loop(number, item)
        except Exception as error:
            self.log(f"share {item['id']}: {error!r}")
            return
        with self.lock:
            if number != self.loop_count:       # another one was picked, or it was taken back
                return
            self.unshare()
            self.loops.append(loop)
            self.changed()
        self.log(f"loop {number}: {loop.seconds:.2f} s, {len(loop.light)} bytes for the phones")

    def add_chop(self, guest, number, order, by):
        loop = self.get_loop(number)
        if not loop:
            raise Refused(409, "This loop is over.")
        by = clean_text(by, 20)
        added = self.add(guest, loop.chop(read_order(order)), f"{by}'s chop" if by else "Chop", by, "chop", chop=True)
        with self.lock:
            loop.count += 1
            self.changed()
        return added

    def fetch_loops(self):
        """Takes in the loops that Nightjar Receive has kept. They don't need open doors: nobody sent them"""
        folder = os.path.join(self.samples, LOOPS)
        try:
            os.remove(os.path.join(folder, NEWS))       # first: a loop that comes from here on brings it back
        except OSError:
            pass
        try:
            names = sorted(name for name in os.listdir(folder) if name.lower().endswith(".wav") and name[0] != ".")
        except OSError:
            return
        for name in names:
            old = os.path.join(folder, name)
            try:
                with open(old, "rb") as file:
                    data = file.read(MAX_BYTES)
                channels, rate, bits, pcm, seconds = read_wav(data)
                title, by, loop = read_loop(data)
                title = title or "Loop"
                os.makedirs(self.night, exist_ok=True)
                with self.lock:
                    self.number += 1
                    number = self.number
                    path = os.path.join(self.night, f"{time.strftime('%H%M%S')}-{number:03d} {file_name(title)}.wav")
                    write(path, make_wav(channels, rate, bits, pcm))    # without the words beside the audio
                    os.remove(old)
                    self.keep({"id": number, "status": "waiting", "seconds": seconds, "name": title, "by": by, "tags": ["loop"],
                               "path": path, "guest": "", "played": False, "loop": loop or (0, 0.0)})
                    self.changed()
                self.log(f"loop {number}: {seconds:.1f} s, {loop}")
            except Refused as refused:
                self.log(f"{LOOPS}/{name}: {refused.text}")
            except OSError as error:
                self.log(f"{LOOPS}/{name}: {error!r}")

    def command(self, words):
        """A command of Maschine's page. False ends the server"""
        verb, rest = words[0], words[1:]
        if verb == "played":            # often, so without a log or a new queue.tsv
            self.play(rest)
            return True
        with self.lock:
            item = next((item for item in self.items if rest and str(item["id"]) == rest[0]), None)
            if verb in ("load", "share") and not item:
                item = next((item for item in self.earlier if rest and item["id"] == rest[0]), None)
            if verb == "call":
                self.start_call(" ".join(rest))
            elif verb == "cancel":
                if self.call and self.call.phase == "call":
                    self.call.phase = "none"
                    self.tell_call()
            elif verb == "unshare":
                self.loop_count += 1            # also one that is still being read
                self.unshare()
            elif verb in ("open", "close"):
                self.open = verb == "open"
                self.hidden = self.read_hidden()
            elif verb == "loaded" and item:
                item["status"] = "loaded"
            elif verb == "off" and item:
                item["status"] = "off"
            elif verb == "skip" and item:
                self.items.remove(item)
                skipped = os.path.join(self.night, "Skipped")
                os.makedirs(skipped, exist_ok=True)
                os.replace(item["path"], os.path.join(skipped, os.path.basename(item["path"])))
                self.write_saved()
            elif verb == "quit":
                return False
            elif verb not in ("load", "share"):
                self.log("unknown command " + verb)
                return True
            self.changed()
        self.log(" ".join(words))
        if verb == "load" and item:
            threading.Thread(target=self.load, args=(item, *map(int, rest[1:3])), daemon=True).start()
        elif verb == "share" and item:
            threading.Thread(target=self.share, args=(item,), daemon=True).start()
        return True

    def public_call(self):
        with self.lock:
            call = self.call
            if not call or call.phase not in ("call", "mix"):
                return None
            return {"id": call.number, "text": call.text, "in": round(call.left() * 1000), "seconds": CALL_SECONDS,
                    "joined": call.joined}

    def tell_call(self):
        self.told = time.monotonic()
        self.changed()
        self.live.tell({"run": self.run, "call": self.public_call()})

    def start_call(self, text):
        with self.lock:
            if self.public_call():
                return
            self.number += 1            # the sound's number, so that phones know it before it exists
            self.call = Call(self.number, clean_text(text, 60) or "Make some noise")
            self.tell_call()

    def tick(self):
        """Every now and then from the main loop"""
        with self.lock:
            call = self.call
            if not call or call.phase != "call":
                return
            if call.is_over():
                call.phase = "mix"
                self.tell_call()
                threading.Thread(target=self.finish_call, args=(call,), daemon=True).start()
            elif time.monotonic() - self.told > 1:
                self.tell_call()

    def finish_call(self, call):
        phase = "none"
        try:
            if call.crowd.takes:
                data, seconds = call.crowd.finish()
                os.makedirs(self.night, exist_ok=True)
                path = os.path.join(self.night, f"{time.strftime('%H%M%S')}-{call.number:03d} {file_name('Crowd ' + call.text)}.wav")
                write(path, data)
                with self.lock:
                    people = "1 phone" if call.crowd.takes == 1 else f"{call.crowd.takes} phones"
                    self.keep({"id": call.number, "status": "waiting", "seconds": seconds, "name": call.text[:MAX_NAME].strip(),
                               "by": people, "tags": ["crowd"], "path": path, "guest": "", "played": False})
                phase = "done"
        except Exception as error:
            self.log(f"crowd: {error!r}")
        with self.lock:
            call.phase = phase
            self.tell_call()
        self.log(f"crowd call {call.number}: {call.joined} joined, {call.crowd.takes} takes, {phase}")

    def join(self, guest):
        with self.lock:
            call = self.call
            if not call or call.phase != "call" or call.left() < 0.3:
                raise Refused(409, "Too late for this one.")
            if call.joined >= MAX_TAKES or call.guests[guest] >= MAX_JOINS_PER_GUEST:
                raise Refused(429, "This one is full.")
            call.guests[guest] += 1
            call.joined += 1
            token = secrets.token_hex(8)
            call.tokens.add(token)
            return {"id": call.number, "run": self.run, "token": token, "in": round(call.left() * 1000), "seconds": CALL_SECONDS}

    def begin_take(self, token):
        with self.lock:
            call = self.call
            if not call or call.phase != "call" or token not in call.tokens or call.left() > 0:
                raise Refused(409, "Too late for this one.")
            call.tokens.remove(token)
            call.coming += 1
            return call

    def end_take(self, call, token, arrived):
        with self.lock:
            call.coming -= 1
            if not arrived:             # it may try again
                call.tokens.add(token)

    def play(self, numbers):
        """Tells the phones and the big screen what has started. No names: everyone hears it"""
        with self.lock:
            items = [item for item in self.items if str(item["id"]) in numbers and item["status"] == "loaded" and not item.get("loop")]
            for item in items:
                item["played"] = True
            tags = sorted({tag for item in items for tag in item["tags"]})
        if items:
            self.live.tell({"run": self.run, "ids": [item["id"] for item in items], "tags": tags})

    def load(self, item, group, sound):
        """Loads a sample through Maschine's MCP server, and leaves the answer in answer-<id>"""
        try:
            Mcp(self.log).load(item["path"], group, sound)
            answer = "ok"
        except Exception as error:      # whatever it is, the page has to hear of it
            answer = "error " + clean_text(error, 200)
        self.log(f"load {item['id']}: {answer}")
        write(os.path.join(self.state, f"answer-{item['id']}"), answer.encode() + b"\n")


class Live:
    """Connections that stay open to hear at once when a sound plays (server-sent events). None of them has a thread: the
    main loop writes to all, and one that doesn't take it at once is dropped. The browser then comes back by itself"""

    def __init__(self):
        self.lock = threading.Lock()
        self.sockets = []

    def is_full(self):
        with self.lock:
            return len(self.sockets) >= MAX_LIVE

    def add(self, connection):
        with self.lock:
            connection.settimeout(0)
            self.sockets.append(connection)

    def has(self, connection):
        with self.lock:
            return any(connection is other for other in self.sockets)

    def tell(self, value=None):
        """An event, or without a value a sign of life, which finds those that are gone"""
        data = b":\n\n" if value is None else b"data: " + json.dumps(value).encode() + b"\n\n"
        with self.lock:
            sockets = list(self.sockets)
        for connection in sockets:
            try:
                if connection.send(data) == len(data):
                    continue
            except OSError:             # also the ones of a secure connection
                pass
            with self.lock:
                self.sockets = [other for other in self.sockets if other is not connection]
            connection.close()


def get_address():
    """This device's address on the network, or nothing. Some phones can't find maschine-plus.local. Sends no packet"""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        try:
            probe.connect(("192.0.2.1", 9))
            return probe.getsockname()[0]
        except OSError:
            return ""


def write(path, data):
    """All or nothing: a reader never sees half a file"""
    with open(path + ".part", "wb") as file:
        file.write(data)
    os.replace(path + ".part", path)


# ----------------------------------------------------------------------------------------------------------------------
# Maschine's own MCP server, on this device only. It answers while MCP Server is on in the ADVANCED settings.

class Mcp:
    def __init__(self, log, port=3009):
        self.log, self.port, self.session, self.count = log, port, None, 0

    def ask(self, method, params=None, answer=True):
        self.count += 1
        body = {"jsonrpc": "2.0", "method": method, "params": params or {}}
        if answer:
            body["id"] = self.count
        headers = {"Content-Type": "application/json", "Accept": "application/json, text/event-stream"}
        if self.session:
            headers["Mcp-Session-Id"] = self.session
        connection = http.client.HTTPConnection("127.0.0.1", self.port, timeout=20)
        try:
            connection.request("POST", "/mcp", json.dumps(body), headers)
            response = connection.getresponse()
            self.session = response.getheader("Mcp-Session-Id") or self.session
            text = response.read().decode("utf-8", "replace")
        except OSError:
            raise RuntimeError("MCP Server is off") from None
        finally:
            connection.close()
        if not answer:
            return None
        if text.lstrip().startswith(("event:", "data:")):
            text = "\n".join(line[5:] for line in text.splitlines() if line.startswith("data:"))
        reply = json.loads(text)
        if "error" in reply:
            raise RuntimeError(reply["error"].get("message", "MCP error"))
        return reply["result"]

    def call(self, tool, **arguments):
        result = self.ask("tools/call", {"name": tool, "arguments": arguments})
        text = "".join(part.get("text", "") for part in result.get("content", []))
        if result.get("isError"):
            raise RuntimeError(text)
        try:
            return json.loads(text)
        except ValueError:
            return text

    def load(self, path, group, sound):
        self.ask("initialize", {"protocolVersion": "2025-03-26", "capabilities": {},
                                "clientInfo": {"name": "nightjar-drop", "version": "1"}})
        self.ask("notifications/initialized", answer=False)
        tools, cursor = {}, None
        while True:
            page = self.ask("tools/list", {"cursor": cursor} if cursor else {})
            tools.update((tool["name"], tool) for tool in page["tools"])
            cursor = page.get("nextCursor")
            if not cursor:
                break
        if "load_into_sound" not in tools:
            raise RuntimeError("no load_into_sound")
        schema = tools["load_into_sound"].get("inputSchema", {})
        self.log("load_into_sound takes " + json.dumps(schema)[:1500])
        arguments = {}
        for name in schema.get("properties", {}):
            if name in ("path", "file", "file_path"):
                arguments[name] = path
            elif name == "group_index":
                arguments[name] = group
            elif name == "sound_index":
                arguments[name] = sound
            elif name == "sound_id":
                arguments[name] = self.sound_id(group, sound)
        missing = [name for name in schema.get("required", []) if name not in arguments]
        if missing or path not in arguments.values() or len(arguments) < 2:
            raise RuntimeError("load_into_sound wants " + ", ".join(missing or schema.get("properties", {})))
        self.log("answer: " + str(self.call("load_into_sound", **arguments))[:500])

    def sound_id(self, group, sound):
        sounds = self.call("list_sounds", group_index=group)
        sounds = sounds.get("sounds", []) if isinstance(sounds, dict) else sounds
        for entry in sounds:
            if entry.get("index") == sound:
                return entry["sound_id"]
        raise RuntimeError("the pad was not found")


# ----------------------------------------------------------------------------------------------------------------------
# The secure connection. Browsers give a page the microphone only over HTTPS. Without a certificate from the performer, one
# is made here: phones warn about it once, because nobody vouches for it. Python can't make certificates, so this does, with
# the curve P-256. The key stays on the card.

P = 2**256 - 2**224 + 2**192 + 2**96 - 1
N = 0xFFFFFFFF00000000FFFFFFFFFFFFFFFFBCE6FAADA7179E84F3B9CAC2FC632551
G = (0x6B17D1F2E12C4247F8BCE6E563A440F277037D812DEB33A0F4A13945D898C296,
     0x4FE342E2FE1A7F9B8EE7EB4A7C0F9E162BCE33576B315ECECBB6406837BF51F5)


def times(k, point=G):
    """k times a point of the curve"""
    def add(a, b):
        if a is None or b is None:
            return a or b
        if a[0] == b[0]:
            if (a[1] + b[1]) % P == 0:
                return None
            slope = 3 * (a[0] * a[0] - 1) * pow(2 * a[1], -1, P)
        else:
            slope = (b[1] - a[1]) * pow(b[0] - a[0], -1, P)
        x = (slope * slope - a[0] - b[0]) % P
        return x, (slope * (a[0] - x) - a[1]) % P
    result = None
    while k:
        if k & 1:
            result = add(result, point)
        point, k = add(point, point), k >> 1
    return result


def make_certificate(names, addresses):
    """A certificate for a year that signs itself, and its key, as PEM"""
    def der(kind, *parts):
        data = b"".join(parts)
        size = len(data)
        length = bytes([size]) if size < 128 else bytes([0x80 | (size.bit_length() + 7) // 8]) + size.to_bytes((size.bit_length() + 7) // 8, "big")
        return bytes([kind]) + length + data

    def number(value):
        return der(2, value.to_bytes(value.bit_length() // 8 + 1, "big"))

    def pem(kind, data):
        return f"-----BEGIN {kind}-----\n{base64.encodebytes(data).decode()}-----END {kind}-----\n"

    def when(seconds):
        return der(0x17, time.strftime("%y%m%d%H%M%SZ", time.gmtime(seconds)).encode())

    def extension(oid, value, critical=False):
        return der(0x30, der(6, oid), der(1, b"\xff") if critical else b"", der(4, value))

    curve = der(6, bytes.fromhex("2a8648ce3d030107"))
    signed_with = der(0x30, der(6, bytes.fromhex("2a8648ce3d040302")))
    key = secrets.randbelow(N - 1) + 1
    public = der(3, b"\0\4" + b"".join(v.to_bytes(32, "big") for v in times(key)))
    who = der(0x30, der(0x31, der(0x30, der(6, b"\x55\4\3"), der(0x0C, b"Nightjar Drop"))))
    others = [der(0x82, name.encode("idna")) for name in names] + [der(0x87, socket.inet_aton(address)) for address in addresses]
    body = der(0x30, der(0xA0, number(2)), number(secrets.randbits(120) + 1), signed_with, who,
               der(0x30, when(time.time() - 86400), when(time.time() + 365 * 86400)), who,
               der(0x30, der(0x30, der(6, bytes.fromhex("2a8648ce3d0201")), curve), public),
               der(0xA3, der(0x30, extension(b"\x55\x1d\x13", der(0x30), True), extension(b"\x55\x1d\x11", der(0x30, *others)),
                             extension(b"\x55\x1d\x25", der(0x30, der(6, bytes.fromhex("2b06010505070301")))))))
    digest, r, s = int.from_bytes(hashlib.sha256(body).digest(), "big"), 0, 0
    while not r or not s:
        once = secrets.randbelow(N - 1) + 1
        r = times(once)[0] % N
        s = pow(once, -1, N) * (digest + r * key) % N
    return (pem("EC PRIVATE KEY", der(0x30, number(1), der(4, key.to_bytes(32, "big")), der(0xA0, curve), der(0xA1, public)))
            + pem("CERTIFICATE", der(0x30, body, signed_with, der(3, b"\0", der(0x30, number(r), number(s))))))


def make_secure(samples, address, log):
    """What wraps a connection, and the name in the performer's own certificate, if there is one. (None, "") without HTTPS"""
    try:
        import ssl
        own, key = (os.path.join(samples, name) for name in ("certificate.pem", "key.pem"))
        if os.path.exists(own):
            try:
                context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
                context.load_cert_chain(own, key)
                names = [name for kind, name in ssl._ssl._test_decode_cert(own).get("subjectAltName", ()) if kind == "DNS" and "*" not in name]
                log(f"secure with certificate.pem, {names}")
                return context, names[0] if names else ""
            except Exception as error:
                log(f"certificate.pem or key.pem doesn't work: {error!r}")
        path = os.path.join(samples, "Made for phones.pem")
        if not os.path.exists(path) or not -86400 < time.time() - os.path.getmtime(path) < 300 * 86400:
            host = re.sub(r"[^a-z0-9-]", "", socket.gethostname().split(".")[0].lower()) or "maschine-plus"
            write(path, make_certificate([host + ".local"], [address] if address else []).encode())
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(path)
        log("secure with a certificate made here")
        return context, ""
    except Exception as error:
        log(f"no secure connection: {error!r}")
        return None, ""


# ----------------------------------------------------------------------------------------------------------------------
# The web

TYPES = {".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".css": "text/css; charset=utf-8",
         ".png": "image/png"}


class Handler(http.server.BaseHTTPRequestHandler):
    server_version, sys_version = "NightjarDrop", ""
    timeout = 20                        # a phone that walked out of the room
    pages = {}                          # path to type, data and checksum, all read at the start
    queue = None
    uploads = threading.BoundedSemaphore(MAX_UPLOADS)

    def log_message(self, *_):
        pass

    def answer(self, status, kind, data, more=()):
        self.send_response(status)
        for name, value in {"Content-Type": kind, "Content-Length": str(len(data)), "Cache-Control": "no-cache",
                            "X-Content-Type-Options": "nosniff", "Referrer-Policy": "no-referrer",
                            "Content-Security-Policy": "default-src 'self'; frame-ancestors 'none'", **dict(more)}.items():
            self.send_header(name, value)
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(data)

    def answer_json(self, status, value):
        self.answer(status, "application/json", json.dumps(value).encode())

    def do_GET(self):
        path = urllib.parse.urlsplit(self.path).path
        if path == "/api/live" and self.command == "GET":
            self.go_live()
            return
        if path == "/api/state":
            data = json.dumps(self.queue.public()).encode()
            kind, tag = "application/json", hashlib.sha256(data).hexdigest()[:16]
        elif path in self.pages:
            kind, data, tag = self.pages[path]
        elif path.startswith("/api/loop/") and self.queue.get_loop(path[10:]):
            loop = self.queue.get_loop(path[10:])
            kind, data, tag = "audio/wav", loop.light, f"{self.queue.run}-{loop.number}"
        else:
            self.answer_json(404, {"error": "Nothing here."})
            return
        if self.headers.get("If-None-Match") == f'"{tag}"':
            self.send_response(304)
            self.send_header("ETag", f'"{tag}"')
            self.end_headers()
            return
        self.answer(200, kind, data, {"ETag": f'"{tag}"'})

    do_HEAD = do_GET

    def go_live(self):
        """Hands the connection to Live, and this thread and its place are free again"""
        if self.queue.live.is_full():
            self.answer_json(503, {"error": "Too many are listening."})
            return
        self.close_connection = True
        self.send_response(200)
        for name, value in (("Content-Type", "text/event-stream"), ("Cache-Control", "no-store"), ("X-Content-Type-Options", "nosniff")):
            self.send_header(name, value)
        self.end_headers()
        self.wfile.write(b"retry: 3000\n\n")
        self.queue.live.add(self.connection)

    def do_POST(self):
        url = urllib.parse.urlsplit(self.path)
        try:
            if url.path not in ("/api/samples", "/api/call/join", "/api/call/take", "/api/chop"):
                raise Refused(404, "Nothing here.")
            # A web page from elsewhere must not send things through a guest's browser
            origin = self.headers.get("Origin")
            if origin and urllib.parse.urlsplit(origin).netloc != self.headers.get("Host"):
                raise Refused(403, "Open the page on the Maschine+ itself.")
            length = self.headers.get("Content-Length", "")
            if not length.isdigit():
                raise Refused(411, "The length is missing.")
            if int(length) > MAX_BYTES:
                raise Refused(413, "This file is too big.")
            field = {name: values[0] for name, values in urllib.parse.parse_qs(url.query, max_num_fields=10).items()}
            guest = self.client_address[0]
            if url.path == "/api/call/join":
                self.receive(min(int(length), 1000))
                self.answer_json(201, self.queue.join(guest))
                return
            if url.path == "/api/call/take":
                self.take(field.get("token"), int(length))
                return
            self.queue.reserve(guest, chop=url.path == "/api/chop")
            try:
                with self.uploads:
                    if url.path == "/api/chop":
                        self.receive(min(int(length), 1000))
                        added = self.queue.add_chop(guest, field.get("loop"), field.get("order"), field.get("from"))
                    else:
                        data = self.receive(int(length))
                        added = self.queue.add(guest, data, field.get("name"), field.get("from"), field.get("tags"))
            except BaseException:       # add() has done it for one that arrived
                self.queue.release(guest)
                raise
            self.answer_json(201, added)
        except Refused as refused:
            self.close_connection = True
            self.answer_json(refused.status, {"error": refused.text})
        except (ConnectionError, TimeoutError, socket.timeout):
            self.close_connection = True
        except Exception as error:
            self.close_connection = True
            self.queue.log(f"error: {error!r}")
            self.answer_json(500, {"error": "That didn't work. Try again."})

    def take(self, token, length):
        if length > 2_000_000:
            raise Refused(413, "This take is too big.")
        call, arrived = self.queue.begin_take(token), False
        try:
            with self.uploads:
                data = self.receive(length)
                arrived = True
                call.crowd.add(data)
        finally:
            self.queue.end_take(call, token, arrived)
        self.answer_json(201, {"id": call.number, "run": self.queue.run, "name": call.text})

    def receive(self, length):
        """The body, within a minute: a slow phone must not hold one of the few places for uploads"""
        data, until = bytearray(), time.monotonic() + 60
        while len(data) < length:
            part = self.rfile.read1(min(65536, length - len(data)))
            if not part:
                raise ConnectionError("cut off")
            data += part
            if time.monotonic() > until:
                raise Refused(408, "That took too long. Move closer to the Wi-Fi and try again.")
        return bytes(data)


class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True
    request_queue_size = 64
    places = threading.BoundedSemaphore(MAX_AT_ONCE)
    secure = None                       # both kinds come in at one port

    def process_request(self, request, address):
        self.places.acquire()
        try:
            super().process_request(request, address)
        except BaseException:
            self.places.release()
            raise

    def process_request_thread(self, request, address):
        try:
            if self.secure:
                request.settimeout(10)
                if request.recv(1, socket.MSG_PEEK) == b"\x16":        # how HTTPS starts
                    request = self.secure.wrap_socket(request, server_side=True)
            super().process_request_thread(request, address)
        except OSError:                 # also a phone that doesn't trust the certificate yet
            self.shutdown_request(request)
        finally:
            self.places.release()

    def shutdown_request(self, request):
        if not (Handler.queue and Handler.queue.live.has(request)):
            super().shutdown_request(request)

    def handle_error(self, request, address):
        pass                            # a guest who went away


# ----------------------------------------------------------------------------------------------------------------------

def step_back():
    """Maschine's sound comes first: the lowest priority, and none of the files that Maschine has open"""
    os.closerange(3, 4096)
    for step in (lambda: os.sched_setscheduler(0, os.SCHED_OTHER, os.sched_param(0)), lambda: os.nice(19),
                 lambda: os.setsid()):
        try:
            step()
        except OSError:
            pass


def read_pages(folder):
    pages = {}
    for name in sorted(os.listdir(folder)):
        kind = TYPES.get(os.path.splitext(name)[1])
        if kind and not name.startswith("."):
            with open(os.path.join(folder, name), "rb") as file:
                data = file.read()
            entry = (kind, data, hashlib.sha256(data).hexdigest()[:16])
            pages["/" + name] = entry
            if name in ("index.html", "cloud.html"):
                pages["/" if name == "index.html" else "/cloud"] = entry
    return pages


def main():
    if len(sys.argv) not in (4, 5):
        sys.exit(__doc__)
    web, samples, state = sys.argv[1:4]
    port = int(sys.argv[4]) if len(sys.argv) == 5 else PORT
    step_back()
    os.makedirs(state, exist_ok=True)
    Handler.pages = read_pages(web)
    server = None
    for _ in range(50):                 # an earlier server may still be on its way out
        try:
            server = Server(("", port), Handler)
            break
        except OSError as error:
            problem = error
            time.sleep(0.1)
    if not server:
        sys.exit(f"port {port}: {problem}")
    for name in os.listdir(state):
        if name.startswith(("cmd-", "answer-", "pads.tsv")):
            os.remove(os.path.join(state, name))
    queue = Handler.queue = Queue(samples, state, port)
    os.makedirs(samples, exist_ok=True)
    server.secure, queue.secure_name = make_secure(samples, queue.address, queue.log)
    queue.secure = server.secure is not None
    queue.changed()                     # the QR code has the name
    write(os.path.join(state, "pid"), str(os.getpid()).encode())
    threading.Thread(target=server.serve_forever, daemon=True).start()
    queue.fetch_loops()
    news = os.path.join(samples, LOOPS, NEWS)
    running, looked, alive, checked = True, time.monotonic(), time.monotonic(), 0.0
    while running:
        time.sleep(0.04)                # a phone should light up with its sound, not after it
        if time.monotonic() - alive > 15:
            alive = time.monotonic()
            queue.live.tell()
        queue.tick()
        if time.monotonic() - checked > 0.5:
            checked = time.monotonic()
            if os.path.exists(news):
                queue.fetch_loops()
        if time.monotonic() - looked > 5:       # another network, or a cable
            looked, address = time.monotonic(), get_address()
            if address != queue.address:
                queue.address = address
                queue.changed()
        try:
            names = [name for name in os.listdir(state) if re.fullmatch(r"cmd-\d+", name)]
        except OSError:
            break                       # the state folder is gone
        for name in sorted(names, key=lambda name: int(name[4:])):
            path = os.path.join(state, name)
            try:
                with open(path, encoding="utf-8") as file:
                    words = file.read().split()
                os.remove(path)
                running = running and (not words or queue.command(words))
            except Exception as error:
                queue.log(f"error in {name}: {error!r}")
    queue.log("ended")
    server.server_close()


if __name__ == "__main__":
    main()
