# Distraction

Distraction is experimental firmware for the **Metalio E-Ink 4 Plus** (ESP32-S31). Pick a book, catch up on the news, or check in on a coding session. The three dots under the Plus display are **Home**, **Previous** and **Next**. The page dots and side keys turn pages in all three apps. In Books and Edition, tap **Aa** to preview a new reading style on the current passage. Each app remembers its own reading style. [Immersive reading](books.md#tune-the-page) hides the toolbars and lets you choose the side and vertical margins independently. [Night mode and full refresh frequency](firmware.md#device-settings) apply across the Plus.

Open **Settings → Themes** on the EEGO A4 or Metalio Plus. Slide the divider across your own Home screen or tap where you want it. Choose a theme at the bottom to keep it. **Snow Crash** opens Evener as a cyberdeck. On **Live**, tap a socket to switch queues or pull the cable across the bank. The numbered roller selects a session, and tapping the strip opens it. Tap **By project** to bring related work together. **Diamond Age** gives Edition an engraved masthead and a shortcut to Sections. Both have [EPUB covers and reading controls](books.md).

![Snow Crash Live and the Diamond Age front page on the EEGO A4](docs/themes-apps.png)

*Rendered with sample data. Compare [these apps on the Plus](docs/themes-apps-plus.png), [Home on the A4](docs/themes.png), [Home on the Plus](docs/themes-plus.png), [Books on the A4](docs/themes-books.png) and [Edition on the Plus](docs/themes-controls.png).*

Open a book and touch the small tab at the top. Try **Book pages**, **Paper** or **Live**. The tabs appear when their content is available. Tap along the right edge to browse. In a chapter, the diamond marks your place. Tap the excerpt to jump there, or close the preview to keep reading where you were.

Each theme also has a **Peek** shortcut. In Snow Crash, tap a face to inspect a session. Other sessions from the same project on that host light up with it. In Diamond Age, tap a section sticking out of the paper to read a brief. Tap the large preview to open the session or story list. Touch the exposed page underneath to return to your place.

![Inspecting a session and a newspaper section over the current page](docs/peek.png)

*Sample data on the A4. [Compare the Plus](docs/peek-plus.png) or see [how to open Peek](docs/switcher.png).*

On the A4 and in either simulator, pull from the top center past a third of the screen to go straight to a preview. How far you pull decides which item you land on. A shorter pull opens the app switcher and light controls. Tap an app name to resume or its shortcut to jump to Library, Sections or the other Evener list.

In [Settings](docs/themes-settings.png), put the sun where you want it. Higher is brighter. Right is warmer. Touch the scale at the left to dim the light without changing its warmth. Tap **Fine tune** on the display layer for separate controls.

[Tune Wi-Fi, route a Hub and compare themes on the A4](docs/controls-a4.png) or [see the same controls on the Plus](docs/controls-plus.png). Tap a signal peak or a Hub socket to inspect it. The network or Hub changes only when you confirm. The page keys move through signals and sockets or shift the theme divider.

Try [the deck on the A4](docs/evener-a4.png) or [the deck on the Plus](docs/evener-plus.png). Drag the ridged grip beside the numbers to scan the loaded batch, or tap a number. The same grip indexes Projects. In a conversation, slide across the bottom keys to scan the loaded pages. The [Evener guide](firmware.md#the-evener-cyberdeck) explains the tap and side-button controls.

Open **Settings → Evener Hubs** to manage connections. The solid cable stays plugged into your current Hub. Below it, the [A4 shows three session strips](docs/patch-panel-a4.png) and the [Plus shows five](docs/patch-panel-plus.png). Each names the project, the work and its status. Tap any strip to open it. Turn the reel with its arrows or the page keys, or swipe vertically on the A4 or in either simulator. The counter follows the center strip.

Try [movable type on the A4](docs/compose-a4.png) or [on the Plus](docs/compose-plus.png). **Words** breaks a draft into individual pieces. **Sentences** gives each sentence a handle. Tap once to pick one up and again where it should land. Tap the printed text below to rewrite it in place. In a read-only simulator, open a conversation and tap **Remix** to experiment on a disposable copy. **Blank** gives you an empty page. Nothing leaves the simulator.

To fix a typo, tap the character on the paper or the enlarged strip below it. Type its replacement, flip its case, or choose **Insert** to type before it. **End** takes you back to the end of the text. The side keys move one character. On the A4 and in both simulators, flick a letter up to change its case or slide along **Space** to move. Try **Settings → Wi-Fi → Try keys** in the read-only simulators. **Done** discards the practice text.

Try the [miniature reader](docs/reading-controls.png) in **Settings → Reading controls**. Tap the middle to set immersive reading, then turn the sample pages with the side keys. The strip of twenty pages below shows which changes will trigger a full clear.

- **[Books](books.md)** opens DRM-free EPUBs from a microSD card. [Find a book across folders](books.md#find-a-book-across-folders) by title or author, jump by initial, or return to books you’ve marked. Try *The Tidal Railway*, an illustrated story built into the reader, without a card or a network. [Taildrop](transfers.md) can send books and fonts to the reader over Wi-Fi.
- **[Edition](edition.md)** opens a newspaper. Page from the lead into **Sections**. Read full briefs, then browse a story list or turn through illustrated stories and posts in order. [Sync](edition-offline.md) saves articles and queues read decisions on the card. Use [Edition `1b8d6ba`](https://github.com/obra/edition/tree/1b8d6baf90ba9bdc468bb191c98d31414a6fbf19) or a newer build with the [reader API](https://github.com/obra/edition/blob/1b8d6baf90ba9bdc468bb191c98d31414a6fbf19/docs/offline-reader.md).
- **[Evener](firmware.md)** connects to an Evener Hub over Tailscale. Read a conversation, hold the AI key to dictate, then review the draft before sending it.

For the **EEGO A4** and **Xteink X4**, see the [experimental native ports](ports/README.md). The A4 uses the Plus EPUB engine with native-size type, immersive reading and configurable edge swipes. The [hardware notes](ports/README.md#eego-a4-hardware-trial) cover the one-boot trial and measured page turns. The X4 has only been tested on the host. Expect SD book reading only on the X4 given the measured memory limit for Tailscale.

## Start on your computer

From a clone of this repository, use Make, CMake, `patch`, Python 3.12 and a host C/C++ compiler with C++20, AddressSanitizer and UndefinedBehaviorSanitizer support. The screen and EPUB tests run without hardware, a Hub or an ESP-IDF installation.

```sh
git submodule update --init --depth 1
make test books-check
```

## Build the firmware

For a compile check, install [ESP-IDF v6.1](https://github.com/espressif/esp-idf/tree/fff9895c82d744c7237be8847347bdd1b07c6643) with Ninja and the ESP32-S31 toolchain. Activate its environment and allow access to the ESP component registry or use a populated cache. Firmware and the Mac simulator also need a separate [Evener Playdate checkout](https://github.com/prime-radiant-inc/evener-client-playdate/tree/ce0e02089e5fef91630357e77c342f16be90ef8d) for the sound decoder. That repository may require access.

```sh
export PLAYDATE_SOURCE=/absolute/path/to/evener-client-playdate
export IDF_COMPONENT_MANAGER=1
make firmware
```

On macOS with SDL2 (`sdl2-config`) and Xcode command line tools, run `make books-simulator` after the build. [Try your own books](books.md#use-the-mac-simulator) or explore the [disposable Hub simulator](firmware.md#run-the-desktop-simulator). To compare the A4 and Plus with the same newspaper and sessions, open the [read-only Mac previews](ports/README.md#browse-real-data-in-a-read-only-window).

**Stop before flashing.** The regular build uses a different partition layout from the tested CrossPoint reader. Generic upload or erase commands can destroy the recovery image and settings. The [one-boot trial and persistent Home notes](trial/README.md) describe a specific bootloader, a different SDK revision, offline checks and recovery limits. There is no general installer. Credentials in internal flash and cached articles on the card are unencrypted. Keep backups, configured images and logs private.

## Engineering notes

The [original design study](research.md), [flash and memory measurements](measurements.md) and [page-turn experiments](books.md#page-turns-on-the-plus) explain how the reader fits the board. Short build identifiers in the lab notes refer to historical experiments that predate this public tree.

Distraction’s original code is available under the [MIT License](LICENSE). See [third-party notices](THIRD_PARTY.md) for fonts, drivers, patches and libraries.
