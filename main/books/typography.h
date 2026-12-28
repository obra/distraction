#pragma once
#include "controls.h"
#include "specimen.h"
#include "../reading_drawer.h"

namespace books {
struct Typography {
    static constexpr bool compact = ReadingPage::compact;
    static constexpr int left = compact ? 18 : 30;
    static constexpr int width = Sheet::width-2*left;
    static constexpr int height = compact ? 62 : 80;

    static constexpr int sampleTop=compact ? 66 : 121;
    static constexpr int sampleBottom=compact ? 390 : 690;
    static int top(const Format& f) { return sampleTop+36+Layout::contentTop(true,f.verticalMargin); }
    static int bottom(const Format& f) { return sampleBottom-20-Layout::contentTop(true,f.verticalMargin); }

    // Use the starting position to choose a grip. Snapping on lift produces
    // one reflow, even when a long drag crosses both detents.
    static Request drag(int x,int y,int dx,int dy,const Format& f) {
        int mid=(sampleTop+sampleBottom)/2;
        Op op;
        int current, delta;
        if (x<Sheet::width/4 || x>=Sheet::width*3/4) {
            if (std::abs(dx)<2*std::abs(dy)) return {};
            op=Op::Margin;
            current=f.margin;
            delta=x<Sheet::width/2 ? dx : -dx;
        } else {
            if (std::abs(dy)<2*std::abs(dx)) return {};
            bool edge=y<top(f)+22 || y>bottom(f)-22;
            op=edge ? Op::VerticalMargin : Op::Leading;
            current=edge ? f.verticalMargin : f.leading;
            delta=edge && y>mid ? -dy : dy;
        }
        if (std::abs(delta)<24) return {};
        int steps=std::abs(delta)>=(compact ? 96 : 120) ? 2 : 1;
        int value=std::clamp(current+(delta>0 ? steps : -steps),0,2);
        if (value==current) return {};
        return {op,size_t(value)};
    }

    static void guides(auto& panel,const Format& f,int inset) {
        int first=top(f)-9, last=bottom(f)+5, mid=Sheet::width/2;
        for (int y:{first,last}) {
            for (int x=inset-6;x<Sheet::width-inset;x+=10) panel.fill(x,y,5,1);
            evener::ui::plate(panel,mid-32,y-5,64,11,5);
            for (int d=-1;d<=1;++d) panel.fill(mid+d*6-1,y-3,2,7,false);
        }
        for (int side:{-1,1}) {
            int edge=side<0 ? inset-6 : Sheet::width-inset+6;
            panel.fill(edge,first,2,last-first);
            int x=edge-side*46, y=sampleTop+15;
            panel.fill(std::min(edge,x),y,46,2);
            panel.fill(edge,y,2,first-y);
            evener::ui::plate(panel,x-22,y-11,44,23,6);
            for (int d:{-1,1}) for (int j=0;j<7;++j)
                panel.fill(x+d*(14-j),y-j,2,1+2*j,false);
        }
        panel.text(evener::Sans(evener::ui::em,true),mid-120,sampleTop+23,compact ? "Drag edges" : "Margins",240,true);
    }

    static constexpr int lip(Drawer drawer) {
        if (drawer==Drawer::Margins) return sampleBottom;
        return drawer==Drawer::Quick ? (compact ? 414 : 736) : (compact ? 214 : 420);
    }

    // Show the passage below an opening illustration, cutting between
    // lines so the preview preserves the current page's glyphs and gray mask.
    static void preview(auto& panel, const Sheet& page, int first, bool notice, Drawer drawer,const Format& f) {
        int startY=drawer==Drawer::Margins ? top(f) : sampleTop;
        int endY=drawer==Drawer::Margins ? bottom(f) : lip(drawer)-16;
        int rows=endY-startY-(notice ? 40 : 0);
        for (const auto& picture : page.pictures)
            if (picture.top<first+rows && picture.bottom+rows<Sheet::height)
                first = std::max(first,picture.bottom);
        auto marked=[&](int y) {
            auto ink=page.ink.begin()+y*Sheet::stride;
            return std::any_of(ink,ink+Sheet::stride,[](uint8_t b){return b!=0;});
        };
        // A plate can leave a large gap before the first line. Spend the
        // limited sample area on whole lines, including at the largest size.
        int start=first;
        while (first<Sheet::height && !marked(first)) ++first;
        first=std::max(start,first-5);
        rows=std::min(rows,Sheet::height-first);
        if (first+rows<Sheet::height)
            while (rows>0 && marked(first+rows)) --rows;
        if (rows>0) panel.sheet(page,first,startY,rows);
    }

