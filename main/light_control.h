#pragma once
#include <algorithm>

namespace evener {
// The end caps select 0 and 100. Beyond them the two buttons make fine
// adjustments without a jump to the nearest end of the scale.
struct LightControl {
    int width, inset, cap;

    int select(int x, int level, bool warmth) const {
        int step = warmth ? 5 : 1;
        if (x < inset-cap) return std::max(0,level-step);
        if (x > width-inset+cap) return std::min(100,level+step);
        int span = width-2*inset;
        return std::clamp(((x-inset)*100+span/2)/span,0,100);
    }

    bool onTrack(int x) const { return x>=inset-cap && x<=width-inset+cap; }
    int clamp(int x) const { return std::clamp(x,inset,width-inset); }

    int position(int level) const {
        return inset+((width-2*inset)*level+50)/100;
    }
};
}
