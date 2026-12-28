"""Check the reader's Hub speech transport and standalone companion in isolation."""
from http.client import HTTPConnection
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import os
from pathlib import Path
import subprocess
import sys
import threading
from tempfile import TemporaryDirectory
from unittest.mock import patch
from websockets.sync.server import serve

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from dictation import service, speech_token


class Hub(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_POST(self):
        samples = self.rfile.read(int(self.headers["Content-Length"]))
        self.server.received.append(samples)
        assert self.path == "/api/speech/transcribe"
        assert self.headers["Host"] == "100.64.1.2:9180"
        assert self.headers["Content-Type"] == "application/octet-stream"
        if self.headers["Authorization"] != "Bearer fixture":
            return self.send_error(401)
        if samples == b"\3"*3200:
            return self.send_error(503)
        if samples == b"\4"*3200:
            return self.send_error(429)
        if samples in (b"\5"*3200, b"\6"*3200):
            if samples[0] == 6:
                self.send_response(200)
                self.send_header("Content-Length", "80")
                self.end_headers()
                self.wfile.write(b"{")
            os.write(self.server.signal, samples[:1])
            self.connection.settimeout(2)
            try:
                assert not self.rfile.read(1)
            except ConnectionResetError:
                # The client may close before reading the partial reply.
                pass
            self.server.cancelled.append(samples[0])
            return
        if samples == b"\2"*3200:
            payload = {"text": None}
        elif samples == b"\1"*3200:
            payload = {"text": "&"*8000}
        else:
            payload = {"text": "Testing dictation." if any(samples) else ""}
        body = json.dumps(payload).replace("&", r"\u0026").encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


features = iter([{"speechTranscriptionV1": True}, {"voice": True, "voiceArmV1": True},
                 {"speechTranscriptionV1": True}, {"speechTranscriptionV1": False},
                 {"speechTranscriptionV1": True}, {"speechTranscriptionV1": "true"},
                 {"speechTranscriptionV1": True}, "discovery", None, {}, {}, "discovery"])


def appwire(socket):
    init = json.loads(socket.recv())
    assert init["method"] == "initialize"
    flags = next(features)
    if flags is None:
        return
    discovery = flags == "discovery"
    if discovery:
        flags = {"speechTranscriptionV1": True}
    socket.send(json.dumps({"id": init["id"], "result": {
        "protocolVersion": "evener-appwire-v7", "features": flags}}))
    assert json.loads(socket.recv())["method"] == "initialized"
    if discovery:
        return
    request = json.loads(socket.recv())
    if request["method"] == "evener/navigation/read":
        result = {"data": {"containers": [{"owner": {"kind": "resource_root"}, "children": ["row"]}],
                           "entities": [{"key": "row", "value": {"ref": "fixture", "ask_pending": True,
                                         "question": {"text": "Which build?"}, "last_message": "Earlier answer"}}],
                           "metadata": {"offset": 0}}}
    else:
        assert request["method"] == "thread/read"
        params = request["params"]
        thread = {"evener": {"instanceId": "one", "ref": "fixture"}}
        if "turnWindow" in params or params.get("includeDiagnostics", True):
            # Hub window responses can carry diagnostics larger than the Plus frame limit.
            thread["evener"]["diagnostics"] = "x"*300000
        socket.send(json.dumps({"id": request["id"], "result": {"thread": thread, "bootGeneration": "a"}}))
        assert not params["includeTurns"] and not params["includeConversation"]
        request = json.loads(socket.recv())
        assert request["method"] == "thread/turns/list"
        assert request["params"]["ref"] == "fixture"
        assert request["params"]["itemTypes"] == ["messages"]
        assert 0 < request["params"]["windowBudgetBytes"] <= 65536
        # Each entry in features describes a different provider configuration.
        # Announce the change before the reply so the next read must negotiate
        # it even if the peer has yet to receive the closing frame.
        socket.send(json.dumps({"method": "evener/auth/updated", "params": {}}))
        result = {"data": [{"items": [{"type": "agentMessage", "text": "Ready."}]}],
                  "window": {"servedTurns": 1}, "bootGeneration": "a"}
    socket.send(json.dumps({"id": request["id"], "result": result}))


starts = []


def navigation(socket):
    init = json.loads(socket.recv())
    socket.send(json.dumps({"id": init["id"], "result": {"protocolVersion": "evener-appwire-v7"}}))
    assert json.loads(socket.recv())["method"] == "initialized"
    request = json.loads(socket.recv())
    params = request["params"]
    method = request["method"]
    def reply(result):
        socket.send(json.dumps({"id": request["id"], "result": result}))
    if method == "thread/start":
        starts.append(params)
        if len(starts) == 1:
            return  # lost acknowledgment
        return reply({"clientMutationId": params["clientMutationId"], "disposition": "replayed",
                      "thread": {"evener": {"ref": "box:created"}}})
    remote = method == "evener/host/request"
    if remote:
        assert params["host"] == "box"
        method, params = params["method"], params["params"]
    if method == "evener/projects/recent":
        return reply({"data": ["/box/new"] if remote else ["/archive/one", "/archive/two"]})
    if method == "evener/path/validate":
        assert params["kind"] == "dir"
        path = params["path"]
        return reply({"path": "/home/test" if path == "~" else path, "valid": path != "/archive/two"})
    if method == "evener/paths/complete":
        assert not params.get("includeFiles")
        prefix = params["prefix"]
        assert prefix in ["/home/test/", "/home/test/leaf with spaces/"]
        paths = [prefix+str(i) for i in range(6)]+[prefix+"leaf with spaces"]
        return reply({"data": paths[:params["limit"]] if prefix == "/home/test/" else []})
    if method == "model/list":
        assert remote and params["cwd"] in ["/git", "/box/new"]
        if params["cwd"] == "/box/new":
            from websockets.exceptions import ConnectionClosed
            try:
                socket.recv(timeout=2)
            except ConnectionClosed:
                return
            raise AssertionError("Reader kept model discovery open")
            return
        one = {"provider": "first", "model": "family/name"}
        two = {**one, "provider": "second"}
        off = {**one, "instanceDisabled": True, "provider": "off"}
        return reply({"data": [one, two, off], "recent": [off, two, {"provider":"stale", "model":"old"}]})
    assert method == "evener/navigation/read" and params["representationVersion"] == 3
    if params["resource"] == "section":
        approval = {"ref": "approve", "state": "active", "approval_pending": True}
        if params["section"] == "needs_you":
            rows = [approval, {"ref": "unseen", "state": "errored"}]
        else:
            assert params["section"] == "live"
            rows = [{"ref": "finished", "state": "awaiting"}, {"ref": "watch", "state": "idle", "armed_watch_count": 1},
                    {"ref": "busy", "state": "active", "wake_pending": True}, approval,
                    {"ref": "alarm", "state": "idle", "wake_pending": True}, {"ref": "job", "state": "idle", "running_job_count": 1}]
            rows += [{"ref": str(i), "state": "active"} for i in range(13)]
    elif params["resource"] == "catalog":
        assert params["catalog"] == "projects"
        rows = [{"key": "one", "name": "One", "working_dir": "/one"},
                {"key": "two", "working_dir": "/two", "sources": ["local", "box"]},
                {"key": "git:3", "working_dir": "/wrong", "members": [
                    {"source": "box", "working_dir": "/git"}, {"source": "local", "working_dir": "/clone"}]},
                {"key": "none"}, {"key": "five", "working_dir": "/five"},
                {"key": "six", "working_dir": "/six"}, {"key": "seven", "working_dir": "/seven"}]
        rows += [{"key": str(i), "working_dir": "/books/"+str(i)} for i in range(6)]
    else:
        assert params["resource"] == "project_page" and params["catalog"] == "projects"
        assert params["projectKey"] == "git:3"
        rows = [{"ref": params["tier"], "state": "ended"}]
    start = params["offset"]
    page = rows[start:start+min(12, params["limit"])]
    keys = [str(i) for i in range(len(page))]
    data = {"containers": [{"owner": {"kind": "resource_root"}, "children": keys}],
            "entities": [{"key": key, "value": row} for key, row in zip(keys, page)][::-1],
            "metadata": {"offset": start, "remaining": len(rows)-start-len(page)}}
    socket.send(json.dumps({"id": request["id"], "result": {"data": data}}))


paired = []


def paired_windows(socket):
    init = json.loads(socket.recv())
    socket.send(json.dumps({"id": init["id"], "result": {"protocolVersion": "evener-appwire-v7",
                              "features": {"speechTranscriptionV1": True}}}))
    assert json.loads(socket.recv())["method"] == "initialized"
    request = json.loads(socket.recv())
    if request["method"] == "evener/navigation/read":
        result = {"data": {"metadata": {"offset": 0}, "entities": [{"key": "book", "value": {"ref": "book"}}],
                           "containers": [{"owner": {"kind": "resource_root"}, "children": ["book"]}]}}
        socket.send(json.dumps({"id": request["id"], "result": result}))
        return
    subscribed = bool(request["params"].get("subscribe"))
    paired.append(subscribed)
    for i, identity in enumerate(("one", "two")):
        if i:
            request = json.loads(socket.recv())
        assert request["method"] == "thread/read" and request["id"] == 2+i*2
        assert bool(request["params"].get("subscribe")) == subscribed
        socket.send(json.dumps({"id": request["id"], "result": {
            "thread": {"evener": {"ref": "book", "instanceId": identity}}}}))
        turn = json.loads(socket.recv())
        assert turn["method"] == "thread/turns/list" and turn["id"] == request["id"]+1
        if i and subscribed:
            socket.send(json.dumps({"method": "history/updated", "params": {"ref": "book"}}))
        socket.send(json.dumps({"id": turn["id"], "result": {"window": {"servedTurns": 0}, "data": []}}))


with serve(paired_windows, "127.0.0.1", 0) as rpc:
    threading.Thread(target=rpc.serve_forever, daemon=True).start()
    subprocess.run([sys.argv[1], "paired-windows", str(rpc.socket.getsockname()[1])],
                   check=True, timeout=12)
    assert paired == [False, True]


windows = []


def window_server(socket):
    init = json.loads(socket.recv())
    socket.send(json.dumps({"id": init["id"], "result": {"protocolVersion": "evener-appwire-v7"}}))
    assert json.loads(socket.recv())["method"] == "initialized"
    ids = []
    windows.append(ids)
    from websockets.exceptions import ConnectionClosed
    try:
        while True:
            frame = socket.recv()
            request = json.loads(frame)
            assert request["method"] == "thread/turns/list"
            assert request["id"] not in ids
            ids.append(request["id"])
            error = sum(map(len, windows)) == 3
            payload = {"error": {"code": -32014}} if error else {"result": {"data": []}}
            socket.send(json.dumps({"id": request["id"], **payload}))
    except ConnectionClosed:
        return


with serve(window_server, "127.0.0.1", 0) as windows_hub:
    threading.Thread(target=windows_hub.serve_forever, daemon=True).start()
    subprocess.run([sys.argv[1], "windows", str(windows_hub.socket.getsockname()[1])],
                   check=True, timeout=12)
    assert sum(map(len, windows)) == 4


with serve(navigation, "127.0.0.1", 0) as nav:
    threading.Thread(target=nav.serve_forever, daemon=True).start()
    with TemporaryDirectory() as drafts:
        subprocess.run([Path(sys.argv[1]).resolve(), str(nav.socket.getsockname()[1])],
                       check=True, timeout=12, cwd=drafts)
    assert len(starts) == 2 and starts[0] == starts[1]
    launch = starts[0]
    assert (launch["source"], launch["cwd"]) == ("box", "/git")
    assert (launch.get("modelProvider"), launch.get("model")) == ("second", "family/name")
    assert launch["clientMutationId"] and launch["input"] == [{"type": "text", "text": "Try this checkout"}]


with serve(appwire, "127.0.0.1", 0) as rpc, HTTPServer(("127.0.0.1", 0), Hub) as server:
    server.received = []
    threading.Thread(target=rpc.serve_forever, daemon=True).start()
    threading.Thread(target=server.serve_forever, daemon=True).start()
    server.cancelled = []
    reader, server.signal = os.pipe()
    try:
        subprocess.run([sys.argv[1], str(server.server_port), str(rpc.socket.getsockname()[1])],
                       check=True, stdin=reader, timeout=12)
    finally:
        os.close(reader)
        os.close(server.signal)
    server.shutdown()
    assert server.cancelled == [5, 6]
    assert server.received == [b"\0\x04"*480000] + [bytes([n])*3200 for n in (0, 1, 2, 3, 4, 5, 6, 0)]


token = speech_token("fixture")
assert token != "fixture"
with service(token, None, "test-key", reader="127.0.0.1") as server:
    assert not server.verify_request(None, ("127.0.0.2", 4567))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    with patch("dictation.lunaroute", return_value="Testing dictation.") as run:
        conn = HTTPConnection(*server.server_address, timeout=3)
        conn.request("POST", "/final", b"\0\x04"*480000, {"Authorization": "Bearer "+token})
        response = conn.getresponse()
        assert response.status == 200 and json.load(response)["text"] == "Testing dictation."
        conn.close()
        run.assert_called_once_with(b"\0\x04"*480000, "test-key")
        for target, key, status in [("/partial", token, 400), ("/final", "fixture", 403)]:
            conn = HTTPConnection(*server.server_address, timeout=3)
            conn.request("POST", target, b"\0\x04"*800, {"Authorization": "Bearer "+key})
            assert conn.getresponse().status == status
            conn.close()
        assert run.call_count == 1
    server.shutdown()
print("Reader voice authorization, PCM limits, HTTP status, cancellation and final submission passed")
