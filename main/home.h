#pragma once
#include <algorithm>
#include "books/library.h"
#include "edition_reader.h"
#include "reader.h"
#include "typefaces.h"
#include "navigation.h"
#include "theme.h"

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

    std::string editionTitle() const {
        if (!issue->paired) return "Pair with Edition";
        if (issue->storage) return "Sync";
        if (issue->article) return issue->article->title;
        if (issue->directory) {
            auto page=issue->offset/Issue::feedRows+1;
            auto count=(issue->feeds.size()+Issue::feedRows-1)/Issue::feedRows;
            return count>1 ? "Feeds   /   "+std::to_string(page)+" of "+std::to_string(count) : "Feeds";
        }
        if (issue->front && issue->contents==News::None) {
            auto brief=issue->brief();
            if (brief && !brief->title.empty() && (!issue->paper || issue->paper->date.empty() ||
                brief->title.find(issue->paper->date)==std::string::npos))
                return brief->title;
            return "Front page";
        }
        if (!issue->front && issue->scope=="all" && issue->stories.empty() && issue->feeds.empty() && !issue->paper)
            return "Open the paper";
        return edition_ui::headingFor(*issue).title;
    }

    const Session* currentSession() const {
        if (!reading) return nullptr;
        if (reading->conversation) return &reading->conversation->session;
        if (auto session=reading->session(reading->listAnchor)) return session;
        return reading->sessions.empty() ? nullptr : &reading->sessions.front();
    }

    // The target is emitted with its row so an unavailable app never leaves
    // an active area behind, even when the remaining rows fill a taller panel.
    void render(auto text, auto& panel, auto target) const {
        constexpr int w = books::Sheet::width, h = books::Sheet::height;
        constexpr int g = books::sizes[0], small = books::sizes[3];
        constexpr int first = 4*g, last = h-4*g;
        constexpr int artWidth = nav::compact ? 176 : 242;
        constexpr int artLeft = w-g-artWidth;
        constexpr int left=g+12, column=artLeft-left-g/2;
        const auto& heading = ui::title(panel.theme,books::sizes[4]);
        const auto& label = Sans(small);
        const auto& strong = Sans(small,true);
        ui::masthead(panel,status);
        int count = 1 + int(book!=nullptr) + int(issue!=nullptr);
        int row = 0;
        auto app = [&](Destination to, const art::Print& print, const std::string& kicker, const char* name,
                       const std::string& title, const std::string& extra, Destination shortcut, const char* key) {
            int y = first + row*(last-first)/count;
            int bottom = first + (++row)*(last-first)/count;
            int center = (y+bottom)/2;
            ui::frame(panel,y,bottom);
            int size=key && nav::compact ? 136 : artWidth;
            int height=size*print.height/print.width;
            int keyHeight=key ? g*5/2 : 0;
            art::draw(panel,ui::icon(panel.theme,print),artLeft+(artWidth-size)/2,center-(height+keyHeight)/2,size);
            bool more = bottom-y >= 9*g && !extra.empty();
            auto lines = nav::wrap(title,label,column,nav::compact ? 2 : 3);
            int base = center - (int(lines.size())-1)*g/2 - (more ? 3*g/4 : 0);
            if (panel.theme==Theme::SnowCrash) {
                panel.fill(10,base-2*g,2*g, g);
                panel.text(strong,10,base-5*g/4,"0"+std::to_string(row),2*g,true,true);
                text(strong,left+g+10,base-5*g/4,kicker,column-g-10);
            } else text(strong,left,base-5*g/4,kicker,column);
            if (panel.theme==Theme::SnowCrash) {
                auto& titleArt=to==Destination::Books ? art::booksTitle :
                               to==Destination::Edition ? art::editionTitle : art::evenerTitle;
                art::draw(panel,titleArt,left,base-2*g/3,8*g);
            } else {
                text(heading,left,base+3*g/4,name,column);
                nav::chevron(panel,left+nav::measure(heading,name)+g/2,base+g/4,true);
            }
            int line = base+2*g;
            for (const auto& part : lines) {
                text(label,left,line,part,column);
                line+=g+2;
            }
            if (more) text(panel.theme==Theme::DiamondAge ? Serif(small,false,true) : label,
                           left,line+g/3,extra,column);
            // The illustration always opens the app. Reserve the lower
            // right corner for a shortcut only when its key is visible.
            target(to,0,y,key ? artLeft : w,bottom-y);
            if (key) {
                int top=center+(height-keyHeight)/2;
                int split=std::min(top,bottom-4*small);
                ui::key(panel,artLeft,top,artWidth,keyHeight,key);
                target(to,artLeft,y,w-artLeft,split-y);
                target(shortcut,artLeft,split,w-artLeft,bottom-split);
            }
        };
        if (book) app(Destination::Books,art::books,resumeBook ? "CONTINUE" : book->title.empty() ? "LIBRARY" : "RECENT","Books",
                      book->title.empty() ? "Open your library" : book->title,book->detail,
                      Destination::Library,resumeBook ? "Library" : nullptr);
        if (issue) {
            auto paper = issue->paper.get();
            auto sectionCount = paper ? std::to_string(std::count_if(paper->sections.begin(),paper->sections.end(),
                [](const Section& item){ return item.kind=="topic"; })) : "";
            app(Destination::Edition,art::edition,paper && !paper->date.empty() ? paper->date : "NEWSPAPER","Edition",
                editionTitle(),
                !paper ? "" : sectionCount + (sectionCount=="1" ? " section" : " sections"),
                Destination::Sections,paper && issue->paired && !issue->storage && !issue->busy &&
                sectionCount!="0" ? "Sections" : nullptr);
        }
        const Session* recent=currentSession();
        bool projects=reading && reading->section==Operation::Projects;
        bool switchList=reading && reading->paired && !reading->busy && !reading->picker &&
                        !reading->conversation && (!reading->sessions.empty() || projects);
        app(Destination::Evener,art::evener,recent && recent->group==Operation::Attention && !recent->offline ?
            "NEEDS YOU" : "SESSIONS","Evener",recent ? recent->title :
            projects ? "Projects" : reading && reading->paired ? "Live and projects" : "Pair with your Hub",
            recent ? recent->project + (recent->reason.empty() ? "" : "    /    "+recent->reason) : "",
            projects ? Destination::Live : Destination::Projects,switchList ? (projects ? "Live" : "Projects") : nullptr);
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
