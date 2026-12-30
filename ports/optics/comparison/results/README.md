# A4 baseline on a single reader

Distraction `05c87624ad0c` and CrossPoint `dcb18c5` with FreeInk `dae6a49a`
ran as temporary app1 builds. The original CrossPoint app0 image matched
the local release binary byte for byte before the comparison. The CrossPoint
change over `bc9d22c` adds a launcher. The tests use its existing A4
display path, with no performance changes to CrossPoint or its driver.

The camera sampled at 30 frames per second. Treat differences near 33 ms as
small. These are repeat measurements on one panel and a few pages, in blocks
by firmware. They measure neither cold opening a book nor physical input
recognition. Dark gray text edges surround a black letter core. The single
illustrated target is a monochrome engraving with antialiased text.

## Matched prepared pages

Each cell reports median / nearest-rank p90 in milliseconds. Each row has
24 accepted turns across the same four transitions. Only one target includes
the engraving. The text metric excludes its rows. Readability requires two
frames with at least 85% new contrast and at most 10% previous contrast.
Local endpoints use each page's own contrast before and after the turn.
The calibrated column removes gain changes using fixed corner markers.

| Reader | Calibrated readable | Unadjusted readable | Stable text | Foreground | With refinement |
|---|---:|---:|---:|---:|---:|
| CrossPoint | 294 / 308 | 263 / 274 | 643 / 674 | 692 / 693 | 692 / 693 |
| Direct gray with preload | 246 / 270 | 232 / 251 | 471 / 549 | 481 / 482 | 809 / 810 |
| Direct gray without preload | 324 / 402 | 301 / 378 | 547 / 592 | 558 / 603 | 886 / 930 |

Stable text adds an edge-to-core weight and core contrast tolerance of 5%
through the last captured frame. The stable calculation uses the unadjusted
readability gate. Timing begins when the host writes a USB command. Median
round-trip overhead outside the device's timed work was about 1 ms. A correct
prediction was supplied before the trigger. The preload itself cost a median
150 ms in the instrumented cleared-reference series. Pacing allows the panel
to idle. There is no artificial wake before the trigger.

Text on the illustrated target reached the calibrated threshold in 295 ms
on CrossPoint, 246 ms on a hit and 370 ms without preload (six samples each).
The two text-only transitions took 301, 249 and 319 ms (12 samples each).
These are already-rendered pages. The experiment does not measure image decoding.

The separate cleared-reference pass accepted 28/28 CrossPoint, 19/28 predicted
and 17/28 unpredicted Direct gray turns. The rejected turns exceeded the
starting contrast tolerance, so that pass is a sensitivity check. Its
unadjusted medians were 261, 182 and 265 ms. No exclusions were needed for
the 72 local endpoint measurements. Optical threshold times precede completion
of both readers' display calls. Completion alone can reverse the ranking.

For monochrome, the cleared-reference pass accepted 12/12 on each reader.
Median calibrated readability was 245 ms on CrossPoint and 246 ms on
Distraction. The median return time dropped from 812 ms to 366 ms.
The rapid series issues each command after the preceding one finishes.
Distraction completes its refinement in that test. This does not model
a human interrupting a turn.

See [all prepared-page records](turns.csv). The run names stock, dist and
dist2 denote CrossPoint, Direct gray with cleared references, and Direct gray
with local references. The phase distinguishes the two CrossPoint series.

## Native EPUB turns

Both readers opened the same generated text EPUB from a temporary directory
on the same card. There were 12 consecutive forward turns per build within
one indexed chapter, with antialiasing enabled, status bars and a 1.6 second
idle interval. No scheduled clear was due. Use each engine's own text layout.
All 12 turns used their reader's prediction. CrossPoint prepared the next
page in RAM. Distraction also staged it in the controller. Distraction's
log confirmed 12 controller hits. CrossPoint first exposed eight pages
from the incremental build, which finished with 36 pages before timing.

| Reader | Median foreground | p90 foreground |
|---|---:|---:|
| CrossPoint | 744.3 ms | 746.1 ms |
| Distraction | 488.5 ms | 489.2 ms |

The observed 34.4% reduction applies to software page dispatch through
foreground return. Distraction can accept another turn before its refinement.
CrossPoint returns after its single refresh and normal page bookkeeping.
This timing includes the readers' separate rendering work and any synchronous
progress writes. The dedicated Distraction trial leaves autosave off. Neither
number measures time to first readable text. Both temporary folders were
removed, including the initial CrossPoint attempt that ended before any
timed turn because the harness mistook the partial chapter for a short book.

See [all native turn records](epub.csv). The [CrossPoint timing follow-up](crosspoint-timing.md)
separates panel power-on, page rendering and progress saves, and measures
continuous turns on the same A4.

## Experimental CrossPoint port

