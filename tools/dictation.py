"""Run alongside the Mac Hub or the disposable fixture. Dictation never dispatches AppWire input."""
import hmac
import io
import json
import secrets
import wave
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.request import Request, urlopen

import numpy as np
from faster_whisper import WhisperModel


def lunaroute(pcm, key, send=urlopen):
    wav = io.BytesIO()
    with wave.open(wav, "wb") as audio:
        audio.setparams((1, 2, 16000, 0, "NONE", ""))
        audio.writeframes(pcm)
    boundary = secrets.token_hex(20)
    parts = [
        b'Content-Disposition: form-data; name="model"\r\n\r\nwhisper-large-v3',
        b'Content-Disposition: form-data; name="response_format"\r\n\r\njson',
        b'Content-Disposition: form-data; name="file"; filename="voice.wav"\r\nContent-Type: audio/wav\r\n\r\n'
        + wav.getvalue(),
    ]
    marker = b"--" + boundary.encode()
    body = b"".join(marker + b"\r\n" + part + b"\r\n" for part in parts) + marker + b"--\r\n"
    request = Request("https://gw.lunaroute.com/v1/audio/transcriptions", body, headers={
        "Content-Type": "multipart/form-data; boundary=" + boundary,
        "LUNAROUTE-API-KEY": key,
    })
    with send(request, timeout=20) as response:
        return json.load(response)["text"].strip()


def speech_token(hub_token):
    if not hub_token:
        raise ValueError("Missing Hub credential")
    return hmac.digest(hub_token.encode(), b"Evener Metalio dictation v1", "sha256").hex()


def service(token, model_dir, cloud_key, *, address=("127.0.0.1", 0), reader=None):
    if reader:
        if not cloud_key:
            raise ValueError("Reader dictation requires LunaRoute")
    else:
        model = WhisperModel(model_dir, device="cpu", compute_type="int8", local_files_only=True)

    class Companion(HTTPServer):
        def verify_request(self, request, client_address):
            return reader is None or client_address[0] == reader

    class Speech(BaseHTTPRequestHandler):
        timeout = 10

        def log_message(self, *args):
            pass

        def do_POST(self):
            if not hmac.compare_digest(self.headers.get("Authorization", ""), "Bearer " + token):
                return self.send_error(403)
            length = self.headers.get("Content-Length", "")
            if reader and self.path != "/final":
                return self.send_error(400)
            if (self.path not in ("/partial", "/final") or not length.isdecimal()
                    or len(length) > 6 or not 0 < int(length) <= 960000 or int(length) % 2):
                return self.send_error(400)
            pcm = self.rfile.read(int(length))
            if len(pcm) != int(length):
                return self.send_error(400)
            try:
                audio = np.frombuffer(pcm, dtype="<i2").astype(np.float32) / 32768
                text = ""
                if np.max(np.abs(audio)) > 0.005:
                    if self.path == "/final" and cloud_key:
                        text = lunaroute(pcm, cloud_key)
                    else:
                        segments, _ = model.transcribe(audio, beam_size=1, language="en", vad_filter=True)
                        text = "".join(segment.text for segment in segments).strip()
                body = json.dumps({"text": text}, ensure_ascii=False).encode()
            except Exception:
                return self.send_error(502)
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

    return Companion(address, Speech)
