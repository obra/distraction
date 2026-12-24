# Third-party notices

The [MIT license](LICENSE) covers original Distraction code. Upstream code, patch context, fixtures and fonts retain their own terms. The [submodule list](.gitmodules) and [ESP component lockfile](dependencies.lock) identify the build inputs.

## Board and display

Thanks to [CloudZao](vendor/metalio) for the Metalio Plus board support, power handling, fonts and Wi-Fi components. [Frontlight, touch and panel settings](main/plus-settings.patch) and [Wi-Fi reconnection](main/wifi-target.patch) adapt the starter. Its [MIT notice](vendor/metalio/LICENSE) covers the vendor’s own work.

The vendor’s [driver provenance](vendor/metalio/tools/firmware-pocket-skill/metalio-plus-firmware/skills/license-compliance/licenses/driver-origin.md) distinguishes EPDiy-derived code under LGPL-3.0 and grayscale waveform material © 2026 mindreset under Apache-2.0. The [LCD clock patch](trial/lcd-group.patch) targets the EPDiy driver. The [ink patch](main/ink.patch) adjusts the Plus waveform using [FreeInk’s panel research](books.md#managing-ghosting). See the vendor’s [license texts](vendor/metalio/tools/firmware-pocket-skill/metalio-plus-firmware/skills/license-compliance/licenses) and [ESP-IDF](https://github.com/espressif/esp-idf/tree/fff9895c82d744c7237be8847347bdd1b07c6643) for the underlying sources and notices.

The [A4 and X4 ports](ports/README.md) use the [FreeInk SDK](https://github.com/Free-Ink/freeink-sdk/tree/3b5b9b60ec6ef086498862cbbd8784c8eeda6c80), copyright © 2026 FreeInk. Its [license](vendor/freeink-sdk/LICENSE) and [notices](vendor/freeink-sdk/NOTICE) credit the Open X4 E-Paper Contributors and describe the individual components. The [A4 touch controller table](https://github.com/Free-Ink/freeink-sdk/blob/3b5b9b60ec6ef086498862cbbd8784c8eeda6c80/libs/hardware/InputManager/src/gsl/EegoA4GslFirmware.h) comes from the stock firmware. Confirm redistribution rights for that material before sharing an A4 binary.

Before distributing a linked firmware image, review the license of each component, including the source, notices and relinking materials described in the driver notes.

## Networking and pairing

- Cameron Malone’s [MicroLink 2.3.0](https://components.espressif.com/components/camm2325/microlink/versions/2.3.0/readme) supplies the independent Tailscale client. The [coordination](main/microlink/ml_coord.patch), [WireGuard manager](main/microlink/ml_wg_mgr.patch) and [Edition peer](main/edition-peers.patch) patches adapt MicroLink for Taildrop and multiple services. Its component LICENSE includes additional provenance and trademark notices.
- The [chirp patch](main/chirp-erasure.patch) adapts the [Evener Playdate sound decoder](https://github.com/prime-radiant-inc/evener-client-playdate/blob/ce0e02089e5fef91630357e77c342f16be90ef8d/src/chirp.c). The decoder comes from a separate checkout.
- [tests/tailnet.json](tests/tailnet.json) combines the “tailnet IPv4 with the longest credential” case in EvenerKit’s [pairing and invitation fixtures](https://github.com/prime-radiant-inc/evener/tree/bd14b037e67310154c0b9a179b25c0b5f11366ee/ios/Packages/EvenerKit/Tests/HubPairingTests/Fixtures). Its two secret keys are synthetic repeated bytes from the [test generator](https://github.com/prime-radiant-inc/evener/blob/bd14b037e67310154c0b9a179b25c0b5f11366ee/cmd/evener-hub/device_pairing_vectors_test.go). The `envelope_spaced_credential` and `envelope_oversized_credential` fields are negative test cases for invalid credentials. Never use these vectors as credentials. This project grants no rights to upstream Evener or Playdate material.
- The ESP component manager also supplies cJSON and libsodium. The [desktop relay tests](tests/relay/go.mod) use Tailscale’s Go modules and their dependencies. Consult each dependency’s own notices.

## Books and typography

[Font notices and SIL Open Font License 1.1](fonts/OFL.txt) accompany the reading faces. The [bitmap packs](tools/typefaces.py) use Adobe Source Serif 4, Schibsted Grotesk, JetBrains Mono, [Literata](https://github.com/google/fonts/tree/ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9/ofl/literata) and [Atkinson Hyperlegible Next](https://github.com/google/fonts/tree/ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9/ofl/atkinsonhyperlegiblenext). Literata.ttf and Atkinson.ttf are static Latin subsets of those two variable fonts. The [reproduction instructions](books.md#font-and-image-sources) give the source files and weights. [Grotesk.ttf and Japanese.ttf](tools/reader_fonts.py) are derived from Schibsted Grotesk and [Noto Sans JP](https://github.com/google/fonts/tree/ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9/ofl/notosansjp). Noto Sans JP and the vendor's [Plus Mono Sans](vendor/metalio/tools/firmware-pocket-skill/metalio-plus-firmware/skills/font-support/licenses/OFL.txt) carry the Adobe 2014–2021 notice with reserved font name “Source”.

Portions of this software are copyright © 2026 The FreeType Project (www.freetype.org). All rights reserved. See the [FreeType Project License](vendor/freetype/docs/FTL.TXT).

The reader uses [miniz](vendor/miniz/LICENSE), [pugixml](vendor/pugixml/LICENSE.md), [stb_image](vendor/stb/LICENSE), [ChaN’s TJpgDec](vendor/tjpgd/src/tjpgd.c) and [pngle](vendor/pngle/LICENSE). A [local patch](main/books/png.patch) connects pngle to the reader's inflater and uses an unsigned shift. The UI also uses [MD4C](vendor/md4c/LICENSE.md) and [Project Nayuki’s QR Code generator](vendor/qr/c/qrcodegen.c).

## MIT notices for upstream patch sources

Copyright (c) 2025 Shenzhen Xinzhi Future Technology Co., Ltd.

Copyright (c) 2025 Project Contributors

Copyright (c) 2025-2026 Cameron Malone

Copyright (c) 2019 kikuchan

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
