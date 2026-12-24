#include "typefaces.h"
#include <array>
#include <cassert>
#include <set>
#include <string_view>

using namespace evener;

int main() {
    constexpr std::string_view sample = "“Café” — £9.50…";
    for (int pixels : {26, 30, 35, 42, 49}) {
        const auto& roman = Serif(pixels);
        const auto& bold = Serif(pixels, true);
        const auto& italic = Serif(pixels, false, true);
        const auto& sans = Sans(pixels);
        const auto& heavy = Sans(pixels, true);
        const auto& literary = Literata(pixels);
        const auto& accessible = Atkinson(pixels);
        assert(&Serif(pixels, true, true) == &bold);
        assert(roman.spec().weight < bold.spec().weight);
        assert(sans.spec().weight < heavy.spec().weight);
        using Page = std::array<uint8_t, 64*64>;
        std::set<Page> samples;
        for (const auto* face : {&roman, &bold, &italic, &sans, &heavy, &literary, &accessible}) {
            assert(face->valid() && face->spec().pixels == pixels);
            for (int cp = 32; cp < 127; ++cp) assert(face->Contains(cp));
            Page ink{};
            plus_font::Surface1bpp surface{ink.data(), ink.size(), 512, 64, 64, true};
            auto result = plus_font::DrawText(*face, surface, sample.data(), sample.size(), 4, face->metrics().ascent);
            assert(result.status == plus_font::Status::Ok && result.missing_glyphs == 0);
            assert(result.width > 0 && result.end_x <= surface.width && result.height <= surface.height);
            assert(ink != Page{});
            samples.insert(ink);
        }
        assert(samples.size() == 7);
    }
    assert(&Serif(0) == &Book());
    assert(&Serif(30, false, true) == &SmallItalic());
    assert(&Serif(42, true) == &LargeBold());
    assert(&Sans(36, true) == &Sans(35, true));
}
