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
