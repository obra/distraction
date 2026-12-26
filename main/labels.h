#pragma once
#include "plus_font.h"
#include <string>
#include <string_view>

namespace evener {
// Single-line controls must leave the continuation mark inside their own
// target. Scan only far enough to find the last complete code point that fits.
inline std::string shorten(const plus_font::Font& face, std::string_view label, int width) {
    const std::string_view dots = face.Contains(0x2026) ? "…" : "...";
    int left = width-plus_font::MeasureText(face,dots.data(),dots.size()).width;
    if (left<0) return {};
    size_t end = 0;
    while (end<label.size()) {
        size_t next = end+1;
        while (next<label.size() && (label[next]&0xc0)==0x80) ++next;
        left -= plus_font::MeasureText(face,label.data()+end,next-end).width;
        if (left<0) break;
        end = next;
    }
    while (end && (label[end-1]==' ' || label[end-1]=='\t')) --end;
    std::string result(label.substr(0,end));
    return result.append(dots);
}
}
