#include "type.h"
#include "../../tests/reading_margins.h"
#include "typefaces.h"
#include <cassert>
#include FT_MODULE_H

using namespace books;

int main() {
    // Tricky fonts can require subglyph positioning instructions even
    // when the caller requests unhinted outlines.
    FT_Library engine;
    assert(FT_Init_FreeType(&engine)==0);
    assert(FT_Get_TrueType_Engine_Type(engine)!=FT_TRUETYPE_ENGINE_TYPE_NONE);
    FT_Done_FreeType(engine);

    // The bitmap font renderer provides an independent per-pixel reference.
    // Exercise every bit alignment, clipped edges and overlapping ink.
    const auto& face = evener::Serif(28);
    const auto& edge = evener::EdgeSerif(28,false);
    Sheet expected;
    expected.gray.resize(expected.ink.size());
    auto surface = [](auto& plane) {
        return plus_font::Surface1bpp{plane.data(),plane.size(),Sheet::width,Sheet::height,Sheet::stride,true};
    };
    auto ink = surface(expected.ink), gray = surface(expected.gray);
    Chapter chapter;
    auto& block = chapter.blocks.emplace_back();
    block.text = "jWg\tA? é!";
    Layout layout;
    Format style;
    style.smooth = true;
    layout.compose(chapter,style);
    auto& lines = layout.pages.front().lines;
    lines.clear();
    for (int i=0; i<8; ++i) {
        for (int x : {-14+i, 48+i, Sheet::width-45+i}) {
            for (int y : {9+i, 90+40*i, Sheet::height-3+i}) {
                lines.push_back({0,0,block.text.size(),x,y,0,0});
                plus_font::DrawText(face,ink,block.text.data(),block.text.size(),x,y);
                plus_font::DrawText(edge,gray,block.text.data(),block.text.size(),x,y);
            }
        }
    }
    Publication book;
    checkMargins(book);
    auto page = layout.render(book,chapter,0);
    assert(page->ink == expected.ink);
    assert(page->gray == expected.gray);

#ifdef EEGO_A4_CARD_FONTS
    // A missing card must not turn an unsupported passage into a blank line.
    block.text = "東京";
    layout.compose(chapter,style);
    auto missing = layout.render(book,chapter,0);
    block.text = "??";
    layout.compose(chapter,style);
    assert(missing->ink == layout.render(book,chapter,0)->ink);
#endif

    // Successive stories and chapters share a layout. They must draw
    // exactly as a separate reader would, including on a change of face.
    for (auto name : {"Grotesk","Atkinson","Literata","Grotesk"}) {
        style.font = name;
        for (bool smooth : {false,true,false}) {
            style.smooth = smooth;
            for (auto text : {"At the ferry landing", "Next stop, the islands"}) {
                block.text = text;
                layout.compose(chapter,style);
                Layout cold;
                cold.compose(chapter,style);
                assert(layout.fontReady() && cold.fontReady());
                auto reused = layout.render(book,chapter,0);
                auto fresh = cold.render(book,chapter,0);
                assert(reused->ink==fresh->ink && reused->gray==fresh->gray);
            }
        }
    }

    // Changing antialiasing on a reused face must invalidate its gray
    // masks without changing line breaks, base glyphs or monochrome pages.
    for (auto name : readingFaces) for (bool smooth : {false,true}) {
        style.font=name;
        style.smooth=smooth;
        block.text="The last train left the station. A gray shadow crossed the track.";
        auto render=[&](bool dark) {
            style.darkText=dark;
            layout.compose(chapter,style);
            return layout.render(book,chapter,0);
        };
        auto normal=render(false);
        auto dark=render(true);
        assert(normal->ink==dark->ink);
        assert((normal->gray!=dark->gray)==smooth);
        for (size_t i=0;i<normal->gray.size();++i) {
            assert(!(dark->gray[i] & ~normal->gray[i]));
            assert(!((normal->gray[i]^dark->gray[i]) & ~normal->ink[i]));
        }
        assert(render(false)->gray==normal->gray);
    }

    // A mask can end at the last byte of either plane. Check every row
    // alignment against single-pixel placement, including overlapping ink.
    constexpr int rows = 9;
    for (int width=1; width<=40; ++width) {
        std::vector<uint8_t> mask((width*rows+7)/8);
        for (size_t i=0; i<mask.size(); ++i) mask[i] = 93*i+57;
        for (int pad=0; pad<8; ++pad) {
            int left = Sheet::width-width-pad, top = Sheet::height-rows;
            std::vector<uint8_t> pixels(Sheet::stride*Sheet::height,0x24);
            auto reference = pixels;
            for (int bit=0; bit<width*rows; ++bit) {
                if (!(mask[bit/8] & (128>>(bit%8)))) continue;
                int x = left+bit%width, y = top+bit/width;
                reference[y*Sheet::stride+x/8] |= 128>>(x%8);
            }
            paintMask(pixels.data(),mask.data(),left,top,width,rows);
            assert(pixels == reference);
        }
    }

    // FreeType masks have no row padding, and gray can cover different pixels.
    Glyph glyph;
    glyph.left = -2;
    glyph.top = 1;
    glyph.width = 11;
    glyph.height = 2;
    glyph.mask = {0xff,0xe0,0x00};
    glyph.gray = {0x00,0x1f,0xfc};
    Sheet sheet;
    sheet.gray.resize(sheet.ink.size());
    glyph.paint(sheet,0,1);
    glyph.paint(sheet,Sheet::width-1,Sheet::height-1);
    assert(sheet.ink[0]==0xff && sheet.ink[1]==0x80 && !sheet.ink[Sheet::stride]);
    assert(sheet.gray[Sheet::stride]==0xff && sheet.gray[Sheet::stride+1]==0x80 && !sheet.gray[0]);
    assert(sheet.ink[sheet.ink.size()-Sheet::stride-1]==7 && sheet.gray.back()==7);
}
