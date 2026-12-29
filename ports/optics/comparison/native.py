"""Add a temporary private single-book timing exercise to an instrumented CrossPoint checkout."""
import sys
from pathlib import Path

root=Path(sys.argv[1])
here=Path(__file__).resolve().parent
activity=root/'src/activities/reader/EpubReaderActivity.cpp'
header=activity.with_suffix('.h')
main=root/'src/main.cpp'
init=main.read_text()
assert '    comparison::run();' in init and 'benchmarkEpub' not in header.read_text()
header.write_text(header.read_text().replace('  explicit EpubReaderActivity(','''  bool benchmarkEpub(const char* directory);
  explicit EpubReaderActivity('''))
activity.write_text(activity.read_text()+'''
bool EpubReaderActivity::benchmarkEpub(const char* directory) {
  RenderLock lock;
  SETTINGS.textAntiAliasing = 1;
  applyInitialOrientation();
  epub = makeUniqueNoThrow<Epub>(bookPath, directory);
  if (!epub || !epub->load(true, SETTINGS.embeddedStyle == 0)) return false;
  epub->setupCacheDir();
  pagesUntilFullRefresh = 1;
  renderBook();
  if (!section) return false;
  const unsigned initial = section->pageCount;
  while (section->isBuilding()) {
    display.controllerIdle();
    if (!section->buildSomeMore(BUILD_PAGES_PER_CHUNK)) return false;
  }
  logSerial.printf("BOOK layout %u %u\\n", initial, unsigned(section->pageCount));
  if (section->pageCount < 14 || section->currentPage != 0) return false;
  renderBook();
  pagesUntilFullRefresh = 50;
  for (unsigned i = 1; i <= 12; ++i) {
    const auto since = millis();
    while (millis() - since < 1600) {
      display.controllerIdle();
      delay(5);
    }
    auto start = esp_timer_get_time();
    if (!pageTurnLocked(true)) return false;
    const bool predicted = pagePrerender.valid && pagePrerender.page == section->currentPage;
    renderBook();
    const auto elapsed = esp_timer_get_time() - start;
    if (!section || section->currentPage != static_cast<int>(i)) return false;
    logSerial.printf("BOOK turn %u %lld %d %u\\n", i, elapsed, int(predicted),
                     unsigned(uxTaskGetStackHighWaterMark(nullptr)));
  }
  return true;
}
''')
init=init.replace('#define CROSSPOINT_COMPARISON 1', '''#include "activities/reader/EpubReaderActivity.h"
#include "''' + str(here.parents[2]/'build-host/comparison/book.h')+'''"
#define CROSSPOINT_COMPARISON 1''')
main.write_text(init.replace('''    display.begin();
    comparison::run();''','''    constexpr const char* folder = "/.a4-turns-cp-0526";
    constexpr const char* path = "/.a4-turns-cp-0526/clock.epub";
    logSerial.printf("BOOK begin crosspoint\\n");
    if (Storage.begin() && !Storage.exists(folder) && Storage.mkdir(folder)) {
      HalFile f;
      bool saved = Storage.openFileForWrite("BENCH", path, f) && f.write(timetable, sizeof(timetable)) == sizeof(timetable);
      f.close();
      bool ok = false;
      if (saved) {
        I18N.setLanguage(static_cast<Language>(SETTINGS.language));
        UITheme::getInstance().reload();
        ButtonNavigator::setMappedInputManager(mappedInputManager);
        setupDisplayAndFonts();
        auto reader = makeUniqueNoThrow<EpubReaderActivity>(renderer, mappedInputManager, path, false);
        if (reader) ok = reader->benchmarkEpub(folder);
      }
      const bool removed = Storage.removeDir(folder) && !Storage.exists(folder);
      logSerial.printf("BOOK end %d %d\\n", int(ok), int(removed));
    } else logSerial.printf("BOOK unavailable\\n");'''))

if 'A4_PORT_PROBE' in init:
    src = activity.read_text()
    src = src.replace('    auto start = esp_timer_get_time();\n    if (!pageTurnLocked',
                      '''    extern unsigned a4PreloadHits;
    const auto beforeHits = a4PreloadHits;
    auto start = esp_timer_get_time();
    if (!pageTurnLocked''')
    activity.write_text(src.replace('i, elapsed, int(predicted),',
                                    'i, elapsed, int(predicted && a4PreloadHits==beforeHits+1),'))
