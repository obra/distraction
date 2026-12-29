SKILLS := vendor/metalio/tools/firmware-pocket-skill/metalio-plus-firmware/skills
HAL := $(SKILLS)/firmware-build/assets/plus-app-base/components/plus_hal
FONT := $(SKILLS)/font-support
WIFI := $(SKILLS)/pocket-integration/assets/wifi-standard
QR := vendor/qr/c
MD := vendor/md4c/src
HOST := build-host
PANEL := main/panel.cc $(FONT)/components/plus_font/plus_font.cc main/generated/body/font.cc main/generated/reading.cc
CXXFLAGS := -std=c++20 -Wall -Wextra -Werror -I main -I $(HAL)/include -I $(WIFI) -I $(QR) -I $(MD) -I $(FONT)/components/plus_font/include
SANITIZE := -fsanitize=address,undefined -fno-omit-frame-pointer

.PHONY: firmware test assets
firmware: assets
	idf.py build

.PHONY: trial trial-check
trial: assets
	cmake -S . -B build-trial -G Ninja -DSDKCONFIG="$(abspath build-trial/sdkconfig)" -DEVENER_TRIAL=ON -DEVENER_EDITION_CHECK=OFF
	cmake --build build-trial --target app partition-table

trial-check: trial
	$(MAKE) test CXX="$(CXX) -DEVENER_TRIAL"
	python3 -B tests/trial.py "$(BACKUP)" $(if $(OUTPUT),--output "$(OUTPUT)")

main/generated/pngle.inc: vendor/pngle/src/pngle.c main/books/png.patch
	mkdir -p $(@D)
	patch -s -i main/books/png.patch -o $@ $<

main/generated/tjpgdcnf.h: vendor/tjpgd/src/tjpgdcnf.h Makefile
	mkdir -p $(@D)
	sed 's/^#define JD_FASTDECODE[[:space:]].*/#define JD_FASTDECODE 2/' $< > $@

main/generated/tjpgd.h: vendor/tjpgd/src/tjpgd.h main/generated/tjpgdcnf.h
	cp $< $@

assets: main/generated/tjpgd.h main/generated/pngle.inc main/generated/railway.cc main/generated/body/font.cc main/generated/app_assets.h main/generated/reading.cc main/generated/packed.cc main/generated/a4.cc

