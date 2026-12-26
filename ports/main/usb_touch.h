#pragma once
#include "board.h"
#include <charconv>
#include <string_view>

namespace pocketboard {
// Test builds accept one tap against the frame the host actually observed.
// A malformed or overlong line is discarded through the next newline.
class UsbTouch {
    char line[32];
    size_t used=0;
public:
    Input take(char byte,unsigned frame) {
        if (byte!='\n') {
            if (used<sizeof(line)) line[used++]=byte;
            return {};
        }
        std::string_view text(line,used);
        used=0;
        if (!frame || text.size()==sizeof(line) || !text.starts_with("tap ")) return {};
        const char* at=line+4;
        const char* end=line+text.size();
        unsigned id,x,y;
        for (auto field:{&id,&x,&y}) {
            auto result=std::from_chars(at,end,*field);
            if (result.ec!=std::errc{}) return {};
            at=result.ptr;
            if (field!=&y && (at==end || *at++!=' ')) return {};
        }
        if (at!=end || id!=frame || x>=552 || y>=768) return {};
        return {Key::Tap,int(x),int(y)};
    }
};
}
