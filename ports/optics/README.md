# Measuring an A4 page turn

Use this diagnostic on a prepared A4 with a verified recovery image and the
existing slot selector. It does not install or restore firmware. The build
leaves card mounting and networking off. Its sample pages come from the
bundled book, with four corner marks added for measurement.

## Offline checks

From the repository root, follow the [A4 prerequisites](../README.md) and
configure the ESP32-S3 app with the regular port SDK defaults. Set
`EEGO_A4_TRIAL`, `EEGO_A4_PANEL_CHECK`, `EEGO_A4_PROGRESSIVE` and
`EEGO_A4_OPTICS` to `ON`. Leave the other A4 options off. Build only the
`app` target. The version prefix is `a4-lab-`.

```sh
BOARD=a4 sh ports/tests/run.sh
uv venv --python 3.12 build-host/optics
uv pip install --python build-host/optics/bin/python -r ports/optics/requirements.txt
build-host/optics/bin/python -B ports/optics/test_optics.py
build-host/optics/bin/python -B ports/optics/run.py --job all --out build-host/synthetic
```

### Black text on white paper

Run `build-host/optics/bin/python -B ports/optics/daylight.py --out build-host/daylight`
to exercise the four settings with synthetic photographs. For a supervised
diagnostic boot, pass `study=daylight.run` to `run.on_boot` on the installer's
open stream. Each mode starts with two cleared reference pages. The runner
then measures a predicted illustrated turn, eight rapid turns and 24 paced
turns without a scheduled clear. The rapid block leaves the lift interruptible.

Direct gray is the control. Dark text promotes coverage 144 through 175
to solid ink while retaining the same outer edge. Deep ink splits 18 black
frames around one neutral frame and holds retained solid black. The fourth
choice combines both. Compare body contrast, lost stroke darkness and
residue from black and gray separately in `daylight.json`. Positive loss
means lighter strokes. Positive residue means darker paper. Camera luma
depends on lighting and exposure. Only physical recordings provide timing
or evidence of pigment behavior.

Use a new output directory for each run. Without a port the executable
exercises the desktop build of the command parser and synthetic photographs.
The desktop display tracks pending work in virtual time. The separate
`a4-progressive` test checks the actual transition planes and pulse records.
Synthetic ghosting is injected to check the measurement code. Its magnitude
cannot predict which timing will look best on a physical reader.

## Supervised alignment

Use one verified diagnostic boot. Support the A4 sideways with all markers
visible, steady light and the long edge nearly filling the camera view.
The live runner requires the exact diagnostic version from the image,
the intended serial port and the camera name. Use the standalone command
only on a transport that does not reset the board when opened. On macOS,
keep the installer's USB handle open through the entire measurement.

```sh
build-host/optics/bin/python -B ports/optics/run.py --job align \
  --port "$A4PORT" --version "$LAB_VERSION" --camera "MacBook Pro Camera" \
  --out build-host/alignment
```

The runner asks for two independent stills of a clean page. It uses
FFmpeg's AVFoundation video input with audio disabled. It checks the four
marker identities, geometry, contrast, target correlation and repeatability.
It discards the camera frame after registration and saves the normalized
screen only. Review the two images and optical scores before a longer run.
The camera can change exposure between stills. Reject comparisons with glare
or drifting light. The current tolerances were chosen on synthetic data.

Alignment leaves the display up. Repeat within three minutes or the trial
will restart into app0. Keep the Mac awake for a batch. Change the job
and output directory to run `controls`, `sweep` or `all`. Every batch repeats
the alignment check, then finishes the trial. Allow time to restore the
ordinary app1 image after the experiment. Reboot alone leaves the diagnostic
stored there.

## Timed grayscale trials

