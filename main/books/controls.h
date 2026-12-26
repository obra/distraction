#pragma once
#include "library.h"
#include "../navigation.h"
#include <algorithm>

namespace books {
struct Bounds {
    int x, y, w, h;
    bool contains(int px, int py) const {
        return px>=x && px<x+w && py>=y && py<y+h;
    }
};

inline void menuItems(const View& view, auto add) {
    add(Op::Type,"Reading settings");
    add(Op::Contents,"Contents");
    add(Op::ToggleMark,view.marked ? "Remove bookmark" : "Bookmark this page");
    add(Op::Marks,"Bookmarks");
    if (view.canReturn) add(Op::Return,"Return to passage");
    add(Op::Shelf,"Library");
}

struct ReadingPage {
    static constexpr int width = Sheet::width, height = Sheet::height;
    static constexpr bool compact = width==552;
    static constexpr int header = Layout::contentTop(false), footer = compact ? 686 : 1152;
    static constexpr int edge = compact ? 176 : 218;
    static constexpr Bounds number{edge,footer,width-2*edge,height-footer};

    // The bars can cover just one edge of a full-page illustration or link.
    // Register the visible part first so it wins over the page-turn gesture.
    static void draw(auto& panel, const View& view, const std::string& notice, int first, int end,
                     auto label, auto target) {
        if (first) {
            constexpr int left = evener::nav::parentWidth;
            constexpr int menu = evener::nav::menuLeft;
            constexpr int type = compact ? 398 : 500;
            constexpr int mark = type-(compact ? 60 : 72);
            auto button = [&](Op op, int x, int right, const char* name) {
                Bounds bounds{x,0,right-x,header};
                if (*name) label(bounds,name,true);
                target(bounds,op,0);
            };
            evener::nav::parent(panel,view.canReturn ? "Return" : "Library",left,header/2);
            button(view.canReturn ? Op::Return : Op::Shelf,0,left,"");
            label({left,0,mark-left,header},notice.empty() ? (view.page || view.section ? view.chapter : view.title) : notice,false);
            button(Op::ToggleMark,mark,type,"");
            int x = (mark+type)/2-12;
            panel.fill(x,16,24,view.marked ? 23 : 3);
            panel.fill(x,16,3,33);
            panel.fill(x+21,16,3,33);
            for (int i=0; i<11; ++i) {
                if (view.marked) {
                    panel.fill(x,39+i,12-i,1);
                    panel.fill(x+12+i,39+i,12-i,1);
                } else {
                    panel.fill(x+10-i,39+i,3,1);
                    panel.fill(x+11+i,39+i,3,1);
                }
            }
            button(Op::Type,type,menu,"Aa");
            button(Op::Menu,menu,width,"");
            evener::nav::menu(panel);
            panel.fill(18,header-4,width-36,2);
        }
        if (end<height) {
            auto turn = [&](Op op, int x, const char* name) {
                Bounds bounds{x,footer,edge,height-footer};
                label(bounds,name,true);
                target(bounds,op,0);
            };
            if (view.previous) turn(Op::Previous,0,"Previous");
            if (view.next) turn(Op::Next,width-edge,"Next");
            label(number,std::to_string(view.page+1)+" / "+std::to_string(view.pages),false);
            panel.fill(18,footer+2,width-36,1);
            // Chapters reflow independently. Weight spine items equally so a
            // chapter transition never resets the progress line.
            if (view.pages && view.sections) {
                uint64_t position = uint64_t(view.section)*view.pages+view.page+1;
                uint64_t total = uint64_t(view.sections)*view.pages;
                panel.fill(18,footer,std::max<int>(1,(width-36)*position/total),5);
            }
        }
        auto regions = [&](const std::vector<Hit>& hits, Op op, int pad) {
            for (size_t i=0; i<hits.size(); ++i) {
                auto& h = hits[i];
                int x = std::max(h.left-pad,0), y = std::max(first,h.top);
                int right = std::min(width,h.right+pad), bottom = std::min(end,h.bottom);
                if (right>x && bottom>y) target({x,y,right-x,bottom-y},op,i);
            }
        };
        regions(view.sheet->links,Op::Follow,8);
        regions(view.sheet->pictures,Op::Illustration,0);
        int third = width/3;
        if (view.previous) target({0,first,third,end-first},Op::Previous,0);
        if (view.next) target({2*third,first,third,end-first},Op::Next,0);
        target({third,first,third,end-first},Op::Menu,0);
    }
};
}
