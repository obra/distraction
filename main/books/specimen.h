#pragma once
#include "controls.h"
#include "../theme.h"

namespace books {
namespace specimen {
using evener::Sans;
using evener::Serif;
using evener::Theme;
namespace ui = evener::ui;

// Display the strikes in increasing order, keeping their saved IDs.
inline constexpr int order[] = {3,0,1,2,4};
inline constexpr const char* spacing[] = {"Tight","Normal","Open"};

inline void lines(auto& panel,int x,int mid,int width,int gap,bool ink) {
    for (int i=-1;i<=1;++i)
        panel.fill(x,mid+i*gap-1,i==1 ? width*2/3 : width,3,ink);
}

// Keep the active size fixed while trying different line spacing, and vice versa.
inline void spacingKeys(auto& panel,Bounds b,int current,auto choice) {
    for (int i=0;i<3;++i) {
        int left=b.x+b.w*i/3, w=b.x+b.w*(i+1)/3-left;
        bool on=current==i;
        ui::plate(panel,left+3,b.y+3,w-6,b.h-6,10);
        if (!on) ui::plate(panel,left+5,b.y+5,w-10,b.h-10,9,false);
        lines(panel,left+w/5,b.y+b.h/2,w*3/5,7+i*5,!on);
        choice(Op::Leading,i,{left,b.y,w,b.h},"",on);
    }
}

inline void console(auto& panel,const Format& f,Bounds b,auto choice) {
    int axis=ui::em*4+16, start=b.x+axis, available=b.w-axis, h=b.h*3/5;
    auto& face=Sans(ui::em,true);
    panel.text(face,b.x,b.y+h/2+ui::em/3,"Size",axis);
    for (int i=0;i<5;++i) {
        int x=start+available*i/5, cell=start+available*(i+1)/5-x, size=order[i];
        bool on=f.size==size;
        ui::plate(panel,x+3,b.y+4,cell-6,h-10,10);
        if (!on) ui::plate(panel,x+5,b.y+6,cell-10,h-14,9,false);
        auto& sample=evener::bodyFace(f.font,sizes[size],f.heavier);
        panel.text(sample,x,b.y+h/2+sizes[size]/3-ui::em/2,"A",cell,true,on);
        panel.text(face,x,b.y+h-20,std::to_string(sizes[size]),cell,true,on);
        choice(Op::Size,size,{x,b.y,cell,h},"",on);
    }
    panel.text(face,b.x,b.y+(b.h+h)/2+ui::em/3,"Spacing",axis);
    spacingKeys(panel,{start,b.y+h,available,b.h-h},f.leading,choice);
}

inline void palette(auto& panel,const Format& f,Bounds b,auto choice) {
    if (panel.theme==Theme::SnowCrash) return console(panel,f,b,choice);
    bool primer=panel.theme==Theme::DiamondAge;
    int split=b.y+b.h*3/5;
    if (primer) {
        panel.fill(b.x,split,b.w,2);
        panel.fill(b.x,split+5,b.w,1);
    } else ui::stripes(panel,b.x,b.x+b.w,b.y+12,"Type size");
    for (int i=0;i<5;++i) {
        int id=order[i], px=sizes[id], w=b.w/5, x=b.x+i*w;
        bool on=f.size==id;
        int y=primer ? b.y+(4-i)*5 : b.y+36;
        int h=split-y-5;
        if (primer) {
            // The five spines grow with the actual size of the selected face.
            ui::plate(panel,x+5,y,w-10,h,7);
            if (!on) ui::plate(panel,x+7,y+2,w-14,h-4,6,false);
            for (int offset:{7,12,h-9}) panel.fill(x+12,y+offset,w-24,2,!on);
        } else {
            ui::plate(panel,x+4,y,w-8,h,12);
            if (!on) ui::plate(panel,x+6,y+2,w-12,h-7,10,false);
        }
        auto& face=evener::bodyFace(f.font,px,f.heavier);
        panel.text(face,x,y+h/2+px/3-ui::em/2,"Aa",w,true,on);
        panel.text(Sans(ui::em,true),x,split-(primer ? 24 : 19),std::to_string(px),w,true,on);
        choice(Op::Size,id,{x,b.y,w,split-b.y},"",on);
    }
    for (int i=0;i<3;++i) {
        int w=b.w/3, x=b.x+i*w, h=b.y+b.h-split;
        bool on=f.leading==i;
        int gap=7+i*3;
        if (primer) {
            if (on) ui::lozenge(panel,x+w/2,split+3,8);
            lines(panel,x+w/4,split+h/3+5,w/2,gap,true);
            panel.text(Serif(ui::em,on,!on),x,split+h-9,spacing[i],w,true);
        } else {
            int mid=split+h/2;
            if (on) ui::capsule(panel,x+3,mid-ui::em-6,w-6,2*ui::em+12);
            lines(panel,x+16,mid,w/5,gap,!on);
            panel.text(Sans(ui::em,true),x+w/3,mid+ui::em/3,spacing[i],2*w/3-7,true,on);
        }
        choice(Op::Leading,i,{x,split,w,h},"",on);
    }
}

// The outside dimensions are constant. Only the printed area moves.
inline void margins(auto& panel,const Format& f,Bounds b,auto choice) {
    int width=b.w/3, height=b.h/3;
    for (int row=0;row<3;++row) for (int col=0;col<3;++col) {
        int x=b.x+col*width, y=b.y+row*height;
        bool on=f.margin==col && f.verticalMargin==row;
        int h=height-20, w=h*Sheet::width/Sheet::height;
        int left=x+(width-w)/2, top=y+10;
        if (on) ui::plate(panel,x+5,y+3,width-10,height-6,ui::em);
        panel.fill(left,top,w,h,!on);
        panel.fill(left+2,top+2,w-4,h-4,on);
        int dx=6+col*w/10, dy=6+row*h/10;
        for (int i=0;i<h-2*dy-1;i+=7)
            panel.fill(left+dx,top+dy+i,(w-2*dx)*(i%42==35 ? 2 : 3)/3,3,!on);
        choice(Op::Margins,3*row+col,{x,y,width,height},"",on);
    }
}
}
}
