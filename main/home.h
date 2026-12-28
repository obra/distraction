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
        constexpr int last=h-4*g;
        const auto& label = Sans(small);
        const auto& strong = Sans(small,true);
        bool desktop=panel.theme==Theme::Apple, console=panel.theme==Theme::SnowCrash;
        int first=ui::masthead(panel,status);
        int count = 1 + int(book!=nullptr) + int(issue!=nullptr);
        int row = 0;
        if (desktop) {
            // Use a two-pixel stipple so the desktop stays visible at panel density.
            for (int y=first;y<last;y+=3)
                for (int x=y%2*3;x<w;x+=6) panel.fill(x,y,2,2);
            panel.fill(0,last,w,3);
        } else if (console) {
            panel.fill(0,first,w,last-first);
        }
        auto app = [&](Destination to, const art::Print& print, const std::string& kicker, const char* name,
                       const std::string& title, const std::string& extra, Destination shortcut, const char* key) {
            int y = first + row*(last-first)/count;
            int bottom = first + (++row)*(last-first)/count;
            auto& symbol=ui::icon(panel.theme,print);
            if (console) {
                // The primary station spans the deck. The other two are
                // independent keys, each with a separate jump pad below it.
                bool pad=count==3 && row>1;
                int x=pad && row==3 ? w/2 : 0, span=pad ? w/2 : w;
                if (count==3) {
                    int middle=first+(last-first)*2/5;
                    if (pad) y=middle;
                    bottom=pad ? last : middle;
                }
                int split=bottom-(key ? 4*small : 0);
                int left=x+g, width=span-2*g;
                auto& letters=to==Destination::Books ? art::booksTitle :
                              to==Destination::Edition ? art::editionTitle : art::evenerTitle;
                int size=pad ? 0 : std::min(bottom-y-24,6*g);
                int column=pad ? width : width-6*g;
                int center=pad ? (y+split)/2 : (y+bottom)/2;
                int top=std::max(y+18,center-(pad ? 4*g : 5*g/2));
                panel.fill(x+5,y+3,span-10,3,false);
                if (pad && row==3) panel.fill(x-1,y,2,bottom-y-10,false);
                ui::slashes(panel,x+span-53,y+3,12,4,false);
                panel.fill(left,top,2*g,g+2,false);
                panel.text(strong,left,top+g*4/5,"0"+std::to_string(row),2*g,true);
                panel.text(strong,left+2*g+9,top+g*4/5,kicker,column-2*g-9,false,true);
                art::draw(panel,letters,left,top+3*g/2,std::min(8*g,column),false);
                int line=top+4*g;
                int limit=std::max(1,((pad ? split : bottom)-line+g-6)/(g+2));
                for (auto& part:nav::wrap(title,label,column,std::min(5,limit))) {
                    panel.text(label,left,line,part,column,false,true);
                    line+=g+2;
                }
                if (!extra.empty() && line+4<center+(pad ? (split-y)/2 : (bottom-y)/2))
                    panel.text(strong,left,line+4,extra,column,false,true);
                if (!pad) {
                    int side=7*g;
                    int artSize=std::min(size,split-y-28);
                    art::draw(panel,symbol,x+span-(side+artSize)/2,y+(split-y-artSize)/2,artSize,false);
                    target(to,x,y,span-side,bottom-y);
                    target(to,x+span-side,y,side,split-y);
                    left=x+span-side;
                    width=side;
                } else target(to,x,y,span,split-y);
                if (key) {
                    ui::plate(panel,left+8,split+10,width-16,4*small-22,12,false);
                    panel.text(strong,left,split+2*small+small/3,key,width,true);
                    target(shortcut,left,split,width,bottom-split);
                }
                return;
            }

            int middle=(y+bottom)/2;
            int offset=desktop ? ((row-1)%3+1)*g/2 : 0;
            int edge=desktop ? w-2*g+offset : w-g;
            int left=offset+g;
            int actionWidth=nav::compact ? 150 : 180;
            if (desktop) {
                int top=y+g/3, height=bottom-y-2*g/3;
                panel.fill(offset+5,top+5,edge-offset,height);
                panel.fill(offset,top,edge-offset,height);
                panel.fill(offset+3,top+3,edge-offset-6,height-6,false);
                ui::stripes(panel,left-8,edge-g+8,top+g,name);
                panel.fill(offset,top+2*g,edge-offset,2);
                middle+=g;
            }
            int size=std::min(bottom-y-(desktop ? 4*g : g),nav::compact ? 112 : (desktop ? 128 : 172));
            art::draw(panel,symbol,left,middle-size/2,size);
            left+=size+g/2;
            int right=edge-(key ? actionWidth : g/2);
            int split=desktop ? (nav::compact ? middle-2*g : bottom-3*g-10)
                              : (nav::compact ? y+80 : middle-3*g/2);
            if (desktop) {
                auto& headline=Sans(nav::compact ? small : g,true);
                int span=nav::compact ? right-left : edge-left-g/2;
                auto lines=nav::wrap(title,headline,span,2);
                int base=middle-(int(lines.size())-1)*(g+4)/2;
                bool more=!extra.empty() && bottom-y>=10*g;
                if (!nav::compact) base-=g;
                text(label,left,base-g/4,kicker,right-left);
                int line=base+g;
                for (const auto& part:lines) {
                    text(headline,left,line,part,span);
                    line+=g+4;
                }
                if (more) text(label,left,bottom-2*g,extra,right-left);
                if (key) ui::key(panel,right,nav::compact ? middle-2*g : bottom-4*g,actionWidth,
                                 nav::compact ? 4*g : 3*g,key);
            } else {
                auto& heading=Serif(books::sizes[2],true);
                int base=middle-(nav::compact ? g : 2*g);
                if (row>1) ui::separator(panel,g,y,w-2*g);
                if (!nav::compact) text(Serif(small,false,true),left,base-3*g/2,kicker,edge-left);
                text(heading,left,base,name,right-left);
                int lead=left+nav::measure(heading,name)+14;
                if (key) {
                    for (int x=lead;x<right-4;x+=10) panel.fill(x,base-6,3,3);
                    ui::key(panel,right,base-2*g,actionWidth,3*g,key);
                }
                int line=split+g;
                for (auto& part:nav::wrap(title,Serif(g),edge-left,nav::compact ? 2 : 3)) {
                    text(Serif(g),left,line,part,edge-left);
                    line+=g+5;
                }
                if (line+8<bottom-g/2 && (!extra.empty() || nav::compact))
                    text(Serif(small,false,true),left,line+6,extra.empty() ? kicker : extra,edge-left);
            }
            if (!key) target(to,0,y,w,bottom-y);
            else {
                target(to,0,y,right,bottom-y);
                if (desktop) {
                    target(to,right,y,w-right,split-y);
                    target(shortcut,right,split,w-right,bottom-split);
                } else {
                    target(to,right,split,w-right,bottom-split);
                    target(shortcut,right,y,w-right,split-y);
                }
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