Build the video sampler on macOS with
`swiftc -O ports/optics/Camera.swift -o build-host/a4-camera`. Use the optical
Python environment in the installer. Immediately after its verified reset,
call `run.on_boot(open_port, version, directory, camera_name, crop, profiles)`.
Supply a fresh output directory, a video rectangle (left, top, width, height)
within 1920×1080 containing the whole display and a finite list of
(frame choice, condition) pairs. Each rested sample costs three presentations,
each warm sample four and each burst sample twelve, plus one for alignment.
Use `rested`, `warm` or `burst` for ordinary submission. Compare with
`staged`, `warm-staged` or `burst-staged` respectively. A `miss` preloads
the wrong page and checks that the supplied target wins. A rested prediction
must leave the old page visible through a 750 ms idle period. Both warm
conditions allow 250 ms after a reference within the normal power hold.
Use burst staging only with direct drives. It takes place after the last
turn of the burst, so include `stage_ms` if measuring sustained throughput.
The trial refuses to stage while an erase is pending or a full clear is due.
Use `bars` for a four-presentation stationary tone check. This fits the plane
from a fresh sheet of text, checks all four marks on the repeating stripes
and measures each combination of old and new black, gray and white. It
immediately replaces the vertical bars, interrupting pending refinement.
Use `settled-bars` to start from a cleared copy of the vertical bars after
an idle period. This costs three presentations and isolates retained gray
from the temporary black strokes of an interrupted preview.

Use `stripe-cycle` immediately after alignment to minimize black flashes.
The runner captures one clean horizontal chart and makes eight differential
turns without any intervening clear. It stages the first and last returns
after refinement and interrupts the two inner pairs. The shared reference
allows direct comparisons across the four returns. Each pair carries
history from the preceding pairs.

Use `round-trip-bars` to go from horizontal bars to vertical bars and
back. The vertical page gets an idle interval to finish its correction.
This preserves the effect of the previous horizontal page, which a
cleared vertical reference would erase.

The sampler passes only that rectangle and host-clock capture timestamps
to a two-second memory buffer. Use matching firmware and host targets.
The marks sit 64 pixels inward from the left and right edges. The
bottom pair ends 56 rows above the lower bezel. The complete 552×712
measurement area must be visible, including all four marks. The runner
checks each complete 6×6 pattern and three white margins. The remaining
margin lies in the shadow of the top or bottom bezel. The runner rejects
individual optical failures and stops on three consecutive failures.
A transport or panel error stops immediately.

Each optical trace lists milliseconds from USB dispatch, old text contrast
and new text contrast. Measure isolated body strokes against nearby paper
and normalize against separate cleared copies of both pages. The first of
two consecutive samples with at least 85% new contrast and at most 10%
absolute old contrast gives `read_ms`. A missing crossing is recorded as null.
This proxy has roughly one video frame of sampling uncertainty. Inspect the
settled page and the entire trace separately for residual ink and flicker.

If the unlit page fails the marker checks, pass an optional sequence such
as `levels=(0, 15, 25, 35, 45)` to `on_boot` on diagnostics that support
the `light` command. This measures the same clear reference at each level,
chooses the highest minimum corner contrast among valid samples, then
rechecks that level and paper stability. The lamp is fixed during timing. The camera checks
the four corners across all five frames of each still. Movement beyond
one pixel can blur the letters, making the crossing look artificially
early. A stationary capture can be attempted twice more after 350 ms
each. The time series and its dispatch time never move.
The diagnostic accepts 0–80 percent on the stationary first reference.
The reader's saved settings are untouched.

## Conditioning both ink and paper

Pass a single `depth` sequence to `on_boot` for a continuous run. Put
all text pairs before the optional chart pairs. For example

```python
profiles = [["depth", ["text", 0, 0, 0], ["text", 18, 24, 0],
             ["text", 8, 12, 0], ["text", 8, 12, 2],
             ["staged", 8, 12, 0], ["refined", 8, 12, 4],
             ["rapid", 8, 12, 4]]]
```

Each entry gives the pair type, black frames, white frames and predicted
return sheet. Text goes from 0 through 1 back to 0. A forecast of 2
conditions sheet 1 for the wrong return. The actual requested sheet 0
is still loaded before the timed turn. This separates incorrect pigment
conditioning from a controller cache miss. Zeroes select ordinary Gray3.
The reader control uses 18 and 24. Prepared text uses advance wake
unless the type is `staged`. Charts go through vertical 3 to horizontal
4 with or without time to refine 3. Every target gets a forecast of
its own next sheet, even when a correction is interrupted.

