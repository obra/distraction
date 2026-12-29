#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace plus_hal {
bool QueueDirectGray(const uint8_t* ink, const uint8_t* edges, bool night, bool full, uint32_t revision);
}

namespace evener {
// The Plus takes even x in the low nibble. Converting eight native pixels at
// once avoids resampling the screen when it is already at panel resolution.
inline void expandPanel(const uint8_t* native, uint8_t* panel, size_t count,
                        const uint8_t* edges=nullptr, bool night=false) {
    static constexpr auto table = [] {
        std::array<std::array<uint8_t,4>,256> gray{};
        for (unsigned byte=0; byte<256; ++byte)
            for (unsigned bit=0; bit<8; ++bit)
                if (!(byte & (128 >> bit))) gray[byte][bit/2] |= bit%2 ? 0xf0 : 0x0f;
        return gray;
    }();
    // The mask overrides both sides of the monochrome glyph boundary.
    // Use complementary middle levels when the page is inverted.
    const uint8_t gray = night ? 0x77 : 0x88;
    for (size_t i=0; i<count; ++i) {
        const auto& ink = table[native[i]];
        auto* pair = panel+4*i;
        if (!edges || !edges[i]) {
            std::memcpy(pair,ink.data(),4);
            continue;
        }
        const auto& keep = table[edges[i]];
        for (int j=0; j<4; ++j)
            pair[j] = (ink[j]&keep[j]) | (gray&~keep[j]);
    }
}
}
