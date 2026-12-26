#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
root=$(mktemp -d)
trap 'rm -rf "$root"' EXIT
font=vendor/metalio/tools/firmware-pocket-skill/metalio-plus-firmware/skills/font-support/components/plus_font
sodium=build-host/sodium/install
c++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer \
    -I main -I main/books -I "$font/include" -I "$sodium/include" -DFREEINK_DEVICE_EEGO_A4=1 \
    -DEEGO_A4_CARD_FONTS=1 -DEEGO_A4_INSTALL_FONTS=1 "-DFONT_ROOT=\"$root\"" \
    ports/tests/card_fonts.cc main/packed.cc main/generated/a4.cc "$font/plus_font.cc" \
    build-host/codec.o "$sodium/lib/libsodium.a" -o build-host/card-fonts
build-host/card-fonts "$root"
