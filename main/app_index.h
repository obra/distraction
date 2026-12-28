#pragma once
#include "home.h"
#include "session_activity.h"

namespace evener {
struct Shortcut {
    Destination to;
    Operation op=Operation::None;
    std::string ref{};
};

struct AppIndex {
    static constexpr int width=nav::width, top=nav::bar, height=nav::compact ? 294 : 468;
    static constexpr int small=ui::em, text=books::sizes[0];
    const Home& page;

    // The ribbon marks the open volume. Each fore-edge tab skips straight
    // to its index, independently of the place saved by the main title.
    template<class Item>
    void volumes(auto& panel,Item current,auto target,auto jump) const {
        constexpr int row=height/3, left=nav::inset, size=row-18;
        constexpr int column=left+size+12, edge=width-(nav::compact ? 134 : 168);
        auto volume=[&](Item item,int i,const art::Print& icon,const char* name,
                        const std::string& entry,Destination to,const char* tab) {
            int y=top+i*row;
            if (i) ui::separator(panel,left,y,edge-left-5);
            art::draw(panel,icon,left,y+(row-size*icon.height/icon.width)/2,size);
            if (current==item) {
                panel.fill(left,y,18,32);
                for (int k=0;k<7;++k) panel.fill(left+8-k,y+25+k,2*k+2,1,false);
                ui::lozenge(panel,left+9,y+11,4,false);
            }
            auto& face=Serif(books::sizes[1],true);
            int end=tab ? edge : width-left;
            int base=y+(nav::compact ? 38 : 51);
            panel.text(face,column,base,name,end-column-10);
            if (tab) {
                for (int x=column+nav::measure(face,name)+12;x<edge-6;x+=9) panel.fill(x,base-5,2,2);
                int first=y+9;
                ui::plate(panel,edge,first,width-edge+12,row-18,14);
                ui::plate(panel,edge+3,first+3,width-edge+12,row-24,12,false);
                ui::plate(panel,edge+6,first+6,width-edge+12,row-30,10);
                panel.text(Serif(small,true),edge+6,y+row/2+small/3,tab,width-edge-6,true,true);
                jump(Shortcut{to},edge,y,width-edge,row);
            }
            for (auto& line:nav::wrap(entry,Serif(small,false,true),end-column-10,nav::compact ? 1 : 2)) {
                base+=small+8;
                panel.text(Serif(small,false,true),column,base,line,end-column-10);
            }
            target(item,0,y,tab ? edge : width,row);
        };
        ui::rule(panel,nav::inset,top,width-2*nav::inset);
        auto& issue=*page.issue;
        auto& hub=*page.reading;
        auto recent=page.currentSession();
        bool projects=hub.section==Operation::Projects;
        bool sections=issue.paired && !issue.storage && !issue.busy && issue.paper &&
            std::any_of(issue.paper->sections.begin(),issue.paper->sections.end(),
                        [](auto& s){return s.kind=="topic";});
        bool browse=hub.paired && !hub.busy && !hub.picker && !hub.conversation &&
                    (projects || !hub.sessions.empty());
        volume(Item::Books,0,art::books,"Books",page.book->title.empty() ? "Your library" : page.book->title,
               Destination::Library,page.resumeBook ? "Library" : nullptr);
        volume(Item::Edition,1,art::edition,"Edition",page.editionTitle(),
               Destination::Sections,sections ? "Sections" : nullptr);
        volume(Item::Evener,2,art::evener,"Evener",recent ? recent->title : projects ? "Projects" :
               hub.paired ? "Live sessions" : "Pair with your Hub",
               projects ? Destination::Live : Destination::Projects,browse ? (projects ? "Live" : "Projects") : nullptr);
        ui::rule(panel,nav::inset,top+height,width-2*nav::inset);
    }

