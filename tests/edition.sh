#!/bin/sh
set -eu
root=$(pwd)
test_name=${2:-Edition}
export METALIO_TEST="$root/build-host/edition-test"
if [ "$test_name" = Offline ]; then export METALIO_TEST="$root/build-host/offline-test"; fi
if [ "$test_name" = Portable ]; then export METALIO_TEST="$root/build-host/desk-test"; fi
cd "$1"
overlay=$(mktemp)
trap 'rm -f "$overlay"' EXIT
python3 - "$root" >"$overlay" <<'PY'
import json, sys
from pathlib import Path
print(json.dumps({"Replace": {str(Path.cwd()/"internal/api/metalio_test.go"):sys.argv[1]+"/tests/edition_test.go"}}))
PY
go test -overlay="$overlay" -count=1 -run "^TestMetalio${test_name}$" ./internal/api
