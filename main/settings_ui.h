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

// The seam divides two renderings of the same Home snapshot. Clip runs
// during drawing so neither reader needs a second framebuffer.
template<class Panel>
struct Proof {
    Panel& panel;
    Theme theme;
    int first,last;
    void fill(int x,int y,int w,int h,bool ink=true) {
        int from=std::max(first,y), end=std::min(last,y+h);
        if (from<end) panel.fill(x,nav::bar+from,w,end-from,ink);
    }
    void text(const auto& font,int x,int y,const std::string& label,int w,bool center=false,bool inverse=false) {
        auto metrics=font.metrics();
        if (y-metrics.ascent>=first && y+metrics.descent<=last)
            panel.text(font,x,nav::bar+y,label,w,center,inverse);
    }
};

inline constexpr int proofEnd=books::Sheet::height-(compact ? 90 : 114);
inline constexpr int proofMiddle=(nav::bar+proofEnd)/2;
inline int splitAt(int y) {
    if (y<nav::bar+40) return nav::bar;
    if (y>proofEnd-40) return proofEnd-1;
    return y;
}

template<class Item>
void themes(auto& panel,auto target,const Home& home,int split) {
    nav::heading(panel,"Settings","Themes");
    int seam=splitAt(split ? split : proofMiddle);
    int cut=seam-nav::bar;
    bool divided=seam>nav::bar && seam<proofEnd-1;
    constexpr int grip=32;
    for (int id:{1,2}) {
        bool snow=id==1;
        if (!divided && snow!=(seam==proofEnd-1)) continue;
        Proof proof{panel,Theme(id),!snow && divided ? cut+grip : 0,
                    snow && divided ? cut-grip : proofEnd-nav::bar};
        home.render([&](auto& face,int x,int y,const auto& label,int w){proof.text(face,x,y,label,w);},
                    proof,[](Destination,int,int,int,int){});
    }
    // This strip owns every touch on the proof, including apparent app
    // shortcuts. Only an explicit choice below can change the preference.
    target(Item::Compare,0,nav::bar,width,proofEnd-nav::bar);
    if (divided) {
        panel.fill(0,seam-grip,width,2*grip,false);
        for (int sign:{-1,1}) {
            panel.fill(0,seam+sign*29,width,3);
            for (int x:{left,width-left}) {
                for (int d=0;d<=10;++d) panel.fill(x-d,seam+sign*(17-d),2*d+1,1);
            }
        }
        panel.text(Sans(small,true),0,seam+small/3,"Tap or drag to compare",width,true);
    }
    int h=books::Sheet::height-proofEnd;
    panel.fill(0,proofEnd,width,h,false);
    panel.fill(0,proofEnd,width,3);
    for (int id:{1,2}) {
        int w=width/2,x=id==1 ? 0 : w;
        auto sample=panel;
        sample.theme=Theme(id);
        if (id==1) {
            ui::plate(sample,x+6,proofEnd+6,w-12,h-12,16);
            ui::slashes(sample,x+w-48,proofEnd+6,10,3,false);
        } else {
            ui::bezel(sample,x+7,proofEnd+7,w-14,h-14);
        }
        bool selected=panel.theme==sample.theme;
        int base=proofEnd+h/2+text/3-9;
        sample.text(ui::title(sample.theme,text),x,base,id==1 ? "Snow Crash" : "Diamond Age",w,true,id==1);
        sample.text(Sans(small),x,base+small+5,selected ? "Current" : "Use theme",w,true,id==1);
        target(Item::ChooseTheme,x,proofEnd,w,h,id);
    }
}

struct Settings {
    int brightness, warmth;
    bool immersive, readOnly;
    std::string network, note;
    bool crosspoint=false, night=false, taildrop=false;
    std::string hub{};
    bool precise=false;
    DeviceSettings otherLight{};
};

// Each branch terminates in the app it feeds. Read the last
// snapshot only. Having a credential says nothing about reachability.
inline constexpr int serviceTop=compact ? 212 : 336;
inline constexpr int serviceHeight=compact ? 232 : 360;

