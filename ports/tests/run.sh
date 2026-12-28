#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build-host
make assets
components=ports/managed_components
if [ ! -d "$components/espressif__libsodium" ]; then components=managed_components; fi
font=vendor/metalio/tools/firmware-pocket-skill/metalio-plus-firmware/skills/font-support/components/plus_font
flags="-std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer"
cc -std=c99 -c vendor/qr/c/qrcodegen.c -o build-host/folio-qr.o
c++ $flags -I main -I ports/main -I vendor/qr/c -I "$font/include" ports/tests/controls.cc ports/main/folio.cc \
  "$font/plus_font.cc" main/generated/reading.cc build-host/folio-qr.o -o build-host/folio-test
build-host/folio-test
c++ $flags -I ports/main ports/tests/board.cc -o build-host/board-test
build-host/board-test
make SODIUM_SRC="$PWD/$components/espressif__libsodium/libsodium" build-host/sodium/install/lib/libsodium.a build-host/codec.o
wifi=vendor/metalio/tools/firmware-pocket-skill/metalio-plus-firmware/skills/pocket-integration/assets/wifi-standard
c++ $flags -I main -I ports/main -I "$wifi" ports/tests/link.cc main/network.cc -o build-host/link-test
build-host/link-test
sodium=build-host/sodium/install
json=$components/espressif__cjson/cJSON
cc -std=c99 -c "$json/cJSON.c" -o build-host/folio-json.o
cc -std=c99 -c vendor/md4c/src/md4c.c -o build-host/folio-md.o
case "${BOARD:-a4}" in
    a4)
        target="-DEEGO_A4_TRIAL=1 -DFREEINK_DEVICE_EEGO_A4=1 -DFREEINK_DEVICE_X4=0 -DEVENER_PACKED_ASSETS -DPUGIXML_NO_XPATH"
        c++ $flags -I ports/main ports/tests/refresh.cc -o build-host/a4-refresh
        build-host/a4-refresh
        c++ $flags -DEEGO_A4_GRAY_CHECK -I ports/main ports/tests/gray.cc -o build-host/a4-masks
        build-host/a4-masks
        python3 -B ports/tests/bitmap_fonts.py
        sh ports/tests/card_fonts.sh
        make build-host/images.o build-host/xml.o
        cmake -S main/books/fonts -B build-host/a4-type -DCMAKE_BUILD_TYPE=Release -DBOOK_OUTLINES_ONLY=ON
        cmake --build build-host/a4-type --parallel 4
        layout="-I vendor/freetype/include -I vendor/pugixml/src main/books/type.cc main/books/epub.cc
            main/books/layout.cc main/books/pictures.cc main/generated/a4.cc main/packed.cc
            build-host/images.o build-host/xml.o build-host/a4-type/libbook_type.a"
        c++ $flags $target -DEEGO_A4_CARD_FONTS=1 -I "$sodium/include" -I main -I main/books -I "$font/include" \
            ports/tests/glyphs.cc $layout main/generated/railway.cc "$font/plus_font.cc" build-host/codec.o \
            "$sodium/lib/libsodium.a" -o build-host/glyphs-test
        build-host/glyphs-test
        python3 -B ports/tests/illustrations.py
        c++ $flags $target -I "$sodium/include" -I main -I main/books -I "$font/include" \
            ports/tests/pictures.cc $layout main/generated/railway.cc "$font/plus_font.cc" build-host/codec.o \
            "$sodium/lib/libsodium.a" -o build-host/pictures-test
        build-host/pictures-test
        c++ $flags -O2 $target -DEEGO_A4_OPTICS=1 -I ports/main -I "$sodium/include" -I main -I main/books -I "$font/include" \
            ports/tests/progressive.cc $layout main/generated/railway.cc "$font/plus_font.cc" build-host/codec.o \
            "$sodium/lib/libsodium.a" -o build-host/a4-progressive
        build-host/a4-progressive
        c++ $flags $target -DEEGO_A4_OPTICS=1 -I ports/main -I "$sodium/include" -I main -I main/books -I "$font/include" \
            ports/tests/optics.cc $layout main/generated/railway.cc "$font/plus_font.cc" build-host/codec.o \
            "$sodium/lib/libsodium.a" -o build-host/a4-optics
        mkdir -p build-host/targets
        build-host/a4-optics build-host/targets
        books="$layout ports/main/home.cc ports/main/settings.cc ports/main/newspaper.cc ports/main/books.cc main/books/library.cc main/books/catalog.cc" ;;
    x4) target="-DFREEINK_DEVICE_X4=1"; books="ports/main/volume.cc main/generated/reading.cc" ;;
    *) echo "Set BOARD to a4 or x4" >&2; exit 1 ;;
esac
program=build-host/desk-test
if [ "${1:-}" = simulator ]; then
    [ "${BOARD:-a4}" = a4 ] || exit 1
    program=build-host/a4-simulator
    flags="$flags -DA4_SIMULATOR $(sdl2-config --cflags)"
    c++ $flags -I main -I "$json" ports/tests/live.cc -o build-host/a4-live-test
    build-host/a4-live-test
    set -- ports/tests/interactive.cc $(sdl2-config --libs)
fi
c++ $flags $target "-DPOCKETLINK_DEVICE_NAME=\"distraction-${BOARD:-a4}\"" -DEDITION_HOST='"100.64.0.8"' -DEDITION_SITE='"edition.example"' -I main -I main/books -I ports/main -I tools -I vendor/qr/c -I "$font/include" -I "$wifi" -I "$json" -I "$sodium/include" -I vendor/md4c/src \
  ports/tests/desk.cc ports/main/folio.cc ports/main/desk.cc main/generated/railway.cc $books \
  "$font/plus_font.cc" main/reader.cc main/pairing.cc main/wire.cc main/edition.cc main/archive.cc main/edition_sync.cc main/markdown.cc tools/draft.cc \
  build-host/folio-json.o build-host/folio-md.o build-host/folio-qr.o build-host/codec.o "$sodium/lib/libsodium.a" "$@" -o "$program"
if [ "$program" = build-host/a4-simulator ]; then exit 0; fi
build-host/desk-test
if [ -n "${EDITION_SOURCE:-}" ]; then sh tests/edition.sh "$EDITION_SOURCE" Portable; fi
if [ -n "${EVENER_SOURCE:-}" ]; then bash tests/disposable.sh desk-test; fi
