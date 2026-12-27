#pragma once
#include <algorithm>
#include "books/library.h"
#include "edition.h"
#include "reader.h"
#include "typefaces.h"
#include "navigation.h"
#include "illustration.h"

namespace evener {
enum class Destination { Books, Edition, Evener, Settings, Receive, Sleep, Library, Sections, Projects, Live };

struct Home {
    struct RecentBook {
        std::string title, detail;
        void remember(const books::View& book) {
            if (!book.title.empty()) {
                title = book.title;
                detail = book.chapter;
                if (book.pages) {
                    detail = std::to_string(book.page+1)+" / "+std::to_string(book.pages)+
                             (detail.empty() ? "" : "    "+detail);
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
    bool readOnly=false, resumeBook=false;

    // The target is emitted with its row so an unavailable app never leaves
    // an active area behind, even when the remaining rows fill a taller panel.
    void render(auto text, auto& panel, auto target) const {
        auto fill = [&](int x,int y,int w,int h){ panel.fill(x,y,w,h); };
        constexpr int w = books::Sheet::width, h = books::Sheet::height;
        constexpr int g = books::sizes[0], small = books::sizes[3];
        constexpr int first = 4*g, last = h-4*g;
        constexpr int artWidth = nav::compact ? 176 : 242;
        constexpr int artLeft = w-g-artWidth;
        constexpr int column = artLeft-2*g;
        const auto& heading = Serif(books::sizes[4],true);
        const auto& label = Sans(small);
        const auto& strong = Sans(small,true);
        art::draw(panel,art::rosette,g,g,2*g);
        text(heading,7*g/2,5*g/2,"Distraction",w-11*g);
        int right = std::min(nav::measure(label,status),7*g);
        text(label,w-g-right,5*g/2-3,status,right);
        fill(g,first-6,w-2*g,4);
        fill(g,first+2,w-2*g,1);
        int count = 1 + int(book!=nullptr) + int(issue!=nullptr);
        int row = 0;
        auto app = [&](Destination to, const art::Print& print, const std::string& kicker, const char* name,
                       const std::string& title, const std::string& extra, Destination shortcut, const char* key) {
            int y = first + row*(last-first)/count;
            if (row) fill(g,y,w-2*g,1);
            int bottom = first + (++row)*(last-first)/count;
            int center = (y+bottom)/2;
            int size=key && nav::compact ? 136 : artWidth;
            int height=size*print.height/print.width;
            int keyHeight=key ? g*5/2 : 0;
            art::draw(panel,print,artLeft+(artWidth-size)/2,center-(height+keyHeight)/2,size);
            bool more = bottom-y >= 9*g && !extra.empty();
            auto lines = nav::wrap(title,label,column,nav::compact ? 2 : 3);
            int base = center - (int(lines.size())-1)*g/2 - (more ? 3*g/4 : 0);
            text(strong,g,base-5*g/4,kicker,column);
            text(heading,g,base+3*g/4,name,column);
            nav::chevron(panel,g+nav::measure(heading,name)+g/2,base+g/4,true);
            int line = base+2*g;
            for (const auto& part : lines) {
                text(label,g,line,part,column);
                line+=g+2;
            }
            if (more) text(label,g,line+g/3,extra,column);
            // The engraving and its key form one secondary target. Keep
            // the entire row for the app until the shortcut can be used.
            target(to,0,y,key ? artLeft : w,bottom-y);
            if (key) {
                ui::key(panel,artLeft,center+(height-keyHeight)/2,artWidth,keyHeight,key);
                target(shortcut,artLeft,y,w-artLeft,bottom-y);
            }
        };
        if (book) app(Destination::Books,art::books,resumeBook ? "CONTINUE" : book->title.empty() ? "LIBRARY" : "RECENT","Books",
                      book->title.empty() ? "Open your library" : book->title,book->detail,
                      Destination::Library,resumeBook ? "Library" : nullptr);
        if (issue) {
            auto paper = issue->paper.get();
            auto brief = issue->front ? issue->brief() : nullptr;
            auto headline = issue->article ? issue->article->title : brief ? brief->title : "";
            auto sectionCount = paper ? std::to_string(std::count_if(paper->sections.begin(),paper->sections.end(),
                [](const Section& item){ return item.kind=="topic"; })) : "";
            app(Destination::Edition,art::edition,paper && !paper->date.empty() ? paper->date : "NEWSPAPER","Edition",
                !issue->paired ? "Pair with Edition" : headline.empty() ? "Open the paper" : headline,
                !paper ? "" : sectionCount + (sectionCount=="1" ? " section" : " sections"),
                Destination::Sections,paper && issue->paired && !issue->storage && !issue->busy &&
                sectionCount!="0" ? "Sections" : nullptr);
        }
        const Session* recent = reading && reading->conversation ? &reading->conversation->session :
                                reading && !reading->sessions.empty() ? &reading->sessions.front() : nullptr;
        bool projects=reading && reading->section==Operation::Projects;
        bool switchList=reading && reading->paired && !reading->busy && !reading->picker &&
                        !reading->conversation && (!reading->sessions.empty() || projects);
        app(Destination::Evener,art::evener,recent && recent->group==Operation::Attention && !recent->offline ?
            "NEEDS YOU" : "SESSIONS","Evener",recent ? recent->title :
            projects ? "Projects" : reading && reading->paired ? "Live and projects" : "Pair with your Hub",
            recent ? recent->project + (recent->reason.empty() ? "" : "    /    "+recent->reason) : "",
            projects ? Destination::Live : Destination::Projects,switchList ? (projects ? "Live" : "Projects") : nullptr);
        fill(g,last,w-2*g,3);
        if (!notice.empty()) text(label,g,last+g,notice,w-2*g);
        auto utility = [&](Destination to, const art::Print& symbol, const std::string& name, bool end) {
            int width = plus_font::MeasureText(strong,name.data(),name.size()).width;
            int x=end ? w-g-width-2*g : g;
            int mid=h-2*g+(notice.empty() ? 0 : g/2);
            art::draw(panel,symbol,x,mid-2*g/3,4*g/3);
            text(strong,x+2*g,mid+small/3,name,width);
            target(to,end ? w/2 : 0,last,w/2,h-last);
        };
        utility(Destination::Settings,art::settings,"Settings",false);
        if (readOnly) {
            const std::string name="Read-only";
            int size=plus_font::MeasureText(label,name.data(),name.size()).width;
            text(label,w-g-size,h-2*g+small/3+(notice.empty() ? 0 : g/2),name,size);
        } else if (book) utility(Destination::Receive,art::receive,"Receive files",true);
        else utility(Destination::Sleep,art::moon,"Sleep now",true);
    }
};
}
