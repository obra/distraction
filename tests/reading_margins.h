#pragma once
#include "books/layout.h"
#include <cassert>

inline void checkMargins(books::Publication& book) {
    using namespace books;
    Chapter chapter;
    auto& block = chapter.blocks.emplace_back();
    for (int i=0; i<100; ++i) block.text += "One wave follows another. ";
    block.marks.assign(block.text.size(),Reference);
    chapter.links.push_back({0,0,block.text.size(),"#waves"});
    Layout layout;
    layout.fullPage = true;
    int previousBaseline = 0;
    size_t previousEnd = block.text.size();
    for (int vertical : {0,1,2}) {
        layout.compose(chapter,{.margin=0,.verticalMargin=vertical});
        const auto& lines = layout.pages.front().lines;
        int inset = Layout::contentTop(true,vertical);
        assert(lines.front().y > previousBaseline && lines.back().y < Sheet::height-inset);
        previousBaseline = lines.front().y;
        assert(lines.back().end < previousEnd);
        previousEnd = lines.back().end;
        Location bookmark{0,0,1000};
        const auto& here = layout.pages[layout.pageAt(bookmark)].lines;
        assert(here.front().first <= bookmark.byte && here.back().end >= bookmark.byte);
        auto page = layout.render(book,chapter,0);
        assert(!page->links.empty());
        for (auto& link : page->links)
            assert(link.top >= inset && link.bottom <= Sheet::height-inset);
    }
    layout.compose(chapter,{.margin=2,.verticalMargin=2});
    assert(layout.pages.front().lines.back().end < previousEnd);
    layout.fullPage = false;
    layout.compose(chapter,{});
    auto standard = layout.render(book,chapter,0);
    layout.compose(chapter,{.verticalMargin=2});
    assert(layout.render(book,chapter,0)->ink == standard->ink);
}
