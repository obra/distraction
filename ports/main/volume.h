#pragma once

#include <cstdio>
#include <memory>
#include <string>

namespace pocketbooks {
// The app owns one cache in an existing directory. Byte offsets always refer
// to extracted UTF-8 text, independent of wrapping and type size.
class Volume {
public:
    bool open(const std::string& epubFile, const std::string& cacheDirectory);
    const std::string& error() const { return message; }
    size_t size() const { return bytes; }
    // A raw byte window, at most 16 KiB. The caller chooses character boundaries.
    std::string read(size_t byte, size_t length);
private:
    std::unique_ptr<FILE, decltype(&fclose)> cache{nullptr, fclose};
    std::string message;
    size_t bytes = 0;
};
}