    static void draw(auto& panel, const Format& f, bool edition, Drawer drawer, bool immersive, auto label, auto choice,int inset) {
        constexpr Bounds done = compact ? Bounds{410,2,126,60} : Bounds{504,14,154,80};
        choice(Op::Read,0,done,"Done",true);
        const int top=lip(drawer);
        choice(Op::Read,0,{0,done.y+done.h,Sheet::width,top-done.y-done.h},"",false);
        const bool quick=drawer==Drawer::Quick;
        const bool page=drawer==Drawer::Page;
        if (edition) evener::ui::drawer(panel,top);
        else {
            constexpr int h=compact ? 44 : 62;
            constexpr int span=10*evener::ui::em;
            int gap=(width-span)/2;
            panel.fill(left,top+h/2,gap,2);
            panel.fill(left+gap+span,top+h/2,gap,2);
            evener::ui::key(panel,left+gap,top,span,h,quick ? "All controls" : "Larger sample");
        }
        choice(Op::Page,size_t(quick ? Drawer::Type : Drawer::Quick),
               {0,top,Sheet::width,compact ? 44 : 62},"",false);
        constexpr int valuesLeft = compact ? 174 : 216;
        constexpr int available = left+width-valuesLeft;
        auto row = [&](Op op, const char* name, int y, int selected, std::initializer_list<const char*> values) {
            label({left,y,valuesLeft-left,height},name);
            int i = 0, w = available/int(values.size());
            evener::ui::rail(panel,valuesLeft,y,available,height,values.size());
            for (auto value : values) {
                choice(op,i,{valuesLeft+w*i,y,w,height},value,selected==i);
                ++i;
            }
        };
        auto spacing=[&](int y) {
            if (panel.theme==evener::Theme::SnowCrash) {
                label({left,y,valuesLeft-left,height},"Spacing");
                specimen::spacingKeys(panel,{valuesLeft,y,available,height},f.leading,choice);
            } else row(Op::Leading,"Line space",y,f.leading,{"Tight","Normal","Open"});
        };
        auto sizesRow=[&] {
            constexpr int sizeY = compact ? 530 : 827;
            constexpr int sizeWidth = compact ? 80 : 92;
            constexpr int sizeLeft = left+width-5*sizeWidth;
            label({left,sizeY,sizeLeft-left,height},"Size");
            evener::ui::rail(panel,sizeLeft,sizeY,5*sizeWidth,height,5);
            using specimen::order;
            for (int i=0; i<5; ++i)
                choice(Op::Size,order[i],{sizeLeft+sizeWidth*i,sizeY,sizeWidth,height},
                       std::to_string(sizes[order[i]]),f.size==order[i]);
        };
        if (quick) {
            int more=compact ? 692 : 1110;
            int start=top+(compact ? 44 : 62);
            specimen::palette(panel,f,{left,start,width,more-start},choice);
            choice(Op::Page,size_t(Drawer::Type),{left,more,width/2,height},"All type",false);
            choice(Op::Page,size_t(Drawer::Page),{left+width/2,more,width/2,height},"Page layout",false);
            return;
        }
        if (drawer==Drawer::Margins && immersive) {
            guides(panel,f,inset);
            int y=top+(compact ? 44 : 62);
            label({left,y,valuesLeft-left,height},"Spacing");
            specimen::spacingKeys(panel,{valuesLeft,y,available,height},f.leading,choice);
            y+=height;
            panel.text(evener::Sans(evener::ui::em),left,y+evener::ui::em+7,
                       compact ? "Tap a page or drag the edges" : "Tap a page below to set the margins",width,true);
            y+=evener::ui::em+12;
            choice(Op::Page,size_t(Drawer::Page),{done.x-164,done.y,156,done.h},"Layout",false);
            specimen::margins(panel,f,{left,y,width,Sheet::height-y-6},choice);
            return;
        }
        constexpr int preset = compact ? 258 : 482;
        const char* presets[] = {"Compact","Classic","Open"};
        for (int i=0; i<3; ++i) {
            bool selected = adjusted(f,{Op::Preset,size_t(i)},edition)==f;
            choice(Op::Preset,i,{left+i*width/3,preset,width/3,height},presets[i],selected);
        }
        constexpr int tabs = compact ? 328 : 586;
        evener::ui::rail(panel,left,tabs,width,height,2);
        for (int i=0; i<2; ++i)
            choice(Op::Page,i,{left+i*width/2,tabs,width/2,height},i ? "Page" : "Type",page==i);
        if (page) {
            if (immersive) {
                choice(Op::Page,size_t(Drawer::Margins),{done.x-164,done.y,156,done.h},"Margins",false);
                int x=done.x-212, y=done.y+(done.h-50)/2;
                panel.fill(x,y,40,50);
                panel.fill(x+2,y+2,36,46,false);
                int h=5+3*f.margin, v=5+4*f.verticalMargin;
                for (int i=v;i<50-v;i+=5) panel.fill(x+h,y+i,40-2*h,2);
                choice(Op::Page,size_t(Drawer::Margins),{x-8,done.y,56,done.h},"",false);
            }
            int top = immersive ? (compact ? 393 : 676) : (compact ? 406 : 692);
            int gap = immersive ? (compact ? 62 : 90) : (compact ? 70 : 103);
            row(Op::Margin,immersive ? "Left/right" : "Margins",top,f.margin,{"Slim","Normal","Wide"});
            if (immersive) {
                top += gap;
                row(Op::VerticalMargin,"Top/bottom",top,f.verticalMargin,{"Slim","Normal","Wide"});
            }
            row(Op::Justify,"Alignment",top+gap,f.justified,{"Left","Justified"});
            row(Op::Paragraph,"Paragraph",top+2*gap,f.paragraph,{"None","Small","Open"});
            row(Op::Indent,"First line",top+3*gap,f.indent,{"Flush","Indent","Deep"});
            if (!edition) row(Op::Hyphens,"Hyphens",top+4*gap,f.hyphens,{"Off","Book"});
            return;
        }

        constexpr int picker = compact ? 393 : 668, faces = compact ? 452 : 722;
        label({left,picker,valuesLeft-left,faces-picker},"Typeface");
        if (!edition) {
            bool builtIn = f.font==readingFaces[faceIndex(f.font)];
            choice(Op::Fonts,0,{valuesLeft,picker,available,faces-picker},
                   builtIn ? "Publisher & card fonts" : f.font,false);
            evener::nav::chevron(panel,left+width-18,(picker+faces)/2,true);
        }
        constexpr int faceWidth = width/readingFaces.size();
        for (size_t i=0; i<readingFaces.size(); ++i) {
            int x=left+faceWidth*int(i);
            bool selected=f.font==readingFaces[i];
            auto& face=evener::bodyFace(readingFaces[i],sizes[3]);
            if (selected) evener::ui::keyFace(panel,x+2,faces+7,faceWidth-4,height-14);
            panel.text(face,x,faces+height/2+sizes[3]/3,i ? readingFaces[i] : "Serif",faceWidth,true,selected);
            choice(Op::Face,i,{x,faces,faceWidth,height},"",selected);
        }
        sizesRow();
        if constexpr (compact) {
            choice(Op::Weight,!f.heavier,{left,608,width/2,height},"Darker fonts",f.heavier);
            choice(Op::Smooth,!f.smooth,{left+width/2,608,width/2,height},"Anti-aliasing",f.smooth);
        } else row(Op::Weight,"Ink",953,f.heavier,{"Regular","Darker"});
        spacing(compact ? 686 : 1079);
    }
};
}