Use `["text", "reader", 1, 0]` in a depth sequence for the Short ink
control. Change 1 to 4 for Steady, 5 for Soft start or 6 for Direct gray.
The last zero is unused for these settings. The diagnostic shares their
drive selection with the reader. Each pair uses the selected setting
on the way out and back. Use `refined` in place of `text` to compare
the same settings on crossed gray bars. For a bounded lab sweep, append
four integers for the isolated edge's black and white pulse lengths,
then the number of dots per 16 with the longer gray correction over
paper and over previous gray. For example, `["text","reader",4,0,6,2,12,8]`
tests a six-frame stroke edge with a two-frame lift. The firmware accepts
one to eight black frames and at most three white frames, fewer than the
black frames. Direct gray takes zero white frames in that record.
An optional fifth integer chooses how many of 16 positions over
recent gray edges receive the longer lift in a solid gray field. It
ranges from zero to eight and cannot extend the regular four-frame lift.

For these illustrated runs, `final_core` is the last six frames' median
contrast of isolated solid text, normalized by corner marks and the
clean reference. `weight_trace` divides the corresponding gray edge
contrast by the solid contrast, both relative to their own references.
Blur mixes these signals. This estimates apparent changes in weight,
not stroke width in physical pixels. `weight_change` is the largest
absolute departure from the final median after the readable crossing.
`stable_ms` requires two or more frames of readability through the
end of the recording with both core and weight within 0.05 of their
settled values. A null result means no such interval was captured.
Check the final contrast and residuals separately.

Shorter black strokes (6–17 frames) apply only to black that will become
paper. Shorter erases (8–18 frames) apply to paper headed for solid ink.
Other erases finish their 24 frames on the correction pass. The
21-frame option gives 18 white frames in the preview and three in
the lift. Paper headed for gray still receives 24. A separate mask
remembers where a second three-frame lift could help. It runs on the
next correction only if the pixel has remained paper. The controller
simulator checks cancellation and interruption of this last lift.

Verify `source` records and pre-command contrast along with the timed return.
A faint starting page or visible future letters invalidate a speedup.
The setup collects all cleared copies together. After the first `depth`
command check the log for zero full refreshes through `finish`. The lab
retains the 400 presentation limit. Normal reader refresh policy is
independent of this experiment.

The timed return is to *The last train*, a page with anti-aliased text
and a black-and-white railway illustration. `read_ms` uses only body
text rows 350–635. `illustration_ms` applies the same two-frame 85% ink
and 10% residual thresholds to rows 160–319. Both measure isolated
black strokes against a cleared reference. A sharp engraving does not
establish that grayscale shading has settled or that a large PNG
finishes decoding in that time.

Depth charts also report `prior_text` and `absent_text`. Each compares
earlier lettering to paper within an old column in the first full gray
band. The latter uses a sheet that was never displayed. Use the pair
alongside the spread and boundary line to check for older ghosts. The
test assumes at least one text pair has run before the charts.

## Pixel history and the first frames

The diagnostic also accepts two extra numbers on a depth step. Use
the extended form throughout one continuous sequence. This example
alternates reader text controls, widened strokes, and unmodified
eight-frame ink. The charts compare different amounts of correction.

```python
profiles = [["depth"] + [
    ["text", 18, 24, 0, 0, 0],
    ["text", 18, 24, 0, 3, 0],
    ["text", 10, 24, 0, 3, 0],
    ["text", 8, 24, 0, 0, 0],
] * 4 + [
    ["refined", 8, 24, 4, 0, 0],
    ["refined", 8, 24, 4, 0, 4],
    ["rapid", 8, 24, 4, 0, 6],
]]
```

The first extra number selects 0–4 leading black frames. Only paper
that was already white and touches a solid stroke on the requested
sheet can receive them. The unused part of those 18 frames erases
the extra width in the same controller activation. A pending erase
takes priority. With widening, 8–18 central frames apply to both
the stroke and its gray primer. Without widening the shorter duration
is reserved for black with paper in the forecast. Use 24 white frames
in this experiment. Ordinary controls use all zeroes.

The second number sets the fraction out of 16 of high-exposure gray
dots that receive four white frames instead of three. Dots already
getting four can receive six at half that density rounded up. Zero
disables this extra correction while keeping the estimator active.
The estimator uses four 52,992-byte planes (211,968 bytes)
and a threshold of 8 out of 15. It counts one confirmed presentation
per turn. Black adds two and gray one near paper. Broad dark fields
hold the count and paper subtracts one. Staging and corrections never
count as another presentation. This is a model of prior content.
It does not measure pigment or integrate the actual drive voltage.

With the correction enabled, the diagnostic also gives three white
frames to paper at level 12 during the existing gray pass, provided no
erase is pending on that pixel. For a saturated stroke followed by white
that happens on the third paper turn. These are additional frames after
the ordinary erase. There is no new controller activation. The earlier
21-frame split-erase experiment is disabled for these trials.

