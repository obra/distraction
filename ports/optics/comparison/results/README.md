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

See [all native turn records](epub.csv).
