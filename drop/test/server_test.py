# SPDX-License-Identifier: Apache-2.0
"""The receiver as guests and Maschine's page see it"""
import http.client
import http.server
import importlib.util
import json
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
        for path in ("/", "/cloud", "/app.js", "/live.js", "/style.css", "/bird.png"):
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
