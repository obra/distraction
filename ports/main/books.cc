#include "desk.h"
#include "books/controls.h"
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
        if (view==View::Edition) {
            if (!newsType.smooth || !newspaper.predict(screen,*edition->view(),pocketlink::online())) return false;
        } else {
            auto next=book.prediction();
            if (!next.sheet || next.sheet->gray.empty()) return false;
            clear();
            bookPage(&next);
        }
        finishPage(!immersive && canSwitch());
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
        if (action==Op::Shelf && !bookView.index.active) {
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
            if (action!=Op::ToggleMark) menu=false;
            if (action==Op::Next || action==Op::Previous) saveAt=now+2000;
            else if (action!=Op::Read) bookmark();
        }
        if (bookView.mode==Mode::Type && !bookView.fontReady)
            note="Using Source Serif fallback";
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
    title=bookView.mode==Mode::Contents ? "Contents" : bookView.mode==Mode::Marks ?
          (bookView.removingMark ? "Remove which?" : "Bookmarks") :
          bookView.mode==Mode::Fonts ? "Typeface" : bookView.folder.empty() ? "Library" : bookView.folder;
    for (size_t i=0;i<bookView.rows.size();++i) {
        auto& row=bookView.rows[i];
        add(row.title,[this,i]{bookAction(Op::Select,i);},row.detail);
    }
    if (items.empty() && note.empty() && !bookView.index.active)
        note=bookView.mode==Mode::Marks ? "No bookmarks yet." : "No books here.";
}

void Desk::bookControl(books::Request request) {
    switch (request.op) {
        case Op::Menu: menu=true; focus=0; break;
        case Op::Shelf: show(View::Library); break;
        case Op::Type: origin=view; show(View::Type); break;
        default: bookAction(request.op,request.index); break;
    }
}

void Desk::bookMenu() {
    title=bookView.title;
    if (!menu) return;
    books::menuItems(bookView,[&](Op op,const char* label) {
        add(label,[this,op]{bookControl({op});},op==Op::Contents ? bookView.chapter : "");
        items.back().book=op;
    });
}

void Desk::bookPage(const books::View* forecast) {
    const auto& page=forecast ? *forecast : bookView;
    // Staging the next frame must leave the displayed page's links active.
    if (!forecast) readingTargets.clear();
    if (page.mode==Mode::Illustration) {
        screen.sheet(*page.sheet);
        return;
    }
    auto controls=forecast && immersive ? Bars{} : bars();
    nav::VisibleRows area{controls.first(),controls.end()};
    if (immersive && !controls.hidden()) area.trim(*page.sheet);
    screen.sheet(*page.sheet,area.first,area.first,area.end-area.first);
    auto label=[&](books::Bounds b,const std::string& name,bool strong) {
        screen.text(Sans(labelSize,strong),b.x+5,b.y+b.h/2+9,name,b.w-10,true);
    };
    auto target=[&](books::Bounds b,Op op,size_t index) {
        if (!forecast) readingTargets.push_back({{b.x,b.y,b.w,b.h,{}},{op,index}});
    };
    books::ReadingPage::draw(screen,page,note,area.first,area.end,label,target);
#ifdef EEGO_A4_TURN_SETTINGS
    if (screen.night) {
        // Invert illustrations here so they retain their original tone
        // when finishPage inverts the whole page. Leave the cache intact.
        for (const auto& pic:page.sheet->pictures)
            for (int y=std::max(pic.top,area.first);y<std::min(pic.bottom,area.end);++y)
                for (int x=std::max(pic.left,0);x<std::min(pic.right,books::Sheet::width);++x)
                    pixel(x,y,!(page.sheet->ink[y*books::Sheet::stride+x/8] & (128>>(x%8))));
    }
#endif
}

bool Desk::bookHit(Input tap,bool activate) {
    if (bookView.mode==Mode::Illustration) {
        if (tap.key==Key::Down || tap.key==Key::Right) bookAction(Op::Next);
        else if (tap.key==Key::Up || tap.key==Key::Left) bookAction(Op::Previous);
        else bookAction(Op::Read);
        return true;
    }
    for (auto& [hit,request]:readingTargets) {
        if (!hit.contains(tap)) continue;
        if (!activate) return request.op==Op::Follow || request.op==Op::Illustration;
        bookControl(request);
        return true;
    }
    return false;
}
}
