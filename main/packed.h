#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>

namespace evener::assets {
struct Release {
    void operator()(uint8_t* bytes) const { std::free(bytes); }
};
using Buffer = std::unique_ptr<uint8_t, Release>;

struct Packed {
    const uint8_t* data;
    size_t compressed, size;
    size_t glyphTableEnd = 0;
    Buffer unpack() const;
};

extern const Packed Body, Japanese, Grotesk, Literata, Atkinson, Lock, Deep;
}
