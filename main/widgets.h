#pragma once
#include "books/layout.h"
#include "typefaces.h"
#include "device_settings.h"
#include "illustration.h"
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

inline const plus_font::Font& title(Theme theme,int size) {
    return theme==Theme::DiamondAge ? Serif(size,true) : Sans(size,true);
}

// The flat sides leave the same label width on a round or cut-corner key.
inline void plate(auto& panel,int x,int y,int w,int h,int r,bool ink=true) {
    r=std::min({r,w/2,h/2});
    if (panel.theme==Theme::Apple) {
        capsule(panel,x,y,w,2*r,ink);
        if (h>2*r) capsule(panel,x,y+h-2*r,w,2*r,ink);
    } else {
        for (int i=0;i<r;++i) {
            int a=panel.theme==Theme::SnowCrash ? 0 : r-i;
            panel.fill(x+a,y+i,w-a-r+i,1,ink);
            panel.fill(x+r-i,y+h-1-i,w-a-r+i,1,ink);
        }
    }
    if (h>2*r) panel.fill(x,y+r,w,h-2*r,ink);
}

inline void lozenge(auto& panel,int x,int center,int r,bool ink=true) {
    for (int y=-r;y<=r;++y) {
        int d=r-std::abs(y);
        panel.fill(x-d,center+y,2*d+1,1,ink);
    }
}

inline void slashes(auto& panel,int x,int y,int h,int count,bool ink=true) {
    for (int i=0;i<count;++i)
        for (int row=0;row<h;++row)
            panel.fill(x+i*10+(h-row)/2,y+row,6,1,ink);
}

inline void rule(auto& panel,int x,int y,int w) {
    if (panel.theme==Theme::Apple) {
        panel.fill(x,y,w,2);
    } else if (panel.theme==Theme::SnowCrash) {
        panel.fill(x,y-3,w/5,5);
        panel.fill(x+w/5+48,y,w-w/5-48,2);
        slashes(panel,x+w/5+5,y-5,8,4);
    } else {
        panel.fill(x,y-3,w,1);
        panel.fill(x,y+1,w,2);
        panel.fill(x+w/2-16,y-3,32,6,false);
        // The passage can begin four pixels below the rule.
        lozenge(panel,x+w/2,y-1,4);
        lozenge(panel,x+w/2-11,y,2);
        lozenge(panel,x+w/2+11,y,2);
    }
}

inline void separator(auto& panel,int x,int y,int w) {
    if (panel.theme==Theme::SnowCrash) {
        for (int i=0;i<w;i+=12) panel.fill(x+i,y,std::min(8,w-i),1);
    } else if (panel.theme==Theme::DiamondAge) {
        panel.fill(x+6,y,w-12,1);
        lozenge(panel,x+3,y,3);
        lozenge(panel,x+w-4,y,3);
    } else panel.fill(x,y,w,1);
}

inline void symbol(auto& panel,const art::Print& image,int x,int center,int size) {
    if (panel.theme==Theme::DiamondAge) {
        art::draw(panel,image,x,center-size/2,size);
        return;
    }
    int pad=em/3;
    plate(panel,x-pad,center-size/2-pad,size+2*pad,size+2*pad,
          panel.theme==Theme::Apple ? (size+2*pad)/3 : pad);
    art::draw(panel,image,x,center-size/2,size,false);
}

inline void keyFace(auto& panel,int x,int y,int w,int h,bool ink=true) {
    if (panel.theme==Theme::Apple) capsule(panel,x,y,w,h,ink);
    else plate(panel,x,y,w,h,h/4,ink);
}

inline void bezel(auto& panel,int x,int y,int w,int h,int rise=0) {
    int rim=panel.theme==Theme::DiamondAge ? 1 : stroke;
    int lift=panel.theme==Theme::DiamondAge ? 0 : rise;
    keyFace(panel,x,y,w,h+lift);
    keyFace(panel,x+rim,y+rim,w-2*rim,h-2*rim,false);
    if (panel.theme==Theme::DiamondAge && rise) {
        keyFace(panel,x+3,y+3,w-6,h-6);
        keyFace(panel,x+5,y+5,w-10,h-10,false);
    }
}

