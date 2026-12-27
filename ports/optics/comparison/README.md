# A4 reader comparison

Use a dedicated A4 and a recoverable one-boot slot. Keep the regular
CrossPoint image in app0 and verify the full flash before and after each
install. The probes require a paired selector and retire their app1 boot
before accepting any test commands. They must never replace the main image.
The host installer owns the serial connection through the entire trial.

## Prepared pages

Use the normal Distraction host tests to render the source pages in
`build-host/targets`. Run `fixtures.py` with the optical environment. Each
firmware embeds the same pixels in its native format. The CrossPoint harness
copies the prepared black layer and both gray planes from PSRAM. Distraction
draws its portrait sheet, including mask rotation, and calls the production
prediction and display paths. The illustrated page is an engraving with
black and white pixels. Grayscale applies to text edges.

Build the predictive one-boot Distraction app with
`-DEEGO_A4_COMPARISON=ON -DEEGO_A4_NATIVE=OFF`. In a dedicated worktree for
CrossPoint's A4 build, run `instrument.py /path/to/worktree` before building
the matching release profile. This inserts only a local diagnostic entry
point. Use a clean checkout for a regular reader. Both tests set brightness
to 58 percent. Do not touch the panel during measurement.

Call `paired.measure(port, folder)` from the installer after starting the
trial. Include this directory and its parent on the module path. A folder
named dist, stock or port identifies the expected test image. An optional
numeric suffix identifies separate boots. A file named settled-only inside
the folder requests only the measurement against local settled contrast.
Only registered pages and summaries are written. The camera captures the
four markers at 30 frames per second.

For each turn, track isolated old and new lettering against adjacent paper.
Use the first of two consecutive samples with at least 85% new contrast and
at most 10% old contrast. The main settled result divides by the simultaneous
corner mark contrast to reduce camera gain changes. The independent cleared
reference pass records excluded readings, including shifts above 30% at
the start. A missed crossing is not a zero. Keep the two methods separate.
The first rapid sample starts rested and is excluded from the rapid summary.

## Native book exercise

Run `book.py` to generate one deterministic text EPUB in a single section.
Use `-DEEGO_A4_NATIVE=ON` with the comparison build for Distraction.
Run `native.py /path/to/worktree` after instrumenting the CrossPoint probe.
Each reader creates its own temporary directory on the card, refuses an
existing directory and removes the test files at the end. Check the final
two flags in the BOOK log for completion and removal. Each trial requests
twelve consecutive turns after 1.6 seconds of idle time. A4 timings measure
software dispatch through the foreground display return. Deferred work is
outside that interval. Hardware input scanning is outside both probes.
