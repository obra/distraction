# Optical measurements on one A4

These are isolated Distraction diagnostic boots on the same reader. Each
sample goes from sheet 1 to sheet 0 of the bundled book. The samples use
prepared sheets, a USB command and the built-in laptop camera at 30 fps.
They exclude button debounce, touch recognition, layout and card access.
The ordinary comparison uses Distraction's reading path and its 24-frame
Gray3 drive. A full clear supplies the optical reference only.

The [runner](README.md) measures isolated body strokes. At the first of two
consecutive frames, new lettering must have at least 85% of the cleared
page's local contrast and previous lettering must have at most 10% left.
The exposure and the camera's own temporal processing affect those values.
Allow about 33 ms for sampling. A shorter command alone proves very little
about when text can be read.

## Shortening the drive

On `d8fe606fea6c`, 31 of 36 trials passed the camera checks. Five failed
exposure validation. With a rested panel the ordinary median was 356 ms
to readable text and 579 ms to the command reply. The eight-frame preview
replied in 401 ms but took 394 ms to readable text. The 14-frame preview
took 338 ms. Those three conditions each have three measurements.

After eight rapid replacements, the ordinary drive had the lowest median
at 266 ms. The split profiles must sometimes finish a previous erase.
The direct 17-frame candidate left a median +0.58 percentage points of
residual contrast on erased black lettering after a rested turn, compared
with +0.09 for ordinary Gray3. This is the signed difference between
black-to-white and white-to-white areas relative to a clean copy.

## Preparing the controller

On `af24a0ff1297`, all 35 trials passed the camera checks. The following
medians use three trials per cell with the same 24-frame waveform.

| Condition | Ordinary | Preloaded | Preparation |
| --- | ---: | ---: | ---: |
| Rested | 335 ms | 233 ms | 130 ms |
| Within the power hold | 286 ms | 170 ms | 129 ms |
| After eight rapid turns | 274 ms | 197 ms | 129 ms |

The prediction is supplied by the test. It can hide the preparation cost
only while the reader is still looking at the prior page. In the burst
experiment the upload follows the eighth turn and precedes the ninth
command. Include it when computing total elapsed time for the burst.
Both deliberate misses showed the requested page. The 20-frame drive
improved the gray target match but left more contrast on erased strokes.

## Gray depends on the previous pixel

On `42ccf85395b1` a prediction hit could trigger the retained masks without
copying them again. The warm reply went from 451 to 432 ms on the ordinary
bank. The panel still signaled BUSY for about 395 ms. These are firmware
measurements. Several optical comparisons failed the exposure or movement
checks, so the first warm reading alone cannot establish a typical gain.

Vertical bars followed by horizontal bars revealed the failure of a fixed
edge lift. On a gray target, the difference between previously black and
previously white stripes was 17–18 percentage points for the ordinary
drive. Four frames of lift brought the gray over white close to the cleared
reference but left gray over black about 15 points too dark.

On `0e480aac4ce3` the preview first drove new ink black for 18 frames.
The second pass lifted new gray edges by four frames over old paper and
five over old black. The black versus white gap dropped to 2–4 percentage
points, but the gray pixels left unchanged still made vertical bars visible.

With the markers tracked through each frame, three warm hits reached the
readability threshold at 186, 178 and 201 ms against controls at 289, 311
and 276 ms. At rest, two hits measured 193 and 199 ms. The third never
crossed within the recording window and the camera gain differed between
the turn and the cleared reference. Using each turn's own final contrast
as a sensitivity check gave a 199 ms rested median versus 308 ms.
For unstaged rapid turns, the two usable split samples measured 277 and
272 ms, compared with ordinary samples at 283, 242 and 298 ms.

## Choosing a correction

On `9b2eba56f3a1` the runner compared two pairs of white pulse durations
with three policies for old gray. Each combination used an 18-frame
preview. The shorter pair lifts paper-origin edges by three frames and
black-origin edges by four. The longer pair uses four and five. Both fit
in the same six-frame refinement with the full erase on old lettering.

The screen showed vertical bars and immediately replaced them with horizontal
bars. On a new gray bar, measure the error against a clean page in each
previous color. The spread is the largest of those three errors minus
the smallest. Rank by spread plus maximum absolute error. The first
short-pair candidate that redrew old gray like black scored slightly better
than the alternative that redrew it like paper. Both gave about one
percentage point of spread on rapid replacements.

That test alone could not select a policy for old gray. The intermediate
page was interrupted while its new gray pixels were still black. On a
separate cleared vertical source, treating old gray like black gave a
12.8-point spread. Treating it like paper gave 3.8 points and preserving
it gave 3.5. Preserving gray had scored 5.4 points on the rapid test.
The ordinary control on the cleared source gave 19.8 points.

## Validation on the physical reader

The best compromise in these experiments was `(18, condition, 3, 2)`.
Load the predicted page without starting a refresh. On a hit, drive new
ink black for 18 frames. During refinement, use three white frames for a
gray target over old paper or gray, and four over old black. Complete the
remaining six frames of white erase where needed. The input can supersede
the refinement. A loaded prediction took 134 ms and survived idle power-off.

The final validation boot used the same prepared pages for each comparison.
All 14 text turns and five bar pairs passed the optical checks. The first
two rows report medians of three trials per variant. The last row is one
pair without preparation and the difference is within a camera frame.

| Condition | Ordinary first ink | Candidate first ink | Ordinary readable | Candidate readable |
| --- | ---: | ---: | ---: | ---: |
| Idle power-off | 239 ms | 102 ms | 339 ms | 182 ms |
| Within the 500 ms power hold | 168 ms | 43 ms | 268 ms | 138 ms |
| After eight rapid turns | 177 ms | 193 ms | 243 ms | 260 ms |

First ink means two consecutive samples with at least 10% new contrast.
Readability improved by 46% after idle and 48% while warm. One rested
control was particularly sensitive to camera gain. Using each turn's
final contrast instead of its cleared reference gave 289 to 201 ms after
idle and 268 to 158 ms while warm. The faster first ink is real within
the limits of this setup. These results do not establish a 75% reduction
in time to readable text. The warm firmware reply was at 353 ms and the
separate gray correction continued afterwards.

The gray spread after a cleared source fell from 19.0 points on the
control to 3.9 and 3.7 on the two candidate repeats. Both rapid
replacements measured 0.7 points. Very faint vertical boundaries remain.
Across the two candidate text conditions the median erased-letter residual
was slightly light, at −0.36 points after idle and −0.25 while warm.
This requires a direct check on the glass before enabling it in the reader.

