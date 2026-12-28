#pragma once
#include "navigation.h"
#include "reader.h"

namespace evener::deck {
using Op=Operation;
inline constexpr int width=nav::width,em=ui::em;
inline constexpr int rail=width-(nav::compact ? 70 : 82);
inline constexpr int unit=nav::compact ? 3 : 4;

// Every cable and roller movement commits on release. A move from
// either bank into the title area must never open a conversation.
inline Request drag(int x,int y,int dx,int dy,auto find) {
    auto start=find(x,y);
    if (start.op==Op::Locate && std::abs(dy)>=24) {
        auto stop=find(x,y+dy);
        if (stop.op==Op::Locate && stop.ref!=start.ref) return stop;
    }
    if (std::abs(dx)<24 || std::abs(dx)<=std::abs(dy)) return {};
    auto end=find(x+dx,y);
    auto bank=[](Op op) {
        if (op==Op::Live || op==Op::Attention || op==Op::Working || op==Op::Waiting || op==Op::Idle) return 1;
        if (op==Op::Current || op==Op::Recent || op==Op::Archived) return 2;
        return 0;
    };
    if (bank(start.op) && bank(start.op)==bank(end.op) && start.op!=end.op) return end;
    return {};
}

inline void sockets(auto& panel,const Reading& state,int y,int h,auto& target) {
    constexpr Op queues[]={Op::Live,Op::Attention,Op::Working,Op::Waiting,Op::Idle};
    constexpr Op history[]={Op::Current,Op::Recent,Op::Archived};
    constexpr const char* names[]={"All","Needs you","Working","Waiting","Idle"};
    constexpr const char* periods[]={"Current","Recent","Archived"};
    constexpr int stops[]={0,17,42,64,85,100};
    bool project=!state.project.key.empty();
    bool all=state.section==Op::Live;
    constexpr int r=em+1;
    int axis=y+h-em-r-13;
    ui::plate(panel,3,y,width-6,h,13);
    for (int x=15;x<width-12;x+=9) panel.fill(x,y+10,3,2,false);
    for (int i=0;i<(project ? 3 : 5);++i) {
        auto op=project ? history[i] : queues[i];
        bool on=op==state.section;
        int x=project ? width*i/3 : width*stops[i]/100;
        int end=project ? width*(i+1)/3 : width*stops[i+1]/100;
        int mid=(x+end)/2;
        if (on) ui::lead(panel,width/2,mid,y+2,axis-y-r-2,true,true);
        ui::capsule(panel,mid-r-3,axis-r-3,2*r+6,2*r+6,false);
        ui::capsule(panel,mid-r,axis-r,2*r,2*r);
        if (on) {
            ui::capsule(panel,mid-r+3,axis-r+3,2*r-6,2*r-6,false);
            for (int side:{-1,1})
                for (int k=-1;k<=1;++k) panel.fill(mid+side*(r+10)-4,axis+7*k,9,3,false);
        }
        if (all || on) {
            auto n=state.sessions.size();
            if (all && !on) n=std::count_if(state.sessions.begin(),state.sessions.end(),
                [&](const auto& s){return s.group==op;});
            panel.text(Sans(books::sizes[0],true),mid-r,axis+books::sizes[0]/3,
                       std::to_string(n),2*r,true,!on);
        } else ui::lozenge(panel,mid,axis,6,false);
        if (on) ui::plate(panel,x+6,y+h-em-9,end-x-12,em+6,6,false);
        panel.text(Sans(em,true),x+3,y+h-6-em/6,project ? periods[i] : names[i],end-x-6,true,!on);
        target(x,y,end-x,h,Request{op});
    }
}

// The rider is also an index. The same pitch draws the numbered
// stop and binds its tap to the actual reference, in display order.
inline void roller(auto& panel,int first,int end,int count,int selected,auto ref,auto& target) {
    int w=width-rail;
    ui::plate(panel,rail+1,first+4,w-9,end-first-8,10,false);
    ui::plate(panel,rail+4,first+7,w-15,end-first-14,8);
    for (int i=0;i<count;++i) {
        int y=first+(end-first)*i/count;
        int h=first+(end-first)*(i+1)/count-y;
        int mid=y+h/2;
        if (i==selected) {
            int size=std::min(h-6,em*2);
            ui::plate(panel,rail+4,mid-size/2,w-15,size,6,false);
            panel.text(Sans(em,true),rail+4,mid+em/3,std::to_string(i+1),w-15,true);
        } else {
            int range=std::min(h/2-8,em);
            for (int j=-range;j<=range;j+=7) {
                int bevel=std::abs(j)*8/em;
                panel.fill(rail+10+bevel,mid+j,w-27-2*bevel,3,false);
            }
        }
        target(rail,y,w,h,Request{Op::Locate,ref(i)});
    }
}

inline void strip(auto& panel,int y,int h,bool selected,bool joined) {
    int left=nav::compact ? 16 : 21;
    int span=rail-left-6;
    ui::plate(panel,left,y+3,span,h-6,10,false);
    if (selected) {
        ui::plate(panel,left+3,y+6,span-6,h-12,8);
        for (int i=-11;i<=11;++i) panel.fill(3,y+h/2+i,12-std::abs(i),1,false);
    }
    if (joined) panel.fill(left+12,y-7,7,14,false);
}

inline void folder(auto& panel,int x,int y,bool dark) {
    int w=13*unit;
    ui::plate(panel,x,y,w/2,4*unit,unit,dark);
    ui::plate(panel,x,y+2*unit,w,8*unit,unit,dark);
    panel.fill(x+2*unit,y+4*unit,w-4*unit,unit,!dark);
    panel.fill(x+2*unit,y+7*unit,w/2,unit,!dark);
}
}
