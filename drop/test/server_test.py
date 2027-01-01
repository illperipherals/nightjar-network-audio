# SPDX-License-Identifier: Apache-2.0
"""The receiver as guests and Maschine's page see it"""
import array
import collections
import hashlib
import http.client
import http.server
import importlib.util
import json
import math
import random
import re
import socket
import ssl
import os
import struct
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import unittest.mock
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("drop_server", HERE.parent / "server.py")
drop = importlib.util.module_from_spec(spec)
spec.loader.exec_module(drop)
PORT = 3932


def wav(seconds=0.1, rate=48000, bits=16, channels=1, kind=1, extra=b""):
    frame = channels * bits // 8
    data = b"\1" * (int(seconds * rate) * frame)
    return (b"RIFF\0\0\0\0WAVE" + extra + b"fmt " + struct.pack("<IHHIIHH", 16, kind, channels, rate, rate * frame, frame, bits)
            + b"data" + struct.pack("<I", len(data)) + data)


class Cleaning(unittest.TestCase):
    def test_text(self):
        self.assertEqual(drop.clean_text(" a\tb\n\u202ec \U0001f600 é ", 40), "a b c é")
        self.assertEqual(len(drop.clean_text("x" * 100, 40)), 40)

    def test_tags(self):
        self.assertEqual(drop.clean_tags("Vocal, #Door  slam,vocal,,é-1,<b>,5,6,7"), ["vocal", "door slam", "é-1", "b", "5"])
        self.assertEqual(drop.clean_tags("rude word,fine", {"rude"}), ["fine"])

    def test_file_name(self):
        self.assertEqual(drop.file_name("../../etc/pass'wd"), "etcpasswd")
        self.assertEqual(drop.file_name("日本"), "Sound")

    def test_wav(self):
        for bits, kind in ((16, 1), (24, 1), (32, 3)):
            channels, rate, out, pcm, seconds = drop.read_wav(wav(bits=bits, kind=kind, channels=2, extra=b"LIST\3\0\0\0abc\0"))
            self.assertEqual((channels, rate, out), (2, 48000, 16 if kind == 3 else bits))
            self.assertAlmostEqual(seconds, 0.1)
            self.assertEqual(drop.read_wav(drop.make_wav(channels, rate, out, pcm))[3], pcm)
        for bad in (b"", b"RIFF" * 20, wav()[:30], wav(seconds=0), wav(seconds=31), wav(channels=5), wav(bits=8), wav(rate=200000),
                    wav()[:12] + b"data\xff\xff\xff\xff" + b"0" * 40):
            with self.assertRaises(drop.Refused):
                drop.read_wav(bad)


