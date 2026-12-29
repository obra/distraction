# Distraction on the EEGO A4 and Xteink X4

These are experimental native builds for firmware developers. Both profiles pass the host tests. On one physical A4, Home, touch, page buttons and the return to CrossPoint worked. The X4 still needs a hardware trial. **Expect SD books only on the X4** until the network memory problem below is resolved.

![X4 Home and button keyboard, followed by an A4 book page](../docs/readers.png)

*Host renders from the firmware, using a test reply and the bundled book.*

**Keep these builds off stock readers.** The [development partition table](partitions.csv) defines one factory app. It provides no second slot or CrossPoint fallback. Never use the Plus installer on either target. Before a hardware trial, identify the exact variant, inspect its flash and boot layout, make and verify a private full backup and prove recovery for that layout.

## EEGO A4 hardware trial

One ESP32-S3 A4 running CrossPoint had 16 MiB of flash, 8 MiB of PSRAM and two 6.25 MiB OTA slots. Build `d05d02e` passed the PSRAM self-test and mounted the microSD. At startup before the network worker, it reported 279,951 bytes of free internal 8-bit RAM and 8,327,992 bytes of free PSRAM. The first display call returned at 5.25 seconds on the firmware clock. This includes initialization and trial verification. It does not measure when the pixels became readable.

The trial used a verified full-chip backup. Only the app image extent in the inactive slot and the second OTA record were written. A full-chip comparison verified those changes before boot. The original loader, partition table, first OTA record and CrossPoint image stayed in place. The optional `EEGO_A4_TRIAL` build checks the running slot and trial state, asks ESP-IDF to validate the other image and invalidate the trial, then checks the next boot target before initializing the UI. A failure before that code runs can require USB recovery. This option does not install an image or make the development partition table safe to flash.

### Switching on a prepared A4

A matching local CrossPoint build adds **Settings → System → Open Distraction**. Cancel is selected first. Confirm to launch Distraction once. In Distraction choose **Settings → Open CrossPoint → Restart**. The original CrossPoint build has no launcher. CrossPoint updates can remove this option or overwrite the other slot. Keep an independent USB recovery path and the original verified backup.

The launcher expects the specific two-slot map above, the first selector on sequence 1, the second retired on sequence 2 and an intact Distraction image identified by `a4-once-<12 hex digits>`. These checks do not authenticate the publisher. For this configuration use `-DEEGO_A4_TRIAL=ON -DEEGO_A4_PANEL_CHECK=OFF` and build only the app. The diagnostic image has a different identifier and runs page turns at startup. Never write the combined development image on a prepared reader.

### Optional A4 card fonts

The default build embeds all fonts. To free space in the A4 app slot, configure with `-DEEGO_A4_CARD_FONTS=ON`. After `make assets`, copy the two matching files from `main/generated/a4-fonts/` into `/.distraction/` on the microSD. Keep the filenames intact. If you need to regenerate a missing pair, run `python3 -B tools/typefaces.py --a4 --packed`. Include [OFL.txt](../fonts/OFL.txt) and `main/generated/body/FONT-NOTICE.txt` when distributing the files.

The interface and ordinary Latin reading faces stay in flash. The reader streams the body and Japanese fallback fonts from the card and verifies the decoded bytes against SHA-256 digests built into the app. A missing or damaged pack can leave question marks in passages that need those fonts. Copy the matching pack to a replacement card before reading.

For a supervised panel check on a prepared A4, `-DEEGO_A4_INSTALL_FONTS=ON` together with card fonts, trial and panel check embeds both files for provisioning. It creates missing files, leaves existing files untouched and loads both from the card before benchmarking. Check for `Panel: fonts=1` before installing a compact build. Turn off the installer, panel check and USB touch for normal use.

With the same Edition configuration, the normal app went from 4,056,784 bytes at `9ab197f` to 2,261,008 bytes at `3322aab`. The card files add 1,723,761 bytes. This saves 1,795,776 bytes in the app slot and 72,015 bytes overall, excluding filesystem overhead. The A4 build uses Wi-Fi station mode and client TLS. It omits access point, enterprise Wi-Fi and TLS server code. The touch controller receives the same 139 page selections and 278 data transfers.

### Compact A4 build

At `8ad9114` the same configuration produced a 2,174,944-byte application. The two files on the card are unchanged. This saves another 86,064 bytes. The A4 generator crops empty bitmap borders while preserving the baseline and advance. FreeType retains the TrueType interpreter for fonts that require it. The reader requests gray outlines. Its A4 build omits unused color layers and packs Adobe glyph names in blocks with shared prefixes. The host profile exercises these same options.

Keep a matching ELF for every release. A4 defaults retain assertion checks but omit their embedded messages. Decode a panic backtrace with `xtensa-esp-elf-addr2line -pfiaC -e build-a4/distraction.elf` followed by the program counter addresses. ESP-IDF defaults apply to a fresh SDK configuration. Check `CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_SILENT=y` if reusing a build directory.

### Driving an A4 test over USB

For a supervised one-boot test, add `-DEEGO_A4_USB_TOUCH=ON` with the panel check off. This produces an `a4-usb-` diagnostic image that the normal CrossPoint launcher refuses. Anyone on the USB console can operate the touchscreen during this test. Use a trusted computer. A physical input stops remote taps until reboot. Leave the option off for ordinary use.

Wait for the panel to finish and report `frame=N`. Send `tap N X Y` followed by a newline, using the current frame number and portrait coordinates from (0,0) to (551,767). Wait for a fresh frame before sending another tap. A background update invalidates the previous number. The diagnostic also reports a SHA-256 digest of the outgoing Evener claim body followed by the displayed comparison, so the operator can match the Hub's one pending claim without printing the invitation or code. Approval remains a separate Hub operation.

