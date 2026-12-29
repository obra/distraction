# Books on the Plus and A4

## Read on the device

Open **Home → Books**. Read the included *The Tidal Railway* or browse a microSD card. Put DRM-free, reflowable EPUBs in the card root or folders. Insert the card before boot. A card is optional. Books works without Wi-Fi, Tailscale, Edition or a Hub.

In either theme, tap **List** for authors and reading status or **Covers** for two rows of three large jackets. Both views show jacket art from the EPUB and keep the same entries and folder position. In a folder with one book, **Covers** gives it the whole shelf. The Library counts shortcuts to recently read books in folders separately. If a book has no supported cover, its title selects a bookplate.

[Send books and fonts by Taildrop](transfers.md) while the Plus is awake. **Home → Receive files** shows the name to pick on your Mac or phone. It can receive while you read. Return to the root shelf to see new books. If you already have **All books** open, tap **Rescan**. Up to three recent arrivals can appear ahead of your reading history until opened or restarted.

| Gesture | Action |
| --- | --- |
| Upper or lower side key | Previous or next page, also in the shelf, contents and bookmarks |
| Three capacitive dots under the Metalio Plus display | **Home**, **Previous**, **Next**. The two page dots follow the side keys, including in immersive reading. Lift between presses. |
| Tap the left or right edge | Turn one page, continuing across chapters |
| Tap an illustration | Fill the page. Tap anywhere to return to the same passage, or use a side key to turn the page. |
| Tap the center of a text page | Open the book menu |
| Tap the page count at bottom center | Clear residual ink and redraw this page in place |
| Tap the bookmark beside **Aa** | Add or remove a bookmark. A filled bookmark marks a saved page. |
| Tap the bookmark row in **•••** | Change the bookmark and see its new state without leaving the menu |
| Tap underlined text | Follow an internal link. Use **‹ Return** at the top left to get back to your passage. |
| Use **••• → Jump in chapter** | Tap the ruler to preview that part of the chapter. Tap a miniature to enlarge it, then tap the large page to jump. **‹ Return** takes you back. |
| **Contents** | Browse chapters, pages and pictures, or choose **List** for longer titles |
| **Reading settings** | Tap **Aa** or open **••• → Reading settings**. Preview the passage you’re reading, then tap **Done** to resume. |
| **Library** | Return to your shelf |
| **Home** | Switch apps. Return to Books to resume. |

The page number counts pages in the current part of the EPUB. The line above it estimates progress through the whole book using the uncompressed sizes of the reading sections. A separate cover image counts as a single small section. Changing type size can change the estimate.

Open **••• → Bookmarks** to pick a passage by its first words. Use **Return** to get back to where you started. If changing the layout puts two saved passages on the same page, tapping the filled bookmark lets you choose which to remove. Tap **Book** to cancel.

### Find a book across folders

Tap **All books** at the top right of any folder. On the first visit Books checks the EPUBs in small batches and saves a catalog on the card. Later visits, including after a restart, reuse that catalog. The built-in sample stays on the root shelf.

- **Titles** opens on covers. Books with readable metadata come first. The index ignores an initial *A*, *An* or *The* when filing English titles. Tap **A-Z** to see the distribution, then choose a letter. Use **#** for numbers and other initials.
- **Authors** groups books by the author name in the EPUB. Tap a name to browse that author’s titles. **Back** takes you to the same place in the author list.
- **Recent** and **Marked** draw from your saved reading history. Marked shows books with bookmarks. Open a book and choose **••• → Bookmarks** to pick a passage.
- Tap **Find title or author**. Enter words in any order with the letter and number keys. Common Latin accents match their unaccented letters. Tap a match as you type or choose **Results** to see the full set.
- Tap the ruler between **Previous** and **Next** to jump far across a shelf. Use the side keys to move one shelf at a time. After opening a book, tap **Library** to return to the results. **Folders** returns to the original directory and view.

After adding, replacing, moving or deleting files on a computer, tap **Rescan**. Books also checks for new arrivals when you return from receiving EPUBs by Taildrop. **Cancel** returns to the folder and leaves the last complete catalog in place. A file without readable metadata can still appear under its filename or Calibre folder label with **Unavailable** on its cover. Selecting it leaves your reading position alone.

