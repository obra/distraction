#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace books {
struct Picture {
    using Key = std::array<uint8_t,16>;
    Key key{};
    int width=0, height=0;
    // Whole panel rows keep the centered, dithered picture byte-aligned.
    std::vector<uint8_t> ink;
};

class PictureCache {
public:
    std::string root;
    unsigned hits=0;
    bool find(Picture& image,int width,int height);
    void queue(Picture image);
    bool flushOne();
private:
    std::vector<Picture> pending;
};
}
