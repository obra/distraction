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

// One release selects a page, live session or section. The edge is a proportional
// index of the loaded batch. The large leaf is the only way into its contents.
struct ThumbIndex {
    static constexpr int width=nav::width, top=nav::bar, inset=nav::inset;
    static constexpr int edge=width-(nav::compact ? 108 : 132);
    static constexpr int bottom=nav::compact ? 647 : 863;
    static constexpr int em=ui::em, foot=bottom-3*em;
    static constexpr int rowHeight=nav::compact ? 59 : 76;
    static constexpr int tabs=bottom+11, end=tabs+(nav::compact ? 56 : 78);
    enum class Source { Default, Pages, Paper, Live };
    Source source=Source::Default;
    bool open=false;
    int page=0, pageCount=0;
    bool hasPaper=false, hasLive=false;
    bool followsLive(Theme theme) const {
        return source==Source::Live || (source==Source::Default && theme==Theme::SnowCrash);
    }
    bool pages() const { return open && source==Source::Pages; }
    bool minis=false;
    static constexpr int gridTop=top+2*em+12, gridStep=(foot-gridTop)/2, toggle=edge/3;
    books::Request inspect() const { return {minis ? books::Op::Minis : books::Op::Inspect,size_t(at)}; }
    int peers[2]{}, related=0;
    int at=0, count=0, landing=-1;
    std::string session;
    uint64_t topic=0;

    void previewPage(size_t index,size_t pages) {
        *this={};
        source=Source::Pages;
        open=true;
        at=int(index);
        minis=pages>3;
    }

    void pull(int y) {
        *this={};
        constexpr int start=books::Sheet::height/3;
        if (y<start) return;
        open=true;
        landing=top+(y-start)*(bottom-top)/(books::Sheet::height-start);
    }

    bool turn(int step) {
        if (!count) return false;
        int next=at+step;
        if (pages() && minis) {
            int first=books::PageSample::first(at);
            next=first+step*books::PageSample::group;
            if (next<0 || next>=count) return false;
        }
        next=std::clamp(next,0,count-1);
        if (at==next) return false;
        at=next;
        session.clear();
        topic=0;
        return true;
    }

    static void printPage(auto& panel,const auto& image,int left,int first) {
        int w=image.width,h=image.height;
        panel.fill(left+4,first+4,w+2,h+2);
        panel.fill(left-2,first-2,w+4,h+4);
        panel.fill(left,first,w,h,false);
        if (image.ink.empty()) return;
        for (int j=0;j<h;++j) {
            auto row=image.ink.data()+j*image.stride;
            int run=0;
            for (int i=0;i<=w;++i) {
                if (i<w && (row[i/8] & (128>>(i%8)))) continue;
                if (i>run) panel.fill(left+run,first+j,i-run,1);
                run=i+1;
            }
        }
    }

    int gridCount() const {
        return std::min(books::PageSample::group,count-int(books::PageSample::first(at)));
    }

    int gridOrigin() const { return gridTop+(gridCount()<=3 ? gridStep/2 : 0); }

    void gallery(auto& panel,const books::PageSample& sample) {
        int first=books::PageSample::first(at);
        for (int i=0;i<int(sample.minis.size());++i) {
            const auto& image=sample.minis[i];
            int columns=std::min(3,gridCount());
            int center=(2*(i%3)+1)*edge/(2*columns);
            int base=gridOrigin()+(1+i/3)*gridStep;
            int left=center-image.width/2, y=base-(gridStep+image.height+em)/2-5;
            if (first+i==at) panel.fill(left-6,y-6,image.width+12,image.height+12);
            printPage(panel,image,left,y);
            int w=em*3;
            if (first+i==page) ui::lozenge(panel,center-w/2-8,base-em,7);
            if (first+i==at) ui::plate(panel,center-w/2,base-2*em+4,w,em+16,6);
            panel.text(Sans(em,true),center-w/2,base-em/2,std::to_string(first+i+1),w,true,first+i==at);
        }
    }

    static bool paperReady(const Issue& issue) {
        return issue.paired && issue.front && issue.paper && !issue.busy && !issue.storage &&
               (!issue.article || issue.contents==News::Topic);
    }

