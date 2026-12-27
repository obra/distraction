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