The baseline above was collected before changing the driver. The port used
the same CrossPoint and FreeInk revisions. It enables a 12-frame monochrome
drive on consecutive reading pages. The first page after a menu still uses
the extended stock drive. On antialiased pages, the driver checks the white
base and effective edge mask byte for byte against the controller preload.
A settled miss uses CrossPoint's original Gray3 pass. A replacement arriving
before the finishing pass inherits any remaining erase. Four-tone images
keep their original panel waveform.

| A4 prepared pages | Calibrated readable | Unadjusted readable | Stable text | Foreground | With refinement |
|---|---:|---:|---:|---:|---:|
| Stock CrossPoint | 294 / 308 | 263 / 274 | 643 / 674 | 692 / 693 | 692 / 693 |
| Port with preload | 231 / 256 | 220 / 242 | 375 / 423 | 454 / 455 | 752 / 753 |
| Port without preload | 272 / 287 | 260 / 287 | 544 / 587 | 721 / 722 | 721 / 722 |

All 48 port turns passed registration and the optical thresholds. The
preloaded result saves 63 ms over the earlier stock block. Within the port
itself, alternating preloaded and unpredicted turns saved 41 ms. The 22 ms
difference between the two stock-waveform blocks is less than one camera
frame. The 15 ms gap between the port and Distraction with prediction is
also below that resolution. These runs do not establish a visible difference
between the two predicted implementations. The added work on a miss includes
recording pigment history. Refinement still takes panel time after return.
Stability uses a tolerance relative to each settled page. No absolute
ghost-free or identical-contrast claim follows from that test.

The native trial on the same 36-page text chapter measured **517.7 ms median,
521.3 ms p90** from dispatch through foreground return. The controller used
12/12 preloads, a 30.4% median time reduction versus stock. These results
cover the text path before extending prerendering to images and adding the
guard against updating a small window during a pending correction.

See [the port camera records](port.csv) and [the native text records](epub.csv).
The port's normal reader build omits all harnesses and counters. To compare
the Direct Gray plan with the original code on the host, build
[check_port.cpp](../check_port.cpp) with C++20 and the Distraction
`ports/main` and FreeInk `libs/display/FreeInkDisplay/src/driver` include
directories. All 158 passes agreed on both wire planes, visible masks,
unfinished erases, pigment levels and edge ages.

## Cold illustrated chapter in CrossPoint

[The illustration probe](../illustrated.py) uses two isolated, fresh SD
directories in one diagnostic boot. Each contains the same chapter with
56 distinct image paths to the same 576 × 180 railway PNG and short text.
Both layouts ended at 23 pages. The control disables image prediction in
the port binary. It exercises CrossPoint's existing placeholder, decode
and full-tone display sequence. The second block enables image prediction.
Both use the same full-tone driver. The control always ran first.

| Native forward turn | Prepared pages | Median foreground | p90 foreground |
|---|---:|---:|---:|
| Ordinary image path | 0/10 | 3699 ms | 3803 ms |
| Image prediction | 10/10 | 1041 ms | 1114 ms |

All 10 pairs matched on CRC32 across the incoming base, LSB and MSB
planes before waveform selection. The run confirmed removal of both test
directories. These figures measure time until the reader returns after
drawing the complete page. The stock placeholder could show some text
much earlier. No camera time was measured in this native image trial.

The illustrated gain comes from preparing the next page while BUSY
is active, populating the existing SD pixel cache, and using its rendered
planes on the turn. This avoids the placeholder paint and the subsequent
transition back to grayscale. It moves work to the preceding page.
A slow decoder can outlast the waveform. Large photographs, chapter
crossings, rapid taps, night mode and cold book opening remain unmeasured.
Unlike Distraction's multichapter cache, this prototype predicts the
adjacent page of a completed section. The host image suite passed 16 tests.
See [paired times and checksums](illustrated.csv).

## Reproduction and integration

Use dedicated checkouts. The diagnostic injection scripts edit the supplied
CrossPoint checkout in place. Generate the prepared sheets and the single
chapter with [fixtures.py](../fixtures.py) and [book.py](../book.py).
Apply [instrument.py](../instrument.py) to CrossPoint, adding `--direct`
only with the port applied. For the native reader test also apply
[native.py](../native.py), followed by [illustrated.py](../illustrated.py)
only for the paired illustration experiment. Use the matching A4 build
environment, `eego_a4_distraction`. The tests depend on the local one-boot
fallback and preflight process. Diagnostic builds are unsuitable for
ordinary reading.

Separate working patches for CrossPoint and its FreeInk SDK applied without
conflicts in temporary Git indexes at `a61c79d` and `4aee76c9` respectively.
Only the installed-version baseline was built and measured. The normal
reader image was built and checked for diagnostic symbols, without running
it on the A4. The experimental driver reserves about 466 KiB in PSRAM for
the life of the panel after the first eligible turn, including the three
prediction planes. If that allocation fails, ordinary Gray3 remains usable.
The host recording-bus tests include that failure, changed pixels, canceled
refinement, loss of BUSY, full-tone pages and periodic cleaning.
