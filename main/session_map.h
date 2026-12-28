#pragma once
#include "navigation.h"
#include "reader.h"

namespace evener {

// The Live resource contains roots and descendant tallies. Only connect
// rows that report the same project on the same host. These are peers,
// never inferred parent/child dependencies.
struct SessionMap {
    static constexpr int width=nav::width, margin=nav::inset;
    static constexpr int em=ui::em, step=em+6;
    const Reading& state;
    std::vector<size_t> order;

    static bool peers(const Session& a,const Session& b) {
        return !a.project.empty() && !a.host.empty() && a.project==b.project && a.host==b.host;
    }

    explicit SessionMap(const Reading& batch) : state(batch) {
        const auto& rows=state.sessions;
        for (size_t i=0;i<rows.size();++i) {
            if (std::find(order.begin(),order.end(),i)!=order.end()) continue;
            order.push_back(i);
            for (size_t j=i+1;j<rows.size();++j)
                if (peers(rows[i],rows[j])) order.push_back(j);
        }
    }

    static std::string signals(const Activity& a) {
        std::string line;
        auto add=[&](int n,const char* name) {
            if (n<=0) return;
            if (!line.empty()) line+="  /  ";
            line+=std::to_string(n)+" "+name;
        };
        add(a.failed,"failed");
        add(a.agents,a.agents==1 ? "agent" : "agents");
        add(a.jobs,a.jobs==1 ? "job" : "jobs");
        add(a.watches,a.watches==1 ? "watch" : "watches");
        add(a.finished,"done");
        return line;
    }

    static void signal(auto& panel,const Session& s,int x,int cy,bool ink) {
        if (s.offline) {
            panel.fill(x-9,cy-2,18,4,ink);
        } else if (s.group==Operation::Attention) {
            panel.fill(x-3,cy-12,6,14,ink);
            panel.fill(x-3,cy+6,6,6,ink);
        } else if (s.group==Operation::Working) {
            ui::slashes(panel,x-15,cy-9,18,3,ink);
        } else if (s.group==Operation::Waiting) {
            for (int dx:{-8,3}) panel.fill(x+dx,cy-9,5,18,ink);
        } else {
            ui::lozenge(panel,x,cy,9,ink);
            if (!s.activity.unseen) ui::lozenge(panel,x,cy,5,!ink);
        }
    }

    // A session keeps its face when a new Hub batch changes the numbers.
    // The eye slit opens for attention and shuts while the session waits.
    static void mask(auto& panel,const Session& s,int left,int y,int unit) {
        uint32_t bits=17;
        for (unsigned char ch:s.ref) bits=bits*31+ch;
        auto tile=[&](int x,int row,int w,int h,bool ink=true) {
            panel.fill(left+(x+6)*unit,y+row*unit,w*unit,h*unit,ink);
        };
        for (int side:{-1,1}) {
            int x=5*side;
            tile(x,1,1,6);
            tile(x-1,3,3,3);
            tile(side*(2+int(bits%3)),0,1,4);
            if (bits&4) tile(x,8,1,2);
            if (bits&8) tile(3*side,9,1,2);
            if (bits&16) tile(6*side,0,1,2);
        }
        tile(-3,1,7,8);
        tile(-4,2,9,6);
        tile(-2,8,5,2);
        tile(-1,10,3,1);
        int eye=s.group==Operation::Attention ? 3 : s.group==Operation::Waiting ? 1 : 2;
        tile(-4,4,9,eye,false);
        if (!s.offline && eye>1)
            for (int i:{-2,2}) tile(i,4,1,eye);
        if (bits&32) tile(-1,1,3,2,false);
        tile(-1,8,3,1,false);
    }