    static bool liveReady(const Reading& hub) {
        return hub.paired && !hub.conversation && !hub.picker && !hub.busy && !hub.pending &&
               hub.section==Operation::Live && std::any_of(hub.sessions.begin(),hub.sessions.end(),
                   [](const Session& s){ return !s.offline && !s.ref.empty(); });
    }

    // Leave the underlying page exposed. Every lit tab changes only the
    // preview. A missing source never starts a fetch or becomes a blind tap.
    template<class Item>
    void rail(auto& panel,const Home& home,auto target) {
        bool book=home.volume && home.volume->mode==books::Mode::Reading && home.volume->pages;
        page=book ? int(home.volume->page) : 0;
        pageCount=book ? int(home.volume->pages) : 0;
        hasPaper=home.issue && paperReady(*home.issue) &&
            std::any_of(home.issue->paper->sections.begin(),home.issue->paper->sections.end(),
                        [](auto& s){ return s.kind=="topic" && s.topicID; });
        hasLive=home.reading && liveReady(*home.reading);
        auto tab=[&](Source kind,int i,const char* title,bool available) {
            constexpr int w=width/3,h=end-tabs;
            int x=w*i;
            bool active=open && source==kind;
            if (!available) return;
            ui::plate(panel,x+5,tabs-5,w-10,h+2,12);
            if (!active) ui::plate(panel,x+8,tabs-5,w-16,h-1,10,false);
            // These are the exposed ends of the stacks. The notch points
            // in the direction they can be pulled.
            for (int d=0;d<10;++d)
                panel.fill(x+w/2-d,tabs+1+d,2*d+1,1,!active);
            panel.text(ui::title(panel.theme,em),x,tabs+h/2+em/3+3,title,w,true,active);
            target(Item::Peek,x,tabs,w,h);
        };
        tab(Source::Pages,0,"Book pages",book);
        tab(Source::Paper,1,"Paper",hasPaper);
        tab(Source::Live,2,"Live",hasLive);
        if (!book && (hasPaper || hasLive))
            panel.text(Sans(em),0,tabs+(end-tabs)/2+em/3,"Preview",width/3,true);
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
        if (source==Source::Default)
            source=panel.theme==Theme::SnowCrash ? Source::Live : Source::Paper;
        bool snow=source==Source::Live;
        std::vector<size_t> rows;
        bool found=false;
        if (pages()) {
            if (!home.volume || !home.volume->sample || !home.volume->pages) {
                *this={};
                return false;
            }
            at=int(home.volume->sample->page);
        } else if (snow && home.reading && liveReady(*home.reading)) {
            const auto& hub=*home.reading;
            for (size_t i=0;i<hub.sessions.size();++i) {
                auto& s=hub.sessions[i];
                if (s.offline || s.ref.empty()) continue;
                if (s.ref==session) { at=rows.size(); found=true; }
                rows.push_back(i);
            }
        } else if (!snow && home.issue && paperReady(*home.issue)) {
            const auto& issue=*home.issue;
            for (size_t i=1;i<issue.paper->sections.size();++i) {
                auto& s=issue.paper->sections[i];
                if (s.kind!="topic" || !s.topicID) continue;
                if (s.topicID==topic) { at=rows.size(); found=true; }
                rows.push_back(i);
            }
        }
        count=pages() ? int(home.volume->pages) : int(rows.size());
        if (!count || (!found && (topic || !session.empty()))) {
            *this={};
            return false;
        }
        if (landing>=0) {
            at=std::clamp((landing-top)*count/(bottom-top),0,count-1);
            landing=-1;
        }
        at=std::min(at,count-1);
        const auto& face=ui::title(panel.theme,em);
        auto tally=std::to_string(at+1)+" / "+std::to_string(count);
        panel.text(face,0,top/2+em/3,"Close",width/3,true);
        panel.text(face,width/3,top/2+em/3,tally,width/3,true);
        if (home.issue && home.reading) {
            panel.text(face,2*width/3,top/2+em/3,"Apps",width/3,true);
            target(Item::Peek,2*width/3,0,width/3,top);
        }
        target(Item::Reveal,0,0,width/3,top);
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
        if (pages()) {
            const auto& book=*home.volume;
            const auto& sample=*book.sample;
            ui::rule(panel,inset,y,span);
            if (sample.marked) ui::ribbon(panel,edge-inset-22,y);
            lines(face,book.chapter.empty() ? book.title : book.chapter,em+12,1);
            y+=em;
            ui::rule(panel,inset,y,span);
            minis=!sample.minis.empty();
            if (minis) gallery(panel,sample);
            else if (!sample.ink.empty()) {
                printPage(panel,sample,(edge-sample.width)/2,y+(foot-y-sample.height)/2);
            } else {
                if (sample.illustrated) lines(Serif(em,false,true),"Illustration",em+9,1);
                lines(Serif(em),sample.text,em+8,(foot-y-12)/(em+8));
            }
            ui::rule(panel,inset,foot,span);
            int offset=count>1 ? toggle : 0;
            if (offset) {
                ui::key(panel,inset,foot+6,toggle-inset,3*em-12,minis ? "Page" : "Minis");
            }
            panel.text(face,offset+inset,foot+2*em,minis ? "Tap to enlarge" : at==page ? "Keep reading" :
                       "Go to page "+std::to_string(at+1),span-offset-22);
            // Each leaf occupies its true fraction of the chapter. Sample
            // long chapters at regular intervals and mark both positions.
            panel.fill(edge,top,width-edge,bottom-top);
            int h=bottom-top;
            int here=top+(2*at+1)*h/(2*count);
            int saved=top+(2*page+1)*h/(2*count);
            int stride=std::max(1,(count*5+h-1)/h);
            for (int i=0;i<count;i+=stride) {
                int x=edge+10+(i%5 ? 19 : 0);
                panel.fill(x,top+(2*i+1)*h/(2*count),width-x-12,2,false);
            }
            ui::lozenge(panel,edge+12,std::clamp(saved,top+10,bottom-11),10,false);
            int mid=std::clamp(here,top+em,bottom-em);
            ui::plate(panel,edge+6,mid-em,width-edge-12,2*em,9,false);
            panel.text(face,edge,mid+em/3,std::to_string(at+1),width-edge,true);
            if (!minis) nav::chevron(panel,edge-inset-14,foot+3*em/2,true);
            target(Item::Peek,0,top,edge,h);
            return true;
        }
        size_t row=rows[at];
        if (snow) {
            const auto& hub=*home.reading;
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
            const auto& issue=*home.issue;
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

    // Pull from a visible tab to a depth in the entire stack. A tap on
    // the exposed edge instead selects among the visible neighbours.
    bool lift(int x,int y,int release) {
        if (y<tabs || y>=end || release<0 || release>bottom) return false;
        if (x<width/3 ? !pageCount : x<2*width/3 ? !hasPaper : !hasLive) return false;
        touch(x,y);
        int position=std::clamp(release,top,bottom-1);
        if (pages()) at=(position-top)*pageCount/(bottom-top);
        else landing=position;
        return true;
    }

    int miniAt(int x,int y) const {
        int row=y-gridOrigin(),columns=std::min(3,gridCount());
        if (row<0 || x<0 || x>=edge) return -1;
        int slot=row/gridStep*3+x*columns/edge;
        return slot<gridCount() ? slot : -1;
    }

    bool commitPage(int x,int y) const {
        return pages() && !minis && x<edge && y>=top && y<bottom && !(count>1 && x<toggle && y>=foot);
    }

    void touch(int x,int y) {
        if (y>=tabs) {
            auto kind=x<width/3 ? Source::Pages : x<2*width/3 ? Source::Paper : Source::Live;
            source=kind;
            minis=false;
            open=true;
            at=pages() ? page : 0;
            topic=0;
            session.clear();
            related=0;
            landing=-1;
        } else if (!open) open=true;
        else if (y<top) *this={};
        else if (pages() && x<edge && y>=foot && x<toggle && count>1) minis=!minis;
        else if (pages() && minis && x<edge) {
            int slot=miniAt(x,y);
            if (slot<0) return;
            int next=int(books::PageSample::first(at))+slot;
            at=next;
            minis=false;
        } else {
            if (pages() && count) at=std::clamp((y-top)*count/(bottom-top),0,count-1);
            else if (x>=edge && shown) at=start+std::clamp(((y-top+1)*shown-1)/(bottom-top),0,shown-1);
            else if (y>=foot-related*rowHeight && y<foot) at=peers[related-1-(foot-1-y)/rowHeight];
            session.clear();
            topic=0;
        }
    }

    int start=0, shown=0;
};
}