An optional third number controls the opening of the preview. In
each nonzero mode, confirmed black at level eight or above holds on
a request for black. A pending erase takes priority over the entire
opening. These examples use a two-dot correction during refinement.

| Step | Opening |
| --- | --- |
| `["text",18,24,0,3,2,0]` | Standard three-frame widening |
| `["text",18,24,0,3,2,1]` | Widen next to solid or gray onto paper below level eight |
| `["text",10,24,0,0,2,2]` | Use ten black frames on high-exposure solids, eighteen elsewhere |
| `["text",18,24,0,2,2,3]` | Start high-exposure gray with two white frames, then sixteen black |

Modes 1 and 3 take one to four initial frames out of eighteen.
Mode 2 takes eight to seventeen solid frames and requires zero
widening. The forecast does not control the shortened pulse in this
mode. All three leave the full white erase unchanged and drive no
pixels before the turn.

Modes 4 and 5 retain two additional bits per pixel (105,984 bytes)
for recent gray edges. Local gray sets three, nearby solid ink clears
it, broad ink holds it and paper counts down. This catches an edge that
alternates with paper and never reaches the four-bit exposure threshold.
Both modes promote a fraction of old edges from three to four white
frames using the history at preview time, before recording the new
target. They omit the level-twelve paper lift and six-frame gray option.

* `["text",18,24,0,2,4,4]` starts high-exposure or recently gray
  dots under new gray with two white frames, followed by sixteen black.
* `["text",8,24,0,0,4,5]` gives high-exposure or recently gray
  dots under new solid ink eight black frames and one white, then holds.

By default a text pair conditions page 1 and shows page 0 with the
same drive. To isolate an easy-to-erase source, put a `source` step
immediately before `text` or `staged`. For example, the following
uses shortened high-exposure strokes on page 1 and the reader drive
on the timed page 0.

```python
profiles = [["depth", ["source",8,24,0,0,4,5], ["text",18,24,0,0,0,0]]]
```

The two settings are logged as `source_edges` and `edges`. Check source
contrast as well as the timing. An improvement confined to an easier
source cannot establish a speedup for continuous reading. A text pair
following a chart can refresh recent stroke history without a clear.
Keep such pairs separate from uninterrupted text in timing comparisons.

The lab stores the five rotated targets separately to avoid doing
the rotation once per trial measurement. Those target buffers are
specific to the fixed diagnostic. The reader has its own cache.

## Timing and gray boundary experiments

The isolated diagnostic accepts a third and fourth option after the lift
and previous-gray policy. For example, the following finite list for
`on_boot` measures the effect of the old white-to-gray boundary.

```python
profiles = [(18, 'settled-bars', 3, 2, 2, side)
            for side in (0, 1, 2, 2, 1, 0)]
profiles += [(0, 'settled-bars'), (18, 'bars', 3, 2, 2, 1)]
```

To measure the carryover from solid text into the following turn, use
`cycle`, `cycle-staged` or `cycle-wake`. The first uses the rested panel,
the second also loads the next page, and the third wakes it before the
command. After two cleared references the camera measures the four returns
from page 1 to page 0 in eight alternating turns. Each trace includes its
pair number and the old text's median pre-command contrast relative to its
cleared reference. Compare this value with the baseline and check both
pages for loss of contrast before counting a faster erase as an improvement.

For example, `(18, 'cycle-wake', 3, 2, 0, 1, 12, 1)` drives solid ink black
for 12 frames and white for one, then holds for five. The last two values
select 8–18 black frames and zero or one white within 18 frames total. This
uses the same spare transition as trim, so set trim to zero. Use 18 and
zero as the untrimmed control. A pending erase keeps priority over this
experiment. Precharge probes cannot be combined with it.

An optional final group selects the numbers of pixels per 4×4 area that
change by one frame during the white correction. For example, use
`(18, 'round-trip-bars', 3, 2, 0, 1, 8, 0, (1, 2, 1, 6))`. On a gray target
the first count gives the longer lift to some dots over paper. The second
does the same over settled gray. The third gives the shorter lift to some
dots over the unfinished gray primer, regardless of the canceled lift. Each
of these counts can be zero to four. The last count, zero to sixteen, gives
the shorter lift to gray over previously shortened solid strokes. A clear
or a replacement needing the erase selector breaks that history. Gray
primers always get their full drive. The experiment uses the existing two lift
durations and leaves the white erase budget alone.

