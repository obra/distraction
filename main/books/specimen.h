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

// A column chooses a type size and a row chooses the line spacing.
// Apply the pair together so there is only one reflow and panel update.
inline void console(auto& panel,const Format& f,Bounds b,auto choice) {
    int axis=ui::em*4+16, cell=(b.w-axis)/5;
    int start=b.y+ui::em+10, step=(b.y+b.h-start)/3;
    panel.fill(0,b.y-4,Sheet::width,b.h+4);
    for (int i=0;i<5;++i) {
        int x=b.x+axis+i*cell, size=order[i];
        panel.text(Sans(ui::em,true),x,b.y+ui::em,std::to_string(sizes[size]),cell,true,true);
        for (int j=0;j<3;++j) {
            int y=start+j*step, mid=y+step/2;
            bool on=f.size==size && f.leading==j;
            if (i==0) panel.text(Sans(ui::em,true),b.x,mid+ui::em/3,spacing[j],axis,false,true);
            ui::plate(panel,x+2,y+2,cell-4,step-4,9,false);
            if (!on) ui::plate(panel,x+4,y+4,cell-8,step-8,8);
            auto& face=evener::bodyFace(f.font,sizes[size],f.heavier);
            panel.text(face,x,mid+sizes[size]/3,"A",cell,true,!on);
            choice(Op::SizeAndLeading,5*j+size,{x,y,cell,step},"",on);
        }
    }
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