### A4 display measurements

A diagnostic build at `50e2b89` exercised the sample book forward and backward on hardware for 209 turns. Timing starts when the reader accepts a simulated page key and ends when the blocking display call returns. It excludes key debounce and does not measure the first visible change. Every tenth change requested a full clear.

| Change | Turns | Median display call | Median total |
|---|---:|---:|---:|
| Fast after 1.2 s | 18 | 680 ms | 751 ms |
| Fast after 40 ms | 171 | 630 ms | 700 ms |
| Full after 1.2 s | 2 | 1,046 ms | 1,127 ms |
| Full after 40 ms | 18 | 997 ms | 1,071 ms |

The observer reported clean margins after the final fast turn and after a full clear of the same frame. The first hold lasted 30 seconds and the second ended on input after 18 seconds. These baseline figures predate the density-specific type and adjacent-page cache. That build used the SDK's standard monochrome drive and idled the panel power supply after 500 ms.

### Monochrome and anti-aliased text on the same panel

The [panel check](tests/panel.cc) at `ce6dc2a` completed 118 turns before starting the network. It used 59 turns in each mode with the same page sequence, delays and clear schedule. Each mode included 20 turns after a pause and 39 rapid turns. The table separates full clears from ordinary turns. Times are medians from accepting a page key to the end of the blocking display call, excluding the pauses.

| Change | Turns per mode | Monochrome | Gray3 |
|---|---:|---:|---:|
| Ordinary after 1.2 s | 18 | 695 ms | 741 ms |
| Ordinary after 40 ms | 36 | 669 ms | 691 ms |
| Scheduled full clear | 5 | 1,036 ms | 1,988 ms |

