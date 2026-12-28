#pragma once
#include "navigation.h"

namespace evener::ui {
inline const art::Print& icon(Theme theme,const art::Print& engraving) {
    if (theme==Theme::DiamondAge) return engraving;
    if (&engraving==&art::books) return art::snowBooks;
    if (&engraving==&art::edition) return art::snowEdition;
    return art::snowEvener;
}

// The picker fits a complete frame in a single sample row.
inline void frame(auto& panel,int top,int bottom) {
    constexpr int w=nav::width, gap=nav::compact ? 6 : 10;
    int y=top+gap, h=bottom-top-2*gap;
    if (panel.theme==Theme::SnowCrash) {
        constexpr int cut=em+5;
        plate(panel,10,y,w-20,h,cut);
        plate(panel,13,y+3,w-26,h-6,cut-2,false);
        panel.fill(10,y,6,h/3);
        panel.fill(w-16,y+2*h/3,6,h/3);
        slashes(panel,w-84,y-1,10,4);
    } else {
        panel.fill(12,y,w-24,1);
        panel.fill(12,y+h,w-24,1);
        int ornament=nav::compact ? 96 : 144;
        panel.fill((w-ornament)/2,y,ornament,1,false);
        art::draw(panel,art::flourish,(w-ornament)/2,y-ornament*24/304,ornament);
        for (int x:{12,w-13}) {
            panel.fill(x,y,1,h);
            for (int side:{-1,1}) {
                int edge=side<0 ? y : y+h;
                int dx=x==12 ? 1 : -1;
                for (int i=0;i<21;++i) panel.fill(x+dx*i,edge-side*(20-i),2,2);
                lozenge(panel,x+dx*7,edge-side*7,4);
            }
        }
    }
}

inline int masthead(auto& panel,const std::string& status) {
    constexpr int w=nav::width, g=books::sizes[0], height=4*g;
    auto& label=Sans(em);
    int right=std::min(nav::measure(label,status),7*g);
    if (panel.theme==Theme::SnowCrash) {
        int length=nav::compact ? 290 : 364;
        panel.fill(0,0,w,height-6);
        art::draw(panel,art::masthead,g,(height-6-length*48/304)/2,length,false);
        slashes(panel,g+length+14,height/2-13,20,3,false);
        panel.text(label,w-g-right,5*g/2-3,status,right,false,true);
        art::draw(panel,art::city,0,height-6,w);
        return height-6+w*art::city.height/art::city.width;
    }
    {
        auto& heading=title(panel.theme,books::sizes[4]);
        int span=nav::measure(heading,"Distraction");
        int crest=(w-span)/2;
        art::draw(panel,art::flourish,12,g,crest-24);
        panel.text(heading,0,2*g+3,"Distraction",w,true);
        panel.text(Serif(em,false,true),w-crest,2*g,status,crest-6,true);
        art::draw(panel,art::valley,0,3*g,w);
        return 3*g+w*art::valley.height/art::valley.width;
    }

}
}
