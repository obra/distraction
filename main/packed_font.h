#pragma once
#include "packed.h"
#include "plus_font.h"

namespace evener::assets {
// Font and its glyphs borrow the bitmap table for their entire lifetime.
struct Bitmap {
    explicit Bitmap(const Packed& file) : bytes(file.unpack()) {
        if (bytes) font.Open(bytes.get(), file.size);
    }
    Buffer bytes;
    plus_font::Font font;
};
}
