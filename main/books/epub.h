#pragma once
#include <cstdint>
#if FREEINK_DEVICE_EEGO_A4
#include "pictures.h"
#endif
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace books {
enum Mark { Strong = 1, Emphasis = 2, Code = 4, Reference = 8 };
enum class Style { Body, Heading, Subheading, Quote, Verse, List, Caption };
enum class Align { Default, Left, Right, Center };
struct Location {
    size_t section = 0, block = 0, byte = 0;
    auto operator<=>(const Location&) const = default;
};
struct Block {
    std::string text, marks, media;
    std::vector<int8_t> baseline;
    Style style = Style::Body;
    Align align = Align::Default;
    bool newPage = false;
};
struct Link {
    size_t block, first, end;
    std::string target;
};
struct Typeface {
    std::string family, path;
    unsigned style;
};
struct Chapter {
    std::vector<Typeface> fonts;
    std::vector<Block> blocks;
    std::map<std::string, Location> anchors;
    std::vector<Link> links;
    std::string error;
};
struct Section {
    std::string path, label;
    bool linear = true, raster = false;
};

std::string resolve(const std::string& from, const std::string& reference);
class Publication {
public:
    std::string title, author, error, cover;
    std::vector<Section> spine, contents;
#if FREEINK_DEVICE_EEGO_A4
    PictureCache pictures;
    Picture::Key pictureKey(const std::string& path,int width,int height,bool enlarge) const;
#endif
    Publication();
    ~Publication();
    bool open(const std::string& file);
    std::string member(const std::string& path, size_t limit = 2*1024*1024);
    // Dithered pictures of the open book. A page drawn again reuses the stored
    // dots instead of decoding its image. Keyed by path, requested box and scaling.
    struct Raster { int width; std::vector<uint8_t> dots; };
    std::map<std::string,Raster> rasters;
    Chapter chapter(size_t index);
    size_t index(const std::string& reference) const;
private:
    struct Archive;
    std::unique_ptr<Archive> archive;
    std::map<std::string, size_t> positions;
    bool package(const std::string& path);
    void navigation(const std::string& path, bool ncx);
};
}