inline void macConnection(auto& panel,const evener::Reading* hub,const Issue* issue) {
    nav::heading(panel,"Settings","Mac connection");
    constexpr int radioWidth=compact ? 158 : 208;
    constexpr int joint=width/5, x=joint+radioWidth/2+18, span=width-x-left;
    constexpr int source=nav::bar+(serviceTop-nav::bar)/2;
    art::draw(panel,art::radioPlate,joint-radioWidth/2,source-radioWidth*50/192,radioWidth);
    panel.text(ui::title(panel.theme,text),x,source-5,"Mac network",span);
    panel.text(Sans(small),x,source+small+6,"Read-only",span);
    int start=source+radioWidth*50/192;
    panel.fill(joint-1,start,3,serviceTop+3*serviceHeight/2-start);
    for (int i:{0,1}) {
        int top=serviceTop+i*serviceHeight;
        int mid=top+serviceHeight/2;
        bool paired=i ? hub && hub->paired : issue && issue->paired;
        bool error=i ? hub && !hub->problem.empty() : issue && !issue->error.empty();
        bool busy=i ? hub && hub->busy : issue && issue->busy;
        std::string status=error ? "Last request failed" : busy ? "Loading…" :
                           paired ? "Paired" : "Not paired";
        int count=0;
        if (paired && !error && !busy) {
            if (i) {
                count=hub->sessions.size();
                if (count) status=std::to_string(count)+(count==1 ? " session loaded" : " sessions loaded");
            } else if (issue->paper) {
                count=std::count_if(issue->paper->sections.begin(),issue->paper->sections.end(),
                                    [](const auto& s){return s.kind=="topic" && s.topicID;});
                if (count) status=std::to_string(count)+(count==1 ? " section loaded" : " sections loaded");
            }
        }
        // Draw the branch up to its actual load, one tick per resident item.
        panel.fill(joint,mid,x-joint-10,2);
        constexpr int icon=compact ? 102 : 142;
        panel.fill(joint-icon/2-7,mid-icon/2-7,icon+14,icon+14,false);
        auto& image=ui::icon(panel.theme,i ? art::evener : art::edition);
        art::draw(panel,image,joint-icon/2,mid-icon*image.height/(2*image.width),icon);
        ui::rule(panel,x,top,span);
        panel.text(ui::title(panel.theme,books::sizes[2]),x,mid-text,i ? "Evener" : "Edition",span-28);
        if (paired) nav::chevron(panel,width-left-12,mid-2*text,true);
        panel.text(Sans(small),x,mid+small,status,span);
        int pitch=std::max(1,span/std::max(count,22));
        for (int k=0;k<count && k<span;++k)
            panel.fill(x+k*pitch,mid+small+18,std::max(1,pitch-4),k%5 ? 17 : 32);
    }
    panel.text(Sans(small),0,books::Sheet::height-38,"Tap a paired app to open it",width,true);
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
inline constexpr int tabDepth=compact ? 10 : 12;
inline bool tabAt(int x,int y,bool held=false) {
    // The tab sits above Swap and Release when a second passage is open.
    int bottom=held ? tabDepth+4 : books::Layout::contentTop(false);
    return std::abs(x-width/2)<2*small && y>=0 && y<bottom;
}

inline void switcherTab(auto& panel,bool home=false) {
    constexpr int mid=width/2, half=2*small, depth=tabDepth;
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

inline constexpr int switcherSky=nav::bar+AppIndex::height+(compact ? 46 : 60)-Sky::top;
inline constexpr int switcherHeight=ThumbIndex::end;

template<class Item>
void switcher(auto& panel,auto target,int brightness,int warmth,Item current,const Home& home,auto jump,ThumbIndex& thumb) {
    constexpr int end=ThumbIndex::tabs;
    constexpr int third=width/3;
    bool snow=panel.theme==Theme::SnowCrash;
    panel.fill(0,0,width,switcherHeight,false);
    target(Item::Reveal,0,switcherHeight,width,books::Sheet::height-switcherHeight);
    if (thumb.draw<Item>(panel,home,target,jump)) {
        thumb.rail<Item>(panel,home,target);
        if (thumb.pages()) {
            // The exposed page dismisses the preview. Its original Previous
            // and Next buttons would promise turns that cannot happen here.
            constexpr int y=std::max(switcherHeight,books::ReadingPage::footer);
            constexpr int h=books::Sheet::height-y;
            panel.fill(0,y,width,h,false);
            ui::key(panel,0,y,width,h,"Back to page "+std::to_string(thumb.page+1));
        }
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
    Sky::draw(panel,brightness,warmth,switcherSky);
    target(Item::Sky,inset,Sky::top+switcherSky,column,Sky::bottom-Sky::top);
    thumb.rail<Item>(panel,home,target);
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
        // Show both saved lamp positions. Only the sky joined to the
        // pointer above is editable, the other half recalls its own mix.
        constexpr int half=width/2, cy=424;
        for (bool night:{false,true}) {
            bool selected=night==state.night;
            int level=selected ? state.brightness : state.otherLight.brightness;
            int heat=selected ? state.warmth : state.otherLight.warmth;
            int x=night ? half : inset, w=half-inset;
            if (night) panel.fill(x,cy-36,w,72);
            else {
                panel.fill(x,cy-36,w,2);
                panel.fill(x,cy+34,w,2);
                panel.fill(x,cy-36,2,72);
            }
            int cx=x+40;
            if (!night) art::draw(panel,art::sun,cx-23,cy-23,46);
            else {
                ui::capsule(panel,cx-21,cy-21,42,42,false);
                ui::capsule(panel,cx-7,cy-25,40,40);
            }
            auto label=night ? "Night" : "Day";
            panel.text(ui::title(panel.theme,text),cx+40,cy-3,label,w-90,false,night);
            auto values=(level ? std::to_string(level)+"%" : "Off")+"  /  "+std::to_string(heat)+"% warm";
            panel.text(Sans(small),cx+40,cy+small+4,values,w-90,false,night);
            if (selected) {
                for (int d=0;d<13;++d) panel.fill(cx-d,cy-48+d,2*d+1,1);
                ui::lozenge(panel,x+w-28,cy-10,9,!night);
            } else target(Item::NightMode,night ? half : 0,378,half,100);
        }
        if (state.night) {
            panel.fill(width/2,cy-36,half-inset,2,false);
            panel.fill(width/2,cy+34,half-inset,2,false);
            panel.fill(width-inset-2,cy-36,2,72,false);
        }
        panel.keepContrast(inset,cy-36,column,72);
    }
    int y=compact ? 367 : 478;
    // Lift the screen to expose the fine light controls. The adjacent
    // reading label stays in place when the sky switches to scales.
    const int height=compact ? 74 : state.readOnly ? 145 : 114;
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
    if (state.readOnly) {
        row(Item::MacConnection,art::radioPlate,"Mac connection","Read-only");
        row(Item::Survey,art::radioPlate,"Wi-Fi","Inspect signals");
        row(Item::HubPreview,art::hubPlate,"Evener Hubs","Read-only");
    } else {
        row(Item::Network,art::radioPlate,"Network",state.network);
        row(Item::Hubs,art::hubPlate,"Evener Hubs",state.hub);
        if constexpr (!compact) row(Item::Taildrop,art::storagePlate,"Taildrop","");
        if (state.crosspoint) row(Item::CrossPoint,art::bootPlate,"Open CrossPoint","Restart");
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
    int sample=0;
};

// This page is a working model. Its paper turns without moving the book
// underneath, while changes to the bars and edge bindings are real.
inline constexpr int sampleLeft=compact ? 150 : 192, sampleRight=width-sampleLeft;
inline constexpr int sampleTop=compact ? 139 : 165, sampleBottom=compact ? 419 : 517;
inline constexpr int sampleWidth=sampleRight-sampleLeft;
inline constexpr int refreshTop=compact ? 527 : 650, refreshEnd=compact ? 660 : 795;
inline constexpr int sleepTop=854, sleepEnd=1010;

inline int turnSample(int page,bool forward) { return (page+(forward ? 1 : 2))%3; }

template<class Item>
void pageSample(auto& panel,auto target,const Reading& state) {
    constexpr int h=sampleBottom-sampleTop;
    constexpr int bar=compact ? 30 : 38, center=sampleTop+h/2;
    auto& label=ui::title(panel.theme,small);
    auto& face=ui::title(panel.theme,text);
    int base=(nav::bar+sampleTop)/2+small/3;
    panel.text(face,left,base,state.immersive ? "Immersive" : "With controls",width/2);
    panel.text(Sans(small),width/2-38,base,state.immersive ? "Tap center for bars" : "Tap center to hide bars",
               width/2+38-left,true);
    target(Item::Immersive,0,nav::bar,width,sampleTop-nav::bar);
    ui::plate(panel,sampleLeft,sampleTop,sampleWidth,h,14);
    int trim=state.immersive ? 6 : bar;
    panel.fill(sampleLeft+6,sampleTop+trim,sampleWidth-12,h-2*trim,false);
    if (!state.immersive) {
        panel.text(label,sampleLeft+14,sampleTop+bar-6,"Aa",54,false,true);
        for (int k=0;k<3;++k) panel.fill(sampleRight-46+10*k,sampleTop+bar/2,5,5,false);
        panel.text(label,sampleLeft,sampleBottom-9,std::to_string(state.sample+1)+" / 3",sampleWidth,true,true);
    }
    constexpr const char* titles[]={"Departure","Crossing","Landfall"};
    auto& picture=state.sample==0 ? art::city : state.sample==1 ? art::valley : art::gazette;
    int y=sampleTop+trim+12, inner=sampleWidth-32, x=sampleLeft+16;
    art::draw(panel,picture,x,y,inner);
    y+=inner*picture.height/picture.width+text+7;
    panel.text(face,x,y,titles[state.sample],inner,true);
    for (int i=0;y+16<sampleBottom-trim-11;++i) {
        y+=10;
        int length=(i+state.sample)%4==3 ? inner*2/3 : inner;
        panel.fill(x,y,length,4);
    }
    constexpr int third=sampleWidth/3;
    for (bool next:{false,true}) {
        int pos=next ? sampleRight-24 : sampleLeft+10;
        panel.fill(pos-4,center-16,22,32,false);
        nav::chevron(panel,pos,center,next);
        target(next ? Item::SampleNext : Item::SampleBack,next ? sampleRight-third : sampleLeft,
               sampleTop,third,h);
    }
    target(Item::Immersive,sampleLeft+third,sampleTop,sampleWidth-2*third,h);
    if constexpr (compact) {
        // The two handles flank the same edges they configure. Moving one
        // cannot change the opposite setting, even if the finger drifts.
        for (bool right:{false,true}) {
            int x=right ? sampleRight : 0, active=right ? state.rightEdge : state.leftEdge;
            panel.text(label,x,sampleTop+small+4,right ? "Right edge" : "Left edge",sampleLeft,true);
            constexpr const char* names[]={"Off","Brightness","Warmth"};
            for (int j=0;j<3;++j) {
                int start=sampleTop+36+j*80;
                int pad=right ? 0 : 8;
                if (j==active) {
                    ui::plate(panel,x+pad,start+11,sampleLeft-8,58,11);
                    panel.fill(right ? x-4 : sampleLeft-15,start+35,19,10);
                } else if (j) panel.fill(x+20,start,sampleLeft-40,1);
                panel.text(label,x+pad,start+40+small/3,names[j],sampleLeft-8,true,j==active);
                target(right ? Item::RightEdge : Item::LeftEdge,x,start,sampleLeft,80,j);
            }
        }
    } else {
        for (bool next:{false,true}) {
            int x=next ? sampleRight : 0, cx=x+sampleLeft/2;
            for (int i=0;i<3;++i)
                nav::chevron(panel,cx-24+i*17,center-16,next);
            panel.text(label,x,center+42,next ? "Next" : "Back",sampleLeft,true);
            target(next ? Item::SampleNext : Item::SampleBack,x,sampleTop,sampleLeft,h);
        }
    }
    panel.text(Sans(small),inset,sampleBottom+small+10,
               compact ? "Slide an edge setting or turn the sample page" : "Turn the sample page to try the layout",column,true);
}

template<class Item>
void cadence(auto& panel,auto target,const Reading& state) {
    int base=refreshTop-13;
    auto interval=state.interval;
    auto label=interval==refreshOff ? "Off" : !interval ? (compact ? "Never" : "Automatic") :
               interval==1 ? "Every change" :
               "Every "+std::to_string(interval)+" changes";
    panel.text(ui::title(panel.theme,text),inset,base,"Full refresh",column/2);
    panel.text(Sans(small),width/2,base,label,column/2,true);
    // A run of twenty sheets makes the spacing of scheduled clears visible.
    // Auto and Off have no fixed cadence. Leave their sheets unmarked.
    int high=compact ? 43 : 54;
    for (int i=0;i<20;++i) {
        int x=inset+i*column/20, w=column/20-3, y=refreshTop+5;
        bool clear=interval && (i+1)%interval==0;
        panel.fill(x,y,w,high);
        if (!clear) panel.fill(x+2,y+2,w-4,high-4,false);
        for (int j=0;j<4;++j) panel.fill(x+5,y+7+j*6,w-10,2,!clear);
        if (clear) ui::lozenge(panel,x+w/2,y+high-8,3,false);
        int closest=1;
        for (int n:refreshOptions)
            if (n && n!=refreshOff && std::abs(n-i-1)<std::abs(closest-i-1)) closest=n;
        target(Item::RefreshEvery,x,refreshTop,inset+(i+1)*column/20-x,high+16,closest);
    }
    int y=refreshTop+high+16;
    constexpr int count=std::size(refreshOptions);
    for (int i=0;i<count;++i) {
        int value=refreshOptions[compact ? (i+1)%count : i], x=inset+i*column/count;
        int w=inset+(i+1)*column/count-x;
        bool selected=value==interval;
        if (selected) {
            ui::plate(panel,x+2,y+4,w-4,refreshEnd-y-8,10);
            for (int k=0;k<10;++k) panel.fill(x+w/2-k,y-5+k,1+2*k,1);
        }
        auto name=value==refreshOff ? "Off" : value ? std::to_string(value) : compact ? "Never" : "Auto";
        panel.text(ui::title(panel.theme,small),x,(y+refreshEnd)/2+small/3,name,w,true,selected);
        target(Item::RefreshEvery,x,y,w,refreshEnd-y,value);
    }
}

template<class Item>
void sleepClock(auto& panel,auto target,int minutes) {
    panel.text(ui::title(panel.theme,text),inset,sleepTop-14,"Sleep after",column/2);
    auto value=minutes ? std::to_string(minutes)+(minutes==1 ? " minute" : " minutes") : "Never";
    panel.text(Sans(small),width/2,sleepTop-14,value,column/2,true);
    constexpr int count=std::size(sleepOptions), radius=27;
    ui::plate(panel,inset,sleepTop,column,sleepEnd-sleepTop,16);
    for (int i=0;i<75;++i)
        panel.fill(inset+10+i*83%(column-20),sleepTop+10+i*i*29%80,i%5 ? 2 : 4,2,false);
    for (int i=0;i<count;++i) {
        int x=inset+i*column/count, w=inset+(i+1)*column/count-x;
        int cx=x+w/2, cy=sleepTop+39+(i-2)*(i-2)*6;
        int delay=sleepOptions[i];
        bool selected=delay==minutes;
        if (delay) {
            ui::capsule(panel,cx-radius,cy-radius,2*radius,2*radius,false);
            if (i) ui::capsule(panel,cx-radius-49+i*12,cy-radius,2*radius,2*radius,true);
        } else art::draw(panel,art::sun,cx-22,cy-22,44,false);
        if (selected) {
            for (int dx:{-1,1})
                for (int k=0;k<10;++k)
                    panel.fill(cx+dx*(35+k),cy-k,1,k*2+1,false);
        }
        auto name=delay ? std::to_string(delay)+" min" : "Never";
        if (selected) ui::plate(panel,x+5,sleepEnd-49,w-10,43,10,false);
        panel.text(Sans(small,selected),x,sleepEnd-19,name,w,true,!selected);
        target(Item::Timeout,x,sleepTop,w,sleepEnd-sleepTop,delay);
    }
}

template<class Item>
void reading(auto& panel,auto target,const Reading& state) {
    nav::heading(panel,"Settings","Reading controls");
    pageSample<Item>(panel,target,state);
    ui::rule(panel,inset,sampleBottom+small+29,column);
    cadence<Item>(panel,target,state);
    if constexpr (!compact) {
        sleepClock<Item>(panel,target,state.sleepMinutes);
        if (!state.readOnly) {
            nav::toggle(panel,left,1072,column,"Vibration",state.feedback);
            target(Item::Feedback,0,sleepEnd,width,1136-sleepEnd);
        }
    }
    footer(panel,target,compact ? 674 : 1136,state.note,state.readOnly,Item::CleanScreen,"Clear screen");
}
}
