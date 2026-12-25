"""Send HTTP requests over TCP to the firmware's card writer."""
import hashlib
import http.client
import json
import os
from pathlib import Path
import signal
import socket
import subprocess
import sys
import tempfile
import unittest
from urllib.parse import quote

server = sys.argv.pop()
a4 = sys.argv[1:] == ["--a4"]
if a4:
    sys.argv.pop()


def invitation(host=b"100.64.1.2", port=9180, scheme=1, path=b"/rpc", magic=b"EVI1"):
    data = (magic + bytes([scheme]) + port.to_bytes(2, "big") + bytes([len(host), len(path)])
            + bytes(range(24)) + host + path)
    return b"EVENER-INVITE1:" + data.hex().encode()


class Taildrop(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.card = Path(directory.name)
        self.process = subprocess.Popen([server, self.card], stdout=subprocess.PIPE, text=True)
        self.addCleanup(self.stop)
        self.port = int(self.process.stdout.readline().split()[0])

    def stop(self):
        if self.process.poll() is None:
            self.process.send_signal(signal.SIGUSR1)
        self.assertEqual(self.process.wait(timeout=5), 0)
        self.process.stdout.close()

    def request(self, method, name, data=None, status=200, **headers):
        conn = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)
        self.addCleanup(conn.close)
        conn.request(method, "/v0/put/"+name, data, headers)
        response = conn.getresponse()
        self.assertEqual(response.status, status)
        return response.read()

    def connect(self):
        conn = socket.create_connection(("127.0.0.1", self.port), timeout=5)
        self.addCleanup(conn.close)
        return conn

    def test_upload(self):
        data = os.urandom(1048589)
        for name in ["読み物 +.epub", "Serif.ttf", "New Text.otf", "Family.ttc"]:
            self.assertEqual(self.request("GET", quote(name)), b"")
            self.assertEqual(json.loads(self.request("PUT", quote(name), data)), {})
            target = self.card if name.endswith(".epub") else self.card / "Fonts"
            self.assertEqual((target / name).read_bytes(), data)
            self.request("PUT", quote(name), b"other", 409)
            self.assertEqual((target / name).read_bytes(), data)

    def test_resume(self):
        data = os.urandom(200000)
        with self.connect() as conn:
            conn.sendall(b"PUT /v0/put/book.epub HTTP/1.1\r\nHost: peer\r\nContent-Length: 200000\r\n\r\n"+data[:72000])
            conn.shutdown(socket.SHUT_WR)
            conn.recv(1024)
        self.assertFalse((self.card / "book.epub").exists())
        self.assertEqual(json.loads(self.request("GET", "")), ["book.epub"])
        records = self.request("GET", "book.epub").splitlines()
        self.assertEqual(json.loads(records[0]), {"size":65536, "algo":"sha256",
                         "checksum":hashlib.sha256(data[:65536]).hexdigest()})
        self.request("PUT", "other.epub", b"tail", 409, Range="bytes=65536-")
        self.request("PUT", "book.epub", data[65536:], Range="bytes=65536-")
        self.assertEqual((self.card / "book.epub").read_bytes(), data)
        self.assertEqual(json.loads(self.request("GET", "")), [])
        self.assertEqual(len(list(self.card.iterdir())), 1)

    def test_unsafe(self):
        for name in ["..%2Fescape.epub", ".hidden.epub", "a%00.epub", "a%5cb.otf", "a.txt", "a%FF.epub",
                     "bad%XZ.epub", "x"*121+".epub"]:
            self.request("PUT", name, b"x", 400)
        self.request("PUT", "size.epub", b"x", 413, **{"Content-Length":"134217729"})
        self.request("PUT", "size.epub", b"x", 400, Range="bytes=0-1")
        self.request("PUT", "size.epub", b"x", 400, **{"Transfer-Encoding":"chunked"})
        self.assertFalse(list(self.card.iterdir()))

    def test_invitation_name(self):
        names = ["Evener.invite", "evener.INVITE", "other.invite", "evener.invite.bak",
                 "..%2Fevener.invite", "evener%2Einvite", "evener.invite%00.epub"]
        if not a4:
            names.append("evener.invite")
        for name in names:
            self.request("PUT", name, invitation(), 400)
        self.assertFalse(list(self.card.iterdir()))

    @unittest.skipUnless(a4, "A4 only")
    def test_invitation(self):
        name = "evener.invite"
        target = self.card / name
        for ending in [b"", b"\n", b"\r\n"]:
            payload = invitation() + ending
            self.request("PUT", name, payload)
            self.request("PUT", name, invitation(port=80), 409)
            self.assertEqual(target.read_bytes(), payload)
            self.assertEqual(json.loads(self.request("GET", "")), [])
            subprocess.run([server, self.card, "pair"], check=True)
            self.assertFalse(target.exists())

    @unittest.skipUnless(a4, "A4 only")
    def test_invalid_invitation(self):
        name = "evener.invite"
        for data in [invitation(scheme=2), invitation(magic=b"EVI2"), invitation(port=0),
                     invitation(host=b"100.128.0.1"), invitation(host=b"100.064.0.1"),
                     invitation(path=b"/api"), invitation()[:-2], invitation()+b"00",
                     invitation()+b"\n\n", b"x"*122]:
            self.request("PUT", name, data, 400)
            self.assertFalse(list(self.card.iterdir()))
        target = self.card / name
        target.write_bytes(b"invalid")
        subprocess.run([server, self.card, "invalid"], check=True)
        self.assertEqual(target.read_bytes(), b"invalid")

    @unittest.skipUnless(a4, "A4 only")
    def test_interrupted_invitation(self):
        with self.connect() as conn:
            conn.sendall(b"PUT /v0/put/evener.invite HTTP/1.1\r\nContent-Length: 110\r\n\r\n"
                         + invitation()[:40])
            conn.shutdown(socket.SHUT_WR)
            conn.recv(1024)
        self.assertEqual(json.loads(self.request("GET", "")), [])
        self.request("PUT", "evener.invite", invitation(), 400, Range="bytes=65536-")
        self.assertFalse(list(self.card.iterdir()))

    def test_segmented_header(self):
        with self.connect() as conn:
            for data in [b"PUT /v0/",b"put/name.epub HTTP/1.1\r\nHost: peer\r\nContent-Le",b"ngth: 3\r\n\r\nabc"]:
                conn.sendall(data)
            self.assertIn(b"200 OK",conn.recv(1024))
        self.assertEqual((self.card / "name.epub").read_bytes(), b"abc")
        with self.connect() as conn:
            conn.sendall(b"GET HTTP/1.1\r\nHost: peer\r\n\r\n")
            self.assertIn(b"400",conn.recv(1024))
        with self.connect() as conn:
            conn.sendall(b"PUT /v0/put/b.epub HTTP/1.1\r\nContent-Length: 1\r\nContent-Length: 2\r\n\r\nx")
            self.assertIn(b"400",conn.recv(1024))
        self.assertFalse((self.card/"b.epub").exists())

    def test_late_conflict(self):
        with self.connect() as conn:
            conn.sendall(b"PUT /v0/put/book.epub HTTP/1.1\r\nHost: peer\r\nContent-Length: 2\r\nExpect: 100-continue\r\n\r\n")
            self.assertIn(b"100 Continue",conn.recv(1024))
            target = self.card / "book.epub"
            target.write_bytes(b"mine")
            conn.sendall(b"ab")
            self.assertIn(b"409",conn.recv(1024))
        self.assertEqual(target.read_bytes(), b"mine")

    def test_cancel(self):
        with self.connect() as conn:
            conn.sendall(b"PUT /v0/put/book.epub HTTP/1.1\r\nHost: peer\r\nContent-Length: 20\r\nExpect: 100-continue\r\n\r\n")
            self.assertIn(b"100 Continue",conn.recv(1024))
            self.stop()
        self.assertFalse(list(self.card.iterdir()))


if __name__ == "__main__":
    unittest.main()
