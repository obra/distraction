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

    static constexpr int columns=3;
    static constexpr int width=Sheet::width/columns;
    static constexpr int top=evener::nav::bar;
    static constexpr int bottom=ReadingPage::compact ? Sheet::height-76 : 1087;
    static constexpr int height=(bottom-top)/(View::contentsPerPage/columns);

    static void contents(auto& panel,const View& view,auto target) {
        namespace nav=evener::nav;
        constexpr int em=sizes[3],wide=Sheet::width;
        auto parent=view.spread==Spread::Pages ? "Chapters" : view.spread==Spread::Page ? "Pages" :
                    view.spread==Spread::Picture ? "Pictures" : "Book";
        int label=nav::measure(ui::title(panel.theme,ui::em),parent);
        int back=std::max(nav::parentWidth,nav::inset+(ReadingPage::compact ? 23 : 27)+label+10);
        // A non-immersive sheet already reserves the bars. Preserve every
        // text pixel when inspecting it, including the real reading size.
        int top=view.enlarged() ? ReadingPage::header : PageImages::top;
        int bottom=view.enlarged() ? ReadingPage::footer : PageImages::bottom;
        int foot=Sheet::height-bottom;
        const auto& caption=view.spread==Spread::Pages ? evener::Serif(em) : ui::title(panel.theme,em);
        const auto& digits=evener::Sans(em,true);
        bool chapters=view.spread==Spread::Chapters, pictures=view.spread==Spread::Pictures;
        auto button=[&](Op op,int x,int y,int w,int h,const std::string& label,bool active=false) {
            nav::choice(panel,x,y,w,h,label,active);
            target(op,x,y,w,h,0);
        };
        auto count=std::to_string(view.offset+1);
        if (!view.enlarged() && view.rows.size()>1)
            count+="–"+std::to_string(view.offset+view.rows.size());
        count+=" of "+std::to_string(view.total);
        nav::parent(panel,parent,back);
        target(chapters || pictures ? Op::Read : Op::Up,0,0,back,top,0);
        ui::rule(panel,nav::inset,top-4,wide-2*nav::inset);
        ui::rule(panel,nav::inset,bottom,wide-2*nav::inset);
        if (view.enlarged()) {
            constexpr int arrow=em*3;
            if (view.previous) {
                nav::chevron(panel,back+em,top/2,false);
                target(Op::Previous,back,0,arrow,top,0);
            }
            panel.text(digits,back+arrow,top/2+em/3,count,wide-back-3*arrow,true);
            if (view.next) {
                nav::chevron(panel,wide-2*arrow+em,top/2,true);
                target(Op::Next,wide-2*arrow,0,arrow,top,0);
            }
            button(Op::Read,wide-arrow,0,arrow,top,"Book");
            if (view.proof) {
                if (!view.sample) {
                    panel.sheet(*view.proof,top,top,bottom-top);
                } else {
                    const auto& larger=*view.sample;
                    int y=top+(bottom-top-larger.height)/2;
                    printPage(panel,larger,(wide-larger.width)/2,y);
                    panel.text(caption,nav::inset,top+(y-top)/2+em/3,view.subject,wide-2*nav::inset,true);
                }
                target(Op::ReadHere,0,top,wide,bottom-top,0);
            } else panel.text(caption,0,Sheet::height/2,view.error,wide,true);
            button(Op::ReadHere,0,bottom,wide/2,foot,"Read here");
            button(Op::Keep,wide/2,bottom,wide/2,foot,view.held.empty() ? "Keep open" : "Replace held",true);
            return;
        }
        if (chapters || pictures) {
            int end=wide-em*4,mid=(end+back)/2;
            if (chapters) nav::choice(panel,back,0,mid-back,top,"Chapters",true);
            else button(Op::Up,back,0,mid-back,top,"Chapters");
            button(Op::Pictures,mid,0,end-mid,top,"Pictures",pictures);
            button(Op::ContentsView,end,0,wide-end,top,view.chapterGrid ? "List" : "Minis");
        } else {
            panel.text(ui::title(panel.theme,em),back,top/2+em/3,view.subject,wide-2*back,true);
            ui::key(panel,wide-back,0,back,top,"Read start");
            target(Op::ReadHere,wide-back,0,back,top,0);
        }
        if (!view.total) {
            panel.text(caption,0,Sheet::height/2,"No pictures in this book",wide,true);
            return;
        }
        constexpr int step=width-2*em;
        if (view.previous) button(Op::Previous,0,bottom,step,foot,"Previous");
        if (view.next) button(Op::Next,wide-step,bottom,step,foot,"Next");
        auto hint=chapters ? (view.chapterGrid ? "Choose a chapter to explore" : "Choose a chapter to read") :
                  pictures ? "Tap a picture to enlarge" : "Tap a page to preview";
        if (view.previous || view.next) {
            auto unit=chapters ? "Chapters " : pictures ? "Pictures " : "Pages ";
            if (nav::measure(digits,unit+count)<wide-2*step) count=unit+count;
            panel.text(digits,step,bottom+foot/2+em/3,count,wide-2*step,true);
        } else panel.text(evener::Sans(em),0,bottom+foot/2+em/3,view.error.empty() ? hint : view.error,wide,true);
        for (int i=0;i<int(view.rows.size());++i) {
            const auto& row=view.rows[i];
            auto number=std::to_string(view.offset+i+1);
            if (!view.chapterGrid && (chapters || pictures)) {
                constexpr int full=Sheet::width, inset=nav::inset, indent=inset+3*em;
                constexpr int span=full-indent-inset-2*em;
                int y=top+i*(bottom-top)/View::contentsPerPage;
                int end=top+(i+1)*(bottom-top)/View::contentsPerPage;
                int center=(y+end)/2;
                if (i) ui::separator(panel,inset,y,full-2*inset);
                if (row.recent) ui::lozenge(panel,inset,center,8);
                panel.text(digits,inset,center+em/3,number,3*em,true);
                auto lines=nav::wrap(row.title,caption,span,2);
                int baseline=center+em/3-(lines.size()==2 ? (em+4)/2 : 0);
                for (const auto& line:lines) {
                    panel.text(caption,indent,baseline,line,span);
                    baseline+=em+4;
                }
                nav::chevron(panel,full-inset-em,center,true);
                target(Op::Select,0,y,full,end-y,size_t(i));
                continue;
            }
            bool strip=pictures && view.total<=3;
            int x=strip ? 0 : i%columns*width;
            int y=top+(strip ? i : i/columns)*height;
            int left=x+(width-MiniPage::width)/2;
            int first=y+(strip ? (height-MiniPage::height)/2 : ReadingPage::compact ? 9 : 13);
            if (strip && i) ui::separator(panel,nav::inset,y,wide-2*nav::inset);
            if (i>=columns && !ReadingPage::compact) ui::separator(panel,x+12,y,width-24);
            if (row.recent) {
                panel.fill(left-6,first-6,MiniPage::width+12,MiniPage::height+12);
                ui::lozenge(panel,left-19,first+12,8);
            }
            if (row.opening) printPage(panel,*row.opening,left,first);
            else ui::symbol(panel,art::contents,x+width/2-22,first+MiniPage::height/2,44);
            // Keep the chapter heading visible and isolate the number from dark artwork.
            constexpr int badge=em+8;
            int span=std::max(badge,nav::measure(digits,number)+10);
            int tab=left-2, base=first+MiniPage::height+2;
            panel.fill(tab,base-badge-3,span+3,badge+3,false);
            ui::plate(panel,tab,base-badge,span,badge,4);
            panel.text(digits,tab,base-badge/2+em/3,number,span,true,true);
            if (strip) {
                constexpr int space=wide-width-2*em;
                auto lines=nav::wrap(row.title,caption,space,4);
                int baseline=y+height/2+em/3-(int(lines.size())-1)*(em+5)/2;
                for (const auto& line:lines) {
                    panel.text(caption,width,baseline,line,space);
                    baseline+=em+5;
                }
                nav::chevron(panel,wide-nav::inset-em/2,y+height/2,true);
                target(Op::Select,0,y,wide,height,size_t(i));
                continue;
            }
            int baseline=base+em+(ReadingPage::compact ? 4 : 8);
            for (const auto& line:nav::wrap(row.title,caption,width-12,ReadingPage::compact ? 1 : 2)) {
                panel.text(caption,x+6,baseline,line,width-12,true);
                baseline+=em+3;
            }
            target(chapters ? Op::Explore : Op::Select,x,y,width,height,size_t(i));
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
