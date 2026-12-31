#include "recovery.h"
#include <initializer_list>
#include <cassert>

int main() {
  for (unsigned level = 0; level < 16; ++level) {
    for (unsigned prior = 0; prior < 4; ++prior) {
      for (bool paper : {false, true}) {
        const auto result = recovery::plan(paper, level & 1, (level >> 1) & 1,
                                          (level >> 2) & 1, level >> 3,
                                          prior >> 1, prior & 1);
        const unsigned code = 2 * result.high + result.low;
        if (!paper || prior == 3 || level == 0) assert(code == prior);
        if (paper && prior == 0 && level) assert(code == (level >= 4 ? 1 : 2));
      }
    }
  }
  const auto mixed = recovery::plan(0x0f, 0x11, 0x22, 0x44, 0x88, 0x80, 0x40);
  assert(mixed.high == 0x83 && mixed.low == 0x4c);
}
