#pragma once
#include "plus_font.h"
#include <string_view>

namespace evener {
const plus_font::Font& BodyFont();
const plus_font::Font& Serif(int pixels, bool bold = false, bool italic = false);
const plus_font::Font& Sans(int pixels, bool bold = false);
const plus_font::Font& Literata(int pixels);
const plus_font::Font& Atkinson(int pixels);
inline const plus_font::Font& bodyFace(std::string_view name, int pixels, bool bold=false, bool italic=false) {
    if (name=="Literata") return Literata(pixels);
    if (name=="Atkinson") return Atkinson(pixels);
    if (name=="Grotesk") return Sans(pixels,bold);
    return Serif(pixels,bold,italic);
}
const plus_font::Font& Book();
const plus_font::Font& Bold();
const plus_font::Font& Italic();
const plus_font::Font& SmallBook();
const plus_font::Font& SmallBold();
const plus_font::Font& SmallItalic();
const plus_font::Font& LargeBook();
const plus_font::Font& LargeBold();
const plus_font::Font& LargeItalic();
const plus_font::Font& EdgeSerif(int pixels, bool bold, bool italic = false);
const plus_font::Font& EdgeLabel();
const plus_font::Font& EdgeMono();
const plus_font::Font& EdgeTitle();
const plus_font::Font& DarkSerif(int pixels, bool bold, bool italic = false);
const plus_font::Font& DarkLabel();
const plus_font::Font& DarkMono();
const plus_font::Font& DarkTitle();
#if !FREEINK_DEVICE_EEGO_A4
const plus_font::Font& EdgeSans(int pixels, bool bold);
const plus_font::Font& DarkSans(int pixels, bool bold);
const plus_font::Font& EdgeLiterata(int pixels);
const plus_font::Font& DarkLiterata(int pixels);
const plus_font::Font& EdgeAtkinson(int pixels);
const plus_font::Font& DarkAtkinson(int pixels);
#endif
const plus_font::Font& Title();
const plus_font::Font& Label();
const plus_font::Font& Mono();
}
