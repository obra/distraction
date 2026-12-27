#pragma once
#include "books/layout.h"
#include "typefaces.h"
#include "widgets.h"
#include <algorithm>
#include <string_view>
#include <vector>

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

inline int measure(const plus_font::Font& face,std::string_view text) {
    return plus_font::MeasureText(face,text.data(),text.size()).width;
}

inline std::vector<std::string> wrap(const std::string& text,const plus_font::Font& face,int column,size_t limit=0) {
    std::vector<std::string> lines;
    size_t start=text.find_first_not_of(" \n");
    while (start<text.size()) {
        size_t end=start, split=start;
        int used=0;
        const bool last=limit && lines.size()+1==limit;
        while (end<text.size() && text[end]!='\n') {
            size_t next=end+1;
            while (next<text.size() && (text[next]&0xc0)==0x80) ++next;
            if (text[end]==' ') split=end;
            used+=plus_font::MeasureText(face,text.data()+end,next-end).width;
            if (end>start && used>column) {
                if (split>start) end=split;
                break;
            }
            if (text[end]=='-' || text[end]=='/' || text[end]=='_') split=next;
            end=next;
        }
        lines.push_back(text.substr(start,end-start));
        start=text.find_first_not_of(" \n",end);
        if (last) {
            if (start<text.size()) {
                auto& tail=lines.back();
                while (!tail.empty() && measure(face,tail)+measure(face,"...")>column) {
                    auto at=tail.rfind(' ');
                    if (at==tail.npos) {
                        at=tail.size()-1;
                        while (at && (tail[at]&0xc0)==0x80) --at;
                    }
                    tail.resize(at);
                }
                tail+="...";
            }
            break;
        }
    }
    return lines;
}

inline std::vector<std::string> headline(const std::string& text,const plus_font::Font& face,int column) {
    auto title=wrap(text,face,column,3);
    // Keep a short last word with its neighbor when both fit.
    if (title.size()<2 || title.back().find(' ')!=std::string::npos) return title;
    auto& prior=title[title.size()-2];
    auto split=prior.rfind(' ');
    if (split==prior.npos || split==prior.find(' ')) return title;
    auto together=prior.substr(split+1)+" "+title.back();
    if (measure(face,together)<=column) {
        prior.resize(split);
        title.back()=std::move(together);
    }
    return title;
}

// Fit complete rows, starting at the page containing the selected record.
// Keep only that page's lines and the previous page's starting position.
template<class Row>
struct ListPage {
    size_t start=0, previous=0;
    std::vector<Row> rows;
    int remaining;

    ListPage(size_t count,size_t anchor,int space,auto makeRow) : remaining(space) {
        for (size_t i=0;i<count;++i) {
            Row row=makeRow(i);
            if (row.height()>remaining && !rows.empty()) {
                if (i>anchor) break;
                previous=start;
                start=i;
                rows.clear();
                remaining=space;
            }
            remaining-=row.height();
            rows.push_back(std::move(row));
        }
    }
    size_t end() const { return start+rows.size(); }
    int padding(size_t count,int limit) const {
        if (rows.empty() || end()==count) return 0;
        return std::clamp(remaining/(2*int(rows.size())),0,limit);
    }
};

inline void waiting(auto& panel,const std::string& message) {
    constexpr int y=bar/2+books::sizes[3]/3;
    panel.text(Sans(books::sizes[3]),inset,y,message,cancelLeft-inset-8);
    panel.text(Sans(books::sizes[3],true),cancelLeft,y,"Cancel",parentWidth,true);
    ui::rule(panel,inset,bar-4,width-inset*2);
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

inline bool middleThird(int x) {
    return x>=width/3 && x<2*width/3;
}

// Keep both page-turn zones active while the controls are hidden.
// A center tap must leave the link underneath available for a second tap.
struct Bars {
    bool header=false, footer=false;
    bool hidden() const { return !header && !footer; }
    int first(int bottom=bar) const { return header ? bottom : 0; }
    int end(int top=compact ? 686 : 1136) const { return footer ? top : books::Sheet::height; }
    bool covers(int y) const { return y<first() || y>=end(); }

    bool tap(int x, int y, bool link, int top=bar, int bottom=compact ? 686 : 1136) {
        if (!middleThird(x)) return false;
        if (hidden()) {
            // A link on the same line as a toolbar cut must remain tappable.
            header = !(link && y<top+VisibleRows::line);
            footer = !(link && y>=bottom-VisibleRows::line);
        } else if (!link && y>=first(top) && y<end(bottom)) {
            *this = {};
        } else return false;
        return true;
    }
};

// Draw navigational marks at panel resolution so the text face, its fallback
// and the shape of its mathematical comparison signs never affect them.
inline void chevron(auto& panel, int x, int center, bool forward) {
    constexpr int half = compact ? 10 : 12;
    if (panel.theme==Theme::SnowCrash) {
        for (int i=0;i<half;++i) panel.fill(x+(forward ? i : half-i),center-half+i,1,2*(half-i));
        return;
    }
    for (int i=0;i<half;++i) {
        int column = x+(forward ? half-1-i : i);
        panel.fill(column,center-i-1,4,3);
        panel.fill(column,center+i-1,4,3);
    }
}

inline void parent(auto& panel, const std::string& name, int right=parentWidth, int center=bar/2) {
    constexpr int left = inset+(compact ? 23 : 27);
    bool reverse=panel.theme==Theme::SnowCrash;
    if (reverse) {
        int h=2*ui::em;
        ui::plate(panel,6,center-h/2,right-10,h,h/4);
        for (int i=0;i<11;++i) panel.fill(inset+i,center-i,1,i*2+1,false);
    } else chevron(panel,inset,center,false);
    panel.text(ui::title(panel.theme,ui::em),left,center+ui::em/3,name,right-left-(reverse ? 10 : 2),false,reverse);
}

inline void choice(auto& panel, int x, int y, int w, int h, const std::string& label, bool selected) {
    if (selected) ui::key(panel,x,y,w,h,label,true);
    else panel.text(ui::title(panel.theme,ui::em),x+5,y+h/2+ui::em/3+1,label,w-10,true);
}

inline void toggle(auto& panel, int x, int center, int width, const std::string& name, bool on) {
    ui::rocker(panel,x,center,width,name,on);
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

inline void menu(auto& panel,int height=bar) {
    constexpr int center=(menuLeft+width)/2;
    int r=std::min(ui::em+1,(height-16)/2);
    if (panel.theme==Theme::SnowCrash) {
        ui::plate(panel,center-r,height/2-r,2*r,2*r,r/2);
        for (int i=-1;i<=1;++i) panel.fill(center-10,height/2+i*7-1,20,3,false);
        return;
    }
    ui::bezel(panel,center-r,height/2-r-3,2*r,2*r,ui::depth);
    for (int i=-1;i<=1;++i) ui::capsule(panel,center+i*10-3,height/2-6,6,6);
}

inline void heading(auto& panel, const std::string& from, const std::string& title) {
    parent(panel,from);
    panel.text(ui::title(panel.theme,books::sizes[0]),parentWidth,bar/2+books::sizes[0]/3,title,width-2*parentWidth,true);
    ui::rule(panel,inset,bar-4,width-inset*2);
}
}
