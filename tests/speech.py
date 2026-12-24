"""Exercise the local Hub companion and inspect a synthetic LunaRoute request."""
import io
import json
import sys
import threading
import wave
from email.parser import BytesParser
from email.policy import default
from http.client import HTTPConnection
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from dictation import service, lunaroute

samples = Path(sys.argv[1]).read_bytes()


def gateway(request, timeout):
    assert request.full_url == "https://gw.lunaroute.com/v1/audio/transcriptions"
    assert request.get_header("Lunaroute-api-key") == "test-key"
    header = "Content-Type: " + request.get_header("Content-type") + "\r\n\r\n"
    parts = BytesParser(policy=default).parsebytes(header.encode() + request.data)
    fields = {part.get_param("name", header="content-disposition"): part.get_payload(decode=True)
              for part in parts.iter_parts()}
    assert set(fields) == {"model", "file", "response_format"}
    assert fields["model"] == b"whisper-large-v3" and fields["response_format"] == b"json"
    with wave.open(io.BytesIO(fields["file"])) as stream:
        assert stream.getframerate() == 16000 and stream.getnchannels() == 1
        assert stream.readframes(stream.getnframes()) == samples
    return io.BytesIO(b'{"text":"field test"}')


assert lunaroute(samples, "test-key", gateway) == "field test"
with service("fixture", sys.argv[2], None) as server:
    threading.Thread(target=server.serve_forever, daemon=True).start()

    def post(data, path="/final", token="fixture", status=200):
        conn = HTTPConnection(*server.server_address, timeout=20)
        conn.request("POST", path, data, headers={"Authorization": "Bearer " + token})
        reply = conn.getresponse()
        assert reply.status == status
        return json.loads(reply.read())["text"] if status == 200 else None

    post(samples, token="unpaired", status=403)
    post(b"a", status=400)
    assert not post(bytes(len(samples)))
    assert post(samples[:80000], "/partial")
    final = post(samples).lower()
    assert "latest message" in final and "field test" in final, final
    print("Local speech, silence, authorization and LunaRoute WAV contract passed")
    server.shutdown()