Books uses the cover named by the publisher. If there’s no declared cover, it looks for a picture on the opening page, including scanned pages with an OCR transcript. An index linking to four or more pictures can show a mosaic of four local images. A marked text-only title page gets a typeset jacket using its heading and byline. Other books keep a decorative bookplate. Books looks inside the EPUB and leaves the file unchanged.

Books stores the catalog at `.distraction/books.idx` and saves rendered covers as you browse. While you browse, Books uses idle time to prepare up to six covers on the next shelf. Folders and All books share the same saved artwork. Jumping ahead or paging quickly can still take longer when the images have never been decoded. Books keeps search keys, author names, sort order and matches in memory. Only visible books need their full title and path read from the card. A rescan writes a separate file and needs space for both copies. If the card is read-only, Books can still build a smaller temporary index.

**Partial index** means the scan reached its estimated 1.5 MiB catalog budget or could not check part of the directory tree. Type a few words and choose **Search card**. This checks folders again, keeping only matching books in memory. It can take longer than searching the index. If the result still says **Partial index**, narrow the query or return to **Folders**.

### Find a chapter by sight

Open **••• → Contents**. The grid shows up to nine chapter openings, starting with the group that contains your current passage. Look for the chapter number in the lower left corner of each page. Each miniature shows the page you will land on, including any illustrations, in your current reading layout. The thick frame and diamond mark the current entry. A title page before the first chapter may have no matching entry.

![Opening pages from The Tidal Railway on the Plus](docs/book-contents.png)

- Tap anywhere on a chapter, including its title, to explore it in groups of nine pages. In your current chapter the grid opens around your reading position.
- Tap **Read start** to go straight to the chapter opening. Use **Return** to go back.
- The first words under each miniature help you recognize a passage. Tap a page to enlarge it. The side keys now move one page at a time. Tap the enlarged page or **Read here** to move your reading position.
- Use the top left control to go back one level. **Pages** restores the same page group and **Chapters** restores the chapter group.
- The side keys and **Previous** and **Next** move nine entries at a time. **List** gives long titles more room and opens a chapter directly. **Minis** restores the same group as pictures. Chapters and Pictures remember their own view while the book is open.
- Tap **Book** to dismiss Contents without moving.

The reader uses the book’s own navigation links. A chapter can start partway through a page, and two links can point to the same page. Books without a contents list use the publication’s reading order. If an opening image cannot be rendered, the title remains available.

### Keep two places open

In **Contents**, tap **Pictures** to see illustrations in reading order. A repeated image appears once, at its first use. In a gallery of up to three pictures, tap anywhere on the row, including the caption. Tap a picture to enlarge it, then use **Read here** to open its source page in context. The reader scans the book the first time you open Pictures. Large books can take longer.

To keep a map nearby while you read, enlarge it and tap **Keep open**. The book returns to your passage. Tap **Swap** in the header to see the map, then **Swap** again to come back. Each place follows your page turns independently. You can also hold an ordinary page from the chapter explorer. In immersive mode, the header appears when you keep a page. Tap the middle third of the page to bring it back later.

Choose **••• → End swap** to release the other place. If you close the book while viewing a held picture, reopening takes you back to the reading passage. **Replace held** trades it for a new one. The second place is temporary and belongs to the open book. Use a bookmark for a passage you want to keep after closing the book.

### Look ahead in a chapter

Open **••• → Jump in chapter** and tap the ruler. On the A4 and in both simulators you can also drag along the ruler and lift. Chapters of four pages or more open on a grid of up to six pages. Shorter chapters show a single large preview. To start on your current page, tap the tab at the top of the page and choose **Book pages**. In immersive mode, tap the center first to show the header.

![A4 chapter grid and enlarged page](docs/chapter-preview.png)

- **Minis** shows nearby pages. Use the side keys to move a group at a time. Tap a miniature to enlarge it. **Page** enlarges the outlined page.
- In the large preview, the keys move one page at a time. The right edge spans the whole chapter in both views. The diamond marks your reading position.
- Tap the enlarged page to move there. **Close** or **Back to page** dismisses the panel without moving. After jumping, use **Return to passage** in the book menu to go back.

