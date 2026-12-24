#pragma once
#include "epub.h"

namespace books {
struct Format {
    int size = 1, leading = 1, margin = 1;
    bool justified = true;
    std::string font{};
    int paragraph = 1, indent = 1;
    bool heavier = false, hyphens = true;
    int pixels() const {
        constexpr int sizes[] = {30, 35, 42, 26, 49};
        return sizes[size];
    }
    bool operator==(const Format&) const = default;
};
struct Hit {
    int left, top, right, bottom;
    std::string target;
};
struct Sheet {
    static constexpr int width = 684, height = 1216, stride = (width+7)/8;
    std::vector<unsigned char> ink = std::vector<unsigned char>(stride*height);
    std::vector<Hit> links;
    std::vector<Hit> pictures;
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
class Layout {
public:
    std::vector<Page> pages;
    void compose(const Chapter& chapter, Format format, size_t section = 0,
                 Publication* book = nullptr, const std::string& root = {});
    bool fontReady() const;
    std::shared_ptr<Sheet> specimen(Publication& book) const;
    std::shared_ptr<Sheet> illustration(Publication& book, const std::string& path) const;
    size_t pageAt(Location at) const;
    std::shared_ptr<Sheet> render(Publication& book, const Chapter& chapter, size_t page) const;
private:
    Format style;
    std::shared_ptr<Fonts> fonts;
};
}
