#pragma once
#include <cstdint>

namespace recovery {
struct Plan {
  uint32_t high;
  uint32_t low;
};

// The split-gray pass supplies one frame for 10, two for 01 and three
// for 11. White pixels already marked 11 are interrupted erases.
inline Plan plan(uint32_t paper, uint32_t a, uint32_t b, uint32_t c, uint32_t d,
                 uint32_t high, uint32_t low) {
  const uint32_t heavy = paper & (c | d);
  const uint32_t recent = paper & (b | a) & ~heavy;
  return {high | recent, low | heavy};
}
}
