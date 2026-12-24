#include "volume.h"
#include <cassert>
#include <cstdint>

int main(int argc, char** argv) {
    assert(argc == 3);
    pocketbooks::Volume book;
    if (!book.open(argv[1],argv[2])) {
        assert(!book.error().empty() && !book.size() && book.read(0,100).empty());
        fprintf(stderr,"%s\n",book.error().c_str());
        return 1;
    }
    assert(book.error().empty() && book.size());
    assert(book.read(SIZE_MAX,SIZE_MAX).empty() && book.read(book.size(),1).empty());
    assert(book.read(0,SIZE_MAX).size() == std::min<size_t>(book.size(),16384));
    size_t position = 0;
    while (position < book.size()) {
        const auto text = book.read(position,2053);
        assert(!text.empty() && text.size() <= 2053);
        assert(fwrite(text.data(),1,text.size(),stdout) == text.size());
        position += text.size();
        // Reproduce a backward page turn even if a multibyte glyph straddles the window.
        size_t back = std::min<size_t>(text.size(),19);
        assert(book.read(position-back,back) == text.substr(text.size()-back));
    }
    assert(position == book.size());
    assert(!book.open("",argv[2]) && !book.size() && book.read(0,1).empty());
}
