#pragma once
#include <algorithm>
#include <cstdlib>

namespace books {
// The gesture resolves on lift. No intermediate panel updates or speculative
// reflows while the reader is still moving a finger across the screen.
enum class Pull { None, Up, Down, Left, Right };
enum class Drawer { Type, Page, Quick, Margins };

inline Pull pull(int width,int height,int x,int y,int dx,int dy) {
    if (x<width/12 || x>=width-width/12) return Pull::None;
    if (std::abs(dy)>=height/10 && std::abs(dy)>=2*std::abs(dx)) {
        if (dy<0 && y>=height*2/3) return Pull::Up;
        if (dy>0) return Pull::Down;
    }
    if (std::abs(dx)>=width/7 && std::abs(dx)>=2*std::abs(dy))
        return dx<0 ? Pull::Left : Pull::Right;
    return Pull::None;
}

inline Drawer slide(Drawer state,Pull direction) {
    if (direction==Pull::Left) return Drawer::Page;
    if (direction==Pull::Right || (direction==Pull::Up && state==Drawer::Quick)) return Drawer::Type;
    return state;
}
}
