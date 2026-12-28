#pragma once
#include "home.h"
#include "session_activity.h"

namespace evener {
struct Shortcut {
    Destination to;
    Operation op=Operation::None;
    std::string ref{};
    NewsRequest news{};
};

// One release selects a live session or section. The edge is a proportional
// index of the loaded batch. The large leaf is the only way into its contents.
struct ThumbIndex {
    static constexpr int width=nav::width, top=nav::bar, inset=nav::inset;
    static constexpr int edge=width-(nav::compact ? 108 : 132);
    static constexpr int bottom=nav::compact ? 647 : 863;
    static constexpr int em=ui::em, foot=bottom-3*em;
    static constexpr int rowHeight=nav::compact ? 59 : 76;
    bool open=false;
    int peers[2]{}, related=0;
    int at=0, count=0, landing=-1;
    std::string session;
    uint64_t topic=0;

    void pull(int y) {
        *this={};
        if (y<books::Sheet::height/3) return;
        open=true;
        landing=y;
    }

    void select(int y) {
        at=std::clamp((y-top)*count/(bottom-top),0,count-1);
        session.clear();
        topic=0;
    }

    bool turn(int step) {
        int next=std::clamp(at+step,0,count-1);
        if (at==next) return false;
        at=next;
        session.clear();
        topic=0;
        return true;
    }

    static bool paperReady(const Issue& issue) {
        return issue.paired && issue.front && issue.paper && !issue.busy && !issue.storage &&
               (!issue.article || issue.contents==News::Topic);
    }

    static const char* status(const Session& s) {
        if (s.group==Operation::Attention) return "NEEDS YOU";
        if (s.group==Operation::Working) return "WORKING";
        return s.group==Operation::Waiting ? "WAITING" : "IDLE";
    }