On rapid ordinary turns the display call alone took 630 ms in monochrome and 662 ms in Gray3. The reader rotates the text and edge masks directly into panel memory. It uses the [A4 driver's](https://github.com/Free-Ink/freeink-sdk/blob/3b5b9b60ec6ef086498862cbbd8784c8eeda6c80/libs/display/FreeInkDisplay/src/driver/Uc8279cA4Driver.cpp) Gray3 busy interval to prepare adjacent text. With Gray3, 21 of the 36 rapid ordinary turns found a prepared page. Their median was 687 ms. The 15 misses took 736 ms at the median. The sample includes illustrations and direction changes, so the two groups have different workloads. Illustration decoding waits for idle time.

That run used the SDK waveforms, voltages and idle power-off. Full clears in Gray3 are expensive. With every tenth change set to clear, the mean across all 59 turns was 721 ms for monochrome and 838 ms for Gray3. These measurements cover one reader and the bundled EPUB. The final Gray3 page had the same framebuffer checksum before and after a forced full clear. A checksum cannot detect ghosting on the glass.

### A4 paging measurements

A repeat at `3322aab` matched the earlier 118 page checksums, delays and refresh modes. Ordinary turns after 1.2 s measured 695 ms in monochrome and 738 ms in Gray3. At the shorter interval they measured 665 ms and 691 ms. On those rapid monochrome turns, median drawing time fell from 33.5 to 22.3 ms. The display call still took 630 ms. The panel settings were unchanged.

The same diagnostic sent eight synthetic forward presses through the sample book across a chapter boundary. Eight individual refreshes took 5.284 s. Eight presses already queued at dispatch took 0.665 s with one refresh. Both ended at the same chapter, page and frame checksum. This single pair of runs measures the time from dispatch through display completion, excluding the preceding refresh and time between physical presses.

Edition retains two rendered pages. On a synthetic text page, the median of five renderings was 12,659 µs. Reusing the same ink took 6 µs at the median. This measures page preparation only. A changed frame still needs the panel.

### UC8279C single-page measurements

For the `8ad9114` measurement, the [A4 timing code](main/a4_refresh.h) applied to consecutive reading pages in the same display mode. The [pinned timing tables](https://github.com/Free-Ink/freeink-sdk/blob/3b5b9b60ec6ef086498862cbbd8784c8eeda6c80/libs/display/FreeInkDisplay/src/lut/Uc8279cA4Luts.h) use a 36-frame monochrome drive. Distraction’s [build-time patch](a4-pages.patch) selects 12 frames for these monochrome turns in a build copy of the FreeInk driver. The submodule stays unchanged. The 20 MHz SPI bus sends 40 scanlines at a time for monochrome and the first gray plane. The driver prepares more text while the controller is busy. The panel voltages and idle timeout stay unchanged. Full clears, the first page and transitions through menus use the standard timing.

In a supervised one-boot panel check, `-DEEGO_A4_COMPARE_DURATIONS=ON` adds a one-minute comparison before the book run. Each row alternates seven times between two text samples, one with a black rectangle. Inspect the blank margin for remaining ink and compare letter density. On this unit 12 frames was the shortest clean sample among 8, 12, 16, 20 and 24. This is a result for one reader and environment. Gray3 at `8ad9114` used 18 black frames followed by five white frames at the text edges, with 24 frames to clear white.

Each diagnostic used the same sequence of 118 simulated page keys with the bundled book before network startup. Timings cover dispatch through display completion. A delay of 1.2 s lets the controller power down. The 40 ms interval keeps it awake. All 118 page checksums matched. A GPIO edge trace measured the final active-low BUSY pulse separately.

| Median per turn | Monochrome at `3322aab` | Monochrome at `8ad9114` | Gray3 at `3322aab` | Gray3 at `8ad9114` |
|---|---:|---:|---:|---:|
| After 1.2 s | 695 ms | 368 ms | 738 ms | 578 ms |
| After 40 ms | 665 ms | 319 ms | 691 ms | 529 ms |
| Full clear | 1023 ms | 991 ms | 1981 ms | 1965 ms |

Across all 59 turns per mode, including the five clears, mean latency fell from 715 to 408 ms in monochrome and from 833 to 685 ms in Gray3. On the fast monochrome turns the median final BUSY pulse was 241 ms, down from 549 ms on the standard timing reference. For the eight-key test above, individual turns took 2561 ms in total. The queued keys reached the same page in 334 ms.

### Reading latency and scheduled clears

The scheduled monochrome clear uses the SDK half-duration bank between consecutive reading pages. It drives every visible pixel through both polarities. A forced clear, the first page and a change of mode keep the standard timing. The clear interval, panel voltages and idle shutdown are unchanged.

The opening page of *The Tidal Railway* includes a monochrome PNG. The decoder can sample several opaque grayscale pixels directly from one unfiltered byte. The A4 also retains one illustrated sheet across chapter changes. On a 552 × 768 screen this holds up to 105,984 bytes of ink and edge masks plus links and metadata. Reflowing or opening a book releases it. During three rapid returns to the illustration per mode, median draw time fell from 228 to 12 ms in monochrome and from 242 to 20 ms in Gray3. In five independent calls to `Layout::render` without that cache, the same illustrated page took a median 118 ms. The renderer starts with a composed chapter and stops before rotation and display.

A controlled run of *The Tidal Railway* at `f51906e` reproduced all 118 page checksums and refresh selections at `8ad9114`. Timing runs from simulated key dispatch through display completion and excludes the wait between inputs. Scheduled clears have their own row. The 95th percentile uses linear interpolation.

| Monochrome | Pairs | Previous median | Measured median | Previous p95 | Measured p95 |
|---|---:|---:|---:|---:|---:|
| After 1.2 s | 18 | 368 ms | 368 ms | 391 ms | 391 ms |
| After 40 ms | 36 | 319 ms | 318 ms | 535 ms | 342 ms |
| Scheduled clear | 5 | 991 ms | 592 ms | 1,050 ms | 651 ms |

The same code path at `7f33059` produced a 592 ms median clear. The observer saw clean margins both before and after a forced reference at turn 238. The largest improvement on ordinary pages came from avoiding repeated image decoding. Among the 12 rapid turns per mode that missed the cache in both runs, drawing time stayed around 33 ms in monochrome and 49 ms in gray.

### Uncached text on A4

Run the panel check with `-DEEGO_A4_CHAPTER_CHECK=ON` to compare a fresh layout with one that keeps the chosen built-in face and glyphs across chapters. Both sides read a chapter and render a new sheet with the page cache bypassed. The test compares every ink and edge byte, alternates which layout goes first and prints `done=22` on success. Skip the first pair of each mode for a warm face. A physical A4 with Grotesk and *The Tidal Railway* gave these medians across the following ten pairs per mode. They exclude rotation and the panel.

| Rendering mode | Load the face each time | Reuse the face |
|---|---:|---:|
| Monochrome | 107.1 ms | 19.5 ms |
| Gray3 | 112.7 ms | 24.9 ms |

The initial face load still costs time. Changing the face or smoothing, using a publisher or card font, or loading the Japanese supplement prevents reuse across the boundary. Within chapters, the packed glyph path saved about 1 ms in monochrome and 2 ms in gray over 13 matched rapid text misses per mode.

### Checking for gray shadows

Two trials shortened the scheduled Gray3 cleanup to a single controller update. The first used 17 frames for ordinary turns. The second used 22, giving erased pixels five more white frames with the edges held. Both trials showed previous lettering after 358 turns, despite correct framebuffer checksums. In the repeat with the SDK cleanup, input ended the final reference hold after 36 seconds. All 358 turns and the white-reference comparison were recorded. Neither single-pass combination is used in normal reading.

| Gray3 timing | Rested median | Repeated median | Scheduled clear |
|---|---:|---:|---:|
| 24 frames, SDK cleanup at `8ad9114` | 578 ms | 529 ms | 1,965 ms |
| 17 frames, single pass at `7f33059` | 489 ms | 439 ms | 817 ms |
| 22 frames, single pass at `f51906e` | 557 ms | 500 ms | 817 ms |
| 17 frames, SDK cleanup at `7d17883` | 489 ms | 439 ms | 1,965 ms |

The 17-frame trial with the SDK cleanup at `7d17883` still showed old text nine ordinary turns after the last scheduled clear. After a white frame and the same page rendered from scratch, the previous lettering was gone. Restoring the three-pass cleanup alone did not prevent the problem. The tests did not isolate the physical cause or establish a ghost-free interval. Normal reading keeps the 24-frame gray drive and the SDK cleanup. The shorter gray timings are confined to the test strips.

The normal build at `e7a82af` is 2,175,856 bytes, 912 bytes larger than `8ad9114`. It uses the same two card fonts.

For a supervised trial with `EEGO_A4_PANEL_CHECK`, leave the reader untouched. After the first 118 turns and the key burst check, it turns 120 more pages per mode with a clear every tenth change. Each sequence begins with a forced clear and ends nine ordinary turns after a scheduled clear. Compare the final stationary page with the automatic reference. Monochrome holds for 30 seconds before and 20 seconds after the clear. Gray3 holds for 75 and 45 seconds. White precedes the gray reference so every edge receives fresh ink. Look for `capture reference=240` followed by `done=118`. The latter counts the initial timed turns. Input stops the test.

A separate `-DEEGO_A4_GRAY_CHECK=ON` panel check holds a fresh first row and exercises five combinations of timing and cleanup in isolation. Each row receives 20 updates including two scheduled clears. All looked clean on this A4, even the two that ghosted on full pages. Use this test only to compare short exposures. Keep it off for endurance testing and normal use.

### Progressive A4 reading trial

For the one-boot panel check, configure the ESP32-S3 build with
`-DEEGO_A4_TRIAL=ON -DEEGO_A4_PANEL_CHECK=ON -DEEGO_A4_PROGRESSIVE=ON`.
The experiment is off by default. It uses the bundled book and the normal
scheduled clear interval. The image has an `a4-test-` version and is excluded
from the normal launcher.

A fast turn previews new text and clears old ink at the same time. Monochrome
uses eight frames followed by four. Gray3 uses twelve followed by twelve.
New gray edges start black. During refinement they receive six more black
frames, five white and one hold. Existing gray edges that stay gray hold
through both passes. These are the active frame counts of the ordinary Gray3
drive with a pause and a second transfer in the middle.

Refinement can start 80 ms after the preview completes if input is idle.
A newer page can replace the pending refinement. A pixel still destined for
white receives only its remaining erase. New ink cancels the old erase.
Each individual refresh runs to completion. Leaving a preview for a menu or
a different display mode forces a clear, as does an unconfirmed refresh on
the next draw.

Run `BOARD=a4 sh ports/tests/run.sh` after the host prerequisites below.
The simulator decodes both controller planes and waveform registers for
pages rendered by the book engine. It checks interrupted turns, frame counts
and predicted pixel states. It cannot predict optical ghosting or contrast.

On the A4, compare the `turn=` times with the separate `refine` records.
The first measures time through preview for ordinary progressive turns.
The second measures the remaining work after the wait. Check the final
stationary pages against the automatic references for old lettering, edge
weight and paper brightness. Check for a visible second change while reading.

### Illustrated books and predictive turns on A4

Books keeps the current page, one previous page and up to three following pages, even when each picture occupies its own linear EPUB section. The existing last-illustration shortcut can retain one extra sheet. A change of layout drops the prepared window. After a pause the reader prepares one page at a time. While working two or three pages ahead it checks for input during PNG and baseline JPEG decoding and dithering. ZIP extraction, card I/O and some decoder operations can still delay a turn.

The reader stores centered, dithered image rows in `/.distraction/pictures/` on the microSD. These files contain book artwork. Removing that directory with the card unmounted from the reader discards the cache without affecting the EPUB, bookmarks or position. The key includes the book and member paths, ZIP size and CRC, target dimensions, enlargement mode and renderer version. Text, menus, panel history and waveforms stay out of the files. Up to 128 buckets hold 16 entries each, with a maximum total payload and index size of about 104 MiB. Full buckets recycle as a unit. Writes pause below 8 MiB free. A missing card, failed write or damaged record leaves ordinary rendering available.

For the one-boot reader use `-DEEGO_A4_TRIAL=ON -DEEGO_A4_PREDICT=ON -DEEGO_A4_PICTURE_CHECK=OFF` with the panel, optics and USB input diagnostics off. The reader starts with anti-aliasing enabled. Only the immediate next page goes to controller RAM. Both image planes must match before a fast turn can use it.

In the predictive reader open **Settings → Reading controls → Gray refresh**.
The selected setting applies to antialiased pages in both Books and
Edition. Direct gray is the default unless you have saved a choice.
Black preview draws the edges in black before refining them. Short ink reduces
the pulse on frequently inked pixels to ten black frames. Gray edges
starts previously inked or recently gray pixels under new gray with two
white frames. Wide start widens strokes for the first three frames.

Steady, Soft start and Direct gray keep the final outline of each letter.
All three use 18 black frames on solid ink and 24 white frames to erase.
For thin edges Steady uses six black frames and two white. Soft start
uses four black and one white. Direct gray uses three black frames from
paper, holds repeated gray and lifts old black toward gray on the
finishing pass. These settings ask for the finishing pass as soon as
input permits it. A new turn can preempt it. Continuous gray areas
use separate lifts based on the previous shade, with an extra white
frame on a fraction of recent gray edges. A dark stroke repeated over
many pages does not by itself change a flat gray fill.

For darker lettering on white, **Dark text** makes more of each antialiased
edge solid black without changing spacing. **Deep ink** splits the same 18
black frames around a neutral frame. **Dark text + Deep ink** combines the
two. Typography presets preserve the selected curve.

Short ink is the control for comparing predictive turns. The daytime
alternatives to Black preview track six bits per pixel and use about
311 KiB of RAM while selected. These waveforms are experimental.

**Direct black** is an experimental night mode for Books and Edition.
It preserves illustrations and uses about 414 KiB for drive history.
It can leave visible ghosting. Choose **Direct gray** to return to the
default daytime setting.

Choose **Settings → Reading controls → Full refresh → Never** to disable
scheduled clears across the A4. With a numbered interval, **Gray refresh →
Skip scheduled clears while reading** exempts only grayscale reading pages.
This switch starts off. The A4 saves these choices locally. You can still
tap the page count or choose **Clear screen** for a manual refresh.
Switching display modes or recovering from a failed refresh can also
cause a full clear.

To repeat the isolated test, enable `EEGO_A4_PICTURE_CHECK` in that trial configuration and build the app. This diagnostic substitutes a generated seven-section illustrated EPUB for the sample. It runs before networking and autosave, displays its medians for 35 seconds and restarts into the fallback. It uses the SD cache for the reopen check. The two turn sequences both use the embedded book with no SD cache so they isolate page preparation and controller staging. The interrupt test abandons a partial PNG before retrying it. Use the regular build for reading.

On one physical A4, build `601775620e4f` produced the following times in milliseconds. The three matching sections skipped a non-linear insert. All three direct turns missed and all three prepared turns hit both the page cache and controller. The rendered pixels matched for every comparison.

| Section index | Decode and render | Reopen SD mask | Prepared draw | Cold turn through preview | Prepared turn through preview |
|---|---:|---:|---:|---:|---:|
| 2 | 698.0 | 55.8 | 29.9 | 1252.2 | 448.4 |
| 3 | 701.4 | 55.6 | 29.9 | 1252.2 | 448.4 |
| 4 | 697.5 | 55.6 | 29.9 | 1252.2 | 448.4 |

The first two columns measure rendering after layout. Turn times start at simulated key dispatch and end when the first panel drive returns. They exclude idle preparation and later gray refinement. These full-page PNGs use dithered black and white in the grayscale reading mode. The results leave first readability, visual ghosting and performance on other books unmeasured.

## Controls and reading

### A4 reading shortcuts

| To do this | Use this control |
|---|---|
| Turn one page in Books or Edition | Swipe left to advance or right to go back. Start in the text area away from the light controls and lift your finger. The side keys also work. |
| Adjust type in Books or Edition | Pull up near the bottom center for size and spacing. Pull up again for the full drawer or tap **Aa** directly. Swipe left for **Page**, right for **Type** or down to close. |
| Choose both margins in immersive mode | Tap **Aa → Page → Margins** and choose a miniature page. Side margins grow across the grid. Top and bottom margins grow down it. |
| Turn pages in immersive mode | Tap the left or right third, swipe or use the side keys. Tap the middle third to show the controls. |
| Clean a ghosted page | Tap the page count or progress indicator at bottom center in Books or an Edition story. In immersive mode, tap the middle third to reveal it first. With anti-aliasing on, the screen flashes white and repaints the same passage. |
| Page through the library, contents, bookmarks or fonts | Use the side keys for a page at a time. Tap a row to open it. |
| Find a book sent over Taildrop | Wait for **saved** on **Receive files**, tap **‹ Home**, then open **Books**. The three newest unopened EPUBs appear above Continue on the root shelf until opened or restarted. Files remain on the card. |

Horizontal swipes leave links and pictures alone. To follow a link or enlarge an illustration, tap it. If a gray page repeatedly shows old lettering, use **Aa → Type** to turn off **Anti-aliasing** in that app. **Darker fonts** works independently.

### Display and navigation

- On the **A4**, open **Settings** at the foot of Home. Put the sun higher for brighter light or farther right for a warmer tint. Touch the vertical scale to adjust brightness alone. **Fine tune** exposes the two tracks and their step buttons. On lit models, swipe vertically within 44 pixels of the right edge to change brightness or the left edge to change warmth. Up increases the value. **Reading controls** lets you reassign each edge or turn it off, request a full clear and set the interval in changed frames. Identical frames do not advance the counter.
- **Fast paging on A4** works while reading a book or an Edition story. Press the side keys again during a refresh. The reader follows up to 32 queued presses in order, including reversals, and draws the destination once. Books can cross chapters. Edition stops at the story boundary. A held key counts once. Release both keys after pressing them together. Taps and menu actions stay out of the queue.
- In **Settings → Reading controls**, tap the center of the miniature to give Books and Edition the full page. Turn the sample with the side keys. Tap or slide a setting beside either edge of the miniature to assign that edge. Open **Aa → Page** to adjust **Left/right** and **Top/bottom** independently. Slim, Normal and Wide give 12, 28 and 48 pixels at each vertical edge on A4. The side margin stays in effect in standard mode. Tap the middle third to show the controls without moving the text. Tap the middle away from a link or picture to hide them again. The outer thirds turn pages all the way to the corners. A link or illustration in those zones opens directly. In the middle, tap once to show the controls and again to open the link or illustration.
- **Aa** previews the current passage. Books and Edition remember separate type and page choices. The 238 PPI A4 uses native 21, 24, 28, 34 and 39 px faces. Books defaults to 28 px and Edition to 24 px. On A4, **Aa → Type** offers independent **Darker fonts** and **Anti-aliasing** switches. Anti-aliasing is off by default. It uses the panel's native middle tone for glyph edges. Normal builds use the committed packs under `fonts/a4`. To rebuild them with the [font prerequisites](../books.md), run `python3 tools/typefaces.py --a4 /path/to/node_modules/@fontsource-variable`.
- **Books on A4** uses the Plus EPUB engine with illustrations, links, contents, bookmarks and publisher or card fonts. Put DRM-free EPUBs on the card. The sample also works without a card.
- On the **X4**, use Up and Down to move through a list, Left and Right to jump by six rows, OK to select and Back to return. In a book or conversation, use the side keys to turn pages. OK opens the menu. Choose **Reading style** to change the page or **Reply** to start typing.
- **Books on X4** requires a writable microSD even for the sample. The shelf lists up to 95 root-level EPUBs and the sample. The [streaming reader](tests/volume.md) extracts one book to `.distraction/volume.txt`. It renders UTF-8 text with four built-in faces. Images, CSS, embedded fonts and link navigation remain outside this renderer. The most recent book and byte offset are saved on exit or sleep.

## Connected features

On the A4, open **Settings → Network**. [The peaks across the top](../docs/controls-a4.png) show all networks in scan order. Taller means stronger. Tap or drag across the peaks to inspect a signal, then tap the large name or a row. A secured network shows its name above the password and offers **Join** after the first character. An open network has a single **Connect** confirmation. Use **Other Wi-Fi** to type a hidden network’s name.

In **Settings → Evener Hubs**, the solid cable goes to the current Hub. Touch a socket, move the cable or use the side keys. Check the full address, then tap **Switch Hub**. To remove another saved pairing, select that socket and choose **Forget… → Forget Hub**. **Add → Use invitation** accepts a temporary invitation. Up to four addresses share a single saved record. A failed write keeps the current route. Finish an Evener draft before switching.

The X4 defers Wi-Fi until a network feature is opened. A4 starts it at boot. **Network** accepts an SSID and visible password. Successful association with a new IP lease saves the profile. Tailscale requires time sync, enough free memory and approval via its QR code. The A4 has room for a larger peer table. On the X4, Wi-Fi association alone does not establish a tunnel.

- **Evener** uses a temporary `evener.invite` at the card root. On A4 open **Receive files** to receive that exact filename by authenticated Taildrop. The reader refuses an invalid file, an overwrite or a partial transfer. **Pair with Hub** validates and removes the file before submitting the claim. Compare every group on the Hub and reader before approving. On X4 remove the file manually. Select an existing conversation or pick a directory and model for a new session. Use touch or move the highlight with the directional keys and press OK. The keyboard supports printable ASCII and up to 1,024 bytes per prompt. **Done** opens a paginated review. Read through the end, then explicitly choose **Send reply** or **Start session**. Neither profile needs a microphone.
- **Edition** uses its own phone approval and credential. Open the paper, browse stories by topic or select sources, feeds and saved posts. On A4 use the page keys to reach Sections, tap anywhere on a brief or its story count to open the list, then choose **Full view** to read through it. On the A4 the saved paper, catalog, sync and live requests run on a worker. Pages already in memory remain available during sync. A request for a saved story can borrow the card between catalog reads. For an uncached section, source or live list, the header offers **Cancel** after a quarter second. Back also cancels these reads. A canceled read returns to the previous page. Writes to the service finish before navigation resumes. **Read & next** marks an article read. On A4, **Sync** offers 16, 32, 64, 128 or 256 MiB of card storage. The X4 has live requests only. The [Edition server instructions](../edition.md) describe the required endpoints.
- **Receive files** on A4 connects to the saved network automatically. Taildrop listens while this screen is active, subject to available memory, card and network. See [Taildrop](../transfers.md) for the file and sender restrictions.

Credentials in internal flash and book text, articles and invitations on the card are unencrypted. Keep configured images, cards, backups and logs private.

## What fits

These figures come from ESP-IDF builds of `8600ae8` with an Edition peer configured. The app and bootloader for each target passed chip ID, checksum and validation hash checks. The remaining internal memory comes from the linker map before startup allocations. It is **not** a measurement of free heap on a running device.

| Target | Portrait | App bytes | Bootloader bytes | Internal bytes remaining | PSRAM |
| --- | --- | ---: | ---: | ---: | ---: |
| [EEGO A4](https://github.com/Free-Ink/freeink-sdk/blob/3b5b9b60ec6ef086498862cbbd8784c8eeda6c80/docs/eego-a4-support.md) · ESP32-S3 | 552 × 768 | 2,096,736 | 20,640 | 209,222 | 8 MiB |
| [Original Xteink X4](https://github.com/open-x4-epaper/sample-firmware) · ESP32-C3 | 480 × 800 | 2,145,200 | 20,704 | 212,725 | None |

On X4, subtract a 48,000-byte display buffer, a 20,480-byte main stack and the 144,096-byte [MicroLink startup threshold](main/link.cc) from 212,725 bytes. That leaves 149 bytes **before** the 6,144-byte link worker, Wi-Fi, the RTOS and filesystem. Expect **Not enough RAM for Tailscale**. Treat Evener, Edition and Taildrop as unavailable on that board. A successful host run exercises the app protocol over loopback without the embedded tunnel. The next hardware measurements are free and largest heap blocks before and after Wi-Fi, task stack high-water marks and card import peaks. Reducing the workload is required before relaxing any startup checks.

X4 caps each inbound WebSocket message and Edition response at 12 KiB, with no compressed Edition reply expansion. The Hub test originally returned a 13,187-byte transcript. Requesting two turns, one lookahead turn and a 2,048-byte message limit brought that fixture to 4,676 bytes. Larger responses can still exceed the cap. A4 retains the larger Plus response limits. Both profiles bound the core EPUB import allocations to 68 KiB, excluding paths, stdio and task stacks.

## Build without flashing

Use the [root prerequisites](../README.md#start-on-your-computer), Ninja, the `patch` utility and [ESP-IDF 6.1](https://github.com/espressif/esp-idf/tree/94639ab7251fc8230ca725df638c9a57dbb17153) with both the ESP32-C3 and ESP32-S3 tools. Activate the IDF environment. From the repository root, run these commands in Bash. The two configurations share the component cache, so build them sequentially.

```bash
git submodule update --init --depth 1
make assets
export IDF_COMPONENT_MANAGER=1
for profile in x4:esp32c3 a4:esp32s3
do
    board=${profile%:*}
    chip=${profile#*:}
    build="$PWD/build-$board"
    IDF_TARGET="$chip" cmake -S ports -B "$build" -G Ninja \
        -DIDF_TARGET="$chip" -DSDKCONFIG="$build/sdkconfig" \
        -DEDITION_NODE="${EDITION_NODE:-}"
    IDF_TARGET="$chip" cmake --build "$build" --target app bootloader partition-table
    python -m esp_idf_size --no-color "$build/distraction.map"
    python -m esptool --chip "$chip" image-info "$build/distraction.bin"
    python -m esptool --chip "$chip" image-info "$build/bootloader/bootloader.bin"
done
```

To include Edition, export `EDITION_NODE` as the Edition machine's Tailscale node name first. Configuration resolves the address and Serve name through the local Tailscale CLI. Pass `-DEDITION_NODE="$EDITION_NODE"` when configuring each new build directory, including one-boot trials. Check for `Edition enabled on Home` when configuring the firmware. Leaving the node empty omits the app from Home, even on a paired device. To restore it, build with the same server selected. The reader reuses its saved login only when the configured address and port match.

## Try the A4 and Plus on a Mac

Run `make a4-simulator` with SDL2 and the host dependencies below installed. The window uses the A4’s 552 × 768 layout, firmware menus, gesture recognizer, text renderer and gray edge mask. Choose **Books → The Tidal Railway** or open **Edition** for a sample paper with sections, linked sources and saved articles. The simulated card and settings last for one run.

Click to tap. Drag sideways for a page swipe or vertically along an edge for a light gesture. Pull up from the lower third of the text for the [reading drawer](../books.md#tune-the-page). Use Up and Down for the page keys, Return for Select and Escape or right-click for Back. Close the window to finish. In the offline simulator, Sleep and a confirmed restart also close the window.

The default window stays offline. Run `make a4-simulator-check` to test the sample paper and book without any account access. Both simulator modes draw complete frames without emulating panel timing or ghosting. The offline window includes simulated Wi-Fi, Taildrop, frontlight and restart controls.

### Check an EPUB without connecting to any service

Run both checks with a local book. Each simulator uses a temporary copy, walks every entry in Contents, and compares its miniature with the rendered destination. The checks print counts and leave the original EPUB alone.

```sh
DISTRACTION_SIM_EPUB="/path/to/book.epub" make a4-simulator-check books-simulator-check
```

### Browse real data in a read-only window

Start Tailscale and the local Evener Hub on the Mac. Replace `my-edition` with the Tailscale machine name of your Edition server. Choose either command, or run each in its own terminal to see both windows side by side.

```sh
make a4-simulator-live EDITION_NODE=my-edition
make plus-simulator-live EDITION_NODE=my-edition
```

In either simulator, tap the small tab at the top center of Home, Library or a reading page to switch apps, open Settings, or adjust the lamp over the page. You can also pull down from the top center, including in Evener and immersive reading. Click **Close**, the current app or the exposed passage to dismiss. The light controls update the simulated settings. The Mac display keeps its own brightness. The A4 input driver recognizes the pull gesture. Use the tab on the Plus, whose touch driver delivers taps.

![Switching apps over Edition in the two A4 themes](../docs/switcher.png)

Try **Settings → Themes**. Tap, drag vertically or use Up and Down to compare both versions of Home. A theme changes only when you select its name at the bottom. In **Evener Hubs**, pull the cable toward **Add** to preview a second socket. Live windows cannot pair, switch or forget Hubs.

**Settings → Wi-Fi** in a live window is a read-only rehearsal. It uses sample signals unless you set `DISTRACTION_SIM_WIFI` to space-separated levels before launch. A negative number means secured, a positive number means open at the corresponding negative dBm, and zero means unknown strength. For example, `DISTRACTION_SIM_WIFI="-48 62 0 -80"` produces four anonymous stations. A hollow mark means there was no signal reading. The simulator never joins a network.

Try these with a book open in either simulator.

- Touch **Book pages**. You can pull the tab up and release near the top for an early page or near the bottom for a later one. Touch the right edge to try another page. Tap the excerpt to jump or close the switcher to stay put.
- The same bottom tabs also work for **Paper** and **Live** in either theme when those lists are loaded. In [Settings → Mac connection](../docs/mac-connection.png), tap a branch to open the paired app. Each mark represents a section or session already loaded in this window.
- In Snow Crash, let the first Live list load in the switcher. Click **Peek** under the face. Move along the column of faces or use the up and down keys. **Also in** lets you inspect up to two other sessions from the same project and host. **Open session** enters the transcript.
- In Diamond Age, visit the front page of Edition once. With a paper loaded, click **Peek** beside Edition. Touch a section tab to try another brief. The story count opens the selected list. The exposed page beneath the panel takes you back without opening anything.
- Pull from the top center past one third of the screen to land on an item. Release farther down for a later item. Drag along the right-hand index or tap a new position. If there is no suitable batch loaded, you get the ordinary switcher.
- Place the sun in Settings or in the switcher to move the lamp level and mix together. Click **Fine tune** on the glass to reveal individual tracks. Use **Reading controls** next to it to enable immersive reading. In **Aa → Page → Margins**, drag the sides, the top or bottom, or the middle of the passage for line spacing.

The [A4 preview](../docs/peek.png) and [Plus preview](../docs/peek-plus.png) use sample data. The read-only simulators follow the first Live batch while the Snow Crash switcher or either theme’s Live preview is open. A project, filter or open conversation keeps its place. The firmware uses the roster its own client has already loaded.

[Compare the Plus switcher](../docs/switcher-plus.png) and [A4 Settings](../docs/themes-settings.png).

To try the library with your own book, set `DISTRACTION_SIM_EPUB` to a DRM-free EPUB path before launching either window. Open **Books → Covers → Shelf**. Each window uses its own temporary copy. The same option adds a walk through the cover grid and opens the book during the read-only checks.

On first use, approve **Distraction Mac Simulator** in your browser. The launcher remembers this separate Edition login in Mac Keychain under the server’s Tailscale DNS name. It uses the existing Mac login for the local Hub. The Hub connection stays on loopback and Edition goes directly to the chosen peer on port 8080. Neither service needs a login from a physical reader.

Look for **Live · Read-only** in the title bar. Open **Edition** to read the paper or **Evener** to browse projects, sessions and conversations. The simulator hides editing controls and only allows browsing requests on its network connections. This restriction belongs to the simulator. The underlying service logins retain their normal permissions. Edition loads on demand. Card sync and file transfers require a reader. Use Escape or right-click to go back. Use the arrow keys for page turns. The Plus also accepts Page Up, Page Down and the scroll wheel. Closing a window discards its local preferences.

In both live windows, drag sideways across text to page through a book, story or list. Drag up from the lower third near the center to adjust size and spacing. Release to see the drawer. Tap its handle to expand or shrink it. Tap the preview to return. Both windows simulate these gestures. The physical Plus currently supports taps and keys.

The upper-left arrow names the parent. Open the menu from the upper right or tap the center of a normal reading page. Page back and forward at the bottom corners. In Evener, **Latest** sits between them. The live windows omit commands that would operate the hardware, including sleep, restart, file transfers and clearing the display.

#### Opening conversations

On the A4, Plus and both simulators, pause on a session using the roller or page to another screen of sessions. After 300 ms the reader can fetch the latest messages for that one position. Moving away interrupts the request. The A4 and read-only simulators can join the matching request in flight. The Plus needs a live subscription when opening a conversation, so it uses completed previews and requests its own subscribed window.

- **Cached · Updating…** means you’re reading the previous window while the reader checks the Hub. When the reply arrives, the reader keeps your page if you’ve moved back and follows the end if you’re on the last page.
- Without a saved window, a slow open shows the session title and any preview from the list. If the host drops out, **Latest** requests the same session again.
- While earlier or newer messages load, the local page keys and bottom corners still turn pages. The center shows your position in the loaded text. Use **Cancel** at the upper right or press Escape to return to the prior view.

Each reader keeps up to eight latest windows in RAM, with a 512 KiB budget for their contents. Windows expire two minutes after fetching. A successful refresh renews the entry. Closing a simulator, restarting a reader, pairing or switching Hubs drops the cache. The reader reuses a clean authenticated connection within the same login and drops it on interruptions. The Plus keeps the open conversation’s subscription separate from other reads.

On paired readers, a cached preview has no writable session identity. Opening the conversation checks the current identity and fetches the messages before enabling input. Cached pages never carry drafts or paging history into another session. Live simulator checks stay read-only.

**Feeds** in a live window lists subscriptions from Edition’s feed directory. It skips the web sidebar’s additional social links. Opening a post leaves its read state unchanged. Back returns to the same feed page. **‹ Feeds** returns to that feed’s place in the directory.

In Evener, the readers fit whole sessions and projects to each screen. Longer titles get up to three lines. Each row keeps its message preview or project summary when available. The side keys and footer move through the loaded records before fetching another batch. Edition fits as many whole rows as each page can hold, based on the headlines, excerpts and sources. The screens share Home, session lists, transcript paging, section rows, source navigation, book navigation, reading settings and light controls. Network setup, audio, hardware input and panel refresh use the device adapters.

With a populated paper and Hub, run `make a4-simulator-live-check plus-simulator-live-check EDITION_NODE=my-edition` to exercise Reading controls, page through the loaded sessions and projects, open a conversation, the paper, a full story and Inbox on both layouts, page through a section when it spans multiple screens, check every Inbox row in the first batch in both directions, open an article and return to the same screen, switch a subscription between All and Unread, and return to the directory without showing a window. The checks report counts and keep the contents private.

Set `DISTRACTION_CHECK_ALL_SESSIONS=1` to open each row in the first Live batch. The check requires a response for the selected session, scans the rendered transcript and checks that Back restores the same list. Each row reports the time from tap through drawing the page, the portion spent fetching and decoding the latest window, and the number of messages displayed. The check reopens each row and reports the time to draw the cached page separately from the time to show the refreshed window. It verifies the selected conversation before and after the refresh, checks connection reuse and exercises local paging during an earlier-history request when the batch includes a suitable multi-page transcript. A successful window can contain zero messages if the last turns contain only tool activity. A failed fetch that leaves only the list preview fails the check.

To check a mixed list of reachable and unavailable sessions, set `DISTRACTION_CHECK_SESSION_WINDOWS=1` instead. This separate check goes straight from device settings to the Live list. It checks reopens against fresh replies and verifies that an unavailable row shows only its own preview with no writable identity. Back must restore the same rows. The check reports missing replies separately and fails if any request goes unanswered or no conversation could be refreshed. The full walkthrough still requires a successful open for every selected row.

For slow remote opens, compare the running controller's build in `evener hub endpoint --json` with the installed CLI. The controller should forward one bounded `thread/turns/list` request to the owning Hub. Looking up the entire roster again can cost much more than fetching the messages. If the Hub read dominates, compare the controller and owner logs for `slow message window`. Their source timings include the wait for the next hop.

## Test on a Mac

After configuration, the host tests use the downloaded cJSON and libsodium sources and macOS CommonCrypto. Run the profiles one at a time. Optionally export `EDITION_SOURCE` for a local [Edition checkout](https://github.com/obra/edition/tree/1b8d6baf90ba9bdc468bb191c98d31414a6fbf19) and `EVENER_SOURCE` for an [Evener checkout](https://github.com/prime-radiant-inc/evener/tree/07973926fff9fc911bf9ab8c4ade9d00f760d920) with its Hub frontend dependencies installed. The service tests require Go and the Hub fixture also needs Node and uv. They use disposable data and a fake model provider.

```sh
BOARD=x4 sh ports/tests/run.sh
BOARD=a4 sh ports/tests/run.sh
python3 -B ports/tests/volume.py
```

The tests cover the controls, page boundaries, reading position, typeface restore and saved Wi-Fi selection. With both service fixtures enabled they follow a paper to a source and check its read state, pair with a Hub, walk a ten-prompt conversation in both directions and verify that a 165-character draft arrives only after review and Send. Real touch calibration, button thresholds, power and wake, SD timing, enrollment and transfer over the radio still need device trials.
