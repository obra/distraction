"""Exercise live launcher isolation without making a claim on a real Hub."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
from live_hub import settings, run_reader

assert settings("100.64.1.2", "http://[::1]:9180/") == ("100.64.1.2", 9180)
for ip, endpoint in [("192.0.2.9", "http://127.0.0.1:9180"), ("100.65.1.7", "http://other:9180")]:
    try:
        settings(ip, endpoint)
    except ValueError:
        continue
    raise AssertionError("Accepted an endpoint outside the Mac Hub")
binary = root / "build-host/simulator"
blocked = subprocess.run([binary, "--live"], env=dict(os.environ, METALIO_CHECK="1",
                         SDL_VIDEODRIVER="dummy"), input=b"100.64.1.2 9180 31400 0 test-only\n", timeout=4)
assert blocked.returncode != 0

with tempfile.TemporaryDirectory() as tmp:
    probe = Path(tmp) / "probe"
    probe.write_text(f"""#!{sys.executable}
import os, sys
from pathlib import Path
assert 'LUNAROUTE_API_KEY' not in os.environ
assert sys.argv[1:] == ['--live']
host, hub, voice, cloud, credential = input().split()
assert host == '100.65.1.7' and hub == '9180' and voice == '31400'
assert cloud == '1' and credential == 'test-speech-only'
Path('draft').touch()
Path(sys.argv[0]).with_name("workspace").write_text(str(Path.cwd()))
""")
    probe.chmod(0o700)
    os.environ["LUNAROUTE_API_KEY"] = "test-only"
    run_reader(probe, "100.65.1.7", 9180, 31400, True, "test-speech-only")
    assert not Path((Path(tmp) / "workspace").read_text()).exists()
print("Live endpoint, automation guard, voice credential and workspace isolation passed")