class Running(unittest.TestCase):
    def setUp(self):
        self.folder = tempfile.TemporaryDirectory()
        self.samples, self.state = Path(self.folder.name, "samples"), Path(self.folder.name, "state")
        self.samples.mkdir()
        (self.samples / "Hidden tags.txt").write_text("rude\n")
        self.count = 0
        self.start()

    def start(self):
        self.server = subprocess.Popen([sys.executable, "-I", HERE.parent / "server.py", HERE.parent / "web", self.samples, self.state, str(PORT)])
        self.wait(lambda: (self.state / "pid").exists() and (self.state / "pid").read_text() == str(self.server.pid))

    def tearDown(self):
        self.server.kill()
        self.server.wait()
        self.folder.cleanup()

    def wait(self, ready):
        for _ in range(100):
            if ready():
                return
            time.sleep(0.05)
        self.fail("waited too long")

    def ask(self, method, path, body=None, headers={}):
        connection = http.client.HTTPConnection("127.0.0.1", PORT, timeout=10)
        connection.request(method, path, body, headers)
        answer = connection.getresponse()
        data = answer.read()
        connection.close()
        return answer.status, json.loads(data) if answer.getheader("Content-Type") == "application/json" else data, answer

    def tell(self, *words):
        self.count += 1
        path = self.state / f"new-{self.count}"
        path.write_text(" ".join(map(str, words)))
        path.rename(self.state / f"cmd-{self.count}")
        self.wait(lambda: not (self.state / f"cmd-{self.count}").exists())
        time.sleep(0.05)

    def queue(self):
        return [line.split("\t") for line in (self.state / "queue.tsv").read_text().splitlines()]

    def test_life(self):
        self.assertEqual(self.ask("POST", "/api/samples", wav())[0], 403)       # closed until it is opened
        self.tell("open")
        status, said, _ = self.ask("POST", "/api/samples?name=Door%09slam&from=Ana&tags=Loud,rude,%3Cb%3E", wav())
        self.assertEqual((status, said["name"], said["tags"]), (201, "Door slam", ["loud", "b"]))
        head, *_, item, end = self.queue()
        self.assertEqual((head[1], head[3], item[1:7], end), (drop.VERSION, "open", ["1", "waiting", "0.1", "Door slam", "Ana", "loud, b"], ["end"]))
        self.assertTrue(Path(item[7]).read_bytes().startswith(b"RIFF"))
        state = self.ask("GET", "/api/state")[1]
        self.assertEqual((state["waiting"], state["tags"]), (1, [{"tag": "b", "count": 1}, {"tag": "loud", "count": 1}]))
        self.assertNotIn("Ana", json.dumps(state))
        self.tell("loaded", 1)                      # its tags stay in the cloud
        self.assertEqual((self.ask("GET", "/api/state")[1]["waiting"], len(self.ask("GET", "/api/state")[1]["tags"])), (0, 2))
        self.ask("POST", "/api/samples?name=Two&tags=gone", wav())
        self.tell("skip", 2)                        # these don't
        self.assertNotIn("gone", json.dumps(self.ask("GET", "/api/state")[1]))
        self.assertEqual(len(list(self.samples.glob("*/Skipped/*Two.wav"))), 1)
        self.tell("close")
        self.assertEqual(self.ask("POST", "/api/samples", wav())[0], 403)

    def test_saved(self):
        """Every sound stays, with what was said about it, also for the next server"""
        old = self.samples / "2026-01-02"
        old.mkdir()
        (old / "101112-007 Old one.wav").write_bytes(drop.make_wav(1, 48000, 16, bytes(96000)))     # from before there were lists
        (old / "broken.wav").write_bytes(b"RIFF")
        self.tell("open")
        for name in ("One", "Two", "Three"):
            self.ask("POST", f"/api/samples?name={name}&from=%C3%89va&tags=loud,b", wav())
        self.tell("loaded", 1)
        self.tell("skip", 2)
        saved = lambda: [line.split("\t") for line in (self.state / "saved.tsv").read_text(encoding="utf-8").splitlines()]
        self.assertEqual([line[1] for line in saved()[:-1]], ["3", "1"])
        self.tell("quit")
        self.server.wait(5)
        self.start()
        lines = saved()
        self.assertEqual([line[1:2] + line[4:7] for line in lines[:-1]],
                         [["s1", "Three", "Éva", "loud, b"], ["s2", "One", "Éva", "loud, b"], ["s3", "Old one", "", ""]])
        self.assertEqual((lines[2][2], lines[2][3], lines[-1]), ("2026-01-02", "1.0", ["end"]))
        self.assertTrue(all(Path(line[7]).exists() for line in lines[:-1]))
        self.assertFalse([line for line in self.queue() if line[0] == "item"])      # none of them waits
        self.assertEqual(self.ask("GET", "/api/state")[1]["tags"], [])

    def test_loops(self):
        """What Nightjar Receive keeps comes into the list with its bars and tempo, also with closed doors"""
        kept = self.samples / "Kept loops"
        with tempfile.TemporaryDirectory() as folder:       # written by Receive's own code
            program = Path(folder, "loop")
            source = HERE.parents[1] / "plugins/linkreceive/test/loop_test.cpp"
            subprocess.run(["g++", "-std=c++20", source, "-o", program], check=True)
            subprocess.run([program, kept], check=True)
            (kept / "broken.wav").write_bytes(b"RIFF")
            data = next(kept.glob("Loop *.wav")).read_bytes()
            self.wait(lambda: any(line[0] == "item" for line in self.queue()))
            (kept / "Loop 2.wav").write_bytes(data[:data.index(b"acid")])       # one without a word about it
            (kept / "New").touch()
            self.wait(lambda: sum(line[0] == "item" for line in self.queue()) == 2)
        first, second = [line for line in self.queue() if line[0] == "item"]
        self.assertEqual(first[1:7] + first[8:], ["1", "waiting", "4.0", "Bass é", "Ana's Mac", "loop", "2", "121.50"])
        self.assertEqual(second[3:7] + second[8:], ["4.0", "Loop", "", "loop", "0", "0.00"])
        plain = drop.make_wav(*drop.read_wav(data)[:4])     # only the audio: Maschine said "missing sample" to more
        self.assertEqual((Path(first[7]).read_bytes(), b"acid" in plain), (plain, False))
        Path(first[7]).write_bytes(data)                    # as an older Drop left it: the next start puts it right
        self.assertEqual([path.name for path in kept.iterdir()], ["broken.wav"])
        state = self.ask("GET", "/api/state")[1]            # the guests hear nothing of it
        self.assertEqual((state["open"], state["waiting"], state["tags"]), (False, 0, []))
        (kept / "Loop 3.wav").write_bytes(data)             # and one from while no server ran
        self.tell("quit")
        self.server.wait(5)
        self.start()
        self.wait(lambda: any(line[0] == "item" for line in self.queue()))
        saved = [line.split("\t") for line in (self.state / "saved.tsv").read_text(encoding="utf-8").splitlines()[:-1]]
        self.assertEqual([line[4:7] + line[8:] for line in saved[:3]],
                         [["Bass é", "Ana's Mac", "loop", "2", "121.50"], ["Loop", "", "loop", "", ""], ["Bass é", "Ana's Mac", "loop", "2", "121.50"]])
        self.assertEqual(Path(first[7]).read_bytes(), plain)

    def test_playing(self):
        """A sound that plays reaches those who listen at once, over both kinds of connection, and they hold no place"""
        self.tell("open")
        said = self.ask("POST", "/api/samples?name=Secret&from=Ana&tags=clap", wav())[1]
        lines = [self.listen(secure) for secure in [False] * (drop.MAX_AT_ONCE + 6) + [True] * 3]
        for line in lines:
            self.assertIn(b"text/event-stream", self.read(line, b"retry: 3000\n\n"))
        self.tell("played", 1)                      # not on a pad yet
        self.assertEqual(self.ask("GET", "/api/state")[1]["pads"], {})
        self.tell("loaded", 1)
        self.assertEqual(self.ask("GET", "/api/state")[1]["pads"], {"1": False})
        lines.pop().close()                         # someone leaves
        self.tell("played", 1, 7)
        for line in lines:
            event = json.loads(self.read(line, b"}\n\n").split(b"data: ")[1])
            self.assertEqual(event, {"run": said["run"], "ids": [1], "tags": ["clap"]})
        state = self.ask("GET", "/api/state")[1]
        self.assertEqual((state["run"], state["pads"]), (said["run"], {"1": True}))
        self.tell("off", 1)
        state = self.ask("GET", "/api/state")[1]
        self.assertEqual((state["pads"], len(state["tags"])), ({}, 1))
        for line in lines: line.close()
        self.tell("played", 1)
        self.assertEqual(self.ask("GET", "/api/state")[0], 200)

    def listen(self, secure):
        line = socket.create_connection(("127.0.0.1", PORT), 5)
        if secure:
            line = ssl._create_unverified_context().wrap_socket(line)
        line.sendall(b"GET /api/live HTTP/1.1\r\nHost: x\r\n\r\n")
        return line

    def read(self, line, until):
        data = b""
        while until not in data:
            part = line.recv(4096)
            self.assertTrue(part)
            data += part
        return data

    def test_chop(self):
        """A sound goes to the phones, and comes back in the order that someone tapped"""
        self.tell("open")
        self.ask("POST", "/api/samples?name=Break", wav(2, channels=2))
        self.tell("share", 1)
        self.wait(lambda: self.ask("GET", "/api/state")[1]["chop"])
        self.assertEqual(self.ask("GET", "/api/state")[1]["chop"], {"id": 1, "name": "Break", "seconds": 2.0, "note": 0})
        status, data, answer = self.ask("GET", "/api/loop/1")
        self.assertEqual((status, answer.getheader("Content-Type"), drop.read_wav(data)[:3]), (200, "audio/wav", (1, 24000, 16)))
        turned = ",".join(map(str, range(15, -1, -1)))
        status, said, _ = self.ask("POST", f"/api/chop?loop=1&order={turned}&from=Maya", "chop")
        self.assertEqual((status, said["name"], said["tags"], said["seconds"]), (201, "Maya's chop", ["chop"], 2.0))
        lines = {line[0]: line for line in self.queue()}
        self.assertEqual((lines["chop"], lines["item"][4:7]), (["chop", "1", "1", "Break"], ["Maya's chop", "Maya", "chop"]))
        for bad in ("", "1,2", turned + ",0", turned.replace("15", "576"), ",".join(["480"] * 16), turned.replace("15", "-1"), turned[:-1] + "16", ",".join(map(str, range(16)))):
            self.assertEqual(self.ask("POST", f"/api/chop?loop=1&order={bad}", "chop")[0], 422, bad)
        self.assertEqual(self.ask("POST", f"/api/chop?loop=7&order={turned}", "chop")[0], 409)
        self.assertEqual(self.ask("POST", f"/api/chop?loop=1&order={turned}", "chop", {"Origin": "http://elsewhere.example"})[0], 403)
        self.tell("share", 99)                      # nothing there: the loop stays
        self.tell("unshare")
        self.assertIsNone(self.ask("GET", "/api/state")[1]["chop"])
        self.assertEqual(self.ask("GET", "/api/loop/9")[0], 404)
        self.assertEqual(self.ask("POST", f"/api/chop?loop=1&order={turned}", "chop")[0], 201)     # someone was still at it
        for _ in range(drop.MAX_WAITING_PER_GUEST - 3):
            self.assertEqual(self.ask("POST", f"/api/chop?loop=1&order={turned}", "chop")[0], 201)
        self.assertEqual(self.ask("POST", f"/api/chop?loop=1&order={turned}", "chop")[0], 429)
        self.tell("close")
        self.tell("skip", 1)                        # a chop needs no open doors, as a sound does
        self.assertEqual(self.ask("POST", f"/api/chop?loop=1&order={turned}", "chop")[0], 201)
        self.assertEqual(self.ask("POST", "/api/samples", wav())[0], 403)

    def test_refusals(self):
        self.tell("open")
        self.assertEqual(self.ask("POST", "/api/samples", b"MP3!" * 20)[0], 415)
        self.assertEqual(self.ask("POST", "/api/samples", wav(), {"Origin": "http://elsewhere.example"})[0], 403)
        self.assertEqual(self.ask("POST", "/api/samples", None, {"Content-Length": str(drop.MAX_BYTES + 1)})[0], 413)
        self.assertEqual(self.ask("POST", "/other", wav())[0], 404)
        for path in ("/../server.py", "/server.py", "/%2e%2e/server.py", "/style.css/../../server.py"):
            self.assertEqual(self.ask("GET", path)[0], 404)
        for _ in range(drop.MAX_WAITING_PER_GUEST):
            self.assertEqual(self.ask("POST", "/api/samples", wav(), {"Origin": f"http://127.0.0.1:{PORT}"})[0], 201)
        self.assertEqual(self.ask("POST", "/api/samples", wav())[0], 429)

    def test_pages(self):
        for path in ("/", "/cloud", "/app.js", "/live.js", "/kept.js", "/calls.js", "/chop.js", "/qr.js", "/style.css", "/bird.png"):
            status, data, answer = self.ask("GET", path)
            self.assertEqual(status, 200)
            self.assertEqual(self.ask("GET", path, headers={"If-None-Match": answer.getheader("ETag")})[0], 304)

    def test_secure(self):
        """HTTPS at the same port, with a certificate made here and then with the performer's own"""
        def ask(trusted, name=None):
            context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
            context.load_verify_locations(trusted)
            with socket.create_connection(("127.0.0.1", PORT), 10) as plain, context.wrap_socket(plain, server_hostname=name) as secure:
                secure.sendall(b"GET /api/state HTTP/1.0\r\n\r\n")
                return json.loads(b"".join(iter(lambda: secure.recv(9999), b"")).split(b"\r\n\r\n")[1])
        made = self.samples / "Made for phones.pem"
        host = socket.gethostname().split(".")[0].lower()
        state = ask(made, host + ".local")
        self.assertEqual((state["secure"], state["secure_name"]), (True, ""))
        self.assertEqual(state["address"], drop.get_address())                  # for the code on the big screen
        self.assertEqual(self.ask("GET", "/api/state")[1], state)               # and without it, still
        with self.assertRaises(ssl.SSLCertVerificationError):
            ask(made, "elsewhere.example")
        before = made.read_text()
        for kind in ("key", "certificate"):
            (self.samples / f"{kind}.pem").write_text("nonsense")
        for own in (False, True):
            if own:
                key, certificate = re.findall(r"-----BEGIN.*?-----END[^\n]*\n", drop.make_certificate(["drop.example"], ["10.0.0.7"]), re.S)
                (self.samples / "key.pem").write_text(key)
                (self.samples / "certificate.pem").write_text(certificate)
            self.server.kill()
            self.server.wait()
            self.start()
            state = ask(self.samples / "certificate.pem", "drop.example") if own else ask(made, host + ".local")
            self.assertEqual(state["secure_name"], "drop.example" if own else "")
        self.assertEqual(made.read_text(), before)              # phones that know it aren't asked again

    def test_many_and_a_new_server(self):
        self.tell("open")
        results = []
        def send():
            results.append(self.ask("POST", "/api/samples", wav(2))[0])
        threads = [threading.Thread(target=send) for _ in range(40)]
        for thread in threads: thread.start()
        for thread in threads: thread.join()
        self.assertEqual((results.count(201), results.count(429)), (drop.MAX_WAITING_PER_GUEST, 40 - drop.MAX_WAITING_PER_GUEST))
        self.assertEqual(sum(line[0] == "item" for line in self.queue()), drop.MAX_WAITING_PER_GUEST)
        self.tell("quit")
        self.assertEqual(self.server.wait(5), 0)
        self.start()
        self.assertEqual(self.queue()[0][3], "closed")


