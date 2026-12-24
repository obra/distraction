#pragma once
#include "plus_font.h"

namespace evener {
const plus_font::Font& Serif(int pixels, bool bold = false, bool italic = false);
const plus_font::Font& Sans(int pixels, bool bold = false);
const plus_font::Font& Literata(int pixels);
const plus_font::Font& Atkinson(int pixels);
const plus_font::Font& Book();
const plus_font::Font& Bold();
const plus_font::Font& Italic();
const plus_font::Font& SmallBook();
const plus_font::Font& SmallBold();
const plus_font::Font& SmallItalic();
const plus_font::Font& LargeBook();
const plus_font::Font& LargeBold();
const plus_font::Font& LargeItalic();
const plus_font::Font& Title();
const plus_font::Font& Label();
const plus_font::Font& Mono();
}