Across all recorded runs in the measurement bundle, 127 text traces and
35 bar comparisons were retained. One trace never reached the threshold.
There were 25 additional optical rejections in those runs. The camera
registration evolved during calibration, so compare paired controls within
one boot. The candidate is confined to the diagnostic. The ordinary
reader still needs a real prediction policy, cancellation and measurement
from physical input through layout and the scheduled full page clear.

## Repeated gray, early wake and precharging

The next two diagnostic builds keep the same voltage, clock, first-ink
and reading thresholds. Their USB commands isolate display work on
prepared samples. A simulated contact event can wake the analog supply
before the final command. The camera is a laptop camera at 30 fps.

On `f711e9ddfee8` the diagnostic reduced the black pulse specifically
for old gray going back to gray. Black and white going to gray retained
the 18-frame preview and four or three white frames respectively. There
was no pending erase on the first turn after a cleared source. That left
a spare transition available for the repeated gray.

| Black frames on repeated gray | 18 | 17 | 16 | 15 | 14 | 13 | 12 | 11 | 10 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Gray spread in points | 3.07 | 1.54 | 0.92 | 2.60 | 3.86 | 6.93 | 6.50 | 9.15 | 12.15 |

The second 18-frame control gave 3.19 and ordinary Gray3 gave 17.07.
The 16-frame repeat gave 0.49 and 1.80 on a separate boot. The two rapid
tests gave 1.77 and 2.39. On one rapid sample all three gray errors
were between 8.6 and 10.4 points too light. Uniformity alone is
insufficient. Camera exposure changed considerably during this run.

Two rejected experiments split one or two frames off the start of the
ordinary preview, then reloaded the rest of the waveform. Before the
turn, the camera already saw 3.91 and 17.23 percentage points of extra
darkness on the future letters. Even one early pulse spoiled the old
page. The diagnostic excluded both measurements from latency results.

In the separate validation boot, the median from an idle panel was
278 ms for ordinary Gray3, 200 ms with the page prepared and 137 ms
with preparation plus advance wake. Each median uses three trials.
Advance wake took 51 ms followed by 100 ms of simulated contact before
dispatch. Its 137 ms figure starts at dispatch. From the start of the
simulated contact the elapsed time was 288 ms. On a warm panel the
prepared median was 129 ms. Two of the three warm controls failed the
initial contrast check, leaving only one control at 231 ms.

After eight fully settled replacements, ordinary turns measured 288
and 297 ms. One prepared wake trial failed the initial contrast check.
The other took 822 ms to cross the reading threshold, with old letters
already below threshold at 155 ms. The smallest of the four marker
contrasts changed from 62 to 94.5 luma levels between the
old and held page. The new stroke trace jumped from 74% to 99% around
800 ms. This sample stays in the measurements. No per-frame gain data
was collected on that boot. The next boot also recorded a separate
trace referenced to the four static marks.

Averaging across entire stripes missed narrow ghosts. The two columns
at old paper-to-gray boundaries were 3.13 points darker than the nearby
interiors in the initial 16-frame test, and 2.42 and 3.56 points darker
on its repeats. These values use the saved display-only photographs.

## Giving one extra white pulse to an old boundary

Diagnostic `c1fd61024786` compared two ways to remove the narrow line.
When the new gray covers a previous boundary between white and gray,
select one side for four frames of white during refinement. The other
side still gets three. Keep the 16 black frames on repeated gray,
18 on new ink, and four frames of white for gray over black. A preview
with an outstanding erase needs the spare selector to finish the erase.

The first boot tested no border correction, gray side and paper side in
that order, then reversed the order. Values are percentage points of
the black-to-white range, using the measurements before PNG clipping.

| Side receiving extra white | Gray spread | Dark line above adjacent interiors |
| --- | --- | --- |
| Neither | 0.64 and 1.50 | 1.91 and 1.23 |
| Gray | 0.67 and 0.74 | 0.05 and 0.25 |
| Paper | 1.99 and 1.60 | 0.53 and 0.43 |
| Ordinary Gray3 | 15.35 | 2.01 |

Gray-side correction also gave the smaller absolute tone errors. The
three gray targets were 2.05 to 2.72 points light in one run and 0.17
to 0.91 points light in the other. In the interrupted test the spread
was 2.33, the line was 1.34 and the gray targets were 3.54 to 5.87
points dark. The physical response to an interrupted preview differs
from that of a settled gray. Keep the interruption result separate.

## Repeat measurements with the gray-side correction

Across both boots of `c1fd61024786`, the ordinary gray spread on a
settled source was 16.64 points (median of three). With gray-side
correction it was 0.74 points (four). The extra density of the narrow
line fell from 2.01 to 0.17 points. In the three interrupted tests,
median spread was 1.69 and narrow-line density 1.01. Faint variations
remain. These tests use a single panel and one orientation of the bars.

| Condition | n | First ink | Readable | Readable using marks |
| --- | --- | --- | --- | --- |
| Warm ordinary | 6 | 173 ms | 269 ms | 273 ms |
| Warm prepared | 5 | 48 ms | 126 ms | 126 ms |
| Idle ordinary | 5 | 222 ms | 323 ms | 342 ms |
| Idle prepared and woken | 6 | 61 ms | 165 ms | 182 ms |
| Ninth ordinary | 2 | 225 ms | 292 ms | 309 ms |
| Ninth prepared and woken | 1 | 60 ms | 127 ms | 127 ms |

These are medians of all retained samples on the two boots. One of
the six prepared idle turns never reached the original reading threshold
in the recording. It ranks later than the five completed turns for the
median. Its mark-referenced crossing was 338 ms. The ninth-turn result
has too few repetitions to establish a gain. The camera rejected five
additional comparisons across these boots.

Warm readable latency fell about 53%. The fastest warm trial reached
new ink contrast at 68 ms, but the previous lettering took 102 ms to
clear. For each warm prepared trial, take the first camera sample at
or after 67 ms, a quarter of ordinary time. Across those five samples,
median time was 81 ms, with 20% old and 76% new lettering. Both miss the
10% and 85% criteria. At idle the gain was about 49% from the final
command with wake already complete. Preparation cost 136 ms before a
prediction hit, and wake took 51 ms plus 100 ms of simulated contact.

The test drove the panel at normal power and clock settings throughout.
Splitting off a visible early pulse would start the perceived turn before
the request. The measurements do not support the 75% readability goal.
The normal reader and the scheduled full refresh have not been changed.

## Conditioning solid strokes for the next turn

