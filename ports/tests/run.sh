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