// The touch cell stays generous even when the visible key hugs its label.
// Raised keys perform an action. Inset black keys indicate a selection.
inline void key(auto& panel,int x,int y,int w,int h,const std::string& text,bool down=false) {
    const auto& face=title(panel.theme,em);
    int span=plus_font::MeasureText(face,text.data(),text.size()).width;
    int height=std::min(h-depth-6,em*2);
    int width=std::min(w-6,span+em*2);
    int top=y+(h-height-(down ? 0 : depth))/2;
    int left=x+(w-width)/2;
    if (down && panel.theme==Theme::Apple) {
        keyFace(panel,left,top,width,height);
        for (int i=height/2;i<width-height/2;i+=4) panel.fill(left+i,top+3,2,1,false);
    } else if (down) keyFace(panel,left,top,width,height);
    else bezel(panel,left,top,width,height,depth);
    if (width>=span+em+8 && panel.theme==Theme::DiamondAge) {
        lozenge(panel,left+em/2,top+height/2,3,!down);
        lozenge(panel,left+width-em/2,top+height/2,3,!down);
    }
    panel.text(face,left+4,top+height/2+em/3+1,text,width-8,true,down);
}

// A rail groups adjacent choices without reducing any of the touch cells.
inline void rail(auto& panel,int x,int y,int w,int h,int count) {
    int height=std::min(h-4,em*2+12);
    if (panel.theme==Theme::SnowCrash) {
        panel.fill(x,y+(h-height)/2,w,2);
        panel.fill(x,y+(h+height)/2-2,w,2);
    } else bezel(panel,x,y+(h-height)/2,w,height);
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
    if (panel.theme==Theme::SnowCrash) {
        panel.fill(0,top,w,3);
        panel.fill(w/2-2*r,top,4*r,r,false);
        art::draw(panel,art::notch,w/2-4*r,top-4*r*22/152,8*r);
        slashes(panel,16,top+8,r-4,5);
        slashes(panel,w-76,top+8,r-4,5);
        return;
    }
    if (panel.theme==Theme::DiamondAge) {
        panel.fill(10,top+8,w-20,1);
        panel.fill(10,top+12,w-20,2);
        panel.fill(w/2-5*r,top+8,10*r,6,false);
        art::draw(panel,art::flourish,w/2-5*r,top-3,10*r);
        return;
    }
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
    if (on) keyFace(panel,x,y,w,h);
    else bezel(panel,x,y,w,h);
    int knob=x+(on ? w-h : 0);
    if (panel.theme==Theme::DiamondAge) lozenge(panel,knob+h/2,center,h/2-4,!on);
    else keyFace(panel,knob+5,y+5,h-10,h-10,!on);
    if (on) panel.fill(x+h/2-1,center-5,3,10,false);
    if (!name.empty()) panel.text(title(panel.theme,em),x+w+12,center+em/3+1,name,width-w-12);
}

inline void step(auto& panel,int x,int center,bool plus) {
    constexpr int size=2*em, arm=em/2;
    bezel(panel,x-size/2,center-size/2-depth/2,size,size,depth);
    panel.fill(x-arm,center-depth/2-2,2*arm,4);
    if (plus) panel.fill(x-2,center-depth/2-arm,4,2*arm);
}

inline void slider(auto& panel,int start,int end,int center,int knob,bool quarters=true) {
    if (panel.theme==Theme::SnowCrash) {
        for (int x=start;x<=end;x+=10) {
            int height=x<=knob ? 22 : 8;
            panel.fill(x,center-height/2,6,height);
        }
    } else {
        panel.fill(start,center-1,end-start,3);
        panel.fill(start,center-5,knob-start,11);
    }
    if (quarters) for (int i=0;i<=4;++i) panel.fill(start+(end-start)*i/4-1,center-8,3,16);
    constexpr int r=em-1;
    if (panel.theme==Theme::DiamondAge) {
        lozenge(panel,knob,center,r+3);
        lozenge(panel,knob,center,r-1,false);
        lozenge(panel,knob,center,r-5);
        lozenge(panel,knob,center,5,false);
        return;
    }
    bezel(panel,knob-r,center-r-depth/2,2*r,2*r,depth);
    for (int dx=-6;dx<=6;dx+=6) panel.fill(knob+dx-1,center-7-depth/2,2,14);
}
}
