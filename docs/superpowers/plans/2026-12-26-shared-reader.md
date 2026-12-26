# Shared reader implementation plan

> For agentic workers, use superpowers:subagent-driven-development to implement this plan task by task.

**Goal** — Make it possible to work through a newspaper, a book or live projects with the same gestures and meaningful context on both readers.
**Architecture** — Share controllers, layout and hit regions in C++ headers under main. Device code provides rendering and effects. Keep distinct Wi-Fi, voice, storage, display and power paths.
**Tech stack** — C++20, plus_font, SDL2, the existing native host tests.
**Spec** — [Shared reading interface](../specs/2026-12-26-shared-reader-design.md)

## Global constraints

Stay local. No physical device access. Use read-only service requests and synthetic test data. Extend existing reading preferences for margins and remember the Plus immersive switch. Keep service APIs unchanged. Preserve X4 behavior.

## Review focus

- Every tappable row fits within the display and retains its preview.
- A long title cannot collide with its value or neighboring action.
- A large bibliography cannot obstruct forward reading.
- An older conversation or failure cannot trap the user on the wrong page.
- Features unavailable on this device cannot leave empty buttons or misleading progress.

## Tasks

- [x] Home and shared text. Test long labels and hit boundaries with both panel sizes. Introduce shared controller and measured label function in main, call from ports/main/home.cc, ports/main/folio.cc, main/screen.cc and ports/main/desk.cc. Keep the same three app destinations and device-appropriate effects.
- [x] Evener. Cover paging through four and six rows, project disambiguation and the latest exchange. Share session browsing via main/reader.cc and a common list controller for both surfaces. Check the page footer on errors.
- [x] Edition. Exercise a section of long stories, inline citations and return anchors. Share summary rows, menu and source navigation between main/screen.cc and ports/main/newspaper.cc. Expose all destinations on one page. No source appendix in the paging path.
- [x] Books and typography. Use the whole page for immersive reading. Cover adjustable side and vertical margins, opening the controls over a link and changing layout on the current passage. Test normal and immersive navigation, preview, menus and separate preferences. Share reading controls in the Plus and A4 frontends. Keep return and bookmark actions.
- [x] Run make test, BOARD=a4 sh ports/tests/run.sh, make a4-simulator-check, live check, and inspect resulting screens at both sizes. Reopen a separate verified read-only simulator for Jesse. Commit each tested change by path.
