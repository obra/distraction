#pragma once
#include "navigation.h"

namespace evener::ui {
inline const art::Print& icon(Theme theme,const art::Print& engraving) {
    if (theme==Theme::DiamondAge) return engraving;
    bool snow=theme==Theme::SnowCrash;
    if (&engraving==&art::books) return snow ? art::snowBooks : art::appleBooks;
    if (&engraving==&art::edition) return snow ? art::snowEdition : art::appleEdition;
    return snow ? art::snowEvener : art::appleEvener;
}

// The same frame encloses a launch target and its sample in the picker.
inline void frame(auto& panel,int top,int bottom) {
    constexpr int w=nav::width, gap=nav::compact ? 6 : 10;
    int y=top+gap, h=bottom-top-2*gap;
    if (panel.theme==Theme::Apple) {
        plate(panel,10,y,w-20,h+3,em+7);
        plate(panel,12,y+2,w-24,h-4,em+5,false);
    } else if (panel.theme==Theme::SnowCrash) {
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

inline void masthead(auto& panel,const std::string& status) {
    constexpr int w=nav::width, g=books::sizes[0], height=4*g;
    auto& label=Sans(em);
    int right=std::min(nav::measure(label,status),7*g);
    if (panel.theme==Theme::SnowCrash) {
        int length=nav::compact ? 290 : 364;
        panel.fill(0,0,w,height-6);
        art::draw(panel,art::masthead,g,(height-6-length*48/304)/2,length,false);
        slashes(panel,g+length+14,height/2-13,20,3,false);
        panel.text(label,w-g-right,5*g/2-3,status,right,false,true);
        return;
    }
    if (panel.theme==Theme::DiamondAge) {
        art::draw(panel,art::flourish,g,2,10*g);
        panel.text(title(panel.theme,books::sizes[4]),g,3*g+3,"Distraction",w-10*g);
        panel.text(label,w-g-right,5*g/2,status,right);
        return;
    }
    capsule(panel,g,g,2*g,2*g);
    art::draw(panel,art::rosette,g+g/4,g+g/4,3*g/2,false);
    panel.text(title(panel.theme,books::sizes[4]),7*g/2,5*g/2+2,"Distraction",w-11*g);
    panel.text(label,w-g-right,5*g/2-3,status,right);
}
}

