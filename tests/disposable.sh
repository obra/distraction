#!/bin/bash
# The local Hub owns the test invitation. Only its isolated operator can approve it.
set -euo pipefail
root="$PWD/build-host"
asr_key=""
if [[ "$1" == simulator && "${METALIO_ASR:-}" == lunaroute && -z "${METALIO_CHECK:-}" ]]; then
    asr_key="${LUNAROUTE_API_KEY:-}"
fi
unset LUNAROUTE_API_KEY
tools="$PWD/tests"
repo_root="$(cd "${EVENER_SOURCE:-../prime-radiant/evener}" && pwd)"
SCRIPT_NAME=metalio-reader
. "$repo_root/scripts/lib/e2e-lib.sh"
(
    cd "$repo_root"
    go build -o "$root/evener" ./cmd/evener
    go build -o "$root/fakellm" ./test/e2e/fakellm/cmd
    go build -o "$root/providers-toml" ./test/e2e/providers/cmd
)
python="$root/fixture/bin/python"
export EVENER_ROOT="$repo_root"
if [[ "$1" == simulator ]]; then
    python="$root/voice/bin/python"
    [[ -f "$MODEL/model.bin" ]] || { echo "Set MODEL to a local faster-whisper checkpoint." >&2; exit 1; }
else
    if [[ ! -x "$python" ]]; then uv venv "$root/fixture"; fi
    uv pip install --quiet --python "$python" 'websockets>=15,<17'
fi
run=$(mktemp -d /tmp/metalio-hub.XXXXXX)
touch "$run/metalio.fixture"
# The shared cleanup function calls exit 0. Keep the test's exit status.
trap '(cd / && e2e_stop_run "$run" metalio.fixture "$run/hub.pid" "$run/fake.pid")' EXIT
cp "$root/evener" "$root/fakellm" "$run/"
e2e_isolate_home "$run"
mkdir "$run/Workspace"
cd "$run/Workspace"
"$run/fakellm" --hold 550ms --rounds 1 127.0.0.1:0 >"$run/fake.log" 2>&1 &
fake=$!
echo "$fake" >"$run/fake.pid"
e2e_wait_for_port "$run/fake.log" "$fake" fakellm
export EVENER_PROVIDERS_CONFIG="$HOME/.config/evener/providers.toml"
"$root/providers-toml" --out "$EVENER_PROVIDERS_CONFIG" --default fake \
    --base-url "http://127.0.0.1:$e2e_port/v1" --api-key fakellm-not-a-secret --session-affinity-headers
EVENER_MODEL=fake/fake-test-model "$run/evener" hub -addr 127.0.0.1:0 -evener "$run/evener" >"$run/hub.log" 2>&1 &
hub=$!
echo "$hub" >"$run/hub.pid"
e2e_wait_for_port "$run/hub.log" "$hub" hub
LUNAROUTE_API_KEY="$asr_key" "$python" -Bu "$tools/operator_hub.py" "$e2e_port" "$root/$1"
