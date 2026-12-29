#include "screen.h"
#include "panel_pixels.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <new>

namespace {
using evener::Screen;
constexpr int width = Screen::width, height = Screen::height;
constexpr int pitch = height/8;

// Only the middle of a reading page is immutable. The return button,
// bookmark, progress bar and footer all belong to the live frame.
constexpr int top = 80, bottom = 1152, body = (bottom-top)/8;
static_assert(top%8 == 0 && bottom%8 == 0 && height%8 == 0);

bool rotateRows(const uint8_t* pixels, uint8_t* native, int rows, int outputStride = pitch) {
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
    for (int y=0; y<rows; y+=8) {
        for (int x=0; x<width; x+=8) {
            const auto* src = pixels+y*Screen::stride+x/8;
            uint64_t tile = 0;
            for (int row=0; row<8; ++row)
                tile = (tile<<1) | columns[src[row*Screen::stride]];
            for (int bit=0; bit<8 && x+bit<width; ++bit) {
                auto& out = native[(width-1-x-bit)*outputStride+y/8];
                changed |= out != uint8_t(tile);
                out = uint8_t(tile);
                tile >>= 8;
            }
        }
    }
    return changed;
}
}

namespace books {
struct PanelPage {
    std::shared_ptr<const Sheet> source;
    std::array<uint8_t,width*body> ink{};

    bool matches(const uint8_t* pixels, bool night) const {
        constexpr int stride = Sheet::stride;
        const auto* page = source->ink.data();
        if (!night) return !std::memcmp(pixels+top*stride,page+top*stride,(bottom-top)*stride);

        // Night mode preserves contrast inside picture bounds. Only reuse
        // the inverted body when every visible pixel is the complement.
        if (!source->pictures.empty()) return false;
        for (int y=top; y<bottom; ++y) {
            int i = y*stride;
            uint8_t inverted = 0xff;
            for (int x=0; x<stride-1; ++x, ++i)
                inverted &= pixels[i]^page[i];
            if (inverted != 0xff || ((pixels[i]^page[i]) & 0xf0) != 0xf0) return false;
        }
        return true;
    }
};

std::shared_ptr<const PanelPage> preparePanel(const std::shared_ptr<const Sheet>& sheet) {
    auto panel = std::shared_ptr<PanelPage>(new(std::nothrow) PanelPage);
    if (!panel) return {};
    panel->source = sheet;
    rotateRows(sheet->ink.data()+top*Sheet::stride,panel->ink.data(),bottom-top,body);
    return panel;
}
}

namespace evener {
bool Screen::grayPanel(const uint8_t* native, uint8_t* packed) const {
    if (!packed || edgeMask.empty() || std::none_of(edgeMask.begin(),edgeMask.end(),[](uint8_t b){ return b; }))
        return false;
    expandPanel(native,packed,nativeBytes);
    // The book cache holds the rotated binary body. Only the sparse edge
    // pixels still need to move from portrait to native panel coordinates.
    for (int y=0; y<height; ++y) {
        for (int x=0; x<width; x+=8) {
            uint8_t bits = edgeMask[y*stride+x/8];
            while (bits) {
                int bit = std::countl_zero(bits);
                if (x+bit>=width) break;
                auto& byte = packed[((width-1-x-bit)*height+y)/2];
                byte = y%2 ? (byte&0x0f)|0x80 : (byte&0xf0)|0x08;
                bits &= ~(128>>bit);
            }
        }
    }
    return true;
}

bool Screen::rotate(const uint8_t* pixels, uint8_t* native) {
    return rotateRows(pixels,native,height);
}

Screen::Rotation Screen::rotateFrame(const uint8_t* pixels, uint8_t* native, const Snapshot& state) const {
    const auto& view = state.books;
    if (!booksVisible() || !view || view->mode != books::Mode::Reading ||
        !view->panel || view->panel->source != view->sheet ||
        !view->panel->matches(pixels,display.night))
        return {rotate(pixels,native), false};

    bool changed = rotateRows(pixels,native,top);
    changed |= rotateRows(pixels+bottom*stride,native+bottom/8,height-bottom);
    for (int row=0; row<width; ++row) {
        auto* out = native+row*pitch+top/8;
        const auto* src = view->panel->ink.data()+row*body;
        if (display.night) {
            for (int i=0; i<body; ++i) {
                auto value = uint8_t(~src[i]);
                changed |= out[i] != value;
                out[i] = value;
            }
        } else {
            if (!changed && !std::memcmp(out,src,body)) continue;
            std::memcpy(out,src,body);
            changed = true;
        }
    }
    return {changed, true};
}
}
