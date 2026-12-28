#pragma once
#include "books/navigator.h"
#include <cstdlib>
#include <fstream>
#include <iostream>

// Exercise the normal Books controls on a disposable card. Only save
// private page images if the caller provided an explicit output path.
inline bool checkContents(auto view,auto tap,auto turn,const std::vector<uint8_t>& pixels,const std::string& card) {
    using namespace books;
    constexpr bool small=ReadingPage::compact;
    constexpr int width=Sheet::width;
    auto fail=[](const char* step,size_t entry=0) {
        std::cerr<<"Contents check failed at "<<step<<" (entry "<<entry<<")\n";
        return false;
    };
    auto open=[&] {
        return tap(width-38,32) && tap(80,small ? 232 : 568) &&
               view().mode==Mode::Contents && view().chapterGrid;
    };
    if (view().mode!=Mode::Reading || !view().sheet) return fail("open book");
    auto origin=view().sheet;
    if (!open() || !view().total || view().sheet!=origin) return fail("contents");
    auto save=[&](std::string suffix) {
        auto path=std::getenv("DISTRACTION_CONTENTS_PROOF");
        if (!path) return true;
        std::ofstream out(path+suffix,std::ios::binary);
        out<<"P4\n"<<width<<" "<<Sheet::height<<"\n";
        out.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
        return bool(out);
    };
    if (!save("")) return fail("proof");
    if (!tap(width-66,33) || view().chapterGrid || !tap(width-66,33) || !view().chapterGrid ||
        !tap(47,30) || view().mode!=Mode::Reading || view().sheet!=origin || !open()) return fail("list and close");
    auto total=view().total;
    constexpr size_t group=9;
    while (view().previous) if (!turn(false)) return fail("first group");
    bool walked=false;
    constexpr int foot=Sheet::height-33;
    constexpr int swap=small ? 210 : 255;
    for (size_t i=0;i<total;++i) {
        auto slot=i%group;
        if (i && !slot && !turn(true)) return fail("next group",i+1);
        if (view().offset!=i-slot || view().rows.size()!=std::min(group,total-view().offset))
            return fail("group",i+1);
        auto mini=view().rows[slot].opening;
        if (!mini || mini->ink.empty()) return fail("missing page",i+1);
        int column=slot%3,row=slot/3;
        int x=column*PageImages::width+PageImages::width/2,y=PageImages::top+row*PageImages::height;
        auto original=view().sheet;
        if (!tap(x,y+88) || view().spread!=Spread::Pages || view().sheet!=original ||
            view().rows.empty() || !view().rows.front().opening || view().rows.front().opening->ink!=mini->ink)
            return fail("chapter pages",i+1);
        if (!walked && view().total>9) {
            if (!save(".pages.pbm") || !turn(true) || view().offset!=9 || !tap(92,180) ||
                view().spread!=Spread::Page || view().offset!=9 || !view().proof || !save(".detail.pbm"))
                return fail("enlarge",i+1);
            auto held=view().proof;
            if (!tap(45,29) || view().offset!=9 || !tap(92,180) ||
                !tap(width*3/4,foot) || view().sheet!=original || view().held.empty() ||
                !tap(swap,30) || view().sheet->ink!=held->ink) return fail("hold page",i+1);
            if (!open() || !tap(x,y+88) || view().spread!=Spread::Pages || view().offset!=9 ||
                !tap(45,29) || !tap(45,29) || view().mode!=Mode::Reading || view().sheet->ink!=held->ink)
                return fail("return to held page group",i+1);
            if (!turn(false)) return fail("turn held",i+1);
            auto moved=view().sheet;
            if (!save(".turn.pbm") || !tap(swap,30)) return fail("tap swap after turn",i+1);
            if (view().sheet->ink!=original->ink) return fail("original passage",i+1);
            if (!tap(swap,30) || view().sheet->ink!=moved->ink) return fail("turned passage",i+1);
            if (!tap(swap,30) || !tap(width-38,30) || !tap(width/2,30)) return fail("tap release",i+1);
            if (!view().held.empty()) return fail("release page",i+1);
            if (!open()) return fail("reopen after swap",i+1);
            while (view().offset<i-slot) if (!turn(true)) return fail("resume group");
            walked=true;
        } else if (!tap(45,29) || view().spread!=Spread::Chapters || view().offset!=i-slot)
            return fail("chapters back",i+1);
        if (!tap(x,y+PageImages::height-26) || view().spread!=Spread::Pages)
            return fail("caption opens pages",i+1);
        // Swapping between sections can evict and re-render the departure page.
        if (!view().sheet || view().sheet->ink!=original->ink) return fail("preview moved passage",i+1);
        if (!tap(width-88,33) ||
            view().mode!=Mode::Reading || !view().sheet || !view().canReturn) return fail("jump",i+1);
        MiniPage landed;
        landed.reduce(*view().sheet);
        if (landed.ink!=mini->ink) return fail("page mismatch",i+1);
        if (!open() || view().offset!=i-slot || slot>=view().rows.size() || !view().rows[slot].recent)
            return fail("current chapter",i+1);
    }
    if (view().next) return fail("last group");
    while (view().previous) if (!turn(false)) return fail("previous group");
    if (view().offset || !tap(47,30) || view().mode!=Mode::Reading ||
        !tap(47,30) || view().mode!=Mode::Reading) return fail("return");
    if (total>=group) {
        if (!open()) return fail("reopen");
        while (view().previous) if (!turn(false)) return fail("first group");
        auto ninth=view().rows.at(group-1).opening;
        if (!tap(width-66,33) || view().chapterGrid || view().offset ||
            !tap(width/2,PageImages::bottom-32) || view().mode!=Mode::Reading || !view().sheet)
            return fail("last list row");
        MiniPage landed;
        landed.reduce(*view().sheet);
        if (!ninth || ninth->ink!=landed.ink) return fail("list destination");
        if (!tap(width-38,32) || !tap(80,small ? 232 : 568) || view().chapterGrid ||
            !tap(width-66,33) || !view().chapterGrid || !tap(47,30)) return fail("remember list");
    }
    if (!open() || !tap(small ? 387 : 450,32) || view().spread!=Spread::Pictures ||
        !save(".pictures.pbm")) return fail("pictures");
    size_t images=view().total;
    auto place=view().sheet;
    for (size_t i=0;i<images;++i) {
        if (!i && !tap(80,173)) return fail("open picture");
        if (i && !turn(true)) return fail("next picture",i+1);
        if (view().spread!=Spread::Picture || !view().proof || view().proof->pictures.empty() ||
            view().sheet!=place || view().offset!=i) return fail("picture preview",i+1);
        if (!i && !save(".picture.pbm")) return fail("picture proof");
    }
    if (images) {
        auto target=view().proof->pictures.front().target;
        if (!tap(width*3/4,foot) || view().sheet!=place || !tap(swap,30) ||
            view().sheet->pictures.empty() || view().sheet->pictures.front().target!=target ||
            !save(".held.pbm") || !tap(swap,30) || view().sheet->ink!=place->ink) return fail("held picture");
        if (!open() || !tap(small ? 387 : 450,32) || !tap(80,173)) return fail("reopen pictures");
        auto file=view().proof->pictures.front().target;
        if (!tap(width/4,foot) || view().mode!=Mode::Reading ||
            std::none_of(view().sheet->pictures.begin(),view().sheet->pictures.end(),
                         [&](auto& pic){ return pic.target==file; })) return fail("image source page");
    }
    Library reopened;
    reopened.catalog(card,{});
    reopened.act({Op::Select,0});
    reopened.act({Op::Select,0});
    auto cached=reopened.act({Op::Contents});
    if (cached.total!=total || reopened.miniatureHits()!=cached.rows.size()) return fail("card cache");
    std::cout<<"Books: "<<images<<" pictures, "<<reopened.miniatureHits()<<" cold-start hits; deep page swap "
             <<(walked ? "passed" : "no long chapter")<<".\n";
    std::cout<<"Books: "<<total<<" chapter openings matched the selected pages on "<<width
             <<"px. List, side keys, close and return passed.\n";
    return true;
}
