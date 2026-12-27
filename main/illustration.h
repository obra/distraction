#pragma once
#include "prints.h"

namespace evener::art {
// Scale run boundaries together so thin engraved lines survive on either
// display. The source lives in flash and drawing needs no scratch image.
inline void draw(auto& panel, const Print& image, int x, int y, int width, bool ink=true) {
    auto scale=[&](int n){ return (n*width+image.width/2)/image.width; };
    for (int row=0;row<image.height;++row) {
        const char* bytes=image.ink+row*(image.width/8);
        int start=0;
        for (int i=0;i<=image.width;++i) {
            if (i<image.width && (bytes[i/8] & (0x80>>(i%8)))) continue;
            if (start<i) panel.fill(x+scale(start),y+scale(row),scale(i)-scale(start),scale(row+1)-scale(row),ink);
            start=i+1;
        }
    }
}
}
