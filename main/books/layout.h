#pragma once
#include "epub.h"
#include <array>

namespace books {
// Indices are the face IDs stored in the reading settings.
inline constexpr std::array<const char*,4> readingFaces{"","Grotesk","Literata","Atkinson"};
inline size_t faceIndex(const std::string& name) {
    for (size_t i=1;i<readingFaces.size();++i)
        if (name==readingFaces[i]) return i;
    return 0;
}

// Stored size indices are shared. The bitmap strikes match each panel's density.
#if FREEINK_DEVICE_EEGO_A4
inline constexpr int sizes[] = {24, 28, 34, 21, 39};
#else
inline constexpr int sizes[] = {30, 35, 42, 26, 49};
#endif

struct Format {
    int size = 1, leading = 1, margin = 1;
    bool justified = true;
    std::string font{};
    int paragraph = 1, indent = 1;
    bool heavier = false, hyphens = true, smooth = false;
    int verticalMargin = 0;
#if FREEINK_DEVICE_EEGO_A4
    bool darkText = false;
    bool darkEdges() const { return darkText; }
    bool thicken() const { return heavier; }
#else
    // With anti-aliasing, darken the coverage curve without growing the strokes.
    bool darkEdges() const { return heavier; }
    bool thicken() const { return heavier && !smooth; }
#endif
    int sideInset() const {
#if FREEINK_DEVICE_EEGO_A4
        constexpr int margins[] = {14, 28, 42};
#else
        constexpr int margins[] = {26, 42, 64};
#endif
        return margins[margin];
    }
    int pixels() const {
        return sizes[size];
    }
    bool operator==(const Format&) const = default;
};
struct Hit {
    int left, top, right, bottom;
    std::string target;
};
struct Sheet {
#if FREEINK_DEVICE_EEGO_A4
    static constexpr int width = 552, height = 768;
#else
    static constexpr int width = 684, height = 1216;
#endif
    static constexpr int stride = (width+7)/8;
    std::vector<unsigned char> ink = std::vector<unsigned char>(stride*height);
    std::vector<uint8_t> gray;
    std::vector<Hit> links;
    std::vector<Hit> pictures;
};
struct Glyph {
    int advance = 0, left = 0, top = 0, width = 0, height = 0;
    std::vector<uint8_t> mask;
    std::vector<uint8_t> gray;
    void paint(Sheet& page, int x, int baseline) const;
};

struct Cover {
    static constexpr int height=Sheet::width==552 ? 192 : 290;
    static constexpr int column=Sheet::width/3, maxWidth=column-22;
    int width, rows;
    std::vector<uint8_t> ink;
    static constexpr int soloHeight=Sheet::width==552 ? 312 : 600;
    static std::shared_ptr<const Cover> read(Publication& book,const Jacket& source,
                                             bool solo=false,bool (*stop)()=nullptr);
};

struct Line {
    size_t block, first, end;
    int x, y, extra, spaces;
    bool hyphen = false;
};
struct Page {
    Location start;
    std::vector<Line> lines;
};
class Fonts;
using Lettering = std::vector<Glyph>;
std::shared_ptr<const Lettering> shelfTitle(const std::string& title, std::shared_ptr<Fonts>& faces);

class Layout {
public:
    // Transient viewport geometry stays independent of saved type preferences.
    bool fullPage = false;
    static constexpr int contentTop(bool full, int verticalMargin = 0) {
        if (!full) return 66;
#if FREEINK_DEVICE_EEGO_A4
        constexpr int insets[] = {12,28,48};
#else
        constexpr int insets[] = {12,36,60};
#endif
        return insets[verticalMargin];
    }
    std::vector<Page> pages;
    void compose(const Chapter& chapter, Format format, size_t section = 0,
                 Publication* book = nullptr, const std::string& root = {}, int firstInset = 0,
                 const Location* through = nullptr);
    Layout nextSection() const;
    bool fontReady() const;
    std::shared_ptr<Sheet> specimen(Publication& book) const;
    std::shared_ptr<Sheet> illustration(Publication& book, const std::string& path,int inset=16) const;
    size_t pageAt(Location at) const;
    std::shared_ptr<Sheet> render(Publication& book, const Chapter& chapter, size_t page,
                                  bool (*stop)() = nullptr) const;
private:
    Format style;
    std::shared_ptr<Fonts> fonts;
};
}