Diagnostic `73e93cdff2a9`, host `698bd79`, one A4 at 80% frontlight.
The laptop camera saw the complete display at 30 fps. Four stationary
captures failed during light selection. All 42 text measurements and
14 stripe comparisons passed after calibration. The earlier exploratory
boots crossed a room lighting change and included blurred references.
They are excluded here. The host now checks movement over the five frames
of each still. With a dim marker all 36 printed cells and the three white
margins clear of the bezel must agree with the target.

Each cycle starts with independent cleared references for pages 1 and 0.
Alternate 1 and 0 four times, timing every return to page 0. Let the
outgoing page finish its own correction. Measure new ink at 85% of the
cleared contrast and old lettering at 10% or less for two consecutive
camera frames. Times below start at USB dispatch and use the first of
those frames. The table excludes a separate pair of single warm turns.
The ordinary, predictive and eight-frame rows each include two blocks
of four. Each other row is one block.

| Drive | n | Readable | Referenced to marks | Old contrast before turn | Final contrast |
| --- | ---: | ---: | ---: | ---: | ---: |
| Ordinary Gray3, idle | 8 | 298 ms | 302 ms | 99% | 100% |
| Predictive reader profile | 8 | 123 ms | 123 ms | 101% | 100% |
| 8 solid frames | 8 | 112 ms | 108 ms | 97% | 95% |
| 10 solid frames | 4 | 111 ms | 124 ms | 98% | 96% |
| 12 solid frames | 4 | 116 ms | 116 ms | 98% | 98% |
| 17 solid frames and one white | 4 | 121 ms | 121 ms | 98% | 98% |
| 8 solid frames and one white | 4 | 110 ms | 110 ms | 93% | 91% |

All predictive rows used a known target, staging and advance wake.
Preparation took 138 ms for the reader profile and 148 ms for eight
solid frames. Wake took 51 ms followed by 100 ms of simulated contact
before dispatch. From that simulated contact the eight-frame result
is about 263 ms. The experiment excludes book rendering, prediction
misses and input handling. No pixel drive started before dispatch.

The 62.3% reduction from 298 to 112 ms includes staging and wake. The
difference between 123 and 112 ms is smaller than a 33 ms camera frame.
No turn crossed the 74.5 ms target. For example, at 74 ms one sample
had 21% old and 78% new contrast. At 107 ms it had 8% and 87%.
Giving solid ink a reverse pulse cost contrast. New lettering and the
erase both contribute to the remaining wait.

### Gray after different histories

Shortening solid strokes uses the selector previously available to trim
repeated gray. Keep 18 black frames on gray. Use a 4×4 pattern to lift
one more frame on one dot over old paper and two dots over settled
gray. For interrupted gray with the paper-origin bit, one dot gets a
shorter lift. These are the three counts `(1, 2, 1)` on this diagnostic.
Each comparison below uses one set of charts. Values are in percentage
points of the black-to-white range. A negative line is lighter than
its neighbors.

| Source of previous vertical stripes | Drive | Gray spread | Boundary line |
| --- | --- | ---: | ---: |
| Cleared | Ordinary | 20.56 | 6.94 |
| Cleared | Predictive | 1.64 | 1.29 |
| Cleared | 8 solid frames, no fractional lift | 2.43 | 1.41 |
| Cleared | 8 solid frames, fractional lift | 0.19 | 0.83 |
| Refined | Predictive | 3.63 | −1.07 |
| Refined | 8 solid frames, fractional lift | 8.46 | −1.14 |
| Interrupted | Predictive | 3.89 | 2.58 |
| Interrupted | 8 solid frames, fractional lift | 7.48 | 2.41 |

The small spread after a clear hides a problem. On the refined return
the gray over shortened black was 3.15 points too light, while gray
over white was 4.12 points too dark. The camera still shows boundaries
in some areas. The three spatial averages alone cannot establish that
the glass is clean.

### Allowing for the actual solid pulse

Diagnostic `5b9bf82acc1c` tracks whether the previous preview used the
short black selector. It also retains the intended edge locations until
the gray lift finishes or a new page takes over. This lets a replacement
distinguish a dot primed for gray from one given the short black pulse.
When a clear or unfinished erase prevented the short pulse, this extra
correction is disabled.

On the same A4 at 80% frontlight, the eight-frame drive used counts
`(1, 2, 4, n)`. The fourth count means that n of 16 gray dots over
shortened black get one fewer white frame. Values in this table are
gray spread in percentage points. The two measurements at nine dots
are separate repeats.

| Profile | Refined round trip | Interrupted round trip |
| --- | ---: | ---: |
| Predictive reader | 2.91 | 3.47 |
| 0 dots | 8.24 | — |
| 6 dots | 2.20 | 1.94 |
| 9 dots | 3.58, 3.15 | 5.12, 4.28 |
| 12 dots | 6.96 | 7.79 |

Six dots gave the smallest spread in this sweep. The refined tones
were still 2.64 to 4.84 points dark compared with the cleared page,
and the interrupted boundary was 1.98 points dark. With nine dots the
cleared-source measurement alone would have suggested 0.38 points of
spread, even though both round trips showed much larger errors.

### Interrupted corrections

On a second boot of `5b9bf82acc1c`, counts `(1, 4, 4, 5)` narrowed the
refined spread to 0.47 and 1.21 points, compared with 2.93 on the reader
profile. Interrupted spreads were 3.57 and 3.61 versus 3.21. Four dots
instead of five gave 2.19 after refinement and 2.45 after interruption.
The cleared-source result at five dots was 1.62.

The eight turns at five dots took a median 114 ms to reach readable
text. Four ordinary turns took 290 ms and four predictive controls
129 ms. The predicted page took 193 ms to prepare. These measurements
are from the same 80% frontlight and the same simulated contact protocol.

The spatial pattern for lifting four dots over old gray selected the
same four dots that were supposed to get a shorter lift after interruption.
The planned correction changed their saved origin bits before the white
pulse happened. On the next turn the driver consulted those bits and
skipped the adjustment. A controller transfer test reproduced this loss.

Diagnostic `b6a1b8afc71e` uses the actual black primer locations even
across multiple interruptions. With the third count at zero the
interrupted spread was 3.40 points. At four dots, gray over gray was
6.31 points dark and the spread was 3.01. The predictive control gave
3.68. The two-dot capture failed the lighting check. Movement and lost
registration ended that run before the repeat could be measured.

### Full flashes and eight consecutive turns

In the individual chart sweeps the log shows a fast vertical presentation,
a fast horizontal presentation and a gray correction. The runner then
requested a clean copy of the same horizontal chart. Each reference
produced two full refresh calls, including a blank page, so a black
flash really could occur between two identical-looking charts. The
next comparison also displayed clean alignment and source pages.

