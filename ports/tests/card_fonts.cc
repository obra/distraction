#include "packed_font.h"
#include "typefaces.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <vector>
#include <cstring>

using namespace evener::assets;
namespace fs=std::filesystem;

static void verify(const Packed& font,const char* original) {
    std::ifstream source(original,std::ios::binary);
    std::vector<char> expected(font.size);
    assert(source.read(expected.data(),expected.size()) && source.peek()==EOF);
    auto decoded=font.unpack();
    assert(decoded && !std::memcmp(decoded.get(),expected.data(),expected.size()));
}

int main(int argc,char** argv) {
    assert(argc==2);
    fs::path root=argv[1];
    assert(evener::Serif(28).valid());
    assert(!Body.unpack() && !Japanese.unpack());
    assert(installFonts());
    verify(Japanese,"fonts/Japanese.ttf");
    verify(Body,"main/generated/body/font.ntf");
    assert(installFonts());
    auto path=root/Japanese.file;
    std::ofstream(path,std::ios::binary|std::ios::app).put('x');
    assert(!Japanese.unpack() && !installFonts());
    assert(fs::file_size(path)==Japanese.compressed+1);
    fs::resize_file(path,Japanese.compressed/2);
    assert(!Japanese.unpack());
    // Even a valid compressed font must match the expected face.
    auto wrong=Body;
    wrong.digest=Japanese.digest;
    assert(!wrong.unpack());
    verify(Body,"main/generated/body/font.ntf");
}
