"""Insert the isolated app1 probe in a dedicated CrossPoint test worktree."""
import sys
from pathlib import Path

here = Path(__file__).resolve().parent
trial = (here.parent.parent / 'main/device.cc').read_text()
fallback = trial[trial.index('static bool selectFallback()'):].split('#endif',1)[0]
path = Path(sys.argv[1]) / 'src/main.cpp'
text = path.read_text()
assert 'CROSSPOINT_COMPARISON' not in text
setup = 'void setup() {'
assert text.count(setup) == 1
prefix = f'''#define CROSSPOINT_COMPARISON 1
#include "{here / 'turns.h'}"
{fallback}
'''
pos = text.index('  powerManager.begin();',text.index(setup)) + len('  powerManager.begin();')
text = text[:pos]+'''
  if (selectFallback()) {
    Frontlight.begin(58, 50, true);
    display.begin();
    comparison::run();
  }
  while (true) {
    display.controllerIdle();
    delay(10);
  }''' + text[pos:]
path.write_text(text.replace(setup,prefix+setup))

# Record actual hardware preload consumption independently of CPU prerendering.
if '--direct' in sys.argv[2:]:
    driver = Path(sys.argv[1]) / 'freeink-sdk/libs/display/FreeInkDisplay/src/driver/Uc8279cA4Driver.cpp'
    src = driver.read_text()
    hit = '      driveDirectGray(bus, false);'
    assert src.count(hit) == 1 and 'a4PreloadHits' not in src
    src = src.replace('namespace freeink {','unsigned a4PreloadHits = 0;\nnamespace freeink {',1)
    driver.write_text(src.replace(hit, '''      if (_direct->prediction == A4DirectGray::Prediction::Loaded) ++a4PreloadHits;
''' + hit))
    path.write_text(path.read_text().replace('#define CROSSPOINT_COMPARISON 1', '''#define CROSSPOINT_COMPARISON 1
#define A4_PORT_PROBE 1
extern unsigned a4PreloadHits;'''))
