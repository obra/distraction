#pragma once
#include "controls.h"
#include "../reading_drawer.h"

namespace books {
struct Typography {
    static constexpr bool compact = ReadingPage::compact;
    static constexpr int left = compact ? 18 : 30;
    static constexpr int width = Sheet::width-2*left;
    static constexpr int height = compact ? 62 : 80;

    static constexpr int lip(Drawer drawer) {
        return drawer==Drawer::Quick ? (compact ? 492 : 840) : (compact ? 214 : 420);
    }

    // Show the passage below an opening illustration, cutting between
    // lines so the preview preserves the current page's glyphs and gray mask.
    static void preview(auto& panel, const Sheet& page, int first, bool notice, Drawer drawer) {
        int rows = lip(drawer)-(compact ? 66 : 121)-16-(notice ? 40 : 0);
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
        if (rows>0) panel.sheet(page,first,compact ? 66 : 121,rows);
    }

    static void draw(auto& panel, const Format& f, bool edition, Drawer drawer, bool immersive, auto label, auto choice) {
        constexpr Bounds done = compact ? Bounds{410,2,126,60} : Bounds{504,14,154,80};
        choice(Op::Read,0,done,"Done",true);
        const int top=lip(drawer);
        choice(Op::Read,0,{0,done.y+done.h,Sheet::width,top-done.y-done.h},"",false);
        evener::ui::drawer(panel,top);
        const bool quick=drawer==Drawer::Quick;
        const bool page=drawer==Drawer::Page;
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
            row(Op::Leading,"Line space",y,f.leading,{"Tight","Normal","Open"});
        };
        auto sizesRow=[&] {
            int sizeY = quick ? (compact ? 536 : 902) : (compact ? 530 : 827);
            constexpr int sizeWidth = compact ? 80 : 92;
            constexpr int sizeLeft = left+width-5*sizeWidth;
            label({left,sizeY,sizeLeft-left,height},"Size");
            evener::ui::rail(panel,sizeLeft,sizeY,5*sizeWidth,height,5);
            // Display the strikes in increasing order, keeping their saved IDs.
            constexpr int order[] = {3,0,1,2,4};
            for (int i=0; i<5; ++i)
                choice(Op::Size,order[i],{sizeLeft+sizeWidth*i,sizeY,sizeWidth,height},
                       std::to_string(sizes[order[i]]),f.size==order[i]);
        };
        if (quick) {
            sizesRow();
            spacing(compact ? 613 : 1002);
            int more=compact ? 692 : 1110;
            choice(Op::Page,size_t(Drawer::Type),{left,more,width/2,height},"All type",false);
            choice(Op::Page,size_t(Drawer::Page),{left+width/2,more,width/2,height},"Page layout",false);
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
            // Show both margins together even on a page whose opening
            // picture or short last paragraph hides the vertical change.
            if (immersive) {
                int x=done.x-66;
                panel.fill(x,7,40,50);
                panel.fill(x+2,9,36,46,false);
                int h=5+3*f.margin, v=5+4*f.verticalMargin;
                for (int y=v;y<50-v;y+=5) panel.fill(x+h,7+y,40-2*h,2);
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
        for (size_t i=0; i<readingFaces.size(); ++i)
            choice(Op::Face,i,{left+faceWidth*int(i),faces,faceWidth,height},
                   i ? readingFaces[i] : "Serif",f.font==readingFaces[i]);
        sizesRow();
        if constexpr (compact) {
            choice(Op::Weight,!f.heavier,{left,608,width/2,height},"Darker fonts",f.heavier);
            choice(Op::Smooth,!f.smooth,{left+width/2,608,width/2,height},"Anti-aliasing",f.smooth);
        } else row(Op::Weight,"Ink",953,f.heavier,{"Regular","Darker"});
        spacing(compact ? 686 : 1079);
    }
};
}