Host `50800d4` and diagnostic `b6a1b8afc71e` ran `stripe-cycle` with
`(18, 'stripe-cycle', 3, 2, 0, 1, 8, 0, (1, 4, 2, 5))` on the same A4.
After the two setup references, the recorded sequence had eight fast
presentations, six confirmed gray refinements and zero full refreshes.
The two inner vertical pages were interrupted. Each remaining page
got a correction. Gray regions initially turn black, so that correction
can be conspicuous on a chart even with no full clear.

Against the one shared horizontal reference, the first refined spread
was 5.62 points and the interrupted spreads were 5.13 and 5.36.
The camera measured 6.89 to 7.48 points of paper noise and rejected
the last return for lighting or paper drift. The per-chart numbers
cannot be compared directly to those with separate clears. Faint
vertical bands are still visible. The shared run verified the refresh
sequence but did not validate a ghost-free setting.

All the new profiles remain in the optical diagnostic. The ordinary
reader's waveform and periodic full refresh are unchanged. The latest
diagnostic ran the stripe sequence only. Its text latency is unmeasured.

## Conditioning black and white together

Diagnostic `e83992fa548d` with runner `e3575a4`. At the current room
lighting, 80% frontlight failed calibration before the first measurement.
The second boot selected 65%. On that boot the three setup sheets
accounted for six full refreshes. After setup the log shows 73 fast
presentations, 63 refinements and zero full refreshes. All 27 body-text
timings passed. There were three observations per setting. The USB
command requested an already rendered page of *The last train* with
a railway illustration and anti-aliased type. The 30 fps camera scored
the body text alone. The quarter-time target on this boot was 78.4 ms.

| Black and white frames | Readable | Marker corrected | Erased text residual, points |
| --- | ---: | ---: | ---: |
| Ordinary Gray3, no preparation | 313 ms | 347 ms | +0.83 |
| Reader 18 and 24 | 128 ms | 153 ms | +0.63 |
| 8 and 24 | 127 ms | 140 ms | +0.46 |
| 8 and 16 | 129 ms | 174 ms | +1.44 |
| 8 and 12 | 116 ms | 147 ms | +2.16 |
| 8 and 12, wrong following sheet | 143 ms | 178 ms | +2.27 |
| 8 and 12, no advance wake | 177 ms | 214 ms | +2.31 |
| 18 and 12 | 131 ms | 164 ms | +2.38 |
| 6 and 10 | 131 ms | 198 ms | +2.42 |

The eight-frame experiments used 164 ms for staging, then 51 ms to
wake and 100 ms of simulated contact except on the no-wake controls.
The diagnostic computed the forecast mask separately before staging.
The fastest median saved 62.9% but left over four times the erased
text contrast of the 8 and 24 setting. Its median first sample at or
after the target, 83 ms, retained 15% old contrast with 77% new.
It needed at most 10% old and at least 85% new. No sample met the goal.

The horizontal chart still showed the old vertical bands. Refined and
interrupted spreads were 3.71 and 5.51 points for the reader, 4.87 and
4.31 for 8 and 12, and 5.93 and 5.66 for 8 and 24. Three subsequent
captures failed the paper stability check and stopped the run. The
disturbance was concentrated on continuously white areas. In body rows
350–649 at least three pixels inside those areas, the mean difference
at earlier sheet 1 strokes versus blank paper on both sheets grew from
about 1.7 to 4.9 points in the six accepted chart PNGs. This is a
diagnostic from clipped, normalized photos. It motivated a delayed
erase on surviving paper.

## Delaying the last three frames

Diagnostic `29aab6902341` selected 58% frontlight. To address the dark
columns over old paper, the shortened black profiles increased the
fractional lifts on old paper and repeated gray. Their counts were
`(4, 4, 3, 0)`. The 21-frame experiment also kept a separate mask of
recently erased strokes for a three-frame lift on the next correction.
Any intervening ink canceled it. Gray in the forecast kept the normal
full erase. The simulator checked actual controller masks after a
wrong prediction and across two interruptions.

The optical run accepted all 32 text measurements, four per setting.
The first two timing columns use separate regions of the same frames.
The third checks sensitivity to gain using fixed corner marks. The final
column is the signed erased-letter contrast in percentage points.

| Frames | Body | Drawing | Body relative to marks | Residual |
| --- | ---: | ---: | ---: | ---: |
| Ordinary | 298 ms | 298 ms | 332 ms | +0.68 |
| Reader 18 and 24 | 127 ms | 120 ms | 153 ms | +0.46 |
| 8 and 24 | 119 ms | 119 ms | 168 ms | +0.43 |
| 8 and 18 | 126 ms | 126 ms | 170 ms | +1.02 |
| 8 and 21 | 117 ms | 117 ms | 158 ms | +0.61 |
| 10 and 21 | 116 ms | 130 ms | 164 ms | +0.68 |
| 6 and 24 | 133 ms | 150 ms | 311 ms | +0.48 |
| 8 and 21, no advance wake | 170 ms | 172 ms | 239 ms | +0.66 |

The fastest median body time saved 61.3%. The earliest individual
reading was 100 ms. The target was under 74.6 ms. At the first sample
after the target in the 10 and 21 trials, the medians were 87 ms,
13% old and 78% new. At six black frames, final text contrast fell
to 93% of the reference. The camera sampled every 33 ms. The small
differences between eight and ten frames are below that resolution.

Six full refreshes occurred in setup. The continuous sequence had 81
fast presentations, 69 refinements and zero full refreshes. Starting
with 8 and 21, refined and interrupted gray spreads were 2.90 and 1.47
points. At 8 and 24 they were 1.05 and 1.20. The reader profile gave
7.43 and 9.66. The final two chart returns at 8 and 21 failed paper
stability. Even with a low spread across previous tones the camera
still showed old words within gray bands. The old text can cross a
whole band without producing a large difference between columns.

### Reverse chart order and test for older letters

Same firmware and 58% frontlight on another boot. After the six setup
refreshes, all 53 presentations were fast with 42 refinements. Four
interleaved samples per setting yielded these medians.

| Condition | Body | Drawing | Old text on white, points |
| --- | ---: | ---: | ---: |
| Ordinary | 293 ms | 318 ms | +0.70 |
| Reader | 126 ms | 133 ms | +0.50 |
| 8 and 24 | 131 ms | 139 ms | +0.35 |
| 8 and 24 without advance wake | 163 ms | 197 ms | +0.33 |
| 8 and 24, incorrect forecast for conditioning | 118 ms | 152 ms | +0.40 |

