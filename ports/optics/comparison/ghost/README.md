# EEGO A4 residual ink experiment

These are diagnostic inputs for the instrumented CrossPoint A4 build used
for #4992. Neither patch is a shipping FreeInk change. They apply separately
to the benchmark copy of Uc8279cA4Driver.cpp with the pending-erase fix and
diagnostic counters (SHA-256 e6180a5ce3d3ad41edadcc8898c5c2fcab9a1f4dfd06626ac5c1430827fb0076).
Use patches.py with the optics targets directory and an output path named
bench_sheets.h. The bench_ink.h entry point expects a one-boot diagnostic
that has verified its fallback before enabling the display.

Each trial draws two text-mode pages and one full-tone target. The first
two pages mark different thirds of each test group in black. The final
chart draws each group uniformly. Each cell has a nearby comparison cell
with the same target and paper on both preceding pages. The book trials use
the original three Railway fixtures. Their final page maps the antialiasing
mask to light gray and does not exercise the chart's dark gray.

Send AaBbbBaAaAbBSsiIiIsSsSIi one key at a time. Wait for the result
and the camera before advancing. Uppercase selects the control in the
same binary. A and B show the chart, S and I the illustration. A and S
allow the finishing pass. B and I turn immediately. Abort on a missed
prediction, unexpected completion, or any periodic cleanup. Driver time
runs from draw entry through return and excludes the pause between pages.
It does not measure the moment a human can read the next page.

Run series.py with the serial log and a directory of rectified grayscale
images named with the log stem, a dash, two-digit zero-based trial index,
key and .png extension. Use test_measure.py with unittest from this directory.
The chart metric is a difference between interiors of adjacent patches,
normalized by marker contrast interpolated across height. Positive values
are darker. Negative values indicate overshoot. These are relative camera
measurements. A crop too small for the optics registration gate cannot
certify that text is free of ghosting.

The first experiment gives recent black six additional white frames on
paper and one more on light gray. The second uses the existing light-gray
pass for a one-frame lift on dark gray over ink, two on ordinary light
gray, and three on light gray over ink or interrupted white recovery.
It removes one hold frame. Both patches contain diagnostic-only dispatch.
Specifically, do not enable the second pass unconditionally on a page
without light gray. That would add a refresh where the normal path has
none. The three-frame recovery also needs longer interruption testing.

Apply fresh-paper.patch **after** split-gray.patch to reproduce the third
variant. This adds one white frame to pixels newly transitioning to paper.
The 01 and 11 codes retain their two- and three-frame assignments. A pixel
which was already paper gets no extra drive unless its erase was interrupted.

Run paper.py with the fixture directory, camera directory and log stem to
check the upper 197 rows below the bezel. It separates prior ink by page,
including overlapping text, and excludes the final title and artwork with a
four-pixel margin. The result is sensitive to registration and illumination.
Use it for exploration only.

## Physical A4 results

Three builds each completed 24 trials, alternating their own control with the
candidate. All 72 trials reported the expected prediction and finish count,
with no periodic cleanup between pages. The ordinary startup display update
is outside the sequence. Three observations per condition are sufficient to
spot large differences, not to establish a small performance win.

| Candidate | Settled image ms, control → trial | Interrupted image ms, control → trial |
| --- | ---: | ---: |
| Extra white and light | 869.88 → 884.86 | 883.97 → 886.97 |
| Split gray | 869.99 → 866.97 | 879.12 → 875.12 |
| Split gray plus fresh paper | 871.92 → 869.89 | 880.99 → 877.99 |

Split gray reduced the median absolute patch difference for recent black
changing to dark gray from 13.73 to 1.16 points settled and 15.71 to 0.61
interrupted across four bands. Light gray went from 2.87 to 0.67 and
3.12 to 1.17. The middle band had the largest dark-gray error in the
settled control. These observations do not establish a top-only fault.

Five charts in the third run failed the lower contrast check. Use top.py
with the photo directory and log stem to analyze only the strip between the
upper marks. Here the fresh-paper trial reduced the recent black-to-white
difference from 1.26 to 0.63 settled and 0.90 to 0.47 interrupted. The
light-gray difference went from +0.36 to -2.06 settled, indicating overshoot.
In the illustration, repeated ink on both earlier pages still left 1.81
points of darkness versus 2.07 in the settled control, and 1.43 versus
1.49 interrupted. Traces are visible above the tracks. The full-resolution
camera gate rejected all frames for size and exposure was automatic, so
the book figures are exploratory. Keep these variants experimental.

