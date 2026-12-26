#include "desk.h"
#include <new>

namespace folio {
using namespace evener;
using namespace pocketboard;
using books::Mode;
using books::Op;

void Desk::prepareTurn(bool textOnly) {
    if (view==View::Books && !menu && bookView.mode==Mode::Reading && dragging==Edge::Off)
        book.prepare(textOnly);
    if (view==View::Edition && reading() && dragging==Edge::Off)
        newspaper.prepare();
}

bool Desk::prepareAhead(size_t distance,bool (*stop)()) {
    return view==View::Books && paging() && dragging==Edge::Off && book.prepareAhead(distance,stop);
}

bool Desk::drawPrediction() {
    if (!paging() || dragging!=Edge::Off) return false;
    try {
        if (view==View::Edition)
            return newsType.smooth && newspaper.predict(screen,*edition->view(),pocketlink::online());
        auto next=book.prediction();
        if (!next.sheet || next.sheet->gray.empty()) return false;
        clear();
        page(&next);
        return true;
    } catch (const std::bad_alloc&) {
        // Speculative drawing must never force a turn or advance progress.
        return false;
    }
}

void Desk::bookmark() {
    saveAt=0;
    if (!bookView.title.empty() && !save("books",book.progress()))
        note="Could not save reading progress.";
}

void Desk::bookAction(Op action,size_t index,std::span<const bool> turns) {
    try {
        if (action==Op::Shelf) {
            // Release the previous chapter, glyph cache and open card file
            // before opening up to six publications for shelf metadata.
            bookView={};
            book.release();
            auto batch=takeArrivals();
            for (auto it=batch.files.rbegin();it!=batch.files.rend();++it) book.received(*it);
            bookView=book.catalog(card() ? root : "",load("books"),bookType,immersive);
        } else bookView=book.act({action,index},turns);
        note=bookView.error;
        if (bookView.mode!=Mode::Type) focus=0;
        if (bookView.mode==Mode::Reading) {
            if (view==View::Library) show(View::Books);
            menu=false;
            if (action==Op::Next || action==Op::Previous) saveAt=now+2000;
            else if (action!=Op::Read) bookmark();
        }
        if (bookView.mode==Mode::Type && !bookView.fontReady)
            note="Font unavailable. Using Source Serif.";
        if (bookType!=bookView.format) {
            bookType=bookView.format;
            if (bookView.mode==Mode::Type) {
                auto stored=books::ReadingSettings(bookType);
                if (!save("bookType",std::string(reinterpret_cast<char*>(&stored),sizeof(stored))))
                    note="Could not save style.";
                bookmark();
            }
        }
    } catch (const std::bad_alloc&) {
        // The A4 shares 8 MiB of PSRAM with the network. A large book can
        // exhaust it mid-chapter, before there is a complete position to save.
        bookView={};
        book.release();
        saveAt=0;
        show(View::Home);
        note="Not enough memory for this book.";
    }
}

bool Desk::bookList() const {
    return view==View::Library ||
           (view==View::Books && (bookView.mode==Mode::Contents || bookView.mode==Mode::Marks)) ||
           (view==View::Type && origin==View::Books && bookView.mode==Mode::Fonts);
}

bool Desk::bookMore(bool forward) {
    if (!(forward ? bookView.next : bookView.previous)) return false;
    bookAction(forward ? Op::Next : Op::Previous);
    return true;
}

void Desk::library() {
    title=bookView.mode==Mode::Contents ? "Contents" : bookView.mode==Mode::Marks ? "Bookmarks" :
          bookView.mode==Mode::Fonts ? "Typeface" : bookView.folder.empty() ? "Library" : bookView.folder;
    for (size_t i=0;i<bookView.rows.size();++i) {
        auto& row=bookView.rows[i];
        add(row.title,[this,i]{bookAction(Op::Select,i);},row.detail);
    }
    if (items.empty() && note.empty())
        note=bookView.mode==Mode::Marks ? "No bookmarks yet." : "No books here.";
}

void Desk::bookMenu() {
    title=bookView.title;
    if (!menu) return;
    add("Contents",[this]{bookAction(Op::Contents);},bookView.chapter);
    add(bookView.marked ? "Remove bookmark" : "Bookmark this page",[this]{bookAction(Op::ToggleMark);});
    add("Bookmarks",[this]{bookAction(Op::Marks);});
    if (bookView.canReturn) add("Return to passage",[this]{bookAction(Op::Return);});
    add("Back to library",[this]{show(View::Library);});
}

void Desk::bookPage(const books::View& b,Bars area) {
    if (b.mode==Mode::Illustration) {
        screen.sheet(*b.sheet);
        return;
    }
    screen.sheet(*b.sheet,area.first(),area.first(),area.end()-area.first());
    if (!area.header) return;
    auto count=std::to_string(b.page+1)+" / "+std::to_string(b.pages);
    screen.text(Sans(labelSize,true),18,39,note.empty() ? (b.page ? b.chapter : b.title) : note,screen.width-164);
    screen.text(Sans(labelSize),screen.width-150,39,count,132,true);
    if (b.marked) screen.fill(screen.width-16,0,10,40);
    int w=screen.width-36;
    screen.fill(18,56,w,1);
    screen.fill(18,54,uint64_t(w)*(b.section*b.pages+b.page+1)/(b.sections*b.pages),4);
}

bool Desk::bookHit(Input tap,bool activate) {
    if (bookView.mode==Mode::Illustration) {
        bookAction(Op::Read);
        return true;
    }
    if (tap.key!=Key::Tap) return false;
    auto hit=[&](const std::vector<books::Hit>& regions,Op action) {
        for (size_t i=0;i<regions.size();++i) {
            auto& r=regions[i];
            if (tap.x>=r.left && tap.x<r.right && tap.y>=r.top && tap.y<r.bottom) {
                if (activate) bookAction(action,i);
                return true;
            }
        }
        return false;
    };
    return hit(bookView.sheet->links,Op::Follow) || hit(bookView.sheet->pictures,Op::Illustration);
}
}
