#pragma once
#include <algorithm>
#include "books/library.h"
#include "edition.h"
#include "reader.h"
#include "typefaces.h"
#include "navigation.h"

namespace evener {
enum class Destination { Books, Edition, Evener, Settings, Receive, Sleep };

struct Home {
    struct RecentBook {
        std::string title, detail;
        void remember(const books::View& book) {
            if (!book.title.empty()) {
                title = book.title;
                detail = book.chapter;
                if (book.pages) {
                    if (!detail.empty()) detail += "    /    ";
                    detail += "Page " + std::to_string(book.page+1) + " of " + std::to_string(book.pages);
                }
            } else if (!book.rows.empty() && book.rows.front().recent) {
                if (title != book.rows.front().title) detail = book.rows.front().detail;
                title = book.rows.front().title;
            }
        }
    };

    const RecentBook* book;
    const Issue* issue;
    const Reading* reading;
    std::string status;
    std::string notice{};
    bool readOnly=false;

    // The target is emitted with its row so an unavailable app never leaves
    // an active area behind, even when the remaining rows fill a taller panel.
    void render(auto text, auto& panel, auto target) const {
        auto fill = [&](int x,int y,int w,int h){ panel.fill(x,y,w,h); };
        constexpr int w = books::Sheet::width, h = books::Sheet::height;
        constexpr int g = books::sizes[0], small = books::sizes[3];
        constexpr int first = 4*g, last = h-4*g;
        const auto& heading = Serif(books::sizes[2],true);
        const auto& label = Sans(small);
        const auto& strong = Sans(small,true);
        text(heading,g,3*g,"Distraction",w-9*g);
        int right = plus_font::MeasureText(label,status.data(),status.size()).width;
        text(label,w-g-std::min(right,7*g),3*g-3,status,7*g);
        fill(g,first,w-2*g,4);
        int count = 1 + int(book!=nullptr) + int(issue!=nullptr);
        int row = 0;
        auto app = [&](Destination to, const std::string& kicker, const char* name,
                       const std::string& title, const std::string& extra) {
            int y = first + row*(last-first)/count;
            if (row) fill(g,y,w-2*g,1);
            int bottom = first + (++row)*(last-first)/count;
            bool more = bottom-y >= 9*g && !extra.empty();
            int center = (y+bottom)/2;
            int base = center - (more ? g : 0);
            int width = w-4*g;
            text(strong,g,base-5*g/4,kicker,width);
            text(heading,g,base+g/2,name,width);
            text(label,g,base+2*g,title,width);
            if (more) text(label,g,base+13*g/4,extra,width);
            nav::chevron(panel,w-2*g,center,true);
            target(to,0,y,w,bottom-y);
        };
        if (book) app(Destination::Books,"LIBRARY","Books",
                      book->title.empty() ? "Open your library" : book->title,book->detail);
        if (issue) {
            auto paper = issue->paper.get();
            auto brief = issue->front ? issue->brief() : nullptr;
            auto headline = issue->article ? issue->article->title : brief ? brief->title : "";
            auto sectionCount = paper ? std::to_string(std::count_if(paper->sections.begin(),paper->sections.end(),
                [](const Section& item){ return item.kind=="topic"; })) : "";
            app(Destination::Edition,paper && !paper->date.empty() ? paper->date : "NEWSPAPER","Edition",
                !issue->paired ? "Pair with Edition" : headline.empty() ? "Open the paper" : headline,
                !paper ? "" : sectionCount + (sectionCount=="1" ? " section" : " sections"));
        }
        const Session* recent = reading && reading->conversation ? &reading->conversation->session :
                                reading && !reading->sessions.empty() ? &reading->sessions.front() : nullptr;
        app(Destination::Evener,"SESSIONS","Evener",recent ? recent->title :
            reading && reading->paired ? "Live and projects" : "Pair with your Hub",
            recent ? recent->project + (recent->reason.empty() ? "" : "    /    "+recent->reason) : "");
        fill(g,last,w-2*g,3);
        if (!notice.empty()) text(label,g,last+g,notice,w-2*g);
        auto utility = [&](Destination to, const std::string& name, bool end) {
            int width = plus_font::MeasureText(strong,name.data(),name.size()).width;
            text(strong,end ? w-g-width : g,h-3*g/2,name,w/2-g);
            target(to,end ? w/2 : 0,last,w/2,h-last);
        };
        utility(Destination::Settings,"Settings",false);
        if (readOnly) {
            const std::string name="Read-only";
            int size=plus_font::MeasureText(label,name.data(),name.size()).width;
            text(label,w-g-size,h-3*g/2,name,size);
        } else if (book) utility(Destination::Receive,"Receive files",true);
        else utility(Destination::Sleep,"Sleep now",true);
    }
};
}