## Four-page exposure trials

Apply history.patch on top of split-gray.patch and provide recovery.h
beside the driver. Use history_ink.h as the benchmark entry header and
history_pages.py to generate bench_sheets.h and the masks from the
optics targets and the bundled Railway EPUB. The additional layouts use
the book text in a host-rendered typeface. The second train drawing uses
the original embedded picture with two gray levels. These are prepared
inputs, so the times exclude EPUB loading and layout.

Send SsAaIibBaAsSiIBbBbIiAasS. Each key starts four text draws with three
prediction hits followed by an illustration. Uppercase always uses the
unchanged split-gray control. S and I end in the original illustration,
A and B in the mixed-gray version. I and B interrupt the final text
finishing pass. There is no periodic reset. The first unpredicted text
draw is outside the timing window. The predicted turns run immediately
after preloading with the controller powered, unlike the earlier 900 ms
pause. Compare times only within matched runs.

The SDK accumulates ink exposure during the text run. Solid ink near
paper adds two units, gray adds one, and paper subtracts one, saturating
at 0 and 15. The counters reset on the next text run after an illustration.
The candidate uses the first refresh's busy interval to modify the two
existing finishing planes. It leaves zero-exposure paper alone, gives
levels 1–3 one frame of white and 4–15 two frames, and preserves the
three frames reserved for outstanding erases. Only the second candidate
also applies short-hold.patch, reducing the idle tail by one frame.

Compile test_recovery.cpp and run it on the host. Compile replay_history.cpp
with the SDK driver include directory and the generated header named
sheets.h. Pass train.raw and mixed.raw paths to write the mapped exposure
bins. Run history_report.py with the frame directory containing these
files and the path of the serial log. The report checks all 24 outcomes,
including prediction hits, interruptions, corrections and cleanup counts.
Its columns are mean predicted text time per sequence in ms, image time
in ms, and upper-paper residuals for low and high ink exposure. The last
two are percentage points of marker contrast. Adjacent trials swap the
control and candidate order. The paired summary uses differences in
absolute values to penalize pale as well as dark remnants.

## Distraction Direct Gray on one EEGO A4

The independent Distraction test uses the existing comparison firmware
and prepared antialiased pages. Exclude one warm-up I. Repeat J, K, I
(two text pages then the illustrated page) twelve times. Precede each
turn with the corresponding R, S or Q preload when the zero-based cycle
plus the fixture number is even. Wait for PAIR done at every step and
capture the illustrated page before starting the next cycle. All 36
measured turns per build used gray=1 and full=0. Each build had 18
verified hits and 18 misses. This includes both warm and idle starts.

Medians in milliseconds from direct-gray.csv follow. Preview runs from
command handling through present(), including copying the prepared page.
Complete includes the preview and confirmed refinement. Preloading is
timed separately. These are firmware times, excluding EPUB layout, image
decoding, input handling and any estimate of human readability.

| Code | PSRAM | Preload | Hit preview | Hit complete | Miss preview | Miss complete |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Baseline 3760771 | 40 MHz | 154.30 | 433.33 | 765.25 | 561.26 | 893.25 |
| Paired planes 82a09f1 | 40 MHz | 126.01 | 432.70 | 737.92 | 532.79 | 837.90 |
| Paired planes and confirmed edge copy 445f085 | 80 MHz | 110.02 | 413.05 | 678.77 | 504.14 | 769.77 |

The board default applies to a fresh sdkconfig. Verify the boot log
when reusing an existing configuration. The shipping path keeps the
same panel pulses. An experimental extra white pulse failed to reduce
residuals here and is excluded.

The last three columns measure excess darkness on paper above the
illustration using paper.py, in percentage points of marker contrast.
Group by ink on only the older page, only the recent page, or both.
Baseline medians were 0.52, 0.51, 0.73. Optimized medians were slightly
higher at 0.64, 0.58, 0.78. All four markers were detected but their
spacing fell below the optical acceptance threshold. The runs were
sequential with automatic exposure. These are exploratory observations.
They cannot establish optical equivalence or freedom from ghosting.
