"""Exercise the Mac live launcher using fictional services and no real credentials."""
from pathlib import Path
import sys
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from a4_live import approval, configuration, login, launch

# Both launch modes must enter the read-only client and keep secrets off argv.
for plus in (True,False):
    for check in (True,False):
        with patch('a4_live.subprocess.run') as process:
            launch('private services',plus,check)
            args = process.call_args.args[0]
            assert args[0].name == ('simulator' if plus else 'a4-simulator')
            mode = '--browse' if plus else '--live'
            assert args[1:] == [mode + ('-check' if check else '')]
            assert process.call_args.kwargs['input'] == b'private services'

peer = "demo.example.ts.net"
start = dict(device_code="secret", user_code="X2BC-DA45", expires_in=30, interval=1,
             verification_uri_complete="https://untrusted.invalid/device")
assert approval(peer, start) == "https://demo.example.ts.net/device?code=X2BC-DA45"
for bad in ("AAA", "X2BC-DA45&more=1"):
    try:
        approval(peer, dict(start, user_code=bad))
    except ValueError:
        continue
    raise AssertionError("Unexpected Edition approval code")

with patch("a4_live.request", side_effect=[
        (200, start), (400, {"error":"authorization_pending"}), (400, {"error":"slow_down"}),
        (200, {"token_type":"Bearer", "access_token":"edition-only"})]), \
     patch("a4_live.time.sleep") as sleep, patch("a4_live.webbrowser.open", return_value=True) as show:
    assert login("100.67.1.2", peer) == "edition-only"
    show.assert_called_once_with(approval(peer, start))
    assert [c.args[0] for c in sleep.call_args_list] == [1,1,6]

mac = "100.65.1.5"
server = "100.67.1.2"
url = "http://127.0.0.1:9180"
assert configuration(mac, url, "hub-only", server, "edition-only").split() == [
    mac, "9180", "hub-only", server, "edition-only"]
for values in [(mac, "http://example.org:9180", "h", server, "e"),
               (mac, url, "h", "192.0.2.1", "e"), (mac, url, "", server, "e"),
               (mac, url, "h", mac, "e"), (mac, url, "h", server, "h"),
               (mac, url, "h", server, "x\ny")]:
    try:
        configuration(*values)
    except ValueError:
        continue
    raise AssertionError("Unsafe Mac service configuration")
print("Edition approval, polling and separate Mac service settings passed")
