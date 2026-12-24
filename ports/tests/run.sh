#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build-host
font=vendor/metalio/tools/firmware-pocket-skill/metalio-plus-firmware/skills/font-support/components/plus_font
flags="-std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer"
cc -std=c99 -c vendor/qr/c/qrcodegen.c -o build-host/folio-qr.o
c++ $flags -I main -I ports/main -I vendor/qr/c -I "$font/include" ports/tests/controls.cc ports/main/folio.cc \
  "$font/plus_font.cc" main/generated/reading.cc build-host/folio-qr.o -o build-host/folio-test
build-host/folio-test
c++ $flags -I ports/main ports/tests/board.cc -o build-host/board-test
build-host/board-test
make assets build-host/sodium/install/lib/libsodium.a build-host/codec.o
wifi=vendor/metalio/tools/firmware-pocket-skill/metalio-plus-firmware/skills/pocket-integration/assets/wifi-standard
c++ $flags -I main -I ports/main -I "$wifi" ports/tests/link.cc main/network.cc -o build-host/link-test
build-host/link-test
sodium=build-host/sodium/install
json=managed_components/espressif__cjson/cJSON
cc -std=c99 -c "$json/cJSON.c" -o build-host/folio-json.o
cc -std=c99 -c vendor/md4c/src/md4c.c -o build-host/folio-md.o
c++ $flags -DPOCKETLINK_DEVICE_NAME='"distraction-a4"' -DEDITION_HOST='"100.64.0.8"' -DEDITION_SITE='"edition.example"' -I main -I main/books -I ports/main -I tools -I vendor/qr/c -I "$font/include" -I "$wifi" -I "$json" -I "$sodium/include" -I vendor/md4c/src \
  ports/tests/desk.cc ports/main/folio.cc ports/main/desk.cc ports/main/volume.cc main/generated/railway.cc main/generated/reading.cc \
  "$font/plus_font.cc" main/reader.cc main/pairing.cc main/wire.cc main/edition.cc main/archive.cc main/edition_sync.cc main/markdown.cc tools/draft.cc \
  build-host/folio-json.o build-host/folio-md.o build-host/folio-qr.o build-host/codec.o "$sodium/lib/libsodium.a" -o build-host/desk-test
build-host/desk-test
if [ -n "${EDITION_SOURCE:-}" ]; then sh tests/edition.sh "$EDITION_SOURCE" Portable; fi
if [ -n "${EVENER_SOURCE:-}" ]; then bash tests/disposable.sh desk-test; fi