    // Fold long lines at the outer stations, leaving an uninterrupted
    // track across the bend. Numbers match the cells in the list.
    void draw(auto& panel,size_t anchor,int y,int end,auto& target) const {
        constexpr int cell=(width-2*margin)/4, h=nav::compact ? 66 : 96;
        constexpr int node=em*4, face=2*em+4;
        const auto& rows=state.sessions;
        const auto& s=rows[anchor];
        int tracks=(order.size()+3)/4;
        panel.text(Sans(em,true),margin,y+step,"PROJECT LINES",width/2);
        panel.text(Sans(em),width/2,y+step,"Tap a station",width/2-margin,true);
        y+=step+6;
        auto point=[&](size_t i) {
            int col=i%4, row=i/4;
            return std::pair{margin+cell*(row%2 ? 3-col : col)+cell/2,y+row*h+h/2};
        };
        for (size_t i=1;i<order.size();++i) {
            if (!peers(rows[order[i-1]],rows[order[i]])) continue;
            auto [x1,y1]=point(i-1);
            auto [x2,y2]=point(i);
            for (int offset : {-5,2}) {
                if (y1==y2) panel.fill(std::min(x1,x2),y1+offset,cell,3);
                else panel.fill(x1+offset,y1,3,h);
            }
        }
        for (size_t i=0;i<order.size();++i) {
            auto [x,cy]=point(i);
            size_t n=order[i];
            const auto& item=rows[n];
            int left=x-node/2, top=cy-face/2;
            bool on=n==anchor;
            ui::plate(panel,left,top,node,face,11);
            if (!on) ui::plate(panel,left+3,top+3,node-6,face-6,9,false);
            if (on) {
                panel.fill(left-5,top-5,node/3,3);
                panel.fill(left-5,top-5,3,face/2);
                panel.fill(left+node-node/3+5,top+face+2,node/3,3);
                panel.fill(left+node+2,top+face/2,3,face/2+5);
            }
            if (item.group==Operation::Attention) panel.fill(left+8,top-4,node-16,6);
            panel.text(Sans(em,true),left+3,cy+em/3,(n<9 ? "0" : "")+std::to_string(n+1),node/2,true,on);
            signal(panel,item,x+em,cy,!on);
            target(x-cell/2,cy-h/2,cell,h,Request{Operation::Inspect,item.ref});
        }
        y+=h*tracks+6;
        constexpr int room=width-2*margin;
        auto& a=s.activity;
        std::string project=s.project.empty() ? "Session" : s.project;
        if (!s.host.empty()) project+=" / "+s.host;
        if (!a.branch.empty()) project+=" / "+a.branch;
        ui::plate(panel,margin,y,room,2*em,em/2);
        panel.text(Sans(em,true),margin+10,y+em+em/3,project,room-20,false,true);
        y+=2*em+6;
        int barEnd=end-2*em-16;
        constexpr int unit=nav::compact ? 5 : 7;
        mask(panel,s,margin+2,y+4,unit);
        int indent=unit*15, maskEnd=y+12*unit;
        auto write=[&](const std::string& line,const auto& font,int dy,int limit) {
            if (line.empty()) return;
            for (const auto& part:nav::wrap(line,font,room-indent,limit)) {
                if (y+dy>barEnd) break;
                panel.text(font,margin+indent,y+dy-5,part,room-indent);
                y+=dy;
            }
        };
        int title=books::sizes[0];
        write(s.title,Sans(title,true),title+6,2);
        std::string status=!s.reason.empty() ? s.reason : s.group==Operation::Working ? "Working" :
            s.group==Operation::Waiting ? "Waiting" : s.group==Operation::Attention ? "Needs you" :
            a.unseen ? "Finished" : "Idle";
        if (a.manager) status+="  /  Manager";
        auto counters=signals(a);
        if (!counters.empty()) status+="  /  "+counters;
        write(status,Sans(em,true),step,1);
        indent=0;
        y=std::max(y,maskEnd);
        if (s.reason.empty() && a.total>0 && y+step<=barEnd) {
            auto progress=std::to_string(a.done)+" / "+std::to_string(a.total)+" tasks";
            if (a.cancelled) progress+="  ("+std::to_string(a.cancelled)+" cancelled)";
            int w=std::min(room*2/3,nav::measure(Sans(em),progress)+16);
            panel.text(Sans(em),margin,y+em,progress,w-6);
            int span=room-w;
            panel.fill(margin+w,y+6,span,em-6);
            panel.fill(margin+w+2,y+8,span-4,em-10,false);
            panel.fill(margin+w,y+6,int(int64_t(span)*std::clamp(a.done,0,a.total)/a.total),em-6);
            if (a.total<=24) for (int i=1;i<a.total;++i)
                panel.fill(margin+w+i*span/a.total,y+6,2,em-6,false);
            y+=step;
        }
        if (s.reason.empty()) {
            write(a.task,Sans(em),step,2);
            if (a.intent!=a.task) write(a.intent,Sans(em),step,2);
        }
        if (s.preview!=a.intent && s.preview!=a.task) write(s.preview,Sans(em),step,5);
        // Give decisions priority over adjacent work. Keep the full station
        // diagram available even when the question uses all remaining space.
        int row=2*em+8;
        y+=8;
        for (bool attention:{true,false}) {
            for (size_t n:order) {
                const auto& other=rows[n];
                if (n==anchor || (other.group==Operation::Attention)!=attention ||
                    (!attention && !peers(s,other))) continue;
                if (y+row>barEnd) break;
                ui::separator(panel,margin,y,room);
                auto label=(n<9 ? "0" : "")+std::to_string(n+1);
                panel.text(Sans(em,true),margin,y+row/2+em/3,label,em*2,true);
                signal(panel,other,margin+3*em,y+row/2,true);
                panel.text(Sans(em,attention),margin+4*em,y+row/2+em/3,
                           (attention ? "Needs you / " : "")+other.title,room-5*em);
                nav::chevron(panel,width-margin-10,y+row/2,true);
                target(0,y,width,row,Request{Operation::Inspect,other.ref});
                y+=row;
            }
        }
        ui::key(panel,0,barEnd,width,end-barEnd,"Open session "+std::to_string(anchor+1),true);
        target(0,barEnd,width,end-barEnd,Request{Operation::Open,s.ref});
    }
};
}
