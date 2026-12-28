#pragma once
#include "navigation.h"
#include "reader.h"

namespace evener::activity {

inline std::string signals(const Activity& a,int width) {
    std::string line;
    auto add=[&](int n,const char* name) {
        if (n<=0) return;
        auto next=line+(line.empty() ? "" : "   ")+std::to_string(n)+" "+name;
        if (nav::measure(Sans(ui::em),next)<=width) line=std::move(next);
    };
    add(a.failed,a.failed==1 ? "agent failed" : "agents failed");
    add(a.agents,a.agents==1 ? "agent" : "agents");
    add(a.jobs,a.jobs==1 ? "job" : "jobs");
    add(a.watches,a.watches==1 ? "watch" : "watches");
    add(a.cancelled,"cancelled");
    if (a.manager && line.empty()) line="Manager";
    return line;
}

// Each session keeps its face as it moves through the list.
// The eye slit opens for attention and shuts while the session waits.
inline void mask(auto& panel,const Session& s,int left,int y,int unit,bool dark=true) {
    uint32_t bits=17;
    for (unsigned char ch:s.ref) bits=bits*31+ch;
    auto tile=[&](int x,int row,int w,int h,bool ink=true) {
        panel.fill(left+(x+6)*unit,y+row*unit,w*unit,h*unit,ink==dark);
    };
    // Mix adjacent identifiers before choosing the outline and antennae.
    bits^=bits>>12;
    bits*=2654435761u;
    int shape=(bits>>16)&3;
    for (int side:{-1,1}) {
        int x=5*side;
        if (shape==0) {
            tile(x,1,1,6);
            tile(x-1,3,3,3);
            tile(side*3,0,1,4);
        } else if (shape==1) {
            tile(x,0,1,8);
            tile(x+side,0,1,4);
            tile(x-side,1,1,6);
        } else if (shape==2) {
            tile(x,3,1,5);
            tile(x+side,4,1,3);
            tile(2*side,0,1,3);
            tile(x-side,7,1,2);
        } else {
            tile(x,2,1,5);
            tile(x+side,2,1,2);
            tile(3*side,1,1,2);
            tile(x,8,1,2);
        }
        if (bits&8) tile(3*side,9,1,2);
    }
    tile(-3,shape==3 ? 0 : 1,7,8);
    tile(-4,2,9,6);
    tile(-2,8,5,2);
    if (shape!=2) tile(-1,10,3,1);
    int eye=s.group==Operation::Attention ? 3 : s.group==Operation::Waiting ? 1 : 2;
    tile(-4,4,9,eye,false);
    if (!s.offline && eye>1)
        for (int i:{-2,2}) tile(i,4,1,eye);
    if (bits&32) tile(-1,1,3,2,false);
    tile(-1,8,3,1,false);
}

inline void progress(auto& panel,const Activity& a,int x,int mid,int width,bool inverse=false) {
    constexpr int em=ui::em;
    auto summary=signals(a,a.total>0 ? width/2 : width);
    if (!summary.empty()) {
        auto& face=Sans(em);
        int span=nav::measure(face,summary);
        panel.text(face,a.total ? x+width-span : x,mid+em/3,summary,span,false,inverse);
        width-=span+16;
    }
    if (a.total<=0) return;
    auto tasks=std::to_string(a.done)+" / "+std::to_string(a.total)+" tasks";
    int w=std::min(width,nav::measure(Sans(em),tasks)+12);
    panel.text(Sans(em),x,mid+em/3,tasks,w-6,false,inverse);
    x+=w;
    width-=w;
    if (width<2*em) return;
    int h=em/2, y=mid-h/2;
    panel.fill(x,y,width,h,!inverse);
    panel.fill(x+2,y+2,width-4,h-4,inverse);
    panel.fill(x,y,int(int64_t(width)*std::clamp(a.done,0,a.total)/a.total),h,!inverse);
    if (a.total<=width/7) for (int i=1;i<a.total;++i)
        panel.fill(x+i*width/a.total,y,2,h,inverse);
}
}
