#pragma once
#include "plus_hal.h"
#include <algorithm>

namespace evener {
// FT6336U bezel contacts use a separate row below the last display pixel.
// Keep the row intact through the same press/release queue as screen taps.
enum class FrontKey { None, Home=100, Previous=200, Next=300 };
constexpr int frontRow=1600, frontTolerance=30;
constexpr FrontKey frontKey(int x,int y) {
    if (y<frontRow-frontTolerance || y>frontRow+frontTolerance) return FrontKey::None;
    for (auto key:{FrontKey::Home,FrontKey::Previous,FrontKey::Next})
        if (x>=int(key)-frontTolerance && x<=int(key)+frontTolerance) return key;
    return FrontKey::None;
}

struct PlusContact {
    bool valid, panel;
    int x, y;
};

constexpr PlusContact plusContact(int rawX,int rawY,int x,int y) {
    // Either raw axis can be the long edge before portrait rotation.
    if (rawX>=0 && rawY>=0 && rawX<plus_hal::kNativeWidth && rawY<plus_hal::kNativeWidth)
        return {true,true,std::clamp(x,0,plus_hal::kLogicalWidth-1),std::clamp(y,0,plus_hal::kLogicalHeight-1)};
    return {frontKey(rawX,rawY)!=FrontKey::None,false,rawX,rawY};
}
}
