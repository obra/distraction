#include "A4DirectGray.h"
#include "recovery.h"
#include "sheets.h"
#include <cassert>
#include <cstdio>

using freeink::A4DirectGray;
using comparison::sheets;
using comparison::bytes;

int main() {
  A4DirectGray driver;
  uint8_t base[bytes];
  for (bool mixed : {false,true}) {
    unsigned exposure[16] = {};
    driver.start();
    for (unsigned i = 0; i < 4; ++i) {
      unsigned page = 1 + (i + (mixed ? 0 : 2)) % 4;
      for (unsigned j = 0; j < bytes; ++j) base[j] = ~sheets[2 * page][j];
      driver.record({base,sheets[2 * page + 1]});
    }
    unsigned image = mixed ? 5 : 0;
    for (unsigned i = 0; i < bytes/4; ++i) {
      uint32_t paper = ~driver.word(sheets[2*image]+4*i);
      auto& l = driver.level;
      auto bits = recovery::plan(paper,l[0][i],l[1][i],l[2][i],l[3][i],0,0);
      assert(((bits.high | bits.low) & ~paper) == 0);
      for (unsigned j = 0; j < 32; ++j) {
        if (!(paper & (1u << j))) continue;
        unsigned value = 0;
        for (unsigned k = 0; k < 4; ++k) value |= ((l[k][i] >> j) & 1u) << k;
        ++exposure[value];
        assert(((bits.high >> j) & 1u) == (value > 0 && value < 4));
        assert(((bits.low >> j) & 1u) == (value >= 4));
      }
    }
    assert(exposure[0] && exposure[1] && exposure[4]);
    for (auto count : exposure) std::printf("%u ",count);
    std::puts("");
  }
}