In the 20 raw traces the first crossing was 103 ms. Median marker
contrast at the end was 122% of its cleared reference. The check
dividing the signal by that contrast did not cross in 15 of 20 turns.
In the previous run those values were 110% and 1 of 32. The marker
and raw body contrast did not track each other reliably. The results
give no evidence for a small timing advantage from altered pulse lengths.

Pooling the two boots gives eight trials each for ordinary, reader and
8 and 24. Their raw body medians were 296, 126 and 126 ms. The corresponding
drawing medians were 306, 129 and 131 ms. The two predictive cases used
roughly 51 ms of supply wake plus 100 ms of simulated contact *before*
time zero, even with controller preparation finished. This also leaves
out the time to choose and rotate a following sheet. A correct prediction
in this diagnostic is supplied. The real reader has to make that choice.

With the reader first, gray spreads were 4.47 and 5.24 points. At 8 and
24 they were 0.93 and 0.95. The delayed 8 and 21 setting gave 2.78 and
the interrupted capture failed the paper check. The middle pair kept
the same position on both boots. Paper noise rose through both sequences.

A second test scores the first full horizontal gray band. In each
previous vertical stripe, compare the pixels under sheet 1 letters
against nearby paper after subtracting the reference and excluding sheet
0 marks. Use sheet 2 as an undisplayed control. Applied retrospectively
to the 11 accepted chart PNGs on these two boots, old letters measured
+2.42 to +3.58 points. The control gave −0.26 to −0.03. In particular,
the 0.93-point result still retained +3.20 points of lettering. A small
spread across three tones does not establish the absence of old text.

Across all three timed boots there were 207 fast presentations and no
full refreshes between them within a boot. The setup, resets between
boots and restoration of the predictive reader are separate. The
experiments have not changed reader defaults.

## History beyond the previous page

The diagnostic uses four bits per pixel to estimate the effect of
recently displayed content. It records the confirmed target once per
presentation. It skips staging, failed confirmations and the correction
pass. Repeated black raises the estimate twice as fast as gray. Paper
decays it one step per turn. This quantity is a heuristic. It has no
feedback from the panel. The previous-page masks still handle pending
erases and interrupted gray primers.

Diagnostic `23dafe601412` tried widening strokes onto immediately
adjacent previously white paper for the first one to four frames.
The same 18-frame preview drives the transient edge white for the
remaining frames. No display pulse starts before the turn command.
This uses the controller selector that is available only when a
previous erase is complete. The camera scored the same isolated
strokes and railway lines as before, with separate cleared references.

| Profile | Accepted | Body | Drawing | Body relative to marks |
| --- | ---: | ---: | ---: | ---: |
| Ordinary | 4 | 294 ms | 298 ms | 341 ms |
| Reader | 3 | 119 ms | 143 ms | 176 ms |
| Short 8-frame ink | 2 | 106 ms | 123 ms | 156 ms |
| One leading frame | 2 | 135 ms | 185 ms | 168 ms |
| Two | 3 | 122 ms | 166 ms | 188 ms |
| Three | 4 | 102 ms | 114 ms | 163 ms |
| Four | 3 | 128 ms | 128 ms | 143 ms |

All seven rejected timings failed motion or registration checks.
The four three-frame turns were 102, 92, 101 and 172 ms. The median
saved 65.4% compared with ordinary. The difference from the reader
was below one camera frame. Interpolating the raw contrast traces
at 75 ms gives 22% old and 76% new for that profile. The actual
reading times always use measured frames, without interpolation.

In the first chart pass, eight-frame ink with normal erases gave the
following results. The correction fraction uses the high bit of the
pixel history to assign some dots a stronger gray lift.

| Extra lift per 16 | Earlier words | Absent words | Spread across former tones |
| --- | ---: | ---: | ---: |
| 0 | +3.49 | +0.12 | 2.03 |
| 2 | +2.64 | +0.04 | 0.01 |
| 4 | +1.92 | +0.06 | 3.68 |
| 6 | +1.90 | −0.05 | 7.38 |
| 0 | +3.12 | +0.08 | 5.04 |

These are single returns in order, in percentage points. The final
three chart captures failed the paper check, ending this boot. There
were 73 fast presentations and no full clears after the six setup
refreshes. Repeated dark fields can raise entire regions above the
threshold, losing the distinction between old letters and paper.
The larger corrections then lighten whole sections of the band.

### Local contrast and shorter stroke centers

Diagnostic `60c458610d02` updates dark counts only near paper, preserving
older text patterns when an illustration covers a page. It also lets
the center of the stroke and gray primer receive a shorter drive
when the widening pulse is active. That pulse occupies the selector
normally used to trim repeated gray.

| Center and widening frames | Accepted | Body | Drawing |
| --- | ---: | ---: | ---: |
| Ordinary | 4 | 313 ms | 330 ms |
| Reader | 4 | 156 ms | 159 ms |
| 8 without widening | 4 | 150 ms | 187 ms |
| 8 and 3 | 4 | 144 ms | 210 ms |
| 10 and 3 | 4 | 160 ms | 160 ms |
| 12 and 3 | 4 | 160 ms | 160 ms |
| 18 and 3 | 3 | 137 ms | 137 ms |

One 18 and 3 trial failed the registration check. The final drawing
measurements at 8, 10 and 12 central frames did not cross within the
recording. Each ranks after completed samples in its median. The
8 and 3 body timings include a 483 ms turn. Shortening the center
diminished the contrast on real pages. The 18 and 3 setting saved
56.3% relative to ordinary, compared with 65.4% on the first boot.

After the same six setup refreshes, 69 fast presentations and 60
corrections completed without a full refresh. The top-band old-letter
signals were 5.83, 1.88 and 1.98 points at 0, 4 and 6 extra lifts
per 16. The 4 setting gave 0.25 points of spread but every gray
region was 4.4–4.7 points darker than the reference. The three
remaining charts failed the paper check. The trial ended before
obtaining a second accepted control.

### Combined leading stroke and history correction

Diagnostic `ec899b7044c9` used a three-frame widening pulse with
18-frame centers and four extra lifts per 16 high-exposure gray dots.
The same correction pass can give three white frames to old paper at
exposure level 12, once as the score decays from 15 to zero. The host
controller test followed that impulse and the intervening holds for 17
turns. The 58% frontlight and 30 fps camera were unchanged.

Each of the four conditions had five accepted samples. The two optical
times measure the body and drawing independently. The final column is
the old-letter signal on white after the page has settled.

| Profile | Body | Drawing | Body relative to marks | Erased text, points |
| --- | ---: | ---: | ---: | ---: |
| Ordinary | 283 ms | 283 ms | 302 ms | +0.65 |
| Reader | 121 ms | 121 ms | 133 ms | +0.51 |
| Combined, advance wake | 106 ms | 100 ms | 140 ms | +0.12 |
| Combined, no advance wake | 147 ms | 138 ms | 202 ms | +0.11 |