class CrowdCalls(unittest.TestCase):
    def clap(self, late=0.0, level=9000):
        """A phone that started late seconds after the others: noise, and claps at 1, 1.8 and 3.1 s"""
        noise = random.Random(int(late * 1000) + level)
        data = array.array("h", (int(noise.gauss(0, 40)) for _ in range(5 * 48000)))
        for moment in (1, 1.8, 3.1):
            for i in range(2000):
                data[int((moment - late) * 48000) + i] = int(level * noise.uniform(-1, 1) * (1 - i / 2000))
        return drop.make_wav(1, 48000, 16, data.tobytes())

    def loud_parts(self, sound):
        """Where the claps are in the finished sound, in hops of 10 ms"""
        loud = drop.levels(array.array("h", sound[44:])[::2], 480)
        above = [x > max(loud) / 4 for x in loud]
        return [at for at, x in enumerate(above) if x and not (at and above[at - 1])]

    def test_lines_up(self):
        crowd = drop.Crowd()
        for late, level in ((0, 9000), (0.4, 3000), (-0.35, 30000), (0.1, 500), (-0.7, 9000)):
            self.assertTrue(crowd.add(self.clap(late, level)))
        self.assertFalse(crowd.add(drop.make_wav(1, 48000, 16, bytes(96000))))      # a silent microphone
        sound, seconds = crowd.finish()
        starts = self.loud_parts(sound)
        self.assertEqual(len(starts), 3, starts)                # not a clap more than there were
        self.assertAlmostEqual(starts[1] - starts[0], 80, delta=2)
        self.assertTrue(2.1 < seconds < 2.6, seconds)
        channels, rate, bits, pcm, _ = drop.read_wav(sound)
        self.assertEqual((channels, rate, bits), (2, 48000, 16))
        self.assertAlmostEqual(max(map(abs, array.array("h", pcm))) / 32767, 0.89, delta=0.01)
        for wrong in (wav(1, channels=2), wav(1, rate=44100)):
            with self.assertRaises(drop.Refused):
                crowd.add(wrong)

    def test_call(self):
        with tempfile.TemporaryDirectory() as folder, unittest.mock.patch.multiple(drop, CALL_LEAD=0.6, CALL_SECONDS=0.3):
            queue = drop.Queue(folder + "/samples", folder + "/state")
            with self.assertRaises(drop.Refused):
                queue.join("a")
            queue.command(["call", "Everybody", "clap!"])
            self.assertEqual(queue.public_call()["text"], "Everybody clap!")
            joined = [queue.join("a") for _ in range(drop.MAX_JOINS_PER_GUEST)]
            with self.assertRaises(drop.Refused):
                queue.join("a")
            with self.assertRaises(drop.Refused):               # before the moment
                queue.begin_take(joined[0]["token"])
            time.sleep(0.7)
            with self.assertRaises(drop.Refused):               # after it
                queue.join("b")
            for said in joined:
                call = queue.begin_take(said["token"])
                call.crowd.add(self.clap())
                queue.end_take(call, said["token"], True)
                with self.assertRaises(drop.Refused):           # one each
                    queue.begin_take(said["token"])
            self.assertEqual(queue.call.phase, "call")
            for _ in range(100):
                queue.tick()
                time.sleep(0.05)
                if queue.call.phase == "done":
                    break
            item = queue.waiting()[0]
            self.assertEqual((item["id"], item["name"], item["by"], item["tags"]), (joined[0]["id"], "Everybody clap!", "4 phones", ["crowd"]))
            self.assertTrue(Path(item["path"]).exists())
            self.assertIsNone(queue.public_call())
            queue.command(["call", "x"])                        # nobody joins, or it is called off
            queue.command(["cancel"])
            self.assertEqual((queue.call.phase, len(queue.waiting())), ("none", 1))


