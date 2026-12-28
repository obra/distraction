#pragma once
#include "device_settings.h"
#include "light_control.h"
#include "navigation.h"
#include "theme.h"
#include "app_index.h"
#include "sky.h"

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
    constexpr const char* names[]={"Snow Crash","Diamond Age"};
    for (int i=0;i<2;++i) {
        int y=nav::bar+i*height/2, end=nav::bar+(i+1)*height/2;
        int center=(y+end)/2;
        auto sample=panel;
        sample.theme=Theme(i+1);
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
        } else {
            art::draw(sample,art::flourish,x,center-67,span-8);
            art::draw(sample,art::valley,x,center+34,span-8);
        }
        sample.text(face,x,center+books::sizes[4]/3+6,names[i],span);
        sample.text(Sans(small),x,end-small*2,i ? "Illustrated paper" : "Live work & tasks",span);
        target(Item::ChooseTheme,0,y,width,end-y,i+1);
    }
}

struct Settings {
    int brightness, warmth;
    bool immersive, readOnly;
    std::string network, note;
    bool crosspoint=false, night=false, taildrop=false;
    std::string hub{};
    bool precise=false;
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

// The thumb is the current setting. A drag lands on the same scale as a
// tap, regardless of which instrument or sheet shows it.
inline void dial(auto& panel,int center,int level,bool warmth) {
    const int start=lightScale.inset, end=width-start, at=lightScale.position(level);
    constexpr int r=small-1;
    if (panel.theme==Theme::SnowCrash) {
        // An illuminated skyline for the lamp and angled fins for heat.
        panel.fill(start,center+15,end-start,2);
        int n=0;
        for (int x=start;x<=end-7;x+=10,++n) {
            int h=warmth ? 7+(x-start)*26/(end-start) : 10+(n*13+n*n*3)%24;
            if (warmth) {
                for (int y=0;y<h;++y)
                    panel.fill(x+y/5,center+14-y,x<=at ? 6 : 1,1);
            } else {
                panel.fill(x,center+15-h,8,h);
                if (x>at) panel.fill(x+2,center+17-h,4,h-3,false);
                else for (int y=4;y<h-3;y+=6) panel.fill(x+2,center+15-h+y,3,2,false);
            }
        }
        ui::plate(panel,at-r,center-r,2*r,2*r,8);
        for (int d=-6;d<=6;d+=6) panel.fill(at+d-1,center-9,2,18,false);
        return;
    }
    // An engraved scale. The pointer travels with the sun.
    panel.fill(start,center+8,end-start,1);
    panel.fill(start,center+12,end-start,2);
    for (int i=0;i<=40;++i) {
        int x=start+(end-start)*i/40, h=i%5==0 ? 19 : i%2==0 ? 11 : 6;
        panel.fill(x-1,center+8-h,i%5 ? 1 : 3,h);
    }
    ui::lozenge(panel,at,center,r+4);
    ui::lozenge(panel,at,center,r+1,false);
    art::draw(panel,warmth ? art::warmth : art::sun,at-r*2/3,center-r*2/3,4*r/3);
}

template<class Item>
void lights(auto& panel,auto target,int offset,int brightness,int warmth) {
    auto slider=[&](Item item,int y,const char* name,int level) {
        y+=offset;
        bool heat=item==Item::Warmth;
        bool snow=panel.theme==Theme::SnowCrash;
        auto value=level || heat ? std::to_string(level)+"%" : "Off";
        auto& face=ui::title(panel.theme,text);
        int label=nav::measure(face,name);
        int span=nav::measure(Sans(small,true),value);
        int x=left+2*text;
        art::draw(panel,heat ? art::warmth : art::sun,left,y-text,text+8);
        panel.text(face,x,y,name,label);
        int right=width-left-span;
        if (snow) {
            ui::plate(panel,right-small,y-small-6,span+small,small+11,8);
            panel.text(Sans(small,true),right-small/2,y-2,value,span,false,true);
            for (int i=x+label+20;i<right-small-15;i+=10) panel.fill(i,y-8,5,2);
        } else {
            for (int i=x+label+15;i<right-14;i+=9) panel.fill(i,y-4,2,2);
            panel.text(Sans(small,true),right,y,value,span);
        }
        int center=y+(compact ? 35 : 54), side=lightScale.inset-lightScale.cap;
        ui::step(panel,side/2,center,false);
        ui::step(panel,width-side/2,center,true);
        dial(panel,center,level,heat);
        target(item,0,y+(compact ? 3 : 12),width,compact ? 75 : 84);
    };
    slider(Item::Brightness,compact ? 137 : 138,"Brightness",brightness);
    slider(Item::Warmth,compact ? 260 : 280,"Warmth",warmth);
}

// Opening the sheet keeps the current app alive. Its controls are the only
// active ones until dismissal, even over a link or a full-bleed page.
// Keep the tab inside the title strip. The narrowest gap is between the
// chapter label and bookmark on the A4. Hidden headers have no touch target.
inline bool tabAt(int x,int y) {
    return std::abs(x-width/2)<2*small && y>=0 && y<books::Layout::contentTop(false);
}

inline void switcherTab(auto& panel,bool home=false) {
    constexpr int mid=width/2, half=2*small, depth=compact ? 10 : 12;
    bool snow=panel.theme==Theme::SnowCrash;
    bool ink=!(home && snow);
    for (int y=0;y<depth;++y) {
        int span=half-y;
        if (snow) panel.fill(mid-span,y,2*span,1,ink);
        else {
            panel.fill(mid-span,y,2*span,1);
            if (y<depth-2) panel.fill(mid-span+3,y,2*span-6,1,false);
        }
    }
    for (int y=0;y<depth-4;++y)
        panel.fill(mid-depth+4+y,y+2,2*(depth-4-y),1,snow ? !ink : ink);
    for (int x:{mid-half/2,mid+half/2}) {
        if (snow) ui::slashes(panel,x-6,2,depth-4,2,!ink);
        else ui::lozenge(panel,x,depth/2-1,2);
    }
}

inline constexpr int switcherApps=AppIndex::height;
inline constexpr int switcherHeight=ThumbIndex::bottom+11;

template<class Item>
void switcher(auto& panel,auto target,int brightness,int warmth,Item current,const Home& home,auto jump,ThumbIndex& thumb) {
    constexpr int apps=switcherApps, end=switcherHeight;
    constexpr int third=width/3;
    bool snow=panel.theme==Theme::SnowCrash;
    panel.fill(0,0,width,end,false);
    target(Item::Reveal,0,end,width,books::Sheet::height-end);
    if (thumb.draw<Item>(panel,home,target,jump)) {
        ui::rule(panel,inset,end-11,column);
        panel.fill(0,end-4,width,4);
        return;
    }
    auto key=[&](Item item,int i,const char* name) {
        int x=i*third;
        ui::key(panel,x,0,third,nav::bar,name,item==current);
        target(item,x,0,third,nav::bar);
    };
    key(Item::Reveal,0,"Close");
    key(Item::Home,1,"Home");
    key(Item::Settings,2,"Settings");
    AppIndex index{home,thumb};
    if (snow) index.console(panel,current,target,jump);
    else index.volumes(panel,current,target,jump);
    lights<Item>(panel,target,apps,brightness,warmth);
    ui::rule(panel,inset,end-11,column);
    panel.fill(0,end-4,width,4);
}

template<class Item>
void root(auto& panel,auto target,const Settings& state,const std::string& from) {
    nav::heading(panel,from,"Settings");
    ui::key(panel,nav::cancelLeft,0,nav::parentWidth,nav::bar,"Themes");
    target(Item::Themes,nav::cancelLeft,0,nav::parentWidth,nav::bar);
    if (state.precise) lights<Item>(panel,target,0,state.brightness,state.warmth);
    else {
        Sky::draw(panel,state.brightness,state.warmth);
        target(Item::Sky,inset,Sky::top,column,Sky::bottom-Sky::top);
    }
    if constexpr (!compact) {
        nav::toggle(panel,left,423,column,"Night mode",state.night);
        panel.text(Sans(small),width/2,423+small/3,state.night ? "Night settings" : "Daytime settings",width/2-left,true);
        target(Item::NightMode,0,378,width,100);
    }
    int y=compact ? 367 : 478;
    // Lift the screen to expose the fine light controls. The adjacent
    // reading label stays in place when the sky switches to scales.
    const int height=state.readOnly ? (compact ? 126 : 192) : (compact ? 99 : 114);
    const int span=std::min((height-4)*192/100,width*2/5);
    const int x=inset+width*2/5;
    const bool snow=panel.theme==Theme::SnowCrash;
    int layer=0;
    auto row=[&](Item item,const art::Print& plate,const char* name,const std::string& detail) {
        int center=y+height/2, label=x+text, end=width-left;
        int at=inset+(x-inset-span)/2;
        int top=center-span*plate.height/plate.width/2;
        if (layer++) {
            for (int hole:{16,108}) {
                int px=at+hole*span/plate.width;
                for (int i=top-height+(hole==16 ? 75 : 97)*span/plate.width;
                     i<top+(hole==16 ? 58 : 80)*span/plate.width;i+=7)
                    panel.fill(px,i,1,3);
            }
            ui::separator(panel,label,y,end-label);
        }
        art::draw(panel,plate,at,top,span);
        int pin=at+span*168/192;
        panel.fill(pin,center,label-pin-8,2);
        ui::lozenge(panel,pin,center,4);
        if (snow) panel.fill(label-10,center-6,4,14);
        else ui::lozenge(panel,label-10,center,4);
        int base=center+text/3-(detail.empty() ? 0 : small*2/3);
        bool toggle=false;
        if constexpr (!compact) toggle=item==Item::Taildrop;
        if (toggle) nav::toggle(panel,label,center,end-label,name,state.taildrop);
        else {
            panel.text(ui::title(panel.theme,text),label,base,name,end-label-24);
            if (!detail.empty()) panel.text(Sans(small),label,base+small+8,detail,end-label-24);
            nav::chevron(panel,end-12,center,true);
        }
        int split=0;
        if (item==Item::ReadingControls) {
            split=x;
            target(Item::Scales,0,y,split,height);
            auto caption=state.precise ? "Sky" : "Fine tune";
            int w=nav::measure(Sans(small,true),caption)+18;
            int b=center+height/2-10;
            ui::plate(panel,x-w-2,b-small-3,w,small+8,6);
            panel.text(Sans(small,true),x-w-2,b,caption,w,true,true);
        }
        target(item,split,y,width-split,height);
        y+=height;
    };
    ui::rule(panel,inset,y-5,column);
    row(Item::ReadingControls,art::displayPlate,"Reading controls",state.immersive ? "Immersive" : "Standard");
    if (state.readOnly) row(Item::MacConnection,art::radioPlate,"Mac connection","Read-only");
    else {
        row(Item::Network,art::radioPlate,"Network",state.network);
        if constexpr (!compact) {
            row(Item::Hubs,art::hubPlate,"Evener Hubs",state.hub);
            row(Item::Taildrop,art::storagePlate,"Taildrop","");
        }
        if (state.crosspoint) row(Item::CrossPoint,art::bootPlate,"Open CrossPoint","Restart");
    }
    if (state.readOnly) {
        if (!compact) {
            auto& scene=snow ? art::city : art::valley;
            art::draw(panel,scene,inset,y+12,column);
        }
        panel.text(Sans(small),inset,compact ? 648 : 1105,"Tap the top tab for apps and light.",column,true);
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

// The miniature shares the toggle’s tap area and shows which page
// furniture will disappear. Keep the three touch zones at equal widths.
inline void pageSample(auto& panel,int right,int center,bool immersive) {
    constexpr int h=compact ? 114 : 164, w=h*width/books::Sheet::height;
    int x=right-w, y=center-h/2, bar=immersive ? 0 : h/8;
    panel.fill(x,y,w,h);
    panel.fill(x+2,y+2+bar,w-4,h-4-2*bar,false);
    if (bar) {
        panel.fill(x+6,y+bar/2,w/2,3,false);
        panel.fill(x+6,y+h-bar/2-2,w-12,2,false);
    }
    for (int i=0;i<h-2*bar-14;i+=7)
        panel.fill(x+7,y+bar+7+i,(w-14)*(i%35==28 ? 2 : 3)/3,3);
    int mid=x+w/2;
    ui::plate(panel,x+2,center-16,w-4,32,7,false);
    nav::chevron(panel,x+7,center,false);
    nav::chevron(panel,right-19,center,true);
    for (int i=-1;i<=1;++i) panel.fill(mid+i*7-2,center-2,4,4);
}

template<class Item>
void reading(auto& panel,auto target,const Reading& state) {
    nav::heading(panel,"Settings","Reading controls");
    pageSample(panel,width-left,compact ? 140 : 178,state.immersive);
    nav::toggle(panel,left,compact ? 128 : 160,width-2*left-100,"Immersive reading",state.immersive);
    panel.text(Sans(small),left,compact ? 184 : 226,"Tap the center to show controls.",width-2*left);
    constexpr int divider=compact ? 218 : 282;
    target(Item::Immersive,0,nav::bar,width,divider-nav::bar);
    ui::rule(panel,inset,divider,column);
    auto choice=[&](Item item,int x,int y,int w,int h,const std::string& label,int value,int current) {
        nav::choice(panel,x,y,w,h,label,value==current);
        target(item,x,y,w,h,value);
    };
    if constexpr (compact) {
        constexpr int edges[]={18,142,351,534};
        constexpr const char* names[]={"Off","Brightness","Warmth"};
        for (int i=0;i<2;++i) {
            int y=226+131*i;
            auto& face=ui::title(panel.theme,text);
            panel.text(face,left,y+40,i ? "Right edge" : "Left edge",column/2);
            panel.text(Sans(small),width/2,y+40,"Swipe up or down",width/2-left,true);
            ui::rail(panel,inset,y+54,column,65,1);
            for (int j=0;j<3;++j)
                choice(i ? Item::RightEdge : Item::LeftEdge,edges[j],y+54,edges[j+1]-edges[j],65,
                       names[j],j,i ? state.rightEdge : state.leftEdge);
        }
        panel.fill(inset,508,column,1);
    }
    int y=compact ? 558 : 366;
    auto cadence=!state.interval ? (compact ? "Never" : "Automatic") : state.interval==1 ? "Every change" :
                 "Every "+std::to_string(state.interval)+" changes";
    panel.text(ui::title(panel.theme,text),left,y,"Full refresh",width/2-left);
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
        panel.text(ui::title(panel.theme,text),left,618,"Sleep after",column);
        art::draw(panel,art::moon,width-left-44,579,40);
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