With policy 2, trim removes zero to eight black frames from a repeated
gray pixel. On settled turns there is no prior erase to finish, so the
controller can use its fourth transition for this shorter pulse. Border
0 leaves the boundary alone. Border 1 gives the gray side of a previous
paper-to-gray boundary one more white frame, and 2 does so on the paper
side. This applies to connected new gray pixels. An interrupted preview
needs the fourth transition for an unfinished erase and skips both changes.

Measure the spread among the three errors on new gray after subtracting
the full reference. Also compare the two columns straddling an old
paper-to-gray boundary against the two neighboring interiors, five to
nine pixels away, on the same new gray band. The signed result is
`stripe_line`. Positive is a dark line. Check absolute tone and photographs
too. Uniform bars can all be the wrong shade.

For a timing comparison use these conditions with the same USB dispatch
clock and independent cleared references.

```python
profiles = [(0, 'rested'), (18, 'staged', 3, 2, 2), (18, 'wake', 3, 2, 2),
            (0, 'warm'), (18, 'warm-staged', 3, 2, 2),
            (0, 'series'), (18, 'series-wake', 3, 2, 2)]
```

* `wake` starts from idle after staging. Simulate touch-down by powering
  the controller, then wait 100 ms after its reply before the turn.
  This measures latency from a later commit, such as finger lift. Include
  the power-on duration and the 100 ms wait for elapsed time from contact.
  No refresh is issued by wake. If the controller is already powered,
  wake leaves the existing half-second cutoff unchanged.
* `series`, `series-staged` and `series-wake` time the ninth turn, after
  eight alternating prepared pages with enough idle time to finish every
  correction. The final change precedes the ordinary scheduled clear.
* `probe1` and `probe2` spend one or two frames of the preview during
  preparation. These tests can change the current picture. A different
  target requires a reference. The runner excludes the turn if new ink
  or lost lettering exceeds one percentage point before dispatch. These
  probes are unsuitable for reading.

The original `trace` and `read_ms` use the independent reference pages.
The additional `calibrated_trace` and `calibrated_ms` use the same two
consecutive samples rule, dividing each contrast by the simultaneous
contrast of the four fixed registration marks before normalizing to
the two reference pages. `marker_gain` is relative to the clean target.
Large changes can indicate camera exposure drift. The correction assumes
a common linear gain across the display. It cannot repair clipping,
motion blur or temporal filtering.

## Comparing the glass by eye

For an attended comparison on the same diagnostic, use
`run.on_boot(port, version, directory, None, None, [], observer=hold)`.
The callback receives `ordinary`, `corrected` and `cleared` in that
order for stripes, then in the same order for text. Each callback
runs after the final idle response. Hold only briefly, for example
18 seconds, within the USB inactivity limit. The runner skips the
camera. Leave the input buttons and screen untouched during the test.

The first two stripe presentations start with cleared vertical bars.
Text uses eight alternating pages, each allowed to settle, before the
illustration. Only the final corrected text turn uses a prediction hit.
The cleared presentation is an independent reference in both sequences.

## Reading a run

The controls cover direct 12-frame monochrome, ordinary 24-frame Gray3,
the historical 17-frame gray timing and both original split timings.
For timed trials, 20 selects a direct 16-frame black drive with four
frames of white on gray edges and 20 frames of white on erased lettering.
Choice 24 keeps those edges and adds four hold frames. It uses the ordinary
18 black frames for solid strokes and 24 white frames for erased lettering.
Choice 0 remains the ordinary 24-frame control with the five-frame edge lift.
Choice 18 is a full black preview followed by a separate six-frame pass.
New gray pixels that started on paper receive four white frames. Those
that started black receive five. Retained gray pixels hold. An interrupted
erase has its own selector for the remaining six white frames.
To measure alternatives with choice 18, append two values to its profile
pair. The first selects three or four frames over paper, with one more
over old black. The second selects hold (0), redraw like old black (1)
or redraw like old white (2) for previous gray. These options are accepted
only before the reference. Check the three signed errors on gray stripes
and the spread between them. An even band can still have the wrong tone.
The sweep varies preview duration and the delay before refinement. A
replacement preview can last longer when it must finish a previous erase.
All split timings retain the normal uninterrupted total drive per pixel.

