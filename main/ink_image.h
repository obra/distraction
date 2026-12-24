#pragma once
#include <cstdint>
#include <vector>

namespace evener {
// Each row starts on a byte boundary. The high bit is the leftmost pixel,
// one is black, and unused bits at the end of a row are zero.
struct InkImage {
    uint16_t width = 0, height = 0;
    std::vector<uint8_t> bits;
};
}