    // The switcher never infers unseen counts or a session relationship.
    // Reuse only a loaded Live batch and bind the callout to its actual ref.
    template<class Item>
    void console(auto& panel,Item current,auto target,auto jump) const {
        constexpr int third=width/3, apps=nav::compact ? 93 : 152;
        constexpr int status=top+apps, rail=top+height-(nav::compact ? 72 : 100);
        panel.fill(0,top,width,apps);
        auto app=[&](Item item,int i,const art::Print& label) {
            int x=i*third;
            if (i) panel.fill(x,top+12,2,apps-24,false);
            int size=third-2*nav::inset;
            int y=top+(apps-size*label.height/label.width)/2;
            art::draw(panel,label,x+nav::inset,y,size,false);
            if (item==current) panel.fill(x+third/3,top+apps-15,third/3,5,false);
            target(item,x,top,third,apps);
        };
        app(Item::Books,0,art::booksTitle);
        app(Item::Edition,1,art::editionTitle);
        app(Item::Evener,2,art::evenerTitle);
        const auto& hub=*page.reading;
        bool ready=hub.paired && !hub.busy && !hub.pending && !hub.picker && !hub.conversation;
        bool live=ready && hub.section==Operation::Live && !hub.sessions.empty();
        const Session* lead=nullptr;
        if (live) for (auto& row:hub.sessions) {
            if (row.offline || row.ref.empty()) continue;
            if (!lead || row.group<lead->group ||
                (row.group==lead->group && row.activity.question && !lead->activity.question)) lead=&row;
        }
        if (lead) {
            int unit=nav::compact ? 5 : 8;
            int x=nav::inset+16*unit, w=width-x-nav::inset;
            activity::mask(panel,*lead,nav::inset+unit,(rail+status-11*unit)/2,unit);
            auto& a=lead->activity;
            auto caption=lead->group==Operation::Attention ? "NEEDS YOU" :
                         lead->group==Operation::Working ? "WORKING" :
                         lead->group==Operation::Waiting ? "WAITING" : "IDLE";
            int tag=nav::measure(Sans(small,true),caption)+22;
            int y=status+small+13;
            ui::plate(panel,x,y-small-4,tag,small+10,7);
            panel.text(Sans(small,true),x,y-1,caption,tag,true,true);
            panel.text(Sans(small),x+tag+12,y,lead->project,w-tag-36);
            nav::chevron(panel,width-nav::inset-12,y-8,true);
            const auto& main=a.question && !lead->preview.empty() ? lead->preview :
                             !a.task.empty() ? a.task : lead->title;
            auto& face=Sans(text,true);
            bool progress=a.total || !activity::signals(a,w).empty();
            for (auto& line:nav::wrap(main,face,w,nav::compact ? 2 : 3)) {
                y+=text+6;
                panel.text(face,x,y,line,w);
            }
            int end=progress ? rail-2*small : rail;
            if (main!=lead->title && y+small+12<end)
                panel.text(Sans(small),x,y+small+6,lead->title,w);
            if (progress && y+small+12<rail) activity::progress(panel,a,x,rail-small,w);
            jump(Shortcut{Destination::Evener,Operation::Open,lead->ref},0,status,width,rail-status);
        } else {
            bool filtered=ready && hub.section!=Operation::Live;
            auto label=hub.conversation ? hub.conversation->session.title :
                       !hub.paired ? "Pair with Evener" : hub.busy ? "Opening sessions…" :
                       hub.section==Operation::Projects ? "Projects" : filtered ? "Resume Evener" :
                       live ? "Sessions offline" : "Open live sessions";
            int end=filtered || live ? rail : top+height;
            ui::key(panel,0,status,width,end-status,label);
            target(Item::Evener,0,status,width,end-status);
            if (filtered) {
                ui::key(panel,0,rail,width,top+height-rail,"All live sessions");
                jump(Shortcut{Destination::Live},0,rail,width,top+height-rail);
            }
        }
        if (!live) return;
        auto key=[&](Operation op,int i,const char* label) {
            int n=std::count_if(hub.sessions.begin(),hub.sessions.end(),[&](auto& s){return s.group==op;});
            auto name=op==Operation::Live ? std::string("Refresh") : std::to_string(n)+" "+(op==Operation::Attention && n==1 ? "needs you" : label);
            ui::key(panel,i*third,rail,third,top+height-rail,name);
            jump(Shortcut{Destination::Evener,op},i*third,rail,third,top+height-rail);
        };
        key(Operation::Attention,0,"need you");
        key(Operation::Working,1,"working");
        key(Operation::Live,2,"");
    }
};
}