The reduction from 282.7 to 105.5 ms was 62.7%. The 75% target was
70.7 ms. Combined turns with advance wake took 100, 106, 107, 114 and
100 ms. Interpolation at 75 ms gave 14% old and 84% new contrast. The
fixed corner marks reversed the small lead over the reader. The
measurements cannot resolve that advantage reliably. Median controller
preparation rose from 146 to 203 ms and the command reply from 402 to
428 ms. A 51 ms wake and 100 ms simulated contact preceded the timed
command. The gray lift followed later. This is a tradeoff for predicted
turns, with extra processing on the current prototype.

| Vertical source | Lift per 16 | Prior letters | Absent control | Gray spread |
| --- | ---: | ---: | ---: | ---: |
| Refined | 4 | +1.24 | +0.14 | 2.48 |
| Refined | 0 | +2.95 | +0.33 | 1.02 |
| Refined | 6 | +0.70 | −0.02 | 3.32 |
| Interrupted | 4 | +1.06 | +0.10 | 1.59 |
| Interrupted | 0 | +1.94 | +0.18 | 2.57 |

The last chart failed the paper check. A stronger lift can leave
lettering lighter than its surroundings in the lower bands. The
first band alone cannot certify the whole page. After setup there
were 53 fast presentations, 41 corrections and no full clears.

### Checking five extra lifts per 16

The first repeat lost its calibration. The panel moved by about three
camera pixels, the corner contrast changed from 53 to about 90 and
five of nine timing attempts were rejected. All four marker-relative
traces missed the threshold. Exclude that boot from comparisons. Its
log still accounts for 19 fast presentations and 13 corrections.

The replacement run gave the camera more time to settle at the same
frontlight level. All 18 raw traces passed the usual checks, six per
setting. Corner contrast still ended about 36% above the cleared
reference, and 11 marker-relative traces never crossed. This limits
how precisely one can compare these results.

| Profile | Body | Drawing | Old letters on white, points |
| --- | ---: | ---: | ---: |
| Ordinary | 288 ms | 288 ms | +0.59 |
| Reader | 123 ms | 121 ms | +0.23 |
| Three leading frames and five extra lifts | 120 ms | 100 ms | −0.02 |

The raw improvement over ordinary on this boot was 58.4%. The
five-lift chart reduced the top-band letter signal from +2.87 to
+0.63 points. Gray spread fell from 1.85 to 1.05. On an interrupted
return the old letters measured +0.34 with 2.43 points of spread.
Six lifts reduced old letters in the top band to +0.19 but spread
rose to 5.41 points. Faint pale text remained in lower bands. The
final return failed the paper check. There were 49 fast presentations,
36 corrections and no full refreshes after setup.

Across the two usable boots with the combined firmware there were
eleven raw measurements per condition with advance wake for the
prepared profiles. Mixing the four- and five-lift cases gives a
descriptive body median of 111 ms and a drawing median of 100 ms.
Ordinary was 283 and 283, and the reader was 122 and 121. The camera
cannot resolve the apparent 11 ms advantage over the reader. No
individual body measurement met the quarter-time target on its boot.

Across the five diagnostic boots, including the discarded repeat,
the logs record 263 fast presentations, 213 confirmed corrections and
zero full refreshes within continuous sequences. Each boot had six
setup refreshes. The ordinary reader retains its own refresh policy.

## Starting the drive from accumulated exposure

Diagnostic `19363a367531` used four runs of each profile interleaved
on one boot. The 58% frontlight, 30 fps camera, reference pages and
thresholds were the same as in the previous history trial. All 24 text
pairs and six chart returns passed. The timer starts on the USB command
to change pages. All prepared profiles used advance wake, about 51 ms
followed by 100 ms of simulated contact. No pixels were driven before
dispatch. The drawing is railway line art on the antialiased text page.

A repeated black dot at exposure eight or higher can hold through the
opening. The spare selector can widen strokes onto paper below level
eight, abbreviate the black pulse on high-exposure dots, or start
high-exposure dots under new gray with white. An outstanding erase
takes the spare selector on an interrupted turn. The controller still
uses ordinary power, frame clock and voltage settings.

| Profile | Body | Drawing | Body relative to marks | Preparation |
| --- | ---: | ---: | ---: | ---: |
| Ordinary Gray3 | 295 ms | 298 ms | 330 ms | — |
| Predictive reader | 118 ms | 127 ms | 141 ms | 146 ms |
| Widen three frames, lift five | 111 ms | 111 ms | 166 ms | 209 ms |
| Widen only on fresher paper, lift two | 128 ms | 97 ms | 161 ms | 223 ms |
| Ten black frames on high exposure, lift two | 110 ms | 123 ms | 140 ms | 164 ms |
| Two white frames before black on gray, no extra lift | 127 ms | 117 ms | 135 ms | 164 ms |

The shortest new median saved 62.8% against ordinary. Its individual
readings were 103, 135, 110 and 110 ms. Interpolating those four traces
at the 73.8 ms target gave medians of 21.5% old contrast and 71.4% new.
A measured frame and its successor must both have at most 10% old and
at least 85% new contrast. No turn qualified at the target. The ordering
changes when dividing by the contrast of the fixed marks, and the gap
to the reader is below one camera frame.

The white-first chart gave 0.99 points of spread across previous shades
and 2.10 points of earlier text in the top band. The first control
without extra lift had 2.46 points of spread and 3.50 points of text.
The interrupted white-first return had 2.90 and 2.64 points respectively.
Faint lettering remained in multiple bands. After the six setup refreshes
there were 61 fast presentations, 52 corrections and no full refreshes.

### Looking for pale letters and dark edges

The upper band alone can hide a problem. To separate old centers from
their antialiased edges, fit the difference from the cleared chart in
five complete horizontal gray bands. Use the middle of each crossing
with a vertical stripe, removing that cell's average first. The model
uses solid and gray masks from both prior text pages and one absent
page, each blurred with a 1.15 pixel Gaussian to approximate the camera.
Coefficients are sensitive to blur and registration. They describe
association with these masks and do not directly measure individual
pigment particles.

On the white-first return the fitted signals of the two solid masks
were about −0.8 and −0.3 points. The corresponding gray edges were
+2.0 and +3.9 points, with −0.1 for the absent page. This retrospective
fit uses the saved normalized photographs, which clip at paper and ink.
A local gray edge alternating with paper adds one then subtracts one
from its four-bit estimate. It never reaches the threshold for the
extra drive even if it occurs on every other page.

