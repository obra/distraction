#pragma once
#include "books/layout.h"
#include <algorithm>
#include <cassert>

// A toolbar should hide the whole stroke that it cuts and leave the lines
// away from the edge in their original position.
inline void checkRevealedText(const std::vector<uint8_t>& page, const std::vector<uint8_t>& shown,
                              int top, int bottom, bool illustration=false) {
    constexpr int stride = books::Sheet::stride;
    auto hasInk = [&](const auto& bits, int row) {
        auto start=bits.begin()+stride*row;
        return std::any_of(start,start+stride,[](auto v){return v!=0;});
    };
    if (!illustration && hasInk(page,top-1)) {
        while (top<bottom && hasInk(page,top)) {
            assert(!hasInk(shown,top));
            ++top;
        }
    }
    if (hasInk(page,bottom)) {
        while (bottom>top && hasInk(page,bottom-1)) {
            --bottom;
            assert(!hasInk(shown,bottom));
        }
    }
    assert(bottom>top);
    assert(std::equal(shown.begin()+top*stride,shown.begin()+bottom*stride,page.begin()+top*stride));
}
