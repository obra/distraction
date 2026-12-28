#pragma once
#include "device_settings.h"
#include "light_control.h"
#include "navigation.h"
#include "theme.h"

namespace evener::settings_ui {
using nav::compact;
using nav::width;
using nav::inset;
inline constexpr int column=width-2*inset, left=compact ? 30 : 36;
inline constexpr int text=books::sizes[0], small=books::sizes[3];
inline constexpr LightControl lightScale{width,compact ? 90 : 142,compact ? 9 : 20};

template<class Item>
void themes(auto& panel,auto target) {
    nav::heading(panel,"Settings","Themes");
    constexpr int height=books::Sheet::height-nav::bar-6;
    constexpr int size=compact ? 152 : 204, x=compact ? 88 : 106;
    constexpr const char* names[]={"Apple","Snow Crash","Diamond Age"};
    for (int i=0;i<3;++i) {
        int y=nav::bar+i*height/3, end=nav::bar+(i+1)*height/3;
        int center=(y+end)/2;
        auto sample=panel;
        sample.theme=Theme(i);
        ui::frame(sample,y,end);
        const auto& face=ui::title(sample.theme,books::sizes[4]);
        const auto& book=ui::icon(sample.theme,art::books);
        art::draw(sample,book,width-left-size,center-size*book.height/(2*book.width),size);
        int span=width-left-size-x-4;
        int radius=small-4;
        ui::bezel(sample,x/2-radius+5,center-radius,2*radius,2*radius);
        if (panel.theme==sample.theme)
            ui::keyFace(sample,x/2-radius+11,center-radius+6,2*radius-12,2*radius-12);
        if (sample.theme==Theme::SnowCrash) {
            ui::slashes(sample,x,center-49,16,6);
            art::draw(sample,art::city,x,center+34,span-8);
        } else if (sample.theme==Theme::DiamondAge) {
            art::draw(sample,art::flourish,x,center-67,span-8);
            art::draw(sample,art::valley,x,center+34,span-8);
        } else {
            for (int i=0;i<6;++i) sample.fill(x,center-59+4*i,span-8,2);
        }
        sample.text(face,x,center+books::sizes[4]/3+6,names[i],span);
        target(Item::ChooseTheme,0,y,width,end-y,i);
    }
}

struct Settings {
    int brightness, warmth;
    bool immersive, readOnly;
    std::string network, note;
    bool crosspoint=false, night=false, taildrop=false;
    std::string hub{};
};

inline void macConnection(auto& panel) {
    nav::heading(panel,"Settings","Mac connection");
    panel.text(Serif(text),left,nav::bar+85,"Edition and Evener are read-only.",width-2*left);
    panel.text(Sans(small),left,nav::bar+148,"Using the Mac’s network.",width-2*left);
}

// Each screen registers only the controls it draws. The device owns the
// actions and storage, including which settings can be changed in a preview.
template<class Item>
void footer(auto& panel,auto target,int y,const std::string& note,bool readOnly,Item action,const char* label) {
    ui::rule(panel,inset,y,column);
    int height=books::Sheet::height-y, baseline=y+height/2+small/3;
    if (!note.empty()) panel.text(Sans(small),inset,baseline,note,column,true);
    else if (!readOnly) {
        int x=width-(compact ? 266 : 294);
        ui::key(panel,x,y,width-x-left,height,label);
        target(action,x,y,width-x,height);
    }
}

template<class Item>
void root(auto& panel,auto target,const Settings& state,const std::string& from) {
    nav::heading(panel,from,"Settings");
    ui::key(panel,nav::cancelLeft,0,nav::parentWidth,nav::bar,"Themes");
    target(Item::Themes,nav::cancelLeft,0,nav::parentWidth,nav::bar);
    auto slider=[&](Item item,int y,const char* name,int level) {
        auto value=level || item==Item::Warmth ? std::to_string(level)+"%" : "Off";
        int span=plus_font::MeasureText(Sans(small),value.data(),value.size()).width;
        art::draw(panel,item==Item::Brightness ? art::sun : art::warmth,left,y-text,text+8);
        panel.text(ui::title(panel.theme,text),left+2*text,y,name,column/2);
        panel.text(Sans(small),width-left-span,y,value,span);
        int center=y+(compact ? 35 : 54), side=lightScale.inset-lightScale.cap;
        ui::step(panel,side/2,center,false);
        ui::step(panel,width-side/2,center,true);
        ui::slider(panel,lightScale.inset,width-lightScale.inset,center,lightScale.position(level));
        target(item,0,y+(compact ? 3 : 12),width,compact ? 75 : 84);
    };
    slider(Item::Brightness,compact ? 137 : 138,"Brightness",state.brightness);
    slider(Item::Warmth,compact ? 260 : 280,"Warmth",state.warmth);
    if constexpr (!compact) {
        nav::toggle(panel,left,423,column,"Night mode",state.night);
        panel.text(Sans(small),width/2,423+small/3,state.night ? "Night settings" : "Daytime settings",width/2-left,true);
        target(Item::NightMode,0,378,width,100);
    }
    int y=compact ? 367 : 478;
    constexpr int height=compact ? 99 : 114;
    auto row=[&](Item item,const art::Print& symbol,const char* name,const std::string& detail) {
        int center=y+height/2, end=width-left-36;
        int span=std::min<int>(end-width/2,plus_font::MeasureText(Sans(small),detail.data(),detail.size()).width);
        ui::separator(panel,inset,y,column);
        ui::symbol(panel,symbol,left,center,text+8);
        panel.text(ui::title(panel.theme,text),left+2*text,center+text/3,name,end-span-left-2*text-12);
        if (span) panel.text(Sans(small),end-span,center+small/3,detail,span);
        nav::chevron(panel,width-left-15,center,true);
        target(item,0,y,width,height);
        y+=height;
    };
    row(Item::ReadingControls,art::book,"Reading controls",state.immersive ? "Immersive" : "Standard");
    if (state.readOnly) row(Item::MacConnection,art::monitor,"Mac connection","Read-only");
    else {
        row(Item::Network,art::network,"Network",state.network);
        if constexpr (!compact) {
            row(Item::Hubs,art::hubs,"Evener Hubs",state.hub);
            ui::separator(panel,inset,y,column);
            nav::toggle(panel,left,y+height/2,column,"Taildrop",state.taildrop);
            target(Item::Taildrop,0,y,width,height);
            y+=height;
        }
        if (state.crosspoint) row(Item::CrossPoint,art::launch,"Open CrossPoint","");
    }
    auto note=state.readOnly && state.note.empty() ? "Changes last until you close this window." : state.note;
    footer(panel,target,compact ? 664 : 1136,note,state.readOnly,Item::Standby,"Sleep");
}

struct Reading {
    bool immersive, readOnly;
    int interval;
    std::string note;
    int leftEdge=0, rightEdge=0, sleepMinutes=0;
    bool feedback=false;
};

template<class Item>
void reading(auto& panel,auto target,const Reading& state) {
    nav::heading(panel,"Settings","Reading controls");
    nav::toggle(panel,left,compact ? 128 : 160,width-2*left,"Immersive reading",state.immersive);
    panel.text(Sans(small),left,compact ? 184 : 226,"Tap the center to show controls.",width-2*left);
    constexpr int divider=compact ? 218 : 282;
    target(Item::Immersive,0,nav::bar,width,divider-nav::bar);
    panel.fill(inset,divider,column,1);
    auto choice=[&](Item item,int x,int y,int w,int h,const std::string& label,int value,int current) {
        nav::choice(panel,x,y,w,h,label,value==current);
        target(item,x,y,w,h,value);
    };
    if constexpr (compact) {
        constexpr int edges[]={18,142,351,534};
        constexpr const char* names[]={"Off","Brightness","Warmth"};
        for (int i=0;i<2;++i) {
            int y=226+131*i;
            panel.text(Serif(text),left,y+40,i ? "Swipe on the right" : "Swipe on the left",width-2*left);
            for (int j=0;j<3;++j)
                choice(i ? Item::RightEdge : Item::LeftEdge,edges[j],y+54,edges[j+1]-edges[j],65,
                       names[j],j,i ? state.rightEdge : state.leftEdge);
        }
        panel.fill(inset,508,column,1);
    }
    int y=compact ? 558 : 366;
    auto cadence=!state.interval ? (compact ? "Never" : "Automatic") : state.interval==1 ? "Every change" :
                 "Every "+std::to_string(state.interval)+" changes";
    panel.text(Serif(text),left,y,"Full refresh",width/2-left);
    panel.text(Sans(small),width/2,y,cadence,width/2-inset,true);
    // Zero is Never at the end on A4 and Auto at the start on Plus.
    constexpr int count=std::size(refreshOptions);
    ui::rail(panel,inset,y+18,column,compact ? 70 : 96,count);
    for (int i=0;i<count;++i) {
        int value=refreshOptions[compact ? (i+1)%count : i], x=inset+i*column/count;
        choice(Item::RefreshEvery,x,y+18,inset+(i+1)*column/count-x,compact ? 70 : 96,
               value ? std::to_string(value) : (compact ? "Never" : "Auto"),value,state.interval);
    }
    if constexpr (!compact) {
        panel.fill(inset,532,column,1);
        panel.text(Serif(text),left,618,"Sleep after",column);
        constexpr int options=std::size(sleepOptions);
        ui::rail(panel,inset,636,column,96,options);
        for (int i=0;i<options;++i) {
            int value=sleepOptions[i], x=inset+i*column/options;
            choice(Item::Timeout,x,636,inset+(i+1)*column/options-x,96,
                   value ? std::to_string(value)+" min" : "Never",value,state.sleepMinutes);
        }
        if (!state.readOnly) {
            panel.fill(inset,786,column,1);
            nav::toggle(panel,left,872,column,"Vibration",state.feedback);
            target(Item::Feedback,0,786,width,172);
        }
    }
    footer(panel,target,compact ? 674 : 1136,state.note,state.readOnly,Item::CleanScreen,"Clear screen");
}
}