### Separate memory for antialiased edges

Diagnostic `c1f186f5cec3` kept two more bits per pixel for recent local
gray edges. Total diagnostic history is six 52,992-byte planes, 310.5
KiB. It selected the opening and any extra edge lift from the history
before the turn. The ordinary and predictive controls retain their own
profiles. The power and timing protocol was unchanged.

| Profile | Body | Drawing | Old text below 10% | Body relative to marks |
| --- | ---: | ---: | ---: | ---: |
| Ordinary Gray3 | 286 ms | 319 ms | 286 ms | 319 ms |
| Predictive reader | 126 ms | 157 ms | 124 ms | 157 ms |
| Ten black frames on high exposure | 126 ms | 142 ms | 109 ms | 146 ms |
| One white first, lift two on edges | 134 ms | 151 ms | 111 ms | 134 ms |
| Two white first, lift four on edges | 122 ms | 140 ms | 116 ms | 140 ms |
| Eight black then one white on prior ink or edges | 136 ms | 205 ms | 100 ms | 170 ms |

All 24 timed pairs passed. Four measurements per condition put the
quarter-time target at 71.5 ms. The short black and white pulse
reduced median starting contrast to 91% of the reference and final
contrast to 93%. An earlier erase did not improve readability since
the arriving page was weaker too.

Of eight chart returns the last two failed the lighting or paper check.
With two white frames first and no extra lift the top-band residual
was 1.40 points and the gray spread 1.76. The corresponding stroke
coefficients for solid and edge were −0.3 and −0.7 on the last page,
0.0 and +1.8 on the earlier page and +0.1 on the absent page. Four
extra lifts reduced that upper-band value to 1.24 while the spread
increased to 6.37. Vertical stripes were clearly visible. The interrupted
return gave 2.38 and 3.32. Successive charts age the history of the old
letters, so these measurements are order dependent. There were 65 fast
presentations and 56 corrections without full clears after the six
setup refreshes.

The ten-frame opening was measured on both boots. Pooling just those
two boots, with eight samples per profile, the ordinary body median
was 291.7 ms, the reader 123.1 and ten frames 120.8. The raw reduction
was 58.6% against ordinary, short of the 72.9 ms target. The 2.3 ms
difference from the reader is much smaller than a 33.3 ms camera frame.
Median stage time was 165 ms against 148 ms for the reader, followed
by 414 versus 406 ms of foreground command execution. These are
prepared optical trials and exclude publication layout, image decode
and physical input. The reader defaults remain unchanged.

### Changing the outgoing pulse separately

The last boot of `c1f186f5cec3` used host runner `813ebd9`. A source
step lets the light drive (eight black then one white on recently
inked dots) appear only on the outgoing sheet. The widening drive
uses three leading frames and five lifts per sixteen. All but one
of 24 timed pairs passed registration. The other pair was rejected
for a 1.80 pixel discrepancy. The numbers are raw medians. Two
drawing traces never crossed the threshold and count after the
finite readings. Nine of 23 body traces failed to cross when
normalized to the corner marks. Median marker gain was 1.19. This
boot is unsuitable for ranking small speed differences.

| Outgoing | Incoming | Pairs | Starting contrast | Old text below 10% | Readable body |
| --- | --- | ---: | ---: | ---: | ---: |
| Ordinary | Ordinary | 4 | 97% | 286 ms | 309 ms |
| Reader | Reader | 4 | 98% | 123 ms | 145 ms |
| Light | Reader | 3 | 85% | 115 ms | 150 ms |
| Reader | Widen | 4 | 98% | 118 ms | 135 ms |
| Light | Widen | 4 | 86% | 89 ms | 170 ms |
| Light | Light | 4 | 88% | 105 ms | 150 ms |

The weaker outgoing page made old text easier to remove but did not
produce an earlier readable page on either incoming drive. No accepted
text pair in these three runs reached a quarter of its own ordinary
median. The fastest individual result was 94 ms on the previous
widening profile.

This boot also alternated chart returns with five extra text pairs,
excluded from the speed comparison above. All six chart returns passed
the paper check. Each used two initial white frames on selected dots.

| Gray primer selection | Extra lifts per 16 | Prior lettering in top band | Spread | Fitted earlier solid | Fitted earlier edge |
| --- | ---: | ---: | ---: | ---: | ---: |
| High exposure | 0 | +1.87 | 2.82 | −1.05 | +2.63 |
| Include recent edges | 0 | +0.94 | 2.97 | −2.17 | −0.52 |
| Include recent edges | 2 | +0.18 | 2.97 | −3.09 | −2.10 |
| Include recent edges, interrupted | 0 | +1.16 | 2.74 | −1.07 | +0.98 |
| Include recent edges | 0 | −0.15 | 3.11 | −3.77 | −2.37 |
| High exposure | 0 | −0.10 | 3.67 | −4.27 | −0.11 |

All entries after the lift count are percentage points. The first and
last controls drifted in opposite directions on the top-band and
whole-chart metrics. A nearly zero top-band score coexisted with
legible pale lettering below. Treat these as ordered observations.
No profile established invisible ghosting. Counting the drive logs on
this boot gives 71 fast presentations, 62 confirmed corrections and
zero full clears after six setup refreshes. The total across all
three boots is 197 fast presentations and 170 confirmed corrections
without a full refresh inside any continuous sequence. This does not
change the normal reader's scheduled refresh interval.

## Fixed letter outlines and strong solid strokes

The question for this series was whether a readable page stays visually
still. The A4 used ordinary Gray3 for the baseline and Short ink as the
predictive control. Each text pair used the same setting on the outgoing
and incoming sheets. All new settings retained 18 black frames for solid
text across their two passes. The tests took one reference per sheet
before the sequence. The illustration is line art on an antialiased
page. These are USB dispatch times on prepared sample pages. The
predictive profiles include controller staging and advance wake *before*
dispatch, as in the earlier history series. They exclude touch duration,
decoding and layout. A 30 fps camera gives about 33 ms resolution.

The lower marks on the initial alignment were clipped. That trial ended
after its reference. The subsequent targets put both lower marks 56 rows
above the bezel. All four marks and the 552 by 712 measurement rectangle
must pass registration. Body text scores use rows 350 through 635.
The weight measure compares isolated edge contrast to the simultaneous
solid strokes relative to the cleared page. Its maximum departure from
the final six-frame median after readability is reported in percentage
points. It cannot directly measure the thickness of individual strokes.
See [the measurement protocol](README.md) for the stability test.

### Initial comparison