The images use your book’s current type, margins, line breaks and illustrations. If memory is tight the reader can show a text excerpt instead.

### Tune the page

Tap **Aa** for the full reading drawer. Tap **Larger sample** to leave just size and line spacing under your passage. Try a setting, then tap the passage or **Done** to keep reading. Tap **All type** or **Page layout** to expand the drawer.

The quick controls follow **Settings → Themes**. On **Snow Crash**, tap a letter for size and one of the three line samples for spacing. Each control leaves the other setting alone. On **Diamond Age**, tap a book spine for the size and a sample of three lines for the spacing.

![Snow Crash spacing samples and Diamond Age spines on the A4](docs/themes-books.png)

On the A4 and in both simulators, pull up from the lower third of a page, away from the side edges, for the small drawer. Pull up again for **Type**. Swipe left for **Page**, right for **Type** or down to close. Lift your finger to apply each gesture. On the physical Plus use the tap controls.

For a page with just the book, tap the miniature reader’s center in **Settings → Reading controls** to choose **Immersive** from Home on either touch reader. The text fills the space used by the toolbars. Tap the left third to go back or the right third to go forward, even at the corners. Tap the middle third to show the controls, then tap the text in the middle to hide them. A link or illustration in an outer third opens directly. In the middle, tap it a second time. The side keys always turn pages.

With immersive reading on, open **Aa → Page** and tap **Margins** or the miniature page next to it. On the A4 and in either simulator, drag either side of the passage in or out to shift both side margins. Pull the top or bottom edge to move both vertical margins. Drag the middle of the text down to open up the lines, or up to draw them closer. The text reflows on release. A longer drag can cross two steps.

On either reader you can also tap a line sample or pick one of [nine printed areas](docs/margins.png) to set both margins with one tap. Side margins grow from left to right and vertical margins grow from top to bottom. Tap **Layout** for the individual **Left/right** and **Top/bottom** controls. Choose **Slim**, **Normal** or **Wide** independently for each pair. Side margins also apply in standard mode. Standard pages reserve space for the controls and leave your immersive top and bottom setting alone. Books and Edition remember separate choices.

Choose **Compact**, **Classic** or **Open** to adjust the layout while keeping your typeface, ink weight and smoothing. The preview shows lines from the current page. On a cover or title page without body text it shows a type specimen. Tap **All controls** to return from the larger sample.

- **Type** shows the four built-in faces in their own lettering. Choose from five sizes (21–39 pixels on A4 and 26–49 on Plus), regular or darker ink and three line spacings.
- On the Plus, **Aa → Type → Direct gray** smooths letter edges. Tap it again for monochrome text. With Direct gray, **Darker fonts** darkens the edges without widening the letters. In monochrome it thickens the strokes. Direct gray starts off, and changing it keeps the same line breaks. Books and Edition remember it separately. On the A4, use **Anti-aliasing** and choose the panel drive under **Settings → Reading controls → Gray refresh**.
- **Page** adjusts the margins, alignment, space between paragraphs and first-line indent. **Hyphens → Book** lets the reader break at soft hyphens the publisher included. **Off** leaves these words intact when they fit on a line.

![Quick reading controls in Edition on the Plus](docs/themes-controls.png)

