#pragma once
#include "books/layout.h"
#include "typefaces.h"
#include <algorithm>

namespace evener::nav {
inline constexpr bool compact = books::Sheet::width==552;
inline constexpr int width = books::Sheet::width, inset = compact ? 18 : 24;
inline constexpr int bar = compact ? 66 : 80, parentWidth = compact ? 152 : 176;
inline constexpr int menuLeft = compact ? 476 : 588;

// Cancellation occupies the same corner as Close and Done. The whole
// header cell is active, including the space around the label.
inline constexpr int cancelLeft = width-parentWidth;
inline bool cancelAt(int x,int y) {
    return x>=cancelLeft && x<width && y>=0 && y<bar;
}

inline void waiting(auto& panel,const std::string& message) {
    constexpr int y=bar/2+books::sizes[3]/3;
    panel.text(Sans(books::sizes[3]),inset,y,message,cancelLeft-inset-8);
    panel.text(Sans(books::sizes[3],true),cancelLeft,y,"Cancel",parentWidth,true);
    panel.fill(inset,bar-4,width-inset*2,2);
}

// A toolbar can cross a glyph anywhere on a full-page layout. Keep the
// underlying sheet fixed and mask the rest of that stroke to the next blank
// scanline. Restrict the search to one line and never trim through artwork.
struct VisibleRows {
    int first, end;
    static constexpr int line = 64;

    void trim(const uint8_t* ink, const uint8_t* gray, bool pictureAbove, bool pictureBelow) {
        constexpr int stride = books::Sheet::stride;
        auto printed = [&](int y) {
            for (int i=y*stride; i<(y+1)*stride; ++i)
                if (ink[i] || (gray && gray[i])) return true;
            return false;
        };
        if (first && !pictureAbove && printed(first-1)) {
            int limit = std::min(first+line,end);
            while (first<limit && printed(first)) ++first;
        }
        if (end<books::Sheet::height && !pictureBelow && printed(end)) {
            int limit = std::max(first,end-line);
            while (end>limit && printed(end-1)) --end;
        }
    }

    void trim(const books::Sheet& sheet) {
        auto picture = [&](int y) {
            return std::any_of(sheet.pictures.begin(),sheet.pictures.end(),
                               [y](const auto& rect){ return rect.top<=y && rect.bottom>y; });
        };
        const uint8_t* gray = nullptr;
#if FREEINK_DEVICE_EEGO_A4
        if (!sheet.gray.empty()) gray=sheet.gray.data();
#endif
        trim(sheet.ink.data(),gray,picture(first),picture(end-1));
    }
};

// Reveal a page without hiding a link under the finger. The second
// tap can then follow the link, or dismiss the controls in the middle.
struct Bars {
    bool header=false, footer=false;
    bool hidden() const { return !header && !footer; }
    int first(int bottom=bar) const { return header ? bottom : 0; }
    int end(int top=compact ? 686 : 1136) const { return footer ? top : books::Sheet::height; }
    bool covers(int y) const { return y<first() || y>=end(); }

    bool tap(int x, int y, bool link, int top=bar, int bottom=compact ? 686 : 1136) {
        if (hidden()) {
            // A link on the same line as a toolbar cut must remain tappable.
            header = !(link && y<top+VisibleRows::line);
            footer = !(link && y>=bottom-VisibleRows::line);
        } else if (!link && y>=first(top) && y<end(bottom) && x>=width/3 && x<2*width/3) {
            *this = {};
        } else return false;
        return true;
    }
};

// Draw navigational marks at panel resolution so the text face, its fallback
// and the shape of its mathematical comparison signs never affect them.
inline void chevron(auto& panel, int x, int center, bool forward) {
    constexpr int half = compact ? 10 : 12;
    for (int i=0;i<half;++i) {
        int column = x+(forward ? half-1-i : i);
        panel.fill(column,center-i-1,4,3);
        panel.fill(column,center+i-1,4,3);
    }
}

inline void parent(auto& panel, const std::string& name, int right=parentWidth, int center=bar/2) {
    chevron(panel,inset,center,false);
    constexpr int left = inset+(compact ? 23 : 27);
    panel.text(Sans(books::sizes[3],true),left,center+books::sizes[3]/3,name,right-left-2);
}

inline void choice(auto& panel, int x, int y, int w, int h, const std::string& label, bool selected) {
    const auto& face = Sans(books::sizes[3],true);
    panel.text(face,x+5,y+h/2+books::sizes[3]/3+1,label,w-10,true);
    if (!selected) return;
    int span = std::min<int>(w-16,12+plus_font::MeasureText(face,label.data(),label.size()).width);
    panel.fill(x+(w-span)/2,y+h-(compact ? 9 : 12),span,compact ? 4 : 5);
}

// A check box is a single on/off setting. Underlines mark one selection
// within a group of alternatives. Tapping the label toggles the box too.
inline void toggle(auto& panel, int x, int center, int width, const std::string& name, bool on) {
    constexpr int size = books::sizes[3];
    int top = center-size/2;
    panel.fill(x,top,size,2);
    panel.fill(x,top+size-2,size,2);
    panel.fill(x,top,2,size);
    panel.fill(x+size-2,top,2,size);
    if (on) panel.fill(x+5,top+5,size-10,size-10);
    panel.text(Sans(size,true),x+size+15,center+size/3+1,name,width-size-15);
}

inline void bookmark(auto& panel, int centerX, int centerY, bool marked) {
    int x = centerX-12, y = centerY-16;
    panel.fill(x,y,24,marked ? 23 : 3);
    panel.fill(x,y,3,33);
    panel.fill(x+21,y,3,33);
    for (int i=0; i<11; ++i) {
        if (marked) {
            panel.fill(x,y+23+i,12-i,1);
            panel.fill(x+12+i,y+23+i,12-i,1);
        } else {
            panel.fill(x+10-i,y+23+i,3,1);
            panel.fill(x+11+i,y+23+i,3,1);
        }
    }
}

inline void menu(auto& panel) {
    for (int i=-1;i<=1;++i) panel.fill((menuLeft+width)/2-18,bar/2-2+i*11,36,4);
}

inline void heading(auto& panel, const std::string& from, const std::string& title) {
    parent(panel,from);
    panel.text(Serif(books::sizes[0],true),parentWidth,bar/2+books::sizes[0]/3,title,width-2*parentWidth,true);
    panel.fill(inset,bar-4,width-inset*2,2);
}
}