Build `df8e1e32ea21` produced 57 consecutive fast presentations,
49 corrections and zero full clears after the references. One Short ink
turn failed registration at 1.52 pixels. All other pairs passed.

| Setting | Accepted | Readable body | Stable body | Weight change | Settled core vs clean |
| --- | ---: | ---: | ---: | ---: | ---: |
| Ordinary Gray3 | 4 | 286 ms | 579 ms | 35.5 | 100% |
| Short ink | 3 | 107 ms | 741 ms | 26.8 | 105% |
| Steady | 4 | 111 ms | 345 ms | 12.3 | 105% |
| Soft start | 4 | 112 ms | 279 ms | 15.0 | 105% |
| Direct gray | 4 | 410 ms | 544 ms | 6.4 | 106% |

The six-frame Direct gray preview reached new ink in 106 ms but stalled
with old contrast near 10% until the second drive. On the two crossed
chart returns its gray over black was 25–26 points too light and its gray
over white 48 points too dark. Steady and Soft start also had visible
stripes. A fast reading threshold alone did not identify a clean turn.

### Separating thin edges from flat gray

Build `6dd401e55658` kept the 18-frame opening erase and put gray pixels
belonging to two-by-two gray squares on a separate drive. It used 6 black
and 2 white frames for Steady edges, 4 and 1 for Soft start and 2 and 0
on fresh paper for Direct gray. A delayed white lift handled old black.
This run compared those profiles with additional edge pulse and gray
correction settings. Two of 28 text pairs failed registration. The last
three of nine chart pairs failed lighting checks, ending the sweep.
There were no full clears during the sequence.

| Setting | Accepted | Readable body | Stable body | Weight change |
| --- | ---: | ---: | ---: | ---: |
| Ordinary Gray3 | 4 | 331 ms | 730 ms | 32.7 |
| Short ink | 4 | 166 ms | 849 ms | 24.7 |
| Steady | 4 | 166 ms | 371 ms | 9.5 |
| Soft start | 3 | 170 ms | 387 ms | 5.5 |
| Direct gray | 4 | 185 ms | 377 ms | 1.4 |

Marker contrast rose by roughly 20% in early turns. Marker-normalized
timings were substantially slower. Compare profiles within a run and
treat small differences cautiously. On the first three new settings,
the spread across previous shades fell to 4.6–5.6 points. Prior text
was still visible in the gray, with 2.5–2.9 points of top-band residual.
The drive was using high accumulated exposure to select less white on
part of the field, preserving the shape of older letters in the mask.

### Three-frame Direct gray and uniform fields

Build `872edb6eca83` lengthened the thin black edge pulse on Direct gray
to three frames. It stopped using accumulated black exposure to shorten
the white drive in a flat gray region. The fixed marks had a higher
contrast during the measurement sequence than during initial reference
capture. Median raw and marker-normalized reading times differed widely.
The table gives both to show why small speed rankings are unreliable.

| Setting | Body | Marker-normalized body | Stable body | Weight change | Core vs clean |
| --- | ---: | ---: | ---: | ---: | ---: |
| Ordinary Gray3 | 345 ms | 528 ms | 704 ms | 31.5 | 87% |
| Short ink | 186 ms | 338 ms | 820 ms | 21.9 | 87% |
| Steady | 188 ms | 522 ms | 397 ms | 6.9 | 89% |
| Soft start | 210 ms | 457 ms | 383 ms | 3.7 | 88% |
| Direct gray | 201 ms | 487 ms | 440 ms | 2.0 | 89% |

All four pairs per setting passed. The quarter-time target was 86 ms.
Interpolating the Direct gray traces there gave median residual old
contrast of 20% and new contrast of 58%. The required limits are 10%
and 85%. The 30 fps camera does not resolve small speed differences
between these candidates.

The firmware logged 57 fast presentations, 49 corrections and zero full
clears within the sequence. Five chart pairs passed before three failed
the lighting check. The first Direct gray chart showed old lettering
on gray and thin vertical lines. The second had only 1.2 points of shade
spread but still 2.6 points of prior text in the upper gray band. The
absence of an exposure-based field adjustment did not eliminate ghosts.

### Final comparison with recent edge correction

Diagnostic `e1f596239d53` and reader `7cac07411c55` use the same
display source. On solid gray the longer lift now applies on eight
of 16 dots over old paper and five over old gray. The default also
promotes four positions per 16 over recent edges where a shorter lift
would otherwise apply. The old gray boundary receives the longer lift.
The real reader keeps the selected waveform and clear cadence.

The text pairs were ordinary, Direct gray, Short ink, Steady, Soft start,
Short ink, Direct gray, ordinary, Soft start and Steady. All passed.
Each entry is a median of two. The camera sampled at 30 fps. The lamp
test selected 58 percent. Median marker gain was roughly 1.16 relative
to the clean page. The alternative normalization yields substantially
different times, so the raw results have more uncertainty than the
sample interval alone. Core contrast is also sensitive to that drift.

| Setting | Readable body | Normalized body | Stable body | Weight change | Final core vs clean |
| --- | ---: | ---: | ---: | ---: | ---: |
| Ordinary Gray3 | 287 ms | 387 ms | 570 ms | 33.5 | 88.2% |
| Short ink | 110 ms | 194 ms | 744 ms | 25.4 | 91.5% |
| Steady | 123 ms | 323 ms | 306 ms | 6.4 | 89.4% |
| Soft start | 138 ms | 271 ms | 304 ms | 1.6 | 91.5% |
| Direct gray | 128 ms | 228 ms | 312 ms | 2.4 | 92.7% |

Direct gray had the strongest measured settled core in this sample.
Its advantage over Short ink was only 1.2 percentage points. There is
no convincing evidence of a blacker maximum. At the quarter-time
target of 71.7 ms, Direct gray still showed 22% of the old contrast
and 68% of the new. No setting crossed the reading threshold by then.
The large reduction in apparent weight change after readability is
more promising than any difference in when the text first appears.

The chart test interleaved correction on 4, 0, 8, 4, 8, 0 and 4 dots
out of 16. The last capture failed the paper stability check. With
four positions the first two accepted gray returns had 3.0 and 3.6
points of shade spread and 1.4 and 1.5 points of earlier lettering.
The eight-position trials left pale boundaries about three points
lighter than nearby gray. The four-position setting is a compromise.
Faint text and stripes remain visible on the stress chart.

There were 35 fast presentations, 31 finishing passes and no full clears
after the three reference pages. The four measured series together
logged 224 fast presentations with no full clears inside the sequences.
Each boot restarted with its own clean references. This was not a
single 224-page endurance test.
