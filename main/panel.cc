#include "screen.h"
#include <array>

namespace evener {
bool Screen::rotate(const uint8_t* pixels, uint8_t* native) {
    // Compare the packed bytes used by the panel. Portrait row padding
    // and non-visible state changes don't warrant an e-ink refresh.
    // Transpose 8x8 tiles. Each byte of the lookup word holds one
    // column, so shifting in eight rows builds eight panel bytes.
    static constexpr auto columns = [] {
        std::array<uint64_t,256> lut{};
        for (unsigned byte=0; byte<256; ++byte)
            for (unsigned bit=0; bit<8; ++bit)
                if (byte & (128 >> bit)) lut[byte] |= uint64_t{1} << (8*bit);
        return lut;
    }();
    bool changed = false;
    for (int y=0; y<height; y+=8) {
        for (int x=0; x<width; x+=8) {
            const auto* src = pixels+y*stride+x/8;
            uint64_t tile = 0;
            for (int row=0; row<8; ++row)
                tile = (tile<<1) | columns[src[row*stride]];
            for (int bit=0; bit<8 && x+bit<width; ++bit) {
                auto& out = native[(width-1-x-bit)*(height/8)+y/8];
                changed |= out != uint8_t(tile);
                out = uint8_t(tile);
                tile >>= 8;
            }
        }
    }
    return changed;
}
}