main/generated/a4.cc: tools/typefaces.py main/generated/app_assets.h fonts/OFL.txt $(wildcard fonts/a4/*.ntf.zlib fonts/*.ttf)
	python3 -B $< --a4 --packed

main/generated/packed.cc: tools/typefaces.py main/generated/app_assets.h fonts/OFL.txt $(wildcard fonts/*.ntf.zlib fonts/*.ttf)
	python3 -B $< --packed

main/generated/reading.cc: tools/typefaces.py fonts/OFL.txt $(wildcard fonts/*.ntf.zlib)
	python3 -B $<

main/generated/body/font.cc: $(FONT)/scripts/prepare_font.py
	python3 -B $< --size 32 --weight 500 --output $(@D)

main/generated/app_assets.h: tools/app_assets.h tools/power.cc main/screen.h $(PANEL)
	mkdir -p main/assets $(HOST)
	$(CXX) $(CXXFLAGS) tools/power.cc $(PANEL) -o $(HOST)/power
	$(HOST)/power
	cp tools/app_assets.h $@

test: assets packed-check
	mkdir -p $(HOST)
	$(CXX) $(CXXFLAGS) $(SANITIZE) -I $(HAL) -isystem $(HAL)/../epdiy tests/ink.cc -o $(HOST)/ink
	$(HOST)/ink
	$(CXX) $(CXXFLAGS) $(SANITIZE) tests/typefaces.cc $(FONT)/components/plus_font/plus_font.cc main/generated/reading.cc -o $(HOST)/typefaces
	$(HOST)/typefaces
	$(CC) -std=c99 $(SANITIZE) -c $(QR)/qrcodegen.c -o $(HOST)/qr.o
	$(CC) -std=c99 $(SANITIZE) -c $(MD)/md4c.c -o $(HOST)/md4c.o
	$(CXX) $(CXXFLAGS) -I $(HAL) $(SANITIZE) tests/test.cc tests/settings.cc main/screen.cc main/markdown.cc main/network.cc \
	    $(PANEL) $(HOST)/qr.o $(HOST)/md4c.o -o $(HOST)/test
	$(HOST)/test
	python3 -B tests/trial_log.py
	python3 -B tests/relay.py

SODIUM := $(HOST)/sodium/install
SODIUM_SRC := $(abspath managed_components/espressif__libsodium/libsodium)
JSON := managed_components/espressif__cjson/cJSON
HUB := main/pairing.cc
HUBFLAGS := -I $(SODIUM)/include -I $(JSON) -I main/books
HUBLIB := $(SODIUM)/lib/libsodium.a

$(HUBLIB): $(SODIUM_SRC)/configure
	mkdir -p $(HOST)/sodium
	cd $(HOST)/sodium && sh "$(SODIUM_SRC)/configure" --disable-shared --disable-dependency-tracking --prefix="$(abspath $(SODIUM))" && $(MAKE) install

.PHONY: hub-test
hub-test: $(HUBLIB)
	$(CXX) $(CXXFLAGS) $(HUBFLAGS) $(SANITIZE) tests/sound_trial.cc $(HUBLIB) -o $(HOST)/sound-trial
	$(HOST)/sound-trial
	$(CC) -std=c99 $(SANITIZE) -c $(JSON)/cJSON.c -o $(HOST)/json.o
	$(CXX) $(CXXFLAGS) $(HUBFLAGS) $(SANITIZE) tests/hub.cc $(HUB) $(HOST)/json.o $(HUBLIB) -o $(HOST)/hub-test
	$(HOST)/hub-test
	$(CXX) $(CXXFLAGS) $(HUBFLAGS) $(SANITIZE) -DPLUS_SIMULATOR tests/reader_window.cc main/reader.cc $(HUB) $(HOST)/json.o $(HUBLIB) -o $(HOST)/reader-window
	$(HOST)/reader-window

PLAYDATE_SOURCE ?= ../prime-radiant/evener-client-playdate
CHIRP := $(PLAYDATE_SOURCE)/src
$(HOST)/chirp.c: $(CHIRP)/chirp.c main/chirp-erasure.patch
	mkdir -p $(HOST)
	patch -s -i main/chirp-erasure.patch -o $@ $<

TYPELIB := $(HOST)/type/libbook_type.a
$(TYPELIB): main/books/fonts/CMakeLists.txt $(wildcard main/books/fonts/*.h)
	cmake -S main/books/fonts -B $(HOST)/type -DCMAKE_BUILD_TYPE=Release
	cmake --build $(HOST)/type -j4

BOOKFLAGS := -I vendor/freetype/include -I main/books -I vendor/pugixml/src -DPUGIXML_NO_XPATH
BOOKS := main/books/type.cc main/books/library.cc main/books/catalog.cc main/books/pictures.cc main/books/epub.cc main/books/layout.cc main/generated/railway.cc
BOOK_HEADERS := $(wildcard main/books/*.h)
TRANSPORT := tools/draft.cc main/wire.cc main/pairing.cc main/reader.cc main/setup_sound.cc
$(HOST)/live: tests/live.cc $(TRANSPORT) $(wildcard main/*.h) $(HOST)/chirp.c $(CHIRP)/chirp.h $(HUBLIB) $(HOST)/codec.o
	$(CC) -std=c99 $(SANITIZE) -c $(JSON)/cJSON.c -o $(HOST)/json.o
	$(CC) -std=c99 $(SANITIZE) -I $(CHIRP) -c $(HOST)/chirp.c -o $(HOST)/live-chirp.o
	$(CXX) $(CXXFLAGS) $(HUBFLAGS) -I $(CHIRP) $(SANITIZE) tests/live.cc $(TRANSPORT) $(HOST)/json.o $(HOST)/live-chirp.o $(HOST)/codec.o $(HUBLIB) -lz -o $@

.PHONY: integration
integration: $(HOST)/live
	bash tests/disposable.sh live

$(HOST)/sim-codec.o: main/books/codec.c main/books/zip.h
	mkdir -p $(HOST)
	$(CC) -std=gnu11 -O2 $(BOOKFLAGS) -c $< -o $@

$(HOST)/sim-images.o: main/books/images.c main/books/images.h main/books/progressive.h main/books/zip.h main/generated/pngle.inc main/generated/tjpgd.h vendor/tjpgd/src/tjpgd.c
	mkdir -p $(HOST)
	$(CC) -std=gnu11 -O2 $(BOOKFLAGS) -c $< -o $@

$(HOST)/sim-xml.o: vendor/pugixml/src/pugixml.cpp
	mkdir -p $(HOST)
	$(CXX) -std=c++20 -O2 $(BOOKFLAGS) -c $< -o $@

SIM_BOOKS := $(BOOKS) $(HOST)/sim-codec.o $(HOST)/sim-images.o $(HOST)/sim-xml.o $(TYPELIB)
$(HOST)/simulator: tools/contents_check.h tools/live_services.h tools/live_input.h tools/live_panel.h main/edition.cc main/edition_sync.cc main/archive.cc $(SIM_BOOKS) $(BOOK_HEADERS) tools/simulator.cc tools/input.cc tools/input.h tools/Info.plist $(HOST)/chirp.c $(CHIRP)/chirp.h $(wildcard main/*.h) $(TRANSPORT) main/screen.cc main/markdown.cc $(MD)/md4c.c $(MD)/md4c.h $(PANEL) $(HUBLIB)
	$(CC) -std=c99 -c $(JSON)/cJSON.c -o $(HOST)/sim-json.o
	$(CC) -std=c99 -c $(QR)/qrcodegen.c -o $(HOST)/sim-qr.o
	$(CC) -std=c99 -c $(MD)/md4c.c -o $(HOST)/sim-md4c.o
	$(CC) -std=c99 -I $(CHIRP) -c $(HOST)/chirp.c -o $(HOST)/chirp.o
	$(CXX) $(CXXFLAGS) $(HUBFLAGS) -I $(CHIRP) $$(sdl2-config --cflags) -DPLUS_SIMULATOR tools/simulator.cc tools/input.cc main/edition.cc main/edition_sync.cc main/archive.cc $(TRANSPORT) $(BOOKFLAGS) $(SIM_BOOKS) main/screen.cc \
	    main/markdown.cc $(PANEL) $(HOST)/sim-qr.o $(HOST)/sim-md4c.o $(HOST)/sim-json.o $(HUBLIB) $(HOST)/chirp.o -lz $$(sdl2-config --libs) \
	    -Wl,-sectcreate,__TEXT,__info_plist,tools/Info.plist -o $@
	codesign --force --sign - --identifier local.evener.metalio.simulator $@

$(HOST)/a4-simulator: tools/contents_check.h tools/live_services.h tools/live_input.h tools/live_panel.h Makefile ports/tests/run.sh ports/tests/desk.cc ports/tests/interactive.cc ports/tests/live.cc $(wildcard ports/main/*.cc ports/main/*.h main/*.cc main/*.h main/books/*.cc main/books/*.h) tools/draft.cc
	BOARD=a4 sh ports/tests/run.sh simulator

# Homebrew's SDL2 compatibility library loads SDL3 at runtime on macOS.
A4_WINDOW = DYLD_FALLBACK_LIBRARY_PATH="$$(sdl2-config --prefix)/lib$${DYLD_FALLBACK_LIBRARY_PATH:+:$$DYLD_FALLBACK_LIBRARY_PATH}" $(HOST)/a4-simulator
.PHONY: a4-simulator a4-simulator-check
a4-simulator: $(HOST)/a4-simulator
	$(A4_WINDOW) $(if $(CARD),--books "$(CARD)",--window)

a4-simulator-check: $(HOST)/a4-simulator
	python3 -B tests/a4_launcher.py
	SDL_VIDEODRIVER=dummy $(A4_WINDOW) --check

LIVE_WINDOWS = a4-simulator-live a4-simulator-live-check plus-simulator-live plus-simulator-live-check
.PHONY: $(LIVE_WINDOWS)
a4-simulator-live a4-simulator-live-check: $(HOST)/a4-simulator
plus-simulator-live plus-simulator-live-check: $(HOST)/simulator
$(LIVE_WINDOWS):
	@test -n "$(EDITION_NODE)" || { echo "Set EDITION_NODE to the Edition Tailscale machine name."; exit 1; }
	python3 -B tools/a4_live.py "$(EDITION_NODE)" $(if $(filter plus-%,$@),--plus) $(if $(filter %-check,$@),--check)

.PHONY: books-simulator books-simulator-check
books-simulator: $(HOST)/simulator
	$(HOST)/simulator --books "$(CARD)"

books-simulator-check: $(HOST)/simulator
	SDL_VIDEODRIVER=dummy METALIO_CHECK=1 $(HOST)/simulator --books

.PHONY: simulator simulator-check
simulator: $(HOST)/simulator $(HOST)/relay $(HOST)/voice/.ready
	bash tests/disposable.sh simulator

simulator-check: $(HOST)/simulator $(HOST)/relay $(HOST)/voice/.ready $(HOST)/phrase.pcm
	SDL_VIDEODRIVER=dummy METALIO_CHECK=1 bash tests/disposable.sh simulator

$(HOST)/relay: tests/relay/*.go tests/relay/go.mod tests/relay/go.sum
	mkdir -p $(HOST)
	cd tests/relay && go test -c -o "$(abspath $@)" .

VOICE := $(HOST)/voice/bin/python
MODEL ?= $(firstword $(wildcard $(HOME)/.cache/huggingface/hub/models--Systran--faster-whisper-base.en/snapshots/*))
export MODEL
$(HOST)/voice/.ready:
	@test -x $(VOICE) || uv venv --python 3.12 $(HOST)/voice
	uv pip install --python $(VOICE) 'faster-whisper==1.2.1' 'websockets>=15,<17' pillow zxing-cpp
	touch $@

$(HOST)/phrase.pcm:
	mkdir -p $(HOST)
	say -v Samantha -o $(HOST)/phrase.aiff "Please read the latest message from the project. Check the status of the field test."
	ffmpeg -loglevel error -i $(HOST)/phrase.aiff -ac 1 -ar 16000 -f s16le -y $@

.PHONY: speech-check reader-voice-check
reader-voice-check: $(HOST)/voice/.ready $(HUBLIB) $(HOST)/codec.o
	$(CC) -std=c99 $(SANITIZE) -c $(JSON)/cJSON.c -o $(HOST)/voice-json.o
	$(CXX) $(CXXFLAGS) $(HUBFLAGS) $(SANITIZE) -DPLUS_SIMULATOR tests/reader_voice.cc tools/draft.cc main/wire.cc main/reader.cc $(HUB) $(HOST)/voice-json.o $(HOST)/codec.o $(HUBLIB) -o $(HOST)/reader-voice
	$(VOICE) -B tests/reader_voice.py $(HOST)/reader-voice

speech-check: reader-voice-check $(HOST)/phrase.pcm
	$(VOICE) -B tests/speech.py $(HOST)/phrase.pcm "$(MODEL)"

.PHONY: simulator-live live-launcher-check
simulator-live: $(HOST)/simulator $(HOST)/voice/.ready
	$(VOICE) -B tools/live_hub.py

live-launcher-check: $(HOST)/simulator $(HOST)/voice/.ready
	$(VOICE) -B tests/live_launcher.py

EDITION_SOURCE ?= $(HOST)/edition-server
.PHONY: edition-check
edition-check: assets $(HUBLIB) $(HOST)/codec.o
	$(CC) -std=c99 $(SANITIZE) -c $(JSON)/cJSON.c -o $(HOST)/edition-json.o
	$(CC) -std=c99 $(SANITIZE) -c $(QR)/qrcodegen.c -o $(HOST)/edition-qr.o
	$(CC) -std=c99 $(SANITIZE) -c $(MD)/md4c.c -o $(HOST)/edition-md.o
	$(CXX) $(CXXFLAGS) $(HUBFLAGS) $(SANITIZE) tests/edition.cc main/edition.cc main/archive.cc main/edition_sync.cc main/wire.cc $(HUB) main/screen.cc main/markdown.cc $(PANEL) \
	    $(HOST)/edition-json.o $(HOST)/edition-qr.o $(HOST)/edition-md.o $(HOST)/codec.o $(HUBLIB) -o $(HOST)/edition-test
	sh tests/edition.sh "$(EDITION_SOURCE)"

main/generated/railway.cc: tools/railway.py
	python3 -B $<

$(HOST)/codec.o: main/books/codec.c main/books/zip.h
	mkdir -p $(HOST)
	$(CC) -std=gnu11 $(SANITIZE) $(BOOKFLAGS) -c $< -o $@

$(HOST)/images.o: main/books/images.c main/books/images.h main/books/progressive.h main/books/zip.h main/generated/pngle.inc main/generated/tjpgd.h vendor/tjpgd/src/tjpgd.c
	mkdir -p $(HOST)
	$(CC) -std=gnu11 $(SANITIZE) $(BOOKFLAGS) -c $< -o $@

$(HOST)/xml.o: vendor/pugixml/src/pugixml.cpp
	mkdir -p $(HOST)
	$(CXX) -std=c++20 $(SANITIZE) $(BOOKFLAGS) -c $< -o $@

.PHONY: books-font-check
books-font-check: books-check
	for face in Grotesk Literata Atkinson Publisher; do \
		METALIO_CHECK_FONT=$$face $(HOST)/books-test main/generated/railway.epub $(wildcard $(HOST)/public-books/*.epub) || exit 1; \
	done

PACKED := main/packed.cc main/generated/packed.cc $(FONT)/components/plus_font/plus_font.cc $(HOST)/codec.o
.PHONY: packed-check
packed-check: assets $(HOST)/codec.o
	$(CXX) $(CXXFLAGS) $(BOOKFLAGS) $(SANITIZE) tests/packed.cc $(PACKED) -o $(HOST)/packed-test
	$(HOST)/packed-test
	$(CXX) $(CXXFLAGS) $(BOOKFLAGS) $(SANITIZE) tests/typefaces.cc $(PACKED) -o $(HOST)/packed-typefaces
	$(HOST)/packed-typefaces

.PHONY: books-check
books-check: assets $(HUBLIB) $(TYPELIB) $(HOST)/images.o $(HOST)/codec.o $(HOST)/xml.o main/generated/railway.cc
	$(CXX) $(CXXFLAGS) $(BOOKFLAGS) $(SANITIZE) -DEVENER_PACKED_ASSETS tests/books.cc $(BOOKS) main/panel.cc $(PACKED) $(HOST)/images.o $(HOST)/xml.o $(TYPELIB) -I $(SODIUM)/include $(HUBLIB) -o $(HOST)/books-test
	python3 -B tests/epub_cases.py
	$(HOST)/books-test main/generated/railway.epub $(wildcard $(HOST)/public-books/*.epub)
	$(CC) -std=c99 $(SANITIZE) -c $(QR)/qrcodegen.c -o $(HOST)/library-qr.o
	$(CC) -std=c99 $(SANITIZE) -c $(MD)/md4c.c -o $(HOST)/library-md.o
	$(CXX) $(CXXFLAGS) $(BOOKFLAGS) $(SANITIZE) -DEVENER_TRANSFER_CHECK tests/library.cc main/screen.cc main/markdown.cc $(HOST)/library-qr.o $(HOST)/library-md.o $(BOOKS) $(PANEL) $(HOST)/images.o $(HOST)/codec.o $(HOST)/xml.o $(TYPELIB) -I $(SODIUM)/include $(HUBLIB) -o $(HOST)/library-test
	python3 -B ports/tests/illustrations.py
	$(HOST)/library-test
	$(CXX) $(CXXFLAGS) $(BOOKFLAGS) $(SANITIZE) -DEVENER_PACKED_ASSETS ports/tests/pictures.cc $(BOOKS) main/panel.cc $(PACKED) $(HOST)/images.o $(HOST)/xml.o $(TYPELIB) -I $(SODIUM)/include $(HUBLIB) -o $(HOST)/plus-pictures-test
	$(HOST)/plus-pictures-test

.PHONY: taildrop-check
taildrop-check: $(HUBLIB)
	$(CC) -std=c99 $(SANITIZE) -c $(JSON)/cJSON.c -o $(HOST)/drop-json.o
	$(CXX) $(CXXFLAGS) $(HUBFLAGS) $(SANITIZE) tests/peers.cc main/microlink/taildrop.cc $(HOST)/drop-json.o -o $(HOST)/peers
	$(HOST)/peers
	$(CXX) $(CXXFLAGS) $(HUBFLAGS) $(SANITIZE) tests/taildrop.cc main/taildrop.cc $(HUBLIB) -o $(HOST)/taildrop-test
	python3 -B tests/taildrop.py $(HOST)/taildrop-test
	$(CXX) $(CXXFLAGS) $(HUBFLAGS) $(SANITIZE) -DFREEINK_DEVICE_EEGO_A4=1 tests/taildrop.cc main/taildrop.cc $(HUB) $(HOST)/drop-json.o $(HUBLIB) -o $(HOST)/taildrop-a4
	python3 -B tests/taildrop.py --a4 $(HOST)/taildrop-a4

.PHONY: archive-check
archive-check: $(HUBLIB)
	$(CC) -std=c99 $(SANITIZE) -c $(JSON)/cJSON.c -o $(HOST)/archive-json.o
	$(CXX) $(CXXFLAGS) $(HUBFLAGS) $(SANITIZE) tests/archive.cc main/archive.cc $(HOST)/archive-json.o $(HUBLIB) -o $(HOST)/archive-test
	$(HOST)/archive-test

.PHONY: offline-check
offline-check: assets $(HUBLIB) $(HOST)/codec.o
	$(CC) -std=c99 $(SANITIZE) -c $(JSON)/cJSON.c -o $(HOST)/offline-json.o
	$(CC) -std=c99 $(SANITIZE) -c $(QR)/qrcodegen.c -o $(HOST)/offline-qr.o
	$(CC) -std=c99 $(SANITIZE) -c $(MD)/md4c.c -o $(HOST)/offline-md.o
	$(CXX) $(CXXFLAGS) $(HUBFLAGS) $(SANITIZE) tests/offline.cc main/edition.cc main/archive.cc main/edition_sync.cc main/wire.cc $(HUB) main/screen.cc main/markdown.cc $(PANEL) \
	    $(HOST)/offline-json.o $(HOST)/offline-qr.o $(HOST)/offline-md.o $(HOST)/codec.o $(HUBLIB) -o $(HOST)/offline-test
	sh tests/edition.sh "$(EDITION_SOURCE)" Offline
