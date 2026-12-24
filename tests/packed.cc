#include "packed_font.h"
#include "typefaces.h"
#include <cassert>
#include <cstring>
#include <fstream>
#include <vector>

using namespace evener::assets;

static void compare(const Packed& asset, const char* path) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    assert(input && size_t(input.tellg()) == asset.size);
    std::vector<char> original(asset.size);
    input.seekg(0);
    assert(input.read(original.data(), asset.size));
    auto bytes = asset.unpack();
    assert(bytes && !std::memcmp(original.data(), bytes.get(), asset.size));
}

int main() {
    compare(Body, "main/generated/body/font.ntf");
    compare(Grotesk, "fonts/Grotesk.ttf");
    compare(Literata, "fonts/Literata.ttf");
    compare(Atkinson, "fonts/Atkinson.ttf");
    compare(Japanese, "fonts/Japanese.ttf");
    compare(Lock, "main/assets/app_lockscreen.bin");
    compare(Deep, "main/assets/app_deep_sleep.bin");
    assert(evener::BodyFont().valid());
    assert(evener::Title().valid() && evener::Label().valid() && evener::Mono().valid());

    auto bad = Body;
    bad.glyphTableEnd = bad.size + 1;
    assert(!bad.unpack());
    bad = Lock;
    --bad.compressed;
    assert(!bad.unpack());
    bad = Lock;
    --bad.size;
    assert(!bad.unpack());
    bad.size += 2;
    assert(!bad.unpack());
    std::vector<uint8_t> corrupt(Lock.data, Lock.data + Lock.compressed);
    corrupt.push_back(0);
    bad = {corrupt.data(), corrupt.size(), Lock.size};
    assert(!bad.unpack());
    --bad.compressed;
    corrupt[bad.compressed-1] ^= 1;
    assert(!bad.unpack());
}