class Code(unittest.TestCase):
    def test_same_as_the_big_screen(self):
        """Read back by two readers there: see sound.mjs, which has the same number"""
        rows = drop.make_qr("http://192.168.8.50:3030")
        self.assertEqual(hashlib.sha256("\n".join(rows).encode()).hexdigest()[:16], "8c75a843a2c302e2")
        self.assertEqual(([len(drop.make_qr("x" * long)) for long in (17, 18, 32, 33, 53)], drop.make_qr("x" * 54)), ([21, 25, 25, 29, 29], []))

    def test_shapes(self):
        """They cover the dark squares and nothing else, and Maschine's page has enough labels for them"""
        page = (HERE.parent / "NightjarDropPage.lua").read_text(encoding="utf-8")
        labels = {shape: int(count) for shape, count in re.findall(r'\["(\dx\d)"\] = (\d+)', page)}
        self.assertEqual({f"{width}x{height}": room for width, height, room in drop.QR_SHAPES} | {"1x1": 130}, labels)
        for at in range(60):
            rows = drop.make_qr(f"http://10.{at * 4}.{at}.{254 - at}:3030" if at % 2 else f"https://{'drop.example-' * 3}{at}:3030")
            found, counts = set(), collections.Counter()
            for shape in drop.qr_shapes(rows):
                width, height, x, y = map(int, re.split("[x:,]", shape))
                found |= {(x + i, y + j) for i in range(width) for j in range(height)}
                counts[shape[:3]] += 1
            self.assertEqual(found, {(x, y) for y, row in enumerate(rows) for x, square in enumerate(row) if square == "1"})
            self.assertTrue(all(count <= labels[shape] for shape, count in counts.items()), counts)

    def test_address(self):
        """A name with a certificate goes first, unless it is too long. Without a network there is no code"""
        with tempfile.TemporaryDirectory() as folder:
            queue = drop.Queue(folder + "/samples", folder + "/state")
            for address, name, url in (("10.0.0.5", "", "http://10.0.0.5:3030"), ("10.0.0.5", "drop.example", "https://drop.example:3030"),
                                       ("10.0.0.5", "x" * 60, "http://10.0.0.5:3030"), ("", "", "")):
                queue.address, queue.secure_name = address, name
                self.assertEqual(queue.code_line().split("\t")[:2], ["code", url] if url else [""])


