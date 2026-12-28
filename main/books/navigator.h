#pragma once
#include "controls.h"
#include "../illustration.h"

namespace books {
namespace art = evener::art;
namespace ui = evener::ui;

// A chapter is the unit with exact page boundaries. Sample the strip once
// on tap, so a jump never requests the pages between here and the target.
struct PageDial {
    static constexpr int side=2*ui::em, width=Sheet::width-2*side;
    static constexpr int top=ReadingPage::compact ? 656 : 1040;

    static size_t destination(int x,size_t pages) {
        int step=std::clamp(x-side,0,width);
        return pages<2 ? 0 : (uint64_t(step)*(pages-1)+width/2)/width;
    }

    static void draw(auto& panel,const View& view) {
        constexpr int margin=evener::nav::inset, center=Sheet::height-(ReadingPage::compact ? 37 : 54);
        constexpr int baseline=top+ui::em+11;
        ui::rule(panel,margin,top,Sheet::width-2*margin);
        if (!enabled(view)) {
            panel.text(evener::Sans(ui::em),margin,(Sheet::height+top)/2+ui::em/3,
                       view.error.empty() ? view.title : view.error,Sheet::width-2*margin,true);
            return;
        }
        auto counter=std::to_string(view.page+1)+" / "+std::to_string(view.pages);
        auto& label=evener::Sans(ui::em,true);
        int span=evener::nav::measure(label,counter);
        panel.text(label,margin,baseline,"Jump in chapter",Sheet::width-2*margin-span);
        panel.text(label,Sheet::width-margin-span,baseline,counter,span);
        int knob=side+int(uint64_t(width)*view.page/(view.pages-1));
        int ticks=std::min<size_t>(view.pages-1,40);
        if (panel.theme==evener::Theme::DiamondAge) {
            panel.fill(side,center-3,width,2);
            panel.fill(side,center+2,width,2);
            for (int i=0;i<=ticks;++i) {
                int x=side+width*i/ticks;
                ui::lozenge(panel,x,center,i%5==0 || i==ticks ? 7 : 4);
            }
            // A cut in the ruler keeps the white notch clear of its ticks.
            panel.fill(knob-11,center-12,22,28,false);
            ui::ribbon(panel,knob-9,center-12);
            panel.fill(knob-15,center-18,30,3);
            return;
        }
        for (int i=0;i<=ticks;++i) {
            int h=i%5==0 ? 14 : 7;
            panel.fill(side+width*i/ticks-1,center-h,2,h*2);
        }
        ui::slider(panel,side,side+width,center,knob,false);
    }

    static bool enabled(const View& view) { return view.pages>1 && view.error.empty(); }
};

inline void spine(auto& panel,int x,int center,const Row& item) {
    constexpr int w=ReadingPage::compact ? 44 : 62, h=w*4/3;
    if (item.folder) {
        art::draw(panel,art::folder,x,center-w/2,w);
        return;
    }
    int y=center-h/2;
    panel.fill(x,y,w,h);
    panel.fill(x+3,y+3,w-6,h-9,false);
    panel.fill(x+8,y+3,2,h-9);
    panel.fill(x+4,y+h-4,w-6,2,false);
    // A typographic bookplate stays recognizable even when a card has no covers.
    int size=w-20;
    if (panel.theme==evener::Theme::SnowCrash)
        ui::slashes(panel,x+14,center-12,18,(size-4)/10);
    else if (panel.theme==evener::Theme::DiamondAge) {
        ui::lozenge(panel,x+14+size/2,center-3,size/2);
        ui::lozenge(panel,x+14+size/2,center-3,size/4,false);
    } else art::draw(panel,art::rosette,x+14,center-size/2-3,size);
    panel.fill(x+14,y+8,size,2);
    panel.fill(x+14,y+h-13,size,2);
}

struct PageImages {
    static void printPage(auto& panel,const auto& image,int left,int first) {
        int w=image.width,h=image.height;
        panel.fill(left+4,first+4,w+2,h+2);
        panel.fill(left-2,first-2,w+4,h+4);
        panel.fill(left,first,w,h,false);
        if (image.ink.empty()) return;
        for (int j=0;j<h;++j) {
            auto row=image.ink.data()+j*image.stride;
            int run=0;
            for (int i=0;i<=w;++i) {
                if (i<w && (row[i/8] & (128>>(i%8)))) continue;
                if (i>run) panel.fill(left+run,first+j,i-run,1);
                run=i+1;
            }
        }
    }

    // The two aspect ratios use the same six entries and paging boundaries.
    static constexpr int columns=ReadingPage::compact ? 3 : 2;
    static constexpr int width=Sheet::width/columns;
    static constexpr int top=evener::nav::bar;
    static constexpr int bottom=ReadingPage::compact ? Sheet::height-76 : 1087;
    static constexpr int height=(bottom-top)/(6/columns);

    static void contents(auto& panel,const View& view,auto target) {
        namespace nav=evener::nav;
        ui::key(panel,nav::cancelLeft,0,nav::parentWidth,top,view.chapterGrid ? "List" : "Minis");
        target(Op::ContentsView,nav::cancelLeft,0,nav::parentWidth,top,0);
        if (!view.chapterGrid) return;
        constexpr int em=sizes[3], pitch=em+3;
        const auto& caption=ui::title(panel.theme,em);
        for (int i=0;i<int(view.rows.size());++i) {
            const auto& row=view.rows[i];
            int x=i%columns*width,y=top+(i/columns)*height;
            auto number=std::to_string(view.offset+i+1);
            int span=std::clamp(nav::measure(evener::Sans(em,true),number)+10,em+10,width-MiniPage::width-12);
            int left=x+std::max((width-MiniPage::width)/2,span+5);
            int first=y+(ReadingPage::compact ? 37 : 13);
            if (i>=columns) ui::separator(panel,x+12,y,width-24);
            if (row.recent) panel.fill(left-6,first-6,MiniPage::width+12,MiniPage::height+12);
            if (row.opening) printPage(panel,*row.opening,left,first);
            else ui::symbol(panel,art::contents,x+width/2-22,first+MiniPage::height/2,44);
            int tab=left-span;
            ui::plate(panel,tab,first+9,span,em+14,5);
            panel.text(evener::Sans(em,true),tab,first+16+em*5/6,number,span,true,true);
            if (row.recent) ui::lozenge(panel,tab+span/2,first+em+40,8);
            int baseline=first+MiniPage::height+em+(ReadingPage::compact ? 20 : 9);
            for (const auto& line:nav::wrap(row.title,caption,width-18,ReadingPage::compact ? 3 : 2)) {
                panel.text(caption,x+9,baseline,line,width-18,true);
                baseline+=pitch;
            }
            target(Op::Select,x,y,width,height,size_t(i));
        }
    }
};

inline void menuIcon(auto& panel,Op op,int x,int center) {
    constexpr int size=ui::em+10;
    if (op==Op::Type) {
        panel.text(evener::Serif(ui::em,true),x-4,center+ui::em/3,"Aa",size+8,true);
        return;
    }
    auto& symbol=op==Op::Contents ? art::contents : op==Op::ToggleMark ? art::bookmark :
                 op==Op::Marks ? art::layers : op==Op::Return ? art::returnTo : art::shelf;
    ui::symbol(panel,symbol,x,center,size);
}
}
