#pragma once
#include "layout.h"
#ifdef EVENER_PACKED_ASSETS
#include "packed.h"
#endif
#include <ft2build.h>
#include FT_FREETYPE_H

namespace books {
void paintMask(uint8_t* plane, const uint8_t* mask, int left, int top, int width, int height);

struct Glyph {
    int advance = 0, left = 0, top = 0, width = 0, height = 0;
    std::vector<uint8_t> mask;
#if FREEINK_DEVICE_EEGO_A4
    std::vector<uint8_t> gray;
#endif
    void paint(Sheet& page, int x, int baseline) const;
};

// Owned by the book worker. The display thread sees only complete sheets.
class Fonts {
public:
    Fonts(const Chapter& chapter, const std::string& choice, Publication* book, const std::string& root);
    ~Fonts();
    Fonts(const Fonts&) = delete;
    bool ready = false, smooth = false;
    bool reusable() const {
#ifdef EVENER_PACKED_ASSETS
        // Release the large Japanese supplement at chapter boundaries
        // and retry failed card reads when the next chapter opens.
        if (triedJapanese) return false;
#endif
        return ready;
    }
    const Glyph* lookup(const Block& block, size_t offset, size_t length, int pixels);
    size_t cached() const { return cache.size(); }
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
#ifdef EVENER_PACKED_ASSETS
    evener::assets::Buffer selectedData, japaneseData;
    bool triedJapanese = false;
#endif
    bool publisher;
    std::map<uint64_t,Glyph> cache;
    // A full cache renders rarer glyphs here instead of evicting the ones
    // that every page repeats.
    Glyph overflow;
};
}
