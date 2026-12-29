#pragma once
#include "board.h"
#include "books/library.h"
#include "typefaces.h"
#if FREEINK_DEVICE_EEGO_A4
#include "navigation.h"
#endif
#include <string_view>

namespace folio {
using Face = plus_font::Font;
inline constexpr int labelSize=books::sizes[3], textSize=books::sizes[0], titleSize=books::sizes[1];

struct Hit {
    int x, y, w, h;
    std::string label;
    bool contains(pocketboard::Input tap) const {
        return tap.x>=x && tap.x<x+w && tap.y>=y && tap.y<y+h;
    }
};

#if FREEINK_DEVICE_EEGO_A4
using Bars = evener::nav::Bars;
#endif

struct Canvas {
    int width, height;
#if FREEINK_DEVICE_EEGO_A4
    evener::Theme theme=evener::Theme::SnowCrash;
    int covered=0;
#endif
#ifdef EEGO_A4_TURN_SETTINGS
    bool night=false;
#endif
    void fill(int x, int y, int w, int h, bool ink=true);
    void text(const Face& face, int x, int baseline, std::string_view label, int w,
              bool center = false, bool inverse = false, bool heavier = false);
    void heading(const std::string& label);
    void button(const Hit& hit, bool selected);
    void qr(const std::string& value);
#if FREEINK_DEVICE_EEGO_A4
    void choice(const Hit& hit, bool selected);
    void sheet(const books::Sheet& page, int first=0, int y=0, int rows=books::Sheet::height);
#endif
    size_t passage(const std::string& title, std::string_view content, const books::Format& f,
                   unsigned percent);
};

enum class Edit { Idle, Changed, Cancel, Done };

struct Keyboard {
    std::vector<Hit> hits;
    size_t focus = 0;
    bool capitals = false, symbols = false;
    void draw(Canvas& screen, const std::string& title, const std::string& value, const char* confirm);
    Edit press(const Canvas& screen, pocketboard::Input input, std::string& value, size_t limit);
};
}