Each profile measures the same page after nine rapid turns and a separate
pair of row and column patterns. A white clear and a fresh copy of the
target follow each held page. In `events.jsonl`, compare the `timing` lines
for preview and refinement separately. For a physical measurement,
`turn_ms` is foreground command execution time on a prepared sheet.
It excludes publication layout and camera capture. Time to first readable
text and visible flicker require observations during motion.

The `measurement` rows report signed changes from the fresh reference in
fractions of the local white-to-black range. Positive `black_to_white`
means excess darkness where old black ink should have disappeared.
Compare against the repeatability result and the other eight tone pairs.
`history_fit` estimates contributions of the listed prior page masks in
order. Repetition prevents assigning a unique age to identical masks.

## Stop conditions

The firmware accepts numbered commands for fixed targets and bounded
profiles only. The first depth setting requires a reference. Later
depth settings preserve panel history. No voltage registers or
arbitrary waveform bytes are exposed. Physical input, invalid commands,
failed refresh confirmation, three minutes of inactivity or 30 minutes
elapsed terminate the trial. A request beyond 400 page presentations
also stops it. A USB loss can leave the current bounded burst running
until it completes. A lost acknowledgment ends the host run without retry.

## Black endpoints and night reading on the A4

Use the same one-boot optical build, host targets and camera helper as above.
For a reading trial, use the predictive reader build and choose **Settings →
Reading controls → Gray refresh → Direct black**. The normal default is Direct
gray. Direct black inverts reading pages in Books and Edition, retaining
illustrations and middle gray. Return to Direct gray to leave night reading.

The experimental planner uses nominal positions of 0, 14 and 18 for paper,
gray and ink. On the foreground pass a new solid pixel gets the difference
from the current position, except that gray going to black can wait for the
four-frame pass. New gray starts at black and lifts by four. Gray that stays
gray holds. Unchanged black and white get zero drive. A replacement page
starts from the most recently confirmed positions. The extra signed history
costs 414 KiB in the reader and records only completed differential pulses
since an SDK reference. Loss of confirmation requires recovery. Balanced
frame counts do not establish physical charge balance or panel lifetime.
The optical levels, letter weight and long-term retention need physical tests.

Run the offline checks after the A4 host suite generates the targets.

```sh
build-host/optics/bin/python -B ports/optics/test_contrast.py
build-host/optics/bin/python -B ports/optics/contrast.py --out build-host/night-rehearsal
```

For hardware call `run.on_boot(port, version, directory, name, crop, [],
study=contrast.run)` on the installer's open handle in a fresh diagnostic
boot. A partial of `contrast.run` with `align_only=True` stops after two
alignment pictures. The installer's normal finish command returns to the
fallback. Keep the screen stationary and fully in frame under steady ambient
light. Start with the frontlight off. The helper requests exposure lock after
36 frames. If unsupported, use `lock=False` only for relative measurements
and treat comparisons across different illumination levels as exploratory.
Only rectified display images are saved. Files ending in `-raw.png` retain
camera luma before brightness normalization. They are not calibrated optical
reflectance. Repeat the measurement if illumination or alignment changes.

The isolated diagnostic uses fixed records, the existing voltages and the
saved VCOM. Each of seven probe banks runs on the same two charts in both
directions. The first compares 36 black frames and a white tail with eight
black frames on retained ink. The next keeps the tail and holds retained
ink. Then come 36 black alone, white first, 18 black, two groups of nine
and 14 black. The 37-frame comparison window is padded with holds. This
isolates the pulses from the production reader's other timing and LUT
differences. Only the first bank repeats retained black, for at most two
transitions. There are explicit reference clears between experiment groups.

Inspect `events.jsonl` for the USB acknowledgments, controller timing, idle
power-off delay and optical traces. The text trace checks old lettering,
time to legibility and edge-weight stability. In `contrast.json` compare
fresh and held black, relative span versus the full reference, retention
drift and old lettering after the staged turn and rapid turns. The lamp
sequence uses 12% and 32% for each channel separately. Compare black/white
camera ratios for writing under load and observing with light off, switching
the light on without refreshing, and doing both. A higher ratio indicates
lighter apparent black relative to white. Verify across runs before inferring
a supply problem. Only electrical measurements can confirm a rail change.