class Chopping(unittest.TestCase):
    def make(self, frames, channels=2, bits=16, rate=48000):
        """A loop whose every slice has a level of its own"""
        width = bits // 8
        pcm = b"".join(((1000 + 100 * (at * 16 // frames)) << (bits - 16)).to_bytes(width, "little") * channels for at in range(frames))
        with tempfile.NamedTemporaryFile(suffix=".wav") as file:
            file.write(drop.make_wav(channels, rate, bits, pcm))
            file.flush()
            return drop.Loop(1, {"path": file.name, "name": "x"})

    def test_cut(self):
        order = [3, 4, 5, 5, 0, 15, 0, 1, 2, 9, 9, 9, 12, 13, 14, 2]
        for frames, channels, bits, rate in ((96000, 2, 16, 48000), (96007, 2, 24, 48000), (50001, 1, 16, 44100)):
            loop = self.make(frames, channels, bits, rate)
            made = drop.read_wav(loop.chop(order))
            data = array.array("h", made[3])
            self.assertEqual((made[0], made[1], made[2], len(data)), (channels, rate, 16, frames * channels))      # exactly as long
            middle = [data[int((at + 0.5) * frames / 16) * channels] for at in range(16)]
            self.assertEqual(middle, [1000 + 100 * piece for piece in order])
            edge = lambda at: round(frames * at / 16) * channels
            self.assertEqual((data[edge(1) + 2 * channels], data[edge(3)], data[edge(3) - 1]), (1400, 0, 0))        # neighbours stay as they are
            light = drop.read_wav(loop.light)
            self.assertEqual(light[0], 1)
            self.assertAlmostEqual(light[4], frames / rate, delta=0.001)

    def test_lengths(self):
        """An eighth from the last slice, 1/16 triplets, 1/32, 1/32 triplets and 1/64. What a long sound covers is not heard"""
        order = [0, 15 + 32, 9, 3 + 16 * 3, 4 + 16 * 4, 15 + 16, 9, 5 + 16 * 5, 1, 2, 3, 4, 5, 6, 7 + 16, 9]
        hits = [(0, 1)] + [(15, 2 / 3)] * 3 + [(3, 1 / 2)] * 2 + [(4, 1 / 3)] * 3 + [(15, 2)] + [(5, 1 / 4)] * 4 + [(at, 1) for at in range(1, 7)] + [(7, 2)]
        for frames, channels in ((96000, 2), (96007, 1)):
            data = array.array("h", drop.read_wav(self.make(frames, channels).chop(order))[3])
            self.assertEqual(len(data), frames * channels)
            at = 0
            for piece, long in hits:
                # The middle of every box that it sounds in, and its end, which fades out
                for part in (0.5, 1.5) if long == 2 else (long / 2,):
                    self.assertEqual(data[int((at + part) * frames / 16) * channels], 1000 + 100 * ((piece + int(part)) % 16), (at, piece))
                self.assertLess(data[(round((at + long) * frames / 16) - 3) * channels] if long != 1 else 0, 100, (at, piece))
                at += long
            self.assertAlmostEqual(at, 16)

    def test_effects(self):
        """Backwards, half as fast, crushed, stopping and silent, each between slices that stay as they are"""
        frames, rate = 96007, 48000
        for channels in (1, 2):
            pcm = array.array("h", (int((9000 - 4000 * side) * math.sin(at * at / 9e5) + at % 97) for at in range(frames) for side in range(channels)))
            with tempfile.NamedTemporaryFile(suffix=".wav") as file:
                file.write(drop.make_wav(channels, rate, 16, pcm.tobytes()))
                file.flush()
                loop = drop.Loop(1, {"path": file.name, "name": "x"})
            order = [0, 1 + 96, 2, 3 + 96 * 2, 4, 5 + 96 * 3, 6, 7 + 96 * 4, 8, 9 + 96 * 5, 10, 11 + 16 * 3 + 96, 12, 13, 15 + 16 + 96, 9]
            made = array.array("h", drop.read_wav(loop.chop(order))[3])
            self.assertEqual(len(made), len(pcm))
            edge = [round(frames * at / 16) for at in range(17)]
            for side in range(channels):
                old, new = pcm[side::channels], made[side::channels]
                get = lambda at, i: new[edge[at] + i]
                size = edge[2] - edge[1]
                for i in (100, 1001, 3000, size - 250):
                    self.assertEqual(get(1, i), old[edge[2] - 1 - i])
                    self.assertEqual(get(3, i), old[edge[3] + i // 2] if i % 2 == 0 else (old[edge[3] + i // 2] + old[edge[3] + i // 2 + 1]) // 2)
                    self.assertEqual(get(9, i), 0)
                    size4 = edge[8] - edge[7]
                    self.assertAlmostEqual(get(7, i), old[edge[7] + int(i - i * i / 2 / size4)], delta=900)
                    self.assertEqual(get(14, i), old[(edge[15] + edge[16] - edge[14] - 1 - i) % frames])        # over two boxes, round the end
                self.assertEqual(get(11, 100), old[edge[11] + (edge[12] - edge[11]) // 2 - 101])                # both halves are turned round
                crushed = new[edge[5] + 100:edge[6] - 250]
                self.assertLessEqual(len(set(crushed)), 13)
                self.assertGreater(len(set(crushed)), 5)
                self.assertEqual(new[edge[2] + 2000], old[edge[2] + 2000])
                self.assertTrue(all(get(at, 0) == 0 for at in (1, 2, 3, 4, 5, 6, 7, 8)))        # no clicks between them

    def test_note(self):
        """One bar of 4/4 has sixteenths, two have eighths. Three bars have no such note"""
        for bars, tempo, note in ((1, 92, 16), (2, 120, 8), (4, 174.5, 4), (8, 120, 2), (3, 120, 0)):
            self.assertEqual(drop.box_note(bars * 4 * 60 / tempo, (bars, tempo)), note)
        self.assertEqual(drop.box_note(2, None), 0)

    def test_short(self):
        with self.assertRaises(drop.Refused):
            self.make(20000)

    def test_a_long_loop_is_quick(self):
        start = time.monotonic()
        self.make(48000 * 21).chop([1 + 16 * 5] * 16)
        self.assertLess(time.monotonic() - start, 10)
        start = time.monotonic()
        self.make(48000 * 21).chop([1 + 96 * effect for effect in (1, 2, 3, 4) * 4])
        self.assertLess(time.monotonic() - start, 10)


class Loading(unittest.TestCase):
    """Through a stand-in for Maschine's MCP server. The real tool's arguments are not known: these are guesses"""

    def load(self, properties):
        calls = []
        class Fake(http.server.BaseHTTPRequestHandler):
            def log_message(self, *_): pass
            def do_POST(self):
                body = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
                method, name = body["method"], body["params"].get("name")
                result = {}
                if method == "tools/list":
                    result = {"tools": [{"name": "load_into_sound", "inputSchema": {"properties": dict.fromkeys(properties, {}), "required": properties}}]}
                elif name == "list_sounds":
                    result = {"content": [{"type": "text", "text": json.dumps({"sounds": [{"index": 0, "sound_id": 70}, {"index": 1, "sound_id": 71}]})}]}
                elif name:
                    calls.append(body["params"]["arguments"])
                    result = {"content": [{"type": "text", "text": "ok"}]}
                data = json.dumps({"jsonrpc": "2.0", "id": body.get("id"), "result": result}).encode()
                self.send_response(200)
                self.send_header("Mcp-Session-Id", "s")
                self.end_headers()
                self.wfile.write(b"event: message\ndata: " + data + b"\n\n")
        with http.server.HTTPServer(("127.0.0.1", 0), Fake) as server:
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                drop.Mcp(lambda text: None, server.server_port).load("/a.wav", 0, 1)
            finally:
                server.shutdown()
        return calls

    def test_arguments(self):
        self.assertEqual(self.load(["path", "sound_id"]), [{"path": "/a.wav", "sound_id": 71}])
        self.assertEqual(self.load(["file_path", "group_index", "sound_index"]), [{"file_path": "/a.wav", "group_index": 0, "sound_index": 1}])
        for unknown in (["path"], ["path", "sound_id", "mystery"]):
            with self.assertRaises(RuntimeError):
                self.load(unknown)


if __name__ == "__main__":
    unittest.main()
