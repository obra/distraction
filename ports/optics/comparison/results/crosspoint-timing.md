# CrossPoint page turns on the EEGO A4

The [earlier A4 comparison](README.md) timed a foreground page turn.
[CrossPoint #4992](https://github.com/crosspoint-reader/crosspoint-reader/pull/4992)
also needs the serial render time and the interval between completed
renders. The distinction matters when the display finishes work after
returning to the reader.

## Continuous text turns

Milliseconds on the same 23 forward turns per build. The first three
columns are medians. The last column shows sustained throughput as average
elapsed time per turn. All 69 pages were in RAM with prerendered planes,
without a panel power-on or scheduled clean.

| Build | ERS render | Foreground | Cycle | Mean cycle |
|---|---:|---:|---:|---:|
| Dec 20 reconstruction | 654 | 690 | 692 | 696 |
| Develop | 655 | 691 | 692 | 695 |
| Port with local reader fixes | 701 | 736 | 1,035 | 819 |

Develop and the historical control had the same median cycle. The port
took 18% longer on average under this input schedule. Its median falls
in the slower of two groups because there was one more miss than hit.

| Controller preload | Turns | Median render | Median foreground | Median cycle |
|---|---:|---:|---:|---:|
| Hit | 11 | 429 | 466 | 577 |
| Miss | 12 | 701 | 738 | 1,037 |

The test calls `controllerIdle()` once between consecutive turns.
On a hit the driver uses that call to finish the current page and returns.
The queued page needs another call to reach the controller. The next turn
misses, and its idle call can load the following page. The result alternates
even though both paths reuse prerendered planes. This measures one specific
dispatch schedule. The interactive loop can call the controller more often
or prioritize queued input.

## Text turns after 1.6 seconds

Medians in milliseconds across 24 forward turns per build. All 72 turns
reused prerendered pages. All 24 port turns hit the controller preload.

| Build | ERS render | Foreground | Per-turn gap | Load | Save | First idle call |
|---|---:|---:|---:|---:|---:|---:|
| Dec 20 reconstruction | 705 | 741.5 | 36.3 | 11.0 | 22.8 | 0.02 |
| Develop | 707 | 743.3 | 36.3 | 11.1 | 22.7 | 0.02 |
| Port with local reader fixes | 487.5 | 524.9 | 36.1 | 11.1 | 22.7 | 298.1 |

Develop's 743 ms foreground median reproduces the earlier 744 ms result.
The 52 ms difference between 655 ms warm and 707 ms paused render times
is close to the 50 ms median panel power-on wait. The wider timer adds
roughly another 36 ms. Timers and panel state explain most of the apparent
gap on this setup. Other cards, books and firmware may give different
results.

## Illustrated pages

On the first eight forward turns after 1.6-second pauses, median foreground
time was 3,700 ms on the historical control, 3,709 ms on develop and
1,051 ms on the port. Both controls decoded all eight on demand. The port
reused all eight prepared pages without controller preload hits. This
includes the complete image. A placeholder can expose some text sooner.

## Revisions

The [upstream measurement report](https://github.com/crosspoint-reader/crosspoint-reader/pull/4992#issuecomment-8238416620)
covers two cadences on three builds. The CSV also includes a separate
paused driver check. All used diagnostic instrumentation.

| CSV build | CrossPoint | FreeInk |
|---|---|---|
| dec20 | `ff7c7565` with the merged [#4518](https://github.com/crosspoint-reader/crosspoint-reader/pull/4518) patch, a reconstruction of the reported setup | `564922d1` |
| develop | `82bb8a3c` | `4aee76c9` |
| port | `32d10b5e` with local fixes for reader input priority, bookmark handling and EPUB image extraction | `aa694c83` |
| driver | Same reader as port | `aa694c83` plus the separate interrupted-erase change |

The separate driver run kept the 1.6-second pauses. Its median foreground
times were 524.8 ms on the 24 forward text turns and 1,053.7 ms on the
eight forward illustrated turns. Those pauses allow the pending erase
to finish, so this comparison cannot tell us whether the change removes
ghosting when another page interrupts the erase.

## How to read the measurements

Each build booted on one EEGO A4 with the same microSD card, font, status
bar and antialiasing enabled. Each created temporary copies of the same
two EPUBs, finished indexing and removed its files on completion. The
chapters laid out to 36 text pages and 23 illustrated pages. These tests
invoke the reader directly. They exclude button detection and cannot
establish when text becomes readable or when ghosting disappears.

Each run includes 28 text turns and 12 illustrated turns. Text turns
1–24 go forward, 25–26 go back, and 27–28 go forward again. Turn 28
requests a full refresh. Illustrated turns 1–8 go forward and 9–12 go back.
The paused runs allow 1.6 seconds from foreground return, servicing the
display while waiting. The continuous runs keep the initial pause and
remove the subsequent waits. Both call the controller idle handler after
each turn. For the continuous comparison, use text turns 2–24 to exclude
the initial power-on and the direction changes.

[Per-turn data](crosspoint-timing.csv) includes the first turn, misses,
reversals, image decodes and scheduled refreshes. Times are in the units
named in the column headers. Blank cells indicate no measurement.

* `render_ms` matches the existing ERS tiled asynchronous page-render log.
  `outer_us` starts just before `pageTurnLocked` and ends when `renderBook`
  returns. It includes `load_us` and `save_us`. Calculate the gap on each
  turn before taking the median.
* `cycle_ms` is the difference between consecutive render end timestamps
  within a book, recorded on the device for continuous runs. It includes
  the previous turn's progress save, any finishing work between turns,
  benchmark logging and the next page load. `idle_us` times only the first
  controller idle call after return. `finish` counts finishing passes.
* `ram` and `planes` record page reuse and prerendered planes. `preload`
  records a controller hit (1), miss (0), or unavailable feature (−1).
  `cleanup` counts scheduled cleans. `image` and `decode` distinguish pages
  with images from those requiring cold decoding.
* `power_ons` counts reported panel power-on waits since the preceding
  render, and `power_on_ms` sums their durations. A page with a placeholder
  and an illustration may wake the panel twice.
