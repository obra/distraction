#pragma once
#include "books/layout.h"
#include "typefaces.h"
#include <algorithm>

namespace evener::ui {
inline constexpr int em=books::sizes[3];
inline constexpr int stroke=em<24 ? 2 : 3;
inline constexpr int depth=stroke+2;

// Round only the ends. Express both the rim and the inset face in the
// panel's own ink polarity so night mode can invert the finished result.
inline void capsule(auto& panel,int x,int y,int w,int h,bool ink=true) {
    int radius=std::min(w,h)/2;
    int cut=radius;
    for (int i=0;i<radius;++i) {
        int dy=radius-i-1;
        while (cut>0 && (radius-cut+1)*(radius-cut+1)+dy*dy<=radius*radius) --cut;
        panel.fill(x+cut,y+i,w-2*cut,1,ink);
        panel.fill(x+cut,y+h-1-i,w-2*cut,1,ink);
    }
    if (h>2*radius) panel.fill(x,y+radius,w,h-2*radius,ink);
}

inline void bezel(auto& panel,int x,int y,int w,int h,int rise=0) {
    capsule(panel,x,y,w,h+rise);
    capsule(panel,x+stroke,y+stroke,w-2*stroke,h-2*stroke,false);
}

// The touch cell stays generous even when the visible key hugs its label.
// Raised keys perform an action. Inset black keys indicate a selection.
inline void key(auto& panel,int x,int y,int w,int h,const std::string& text,bool down=false) {
    const auto& face=Sans(em,true);
    int span=plus_font::MeasureText(face,text.data(),text.size()).width;
    int height=std::min(h-depth-6,em*2);
    int width=std::min(w-6,span+em*2);
    int top=y+(h-height-(down ? 0 : depth))/2;
    int left=x+(w-width)/2;
    if (down) capsule(panel,left,top,width,height);
    else bezel(panel,left,top,width,height,depth);
    panel.text(face,left+4,top+height/2+em/3+1,text,width-8,true,down);
}

// A rail groups adjacent choices without reducing any of the touch cells.
inline void rail(auto& panel,int x,int y,int w,int h,int count) {
    int height=std::min(h-4,em*2+12);
    bezel(panel,x,y+(h-height)/2,w,height);
    for (int i=1;i<count;++i) {
        int divider=x+i*w/count-1;
        panel.fill(divider,y+(h-height)/2,2,stroke+4);
        panel.fill(divider,y+(h+height)/2-stroke-4,2,stroke+4);
    }
}

// A stippled cast shadow keeps the sheet distinct from the text on a
// binary panel. The handle is drawn in the same cell that changes height.
inline void drawer(auto& panel,int top) {
    constexpr int w=books::Sheet::width, r=em;
    for (int i=0;i<4;++i)
        for (int x=r+(i%2)*3;x<w-r;x+=6) panel.fill(x,top-11+3*i,1+i/2,1+i/2);
    capsule(panel,0,top,w,2*r);
    capsule(panel,stroke,top+stroke,w-2*stroke,2*r,false);
    panel.fill(0,top+r,w,r+stroke,false);
    capsule(panel,w/2-2*em,top+em/2,4*em,stroke*4);
}

inline void rocker(auto& panel,int x,int center,int width,const std::string& name,bool on) {
    constexpr int h=em+10, w=2*h;
    int y=center-h/2;
    if (on) capsule(panel,x,y,w,h);
    else bezel(panel,x,y,w,h);
    int knob=x+(on ? w-h : 0);
    capsule(panel,knob+5,y+5,h-10,h-10,!on);
    if (on) panel.fill(x+h/2-1,center-5,3,10,false);
    if (!name.empty()) panel.text(Sans(em,true),x+w+12,center+em/3+1,name,width-w-12);
}

inline void step(auto& panel,int x,int center,bool plus) {
    constexpr int size=2*em, arm=em/2;
    bezel(panel,x-size/2,center-size/2-depth/2,size,size,depth);
    panel.fill(x-arm,center-depth/2-2,2*arm,4);
    if (plus) panel.fill(x-2,center-depth/2-arm,4,2*arm);
}

inline void slider(auto& panel,int start,int end,int center,int knob,bool quarters=true) {
    panel.fill(start,center-1,end-start,3);
    panel.fill(start,center-5,knob-start,11);
    if (quarters) for (int i=0;i<=4;++i) panel.fill(start+(end-start)*i/4-1,center-8,3,16);
    constexpr int r=em-1;
    bezel(panel,knob-r,center-r-depth/2,2*r,2*r,depth);
    for (int dx=-6;dx<=6;dx+=6) panel.fill(knob+dx-1,center-7-depth/2,2,14);
}
}
