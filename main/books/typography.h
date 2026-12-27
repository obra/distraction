#pragma once
#include "controls.h"

namespace books {
struct Typography {
    static constexpr bool compact = ReadingPage::compact;
    static constexpr int left = compact ? 18 : 30;
    static constexpr int width = Sheet::width-2*left;
    static constexpr int height = compact ? 62 : 80;

    // Show the passage below an opening illustration, cutting between
    // lines so the preview preserves the current page's glyphs and gray mask.
    static void preview(auto& panel, const Sheet& page, int first, bool notice) {
        int rows = compact ? (notice ? 142 : 178) : 294;
        for (const auto& picture : page.pictures)
            if (picture.top<first+rows && picture.bottom+rows<Sheet::height)
                first = std::max(first,picture.bottom);
        rows = std::min(rows,Sheet::height-first-1);
        if (rows<=0) return;
        auto ink = page.ink.begin()+(first+rows)*Sheet::stride;
        while (rows>(compact ? 76 : 218) && std::any_of(ink,ink+Sheet::stride,[](uint8_t b){return b!=0;})) {
            ink -= Sheet::stride;
            --rows;
        }
        panel.sheet(page,first,compact ? 66 : 121,rows);
    }

    static void draw(auto& panel, const Format& f, bool edition, bool page, bool immersive, auto label, auto choice) {
        constexpr Bounds done = compact ? Bounds{410,2,126,60} : Bounds{504,14,154,80};
        choice(Op::Read,0,done,"Done",true);
        constexpr int preset = compact ? 258 : 482;
        // Tap the sample to return to that passage from either style tab.
        choice(Op::Read,0,{0,compact ? 66 : 121,Sheet::width,compact ? 178 : 294},"",false);
        const char* presets[] = {"Compact","Classic","Open"};
        for (int i=0; i<3; ++i) {
            bool selected = adjusted(f,{Op::Preset,size_t(i)},edition)==f;
            choice(Op::Preset,i,{left+i*width/3,preset,width/3,height},presets[i],selected);
        }
        constexpr int tabs = compact ? 328 : 586;
        evener::ui::rail(panel,left,tabs,width,height,2);
        for (int i=0; i<2; ++i)
            choice(Op::Page,i,{left+i*width/2,tabs,width/2,height},i ? "Page" : "Type",page==i);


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
        if (page) {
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
        constexpr int sizeY = compact ? 530 : 827, sizeWidth = compact ? 80 : 92;
        constexpr int sizeLeft = left+width-5*sizeWidth;
        label({left,sizeY,sizeLeft-left,height},"Size");
        evener::ui::rail(panel,sizeLeft,sizeY,5*sizeWidth,height,5);
        // Display the strikes in increasing order, keeping their saved IDs.
        constexpr int order[] = {3,0,1,2,4};
        for (int i=0; i<5; ++i)
            choice(Op::Size,order[i],{sizeLeft+sizeWidth*i,sizeY,sizeWidth,height},
                   std::to_string(sizes[order[i]]),f.size==order[i]);
        if constexpr (compact) {
            choice(Op::Weight,!f.heavier,{left,608,width/2,height},"Darker fonts",f.heavier);
            choice(Op::Smooth,!f.smooth,{left+width/2,608,width/2,height},"Anti-aliasing",f.smooth);
        } else row(Op::Weight,"Ink",953,f.heavier,{"Regular","Darker"});
        row(Op::Leading,"Line space",compact ? 686 : 1079,f.leading,{"Tight","Normal","Open"});
    }
};
}
