#pragma once
#include "books/navigator.h"
#include <cstdlib>
#include <fstream>
#include <iostream>

// Exercise the normal Books controls on a disposable card. Only save
// private page images if the caller provided an explicit output path.
inline bool checkContents(auto view,auto tap,auto turn,const std::vector<uint8_t>& pixels) {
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
    if (auto path=std::getenv("DISTRACTION_CONTENTS_PROOF")) {
        std::ofstream out(path,std::ios::binary);
        out<<"P4\n"<<width<<" "<<Sheet::height<<"\n";
        out.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
        if (!out) return fail("proof");
    }
    if (!tap(width-66,33) || view().chapterGrid || !tap(width-66,33) || !view().chapterGrid ||
        !tap(47,30) || view().mode!=Mode::Reading || view().sheet!=origin || !open()) return fail("list and close");
    auto total=view().total;
    constexpr size_t group=9;
    while (view().previous) if (!turn(false)) return fail("first group");
    for (size_t i=0;i<total;++i) {
        auto slot=i%group;
        if (i && !slot && !turn(true)) return fail("next group",i+1);
        if (view().offset!=i-slot || view().rows.size()!=std::min(group,total-view().offset))
            return fail("group",i+1);
        auto mini=view().rows[slot].opening;
        if (!mini || mini->ink.empty()) return fail("missing page",i+1);
        int column=slot%3,row=slot/3;
        if (!tap(column*PageImages::width+PageImages::width/2,PageImages::top+row*PageImages::height+96) ||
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
    }
    std::cout<<"Books: "<<total<<" chapter openings matched the selected pages on "<<width
             <<"px. List, side keys, close and return passed.\n";
    return true;
}
