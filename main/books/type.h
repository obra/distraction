#pragma once
#include "layout.h"
#include <ft2build.h>
#include FT_FREETYPE_H

namespace books {
struct Glyph {
    int advance = 0, left = 0, top = 0, width = 0, height = 0;
    std::vector<uint8_t> mask;
    void paint(Sheet& page, int x, int baseline) const;
};

// Owned by the book worker. The display thread sees only complete sheets.
class Fonts {
public:
    Fonts(const Chapter& chapter, const std::string& choice, Publication* book, const std::string& root);
    ~Fonts();
    Fonts(const Fonts&) = delete;
    bool ready = false;
    const Glyph* lookup(const Block& block, size_t offset, size_t length, int pixels);
private:
    FT_Library engine = nullptr;
    struct Face {
        std::string data;
        FT_Face face = nullptr;
        unsigned style = 0;
        size_t family = 0;
    };
    std::vector<Face> faces;
    FT_Face japanese = nullptr;
    bool publisher;
    std::map<uint64_t,Glyph> cache;
};
}