    // Keep the same face under inspection as the Hub reorders its list.
    // If it disappears, withdraw the leaf instead of substituting a session.
    template<class Item>
    bool draw(auto& panel,const Home& home,auto target,auto jump) {
        if (!open) return false;
        related=0;
        const auto& hub=*home.reading;
        const auto& issue=*home.issue;
        bool snow=panel.theme==Theme::SnowCrash;
        std::vector<size_t> rows;
        bool found=false;
        if (snow && hub.paired && !hub.conversation && !hub.picker && !hub.busy &&
            !hub.pending && hub.section==Operation::Live) {
            for (size_t i=0;i<hub.sessions.size();++i) {
                auto& s=hub.sessions[i];
                if (s.offline || s.ref.empty()) continue;
                if (s.ref==session) { at=rows.size(); found=true; }
                rows.push_back(i);
            }
        } else if (!snow && paperReady(issue)) {
            for (size_t i=1;i<issue.paper->sections.size();++i) {
                auto& s=issue.paper->sections[i];
                if (s.kind!="topic" || !s.topicID) continue;
                if (s.topicID==topic) { at=rows.size(); found=true; }
                rows.push_back(i);
            }
        }
        count=rows.size();
        if (!count || (!found && (topic || !session.empty()))) {
            *this={};
            return false;
        }
        if (landing>=0) {
            select(landing);
            landing=-1;
        }
        at=std::min(at,count-1);
        const auto& face=ui::title(panel.theme,em);
        auto tally=std::to_string(at+1)+" / "+std::to_string(count);
        panel.text(face,0,top/2+em/3,"Close",width/3,true);
        panel.text(face,width/3,top/2+em/3,tally,width/3,true);
        panel.text(face,2*width/3,top/2+em/3,"Apps",width/3,true);
        target(Item::Reveal,0,0,width/3,top);
        target(Item::Peek,2*width/3,0,width/3,top);
        target(Item::Peek,edge,top,width-edge,bottom-top);

        constexpr int span=edge-2*inset;
        int y=top;
        auto lines=[&](const auto& font,const std::string& copy,int pitch,int maxLines) {
            if (maxLines<1) return;
            for (auto& line:nav::wrap(copy,font,span,maxLines)) {
                y+=pitch;
                panel.text(font,inset,y,line,span);
            }
        };
        auto index=[&](auto drawRow) {
            constexpr int limit=(bottom-top)/(em*2);
            int visible=std::min(limit,count);
            int first=std::clamp(at-visible/2,0,count-visible);
            // Dense batches use a moving window. Touch and ink share it.
            start=first;
            shown=visible;
            for (int i=0;i<visible;++i) {
                int a=top+i*(bottom-top)/visible, b=top+(i+1)*(bottom-top)/visible;
                drawRow(rows[i+first],a,b,i+first==at);
            }
        };
        size_t row=rows[at];
        if (snow) {
            auto& s=hub.sessions[row];
            session=s.ref;
            auto& a=s.activity;
            panel.fill(0,top,edge,2*em);
            panel.text(Sans(em,true),inset,top+em+em/3,status(s),span,false,true);
            int unit=nav::compact ? 8 : 11;
            y+=2*em+inset;
            activity::mask(panel,s,inset,y,unit);
            int x=inset+16*unit;
            panel.text(Sans(em,true),x,y+em,s.project,edge-x-inset);
            panel.text(Sans(em),x,y+2*em+6,s.host,edge-x-inset);
            y+=12*unit;
            if (a.total || !activity::signals(a,span).empty()) {
                activity::progress(panel,a,inset,y+em,span);
                y+=2*em;
            }
            lines(Sans(books::sizes[0],true),s.title,books::sizes[0]+6,2);
            y+=em/2;
            auto& body=a.question || a.task.empty() ? s.preview : a.task;
            for (int i=0;i<count && related<2;++i)
                if (i!=at && hub.sessions[rows[i]].sameProject(s)) peers[related++]=i;
            int stop=foot-related*rowHeight;
            int limit=stop-y-10-(related ? 2*em : 0);
            if (body!=s.title) lines(Sans(em),body,em+7,limit/(em+7));
            if (related) {
                panel.text(Sans(em,true),inset,stop-10,"Also in "+s.project,span);
                for (int i=0;i<related;++i) {
                    auto& peer=hub.sessions[rows[peers[i]]];
                    int mid=stop+i*rowHeight+rowHeight/2;
                    panel.fill(inset,mid-rowHeight/2,span,1);
                    activity::mask(panel,peer,inset+4,mid-22,4);
                    panel.text(Sans(em),inset+68,mid+em/3,peer.title,span-68);
                }
                target(Item::Peek,0,stop,edge,foot-stop);
            }
            panel.fill(0,foot,edge,2);
            panel.text(face,inset,foot+2*em,"Open session",span);
            index([&](size_t r,int a,int b,bool active) {
                auto& peer=hub.sessions[r];
                int scale=std::min((b-a-4)/11,(width-edge-20)/14);
                int mid=(a+b)/2;
                panel.fill(edge,a,width-edge,b-a);
                if (active || peer.sameProject(s)) {
                    panel.fill(edge+(active ? 0 : 8),a+1,width-edge-14,b-a-2,false);
                    if (active) panel.fill(edge-10,mid-3,24,6);
                }
                activity::mask(panel,peer,(width+edge)/2-6*scale,mid-11*scale/2,scale,
                               active || peer.sameProject(s));
            });
            Shortcut link{Destination::Evener,Operation::Open,s.ref};
            jump(link,0,top,edge,stop-top);
            jump(link,0,foot,edge,bottom-foot);
        } else {
            auto& s=issue.paper->sections[row];
            topic=s.topicID;
            ui::rule(panel,inset,top,span);
            ui::ribbon(panel,inset+6,top);
            panel.text(Serif(em,false,true),inset+32,top+em+10,issue.paper->date,span-64,true);
            y+=em*2;
            lines(Serif(books::sizes[2],true),s.title,books::sizes[2]+6,2);
            y+=em;
            ui::rule(panel,inset,y,span);
            lines(Serif(em),edition_ui::summary(s),em+7,(foot-y-12)/(em+7));
            ui::rule(panel,inset,foot,span);
            panel.text(face,inset,foot+2*em,edition_ui::briefLink(s),span);
            index([&](size_t r,int a,int b,bool active) {
                int pad=active ? 0 : 12;
                int height=std::min(b-a-4,em*4);
                int mid=(a+b)/2;
                auto& title=issue.paper->sections[r].title;
                ui::plate(panel,edge+pad,mid-height/2,width-edge+14,height,12);
                if (!active) ui::plate(panel,edge+pad+2,mid-height/2+2,width-edge+14,height-4,11,false);
                auto& font=Serif(em,true);
                int space=width-pad-edge-10;
                auto words=nav::wrap(title,font,space,height>3*em ? 2 : 1);
                int base=mid+em/3-(words.size()>1 ? em/2+1 : 0);
                for (auto& word:words) {
                    panel.text(font,edge+pad+6,base,word,space,true,active);
                    base+=em+2;
                }
            });
            jump({Destination::Edition,Operation::None,{}, {News::Topic,row}},0,top,edge,bottom-top);
        }
        nav::chevron(panel,edge-inset-14,foot+3*em/2,true);
        return true;
    }

    void touch(int x,int y) {
        if (!open) open=true;
        else if (y<top) *this={};
        else {
            if (x>=edge) at=start+std::clamp(((y-top+1)*shown-1)/(bottom-top),0,shown-1);
            else if (y>=foot-related*rowHeight && y<foot) at=peers[related-1-(foot-1-y)/rowHeight];
            session.clear();
            topic=0;
        }
    }

    int start=0, shown=0;
};
}