The same taps work in [Edition](edition.md#make-the-paper-yours). Your choices apply across Books. Edition keeps its own settings. The controls work without a network connection.

### Choose a font

Open a book and choose **Aa → Type**. Tap a face to try it on the current page. The four built-in faces are **Source Serif**, **Grotesk**, **Literata** and **Atkinson**. Try Literata at 35 px for a novel, or Atkinson Hyperlegible Next at 30 px for distinct letter and number shapes. Choose **Publisher & card fonts → Publisher** to use fonts embedded in the EPUB. When a book or card font is selected, tap its name above the four faces to return to the picker.

![The same opening page in Literata and Atkinson](docs/reading-pair.png)

*Literata on the left and Atkinson on the right. These pages were rendered from the full upright TrueType faces on a simulated card.*

Put TTF, OTF or TTC files in a folder named `Fonts` at the root of the microSD card. Reopen the picker to scan the folder. Select a file by name. The first face of a collection is used. If the reader cannot open the font, it keeps the preference and uses Source Serif for that section.

The picker lists up to 59 files with names up to 120 bytes. Each section can load up to eight publisher faces, 2.5 MiB per file and 3.5 MiB combined. Local CSS URLs resolve from their own stylesheet. The reader does not contact font servers. The Japanese fallback includes kana, half-width forms and both JIS X 0208 kanji levels. Coverage beyond those sets depends on the selected face.

Books keeps text locations, bookmarks and reading settings in internal NVS. Each location refers to a spine item, paragraph and byte offset. This lets the reader reflow text without relying on a fixed page number. Replacing a file at the same path can invalidate old locations. The page count applies to the current chapter. When space permits, **Ch** gives the chapter number. **Next chapter** appears on its final page when another chapter follows. The progress line estimates your place in the whole book by giving each item in the spine equal weight. Front matter and notes can each count as an item. Open **•••** to see your place in the chapter.

The shelf promotes up to three recent books. The history budget is 2,000 bytes for up to 16 recent books and 32 marks per book. Long paths or many marks reduce the number of older records that fit. The device coalesces rapid page turns for two seconds before requesting a save. Abrupt power loss can lose recent turns. No history is written to the card or sent to a server. Internal storage is shared with the recovery firmware.

### Preview storage

Books stores one-bit miniatures of chapter openings, pages and artwork in `.distraction/minis` on the mounted card. These pictures can reveal book content to anyone with the card. Removing this directory with the reader off discards the generated previews without changing bookmarks or book files. The cache has 4,096 slots in 256 files, at most about 8.5 MiB of file data on the A4 or 16.3 MiB on the Plus. The filesystem may allocate extra space.

A change to the EPUB directory, panel geometry or reading style selects a different set of page previews. Pictures are independent of type settings. Replaceable fonts from the card skip persistent text previews. With no card, an unreadable record or insufficient space, Books can still draw previews from the EPUB. The reader prepares chapter openings one at a time when idle. It prepares other pages and images as you browse.

## Use the Mac simulator

With the [simulator dependencies](firmware.md#run-the-desktop-simulator) and submodules installed, run one of the following commands in this repository.

```sh
make books-simulator
make books-simulator CARD="/path/to/a/folder/of/books"
make a4-simulator CARD="/path/to/a/folder/of/books"
```

Use a working copy of your books as the simulated card. The reader can write caches inside it. **make books-simulator** opens the Plus. **make a4-simulator** starts at A4 Home. Choose **Books → All books** to search the folder and its subfolders. Click to tap and use the arrow keys to turn pages. In the Plus simulator, **Home**, **Page Up** and **Page Down** simulate the three front dots. **Home** or Escape closes the standalone Plus preview. Desktop reading progress lasts for the process. Both commands work offline.

## Rendering and limits

The archive reader uses miniz and pugixml for the container, package, spine, EPUB 2 NCX and EPUB 3 navigation. The layout engine supports headings, emphasis, quotations, ordered and unordered lists, basic tables, captions, preformatted lines, superscripts, subscripts and internal notes. A discretionary hyphen appears only at a line break. Japanese line breaking keeps common punctuation attached to adjacent text. Simple element, class and ID selectors can set alignment, family, weight, italics, visibility and page breaks. See [EPUB 3.3](https://www.w3.org/TR/epub-33/) for the underlying format.

On the Plus, Books keeps the previous page and prepares up to three pages ahead, including across chapter boundaries. It skips non-linear spine entries such as endnotes. Turning a page takes priority over background illustration decoding. Changing the layout discards the prepared pages. Each 684 × 1216 sheet takes 104,576 bytes for the monochrome text and pictures, plus the same amount for the optional gray edges.

The reader can reuse the rotated middle of a prepared page after checking the visible pixels. It still draws the bookmark, progress, controls and footer on each turn. A changed passage, an overlay or a picture in Night mode uses ordinary rotation. Use **Settings → Reading controls → Clear screen** to clear ghosting. The book view ignores unrelated radio updates.

The Plus saves dithered book illustrations in `.distraction/pictures` on the card during idle time. These files contain book artwork. The Plus uses separate `.plus` files, with up to 128 buckets of 16 pictures each, about 204 MiB at maximum size. It skips writes below 8 MiB free. A missing or damaged entry falls back to the EPUB. You can remove the `.plus` files while the card is out of the reader without losing your place or bookmarks.

PNG scanlines and baseline JPEG blocks are reduced into a page-sized buffer, composited on paper and dithered with serpentine error diffusion. An image may occupy an entire spine entry. The streaming decoder accepts baseline JPEGs and PNGs up to 8 MiB. Other images have a 2 MiB limit. The maximum dimension is 4,096 pixels. For progressive JPEGs above 800,000 pixels, Books decodes the luminance of grayscale and standard YCbCr images one strip at a time, with up to 12 luminance scans. The first frame of a GIF must fit within 800,000 pixels. Unsupported pictures use alternate text when present. The folder limit is 4,096 entries, the archive limit is 10,000 members and the maximum expanded chapter markup is 1.5 MiB.

This is a reflowable reader. It has no DRM support, embedded font deobfuscation, complete CSS cascade, general SVG renderer, complex-script shaping, vertical writing, fixed-layout fidelity, search or annotations beyond bookmarks. Scripts and videos do not run.

## Page turns on the Plus

[FreeInk’s Plus display notes](https://github.com/Free-Ink/freeink-sdk/blob/3b5b9b60ec6ef086498862cbbd8784c8eeda6c80/docs/metalio-eink4-plus-support.md) and its [panel driver](https://github.com/Free-Ink/freeink-sdk/blob/3b5b9b60ec6ef086498862cbbd8784c8eeda6c80/libs/display/FreeInkDisplay/src/driver/EpdiyDriver.cpp) describe the path used by the local CrossPoint fork. The Plus has an eight-phase binary waveform in addition to the stock twenty-phase table. On monochrome turns, Books uses all eight phases with the [same black and white conditioning](https://github.com/Free-Ink/epdiy/blob/76d3793abf81f0bf9a7c1818495cd76d7679314f/src/waveforms/my_waveform.c) and keeps the rails powered for at most 650 ms after a fast turn. It releases them immediately after the final cleanup phase. Sleep and flash drain the panel under the same lock. The startup clear, explicit clean, password concealment and error recovery keep the long waveform. The reader transposes portrait tiles eight pixels at a time and expands native bytes directly to panel nibbles.

Direct gray uses the Plus panel’s GL16 profile for pages with antialiased text. The renderer packs the edge mask into the same display queue as black and white pixels. Day and night use complementary middle tones. The driver selects the vendor’s 37-phase GL16 table when available and otherwise uses its regular GL16 table. Returning to monochrome first removes any remaining gray, then the short DU path can resume. Automatic and manual cleans still use GC16. The following monochrome timings do not measure GL16.

For side-key turns, the first sample after a stable release can wake the panel while the key debounces. The page stays put until the key qualifies. A canceled press cannot draw and releases an unused power lease 150 ms after startup. Touch turns can reuse prepared pages but get no early power hint.

### Side-key timings from rest

On 25 December 2026 UTC, one-boot trial `fe280ff` ran on a Metalio E-Ink 4 Plus. It alternated two cached pages of *The Tidal Railway*, one illustrated and one text. On each turn the power task injected an 80 ms press at the first hardware sample. Timing includes button debounce, the library worker, drawing and the panel driver through the first healthy display receipt. It excludes time from finger contact to the first poll, optical settling and later white conditioning.

The [button benchmark](trial/turn_check.h) used Day, Auto and no Wi-Fi. The first 56 turns waited 1.2 seconds each. The control used ordinary rotation and powered up after the page was queued. The candidate used prepared pixels and started power during debounce. Both used the standard 48-phase maintenance table in the same binary. The two groups had equal numbers of forward and reverse turns in each category.

| Turn from rest | Per path | Control median | Candidate median | Control p95 | Candidate p95 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Partial | 24 | 359.9 ms | 293.0 ms | 437.7 ms | 316.3 ms |
| Maintenance | 4 | 1,024.1 ms | 959.5 ms | 1,029.5 ms | 979.5 ms |

The 95th percentile uses nearest rank. For four samples it is the maximum. Median rotation on partial turns fell from 13.0 to 5.6 ms. Power started early on every candidate turn from rest. These stages overlap, so their times cannot be added to estimate a turn. This test covers repeated cached pages. Opening a chapter or connecting to the network can add work.

After the rested comparison the candidate made another 321 turns with an 80 ms pause between frames and the next press request. Median key sample to healthy display was 251.5 ms for 275 partials and 918.7 ms for 46 maintenance turns. Median time from accepting the action was 202.9 ms and 870.1 ms respectively. Every seventh turn after the first cleanup used maintenance. The period depends on the pages and the refresh setting.

All 377 frames were consecutive and successful, with 54 standard maintenance cycles and no logged recovery retries. All 349 candidate turns reused prepared panel pixels. The final text page came three partial turns after the last maintenance refresh. The white pass took 76 ms and all three power controls read low.

**Idle darkening is unresolved.** The observer saw gray during a 45-second hold. The diagnostic then invoked the normal manual clear on the same page. The 1.78-second update included an 878 ms clear. The driver reported an unchanged framebuffer, a successful full redraw and all three power controls low. The page looked clean briefly and then darkened again with no further frame in the log. That observation excludes another page update as the immediate cause. Pin readings cannot measure residual electrode voltage or ink movement. The automatic comparison runs only in the diagnostic.

An earlier test, `4628c6f`, tried the vendor’s 36-phase GC16 table on the same 56 rested and 321 continuous turns. Median candidate maintenance from rest was 779.5 ms. The observer saw a gray background after the final partials. All three power controls read low after the white pass. There was no new frame for 44 seconds. The capture recorded successful final frames but its log filter omitted retry warnings. Every timed waveform was shorter than the clear alone in a recovery cycle. The shorter table is restricted to an explicit diagnostic build. The observation alone does not identify which part of the drive caused the gray.

An initial run stopped after nine turns while Tailscale started. Its flash lock resets pending key input. The standalone [trial procedure](trial/README.md#bench-check-for-reading-and-transfers) leaves Wi-Fi inactive and excludes interrupted runs. Daily Home keeps networking enabled.

### Historical action timings

On 23 December 2026 the diagnostic trial used the real screen controls to turn between the same cached pages of *The Tidal Railway*. It waited 1.4 seconds before three of the reverse turns. Timing runs from accepting the action until the input loop observes a successful displayed revision. It includes waiting for the library worker, drawing, rotation, queuing, power and panel drive. It excludes physical key debounce and optical settling after the driver returns. The test uses a private reading position and does not save it.

| One-boot diagnostic | Turns | Median | Range |
| --- | ---: | ---: | ---: |
| 3f2d245, original display path | 11 | 980 ms | 970–990 ms |
| fe4e115, fast display path | 11 | 210 ms | 206–382 ms |
| 3e3a8ab, with images and typefaces | 11 | 205 ms | 204–310 ms |
| 3e3a8ab, panel already powered | 8 | 205 ms | 204–206 ms |
| 3e3a8ab, after a pause | 3 | 302 ms | 300–310 ms |

The last two rows break down the 11 turns above them. Median panel drive went from 343 to 175 ms. Expansion went from 62 to 7 ms. The display worker can preempt the caller during queue submission, so the paint and display intervals overlap. Use `turn_us` for comparisons. No personal book was opened.

### Managing ghosting

On the Plus, scanning the screen repeatedly can darken even areas that stay white. FreeInk [documents the placement of white pulses](https://github.com/Free-Ink/epdiy/blob/76d3793abf81f0bf9a7c1818495cd76d7679314f/src/waveforms/my_waveform.c#L483-L501). The first test (`3363dd4`) extended only black-to-white transitions. In 41 alternating turns the median was 215 ms, but the shelf looked gray and blotchy. A separate full clear restored a clean background.

The [display policy](main/paper.h) applies to all the apps. It estimates ink erased by sampling pairs of pixels. A change that clears at least 1% of the panel schedules one cleanup after 250 ms of quiet. Only the latest page qualifies. The waveform uses **every** pixel in that page's transition map. It drives white on both kinds of white destination, leaves text alone and ends with three neutral phases. Only the panel worker can start this pass, with the rails already on. Lock, standby, flash access and new page requests take precedence.

In [Settings → Reading controls → Full refresh](firmware.md#device-settings), choose **Auto**, a fixed number of visible changes, or **Off**. Off skips scheduled full refreshes. You can still clear the page manually, and startup, privacy and recovery clears remain active. In Auto, a substantial change that reaches 45% accumulated erased area or follows seven partial scans uses one full-panel GC16 cycle instead. This slower clean runs as part of the change. No periodic timer redraws a static page. For a stubborn afterimage tap the page number for the longer manual clear.

### Checking paper while idle

A clean-looking frame at the end of a draw can still darken while the page is motionless. In trial `929a2bc` the shelf's last white pass finished at 20:13:21.142 UTC and the next operation started ten seconds later. The tester saw the background darken during the pause. Additional redraws cannot explain that interval.

At startup the reader uses the [TPS65185 kick-back measurement](https://www.ti.com/lit/ds/symlink/tps65185.pdf#page=21), averaging eight samples during neutral scans. The [FreeInk Plus driver](https://github.com/Free-Ink/freeink-sdk/blob/3b5b9b60ec6ef086498862cbbd8784c8eeda6c80/libs/display/FreeInkDisplay/src/driver/EpdiyDriver.cpp#L521-L566) accepts 500–3500 mV. A failed or out-of-range measurement leaves the board default of 1200 mV in use. Values refer to the magnitude of the negative common-electrode voltage. The setting is volatile. No permanent PMIC setting changes.

After a quiet page's white pass, the display worker requests power-off immediately. It reads VCOM_CTRL, PWRUP and WAKEUP from the expander and repeats the board shutdown sequence if it cannot confirm that all three are low. A successful readback verifies digital controls. It cannot measure the residual voltage on the glass or prove the contrast is stable.

### 41-turn stress test

The Plus alternated the first two cached sample pages 41 times, with a 1.4 second pause before three reverse turns. The numbers are measured from the turn action to observing a successful panel presentation. An already visible page can still receive the deferred pass. No time was subtracted for network load, cleanup or repowering the display.

| One-boot build | Median of all 41 turns | Warm fast turns | Cold fast turns | Whole-sheet GC16 turns |
| --- | ---: | ---: | ---: | ---: |
| `3363dd4`, old ink only | 215 ms | 214 ms × 35 | 316 ms × 5 | 875 ms × 1 |
| `929a2bc`, whole white background | 291 ms | 220 ms × 27 | 322 ms × 8 | 885 ms × 6 |
| `8254037`, measured panel and immediate release after cleanup | 213 ms | 212 ms × 27 | 312 ms × 8 | 882 ms × 6 |

Each subgroup shows its own median and count. The middle run includes scheduling delays during network startup. Single runs cannot establish a speedup from calibration. In `8254037`, the warm range was 211–348 ms and the whole-sheet range was 874–980 ms. A separate white pass took about 77 ms. Turns 3, 10, 17, 24, 31 and 38 used GC16. The first interval includes navigating the library and illustration before the timed portion.

The controller reported a 1200 mV measurement, matching the board default. The last shelf pass ended at 20:23:27.096 UTC, the three pins read low at 20:23:27.100 and the next test started at 20:23:56.790. No redraw or power retry appeared during that pause. Optical stability during the pause remains unconfirmed.

To compare on the glass, open **Books** and turn several pages. Return to **Library** and watch a blank margin for 30 seconds without touching it. For a clean reference on a reading page, tap the page number, wait for the clear and compare the same margin again.

## Font and image sources

The build uses [FreeType 2.14.3](vendor/freetype/docs/FTL.TXT), [pngle](vendor/pngle), [ChaN’s TJpgDec](vendor/tjpgd/src/tjpgd.c) and [stb_image](vendor/stb/stb_image.h). Portions of this software are copyright © 2026 The FreeType Project (www.freetype.org). All rights reserved. [Font notices and SIL OFL](fonts/OFL.txt) accompany the built-in fonts. Source packs are checked in so the build is offline after submodule setup.

To reproduce the additional reading faces, use the FontTools environment from the typeface generator and run `tools/reader_fonts.py` with [Noto Sans JP](https://github.com/google/fonts/tree/ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9/ofl/notosansjp) and the Evener web font `schibsted-grotesk-latin-wght-normal.woff2` as arguments. The source TTF SHA-256 is `c2f3b4d463500a2ddcd3849cded1fceeb9fd6d1c32e6cbecd568453ba50fc68f`.

For the two other faces, start with the upright variable TTFs from [Literata](https://github.com/google/fonts/tree/ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9/ofl/literata) and [Atkinson Hyperlegible Next](https://github.com/google/fonts/tree/ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9/ofl/atkinsonhyperlegiblenext). These examples use FontTools 4.69.1, Pillow 13.0.0 and Brotli. Run from the repository root with the path to the Evener web font directory containing the three original families. The firmware uses a Latin subset with Literata at weight 450 and optical size 12, and Atkinson at weight 460. Larger character sets can be loaded from a card.

```sh
python3 tools/reader_fonts.py --pair '/path/to/Literata[opsz,wght].ttf' '/path/to/AtkinsonHyperlegibleNext[wght].ttf'
python3 tools/typefaces.py /path/to/node_modules/@fontsource-variable
```

## Verification

```sh
make books-font-check
make books-simulator-check
```

The library tests build a 10,000-entry folder tree. They check the last title, author groups, typing and deleting, canceling a scan, replacing a catalog and recovering from a truncated index. A separate cover test checks that a cached jacket still renders without the original file, then replaces the book and rescans.

The tests generate their own EPUB 2 and EPUB 3 fixtures. They exercise compressed files, notes and returns, malformed and oversized content, reflow, cached turns, reading history, bookmarks and the actual Plus hit targets. The additional interoperability run used the [IDPF EPUB samples](https://github.com/IDPF/epub3-samples/tree/7651e2002b631e6577fadf7e9e0692fa6efb8746/30) at revision `7651e200`. With a local checkout containing the five source folders, use `python3 -B tests/package_samples.py /path/to/epub3-samples/30` and repeat `make books-font-check`. Use `make books-check` to run just the default typeface and focused fixtures.

| Book | Spine items | Pages rendered at default settings | Raster images shown |
| --- | ---: | ---: | ---: |
| Accessible EPUB 3 | 22 | 325 | 3 of 3 |
| Children's Literature | 3 | 441 | 1 of 1 |
| Internal links | 7 | 26 | 8 of 8 |
| Moby-Dick | 144 | 1,834 | 2 of 2 |
| The Waste Land | 1 | 54 | 0 of 0 |

The host reader rendered 2,680 pages in Source Serif, 2,620 in Grotesk and 2,380 with Publisher selected. Each pass covered all 14 plates. The reader ran with address and undefined behavior sanitizers enabled. The tests also opened embedded faces from *Accessible EPUB 3* and *Moby-Dick*. The separate FreeType static library used the release configuration. Page counts measure the local layout. The run checks decoding, memory handling and link bounds. It does not establish visual equivalence to a desktop browser.

The integrated diagnostic `3e3a8ab` opened and dismissed the sample illustration, ran the 11 timed turns, followed a note, returned to the passage, selected Grotesk, resumed reading and navigated to a different chapter through Contents. It reached Home, read through Edition and returned Home. The panel reported successful frames. The USB console cannot measure contrast or ghosting. [Persistent Home](trial/README.md#physical-verification-on-23-december-2026-utc) includes additional layout changes and enlarged small illustrations. It ships without automatic input.

On 23 December 2026, diagnostic firmware `f7d2892` on the actual Plus detected a mounted card. It opened the embedded illustrated EPUB in 46 ms, prepared the next page, served a cached turn in under 1 ms, followed a note, returned, used Contents, and saved the reading position. The physical panel reported completed DU frames about a second apart. The run used scripted taps through real controls. No personal EPUB was selected. The first hardware attempt exposed an ESP32-S31 linker collision with the ROM inflater. The RV32 compiler measured 10,992 bytes for the ROM decoder state and 8,364 bytes for the bundled version. The failing archive call went to the ROM address. The firmware uses a private decoder name, with an ELF check guarding against recurrence.
