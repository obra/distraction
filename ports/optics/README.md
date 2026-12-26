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

Use a new output directory for each run. Without a port the executable
exercises the desktop build of the command parser and synthetic photographs.
The desktop display tracks pending work in virtual time. The separate
`a4-simulator` test checks the actual transition planes and pulse records.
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

The sampler passes only that rectangle and host-clock capture timestamps
to a two-second memory buffer. Rounded corners can obscure marker borders.
Here the runner registers the printed page, then checks the exposed cells
of every marker. It rejects individual optical failures and stops on three
consecutive failures. A transport or panel error stops immediately.

Each optical trace lists milliseconds from USB dispatch, old text contrast
and new text contrast. Measure isolated body strokes against nearby paper
and normalize against separate cleared copies of both pages. The first of
two consecutive samples with at least 85% new contrast and at most 10%
absolute old contrast gives `read_ms`. A missing crossing is recorded as null.
This proxy has roughly one video frame of sampling uncertainty. Inspect the
settled page and the entire trace separately for residual ink and flicker.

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
profiles only. New profiles require a reference. No voltage registers or
arbitrary waveform bytes are exposed. Physical input, invalid commands,
failed refresh confirmation, three minutes of inactivity or 30 minutes
elapsed terminate the trial. A request beyond 400 page presentations
also stops it. A USB loss can leave the current bounded burst running
until it completes. A lost acknowledgment ends the host run without retry.
