#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace evener {
// The Plus takes even x in the low nibble. Converting eight native pixels at
// once avoids resampling the screen when it is already at panel resolution.
inline void expandPanel(const uint8_t* native, uint8_t* panel, size_t count) {
    static constexpr auto table = [] {
        std::array<std::array<uint8_t,4>,256> gray{};
        for (unsigned byte=0; byte<256; ++byte)
            for (unsigned bit=0; bit<8; ++bit)
                if (!(byte & (128 >> bit))) gray[byte][bit/2] |= bit%2 ? 0xf0 : 0x0f;
        return gray;
    }();
    for (size_t i=0; i<count; ++i)
        std::memcpy(panel+4*i, table[native[i]].data(), 4);
}
}
