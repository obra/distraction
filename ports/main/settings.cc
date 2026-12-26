#include "desk.h"
#include "light_control.h"
#include <algorithm>
#include <cstdlib>

namespace folio {
using namespace pocketboard;
using namespace evener;
namespace {
constexpr LightControl lightScale{552,90,9};
constexpr int intervals[]={1,3,5,10,20};
constexpr int edgeStart[]={18,142,351,534};
constexpr const char* assignments[]={"Off","Brightness","Warmth"};

int setting(const char* name,int fallback,int high) {
    auto value=load(name);
    if (value.empty()) return fallback;
    char* end=nullptr;
    long n=std::strtol(value.c_str(),&end,10);
    return *end || n<0 || n>high ? fallback : int(n);
}
}

void Desk::restoreDisplay() {
    brightness=setting("lamp",0,100);
    warmth=setting("warmth",50,100);
    light(brightness,warmth);
    left=Edge(setting("leftEdge",int(Edge::Warmth),2));
    right=Edge(setting("rightEdge",int(Edge::Brightness),2));
    immersive=setting("immersive",0,1);
    int cadence=setting("refresh",10,20);
    for (int n:intervals) if (cadence==n) interval=n;
}

bool Desk::adjustLight(Input input) {
    if (input.key==Key::Slide && dragging==Edge::Off) {
        dragging=input.x<screen.width/2 ? left : right;
        initial=dragging==Edge::Brightness ? brightness : warmth;
    }
    if (dragging==Edge::Off) return false;
    auto& level=dragging==Edge::Brightness ? brightness : warmth;
    if (input.key==Key::Slide) {
        int value=std::clamp(initial+input.y/4,0,100);
        if (level!=value) {
            level=value;
            light(brightness,warmth);
        }
        return false;
    }
    // Update the lamp during the gesture, the screen and flash only on lift.
    auto channel=dragging;
    dragging=Edge::Off;
    if (initial==level) return false;
    if (!save(channel==Edge::Brightness ? "lamp" : "warmth",std::to_string(level))) {
        level=initial;
        light(brightness,warmth);
        note="Light setting could not be saved.";
    }
    return view==View::Settings;
}

void Desk::settings() {
    screen.heading("Settings");
    auto slider=[&](int y,std::string name,int level,std::string value) {
        screen.text(Serif(textSize),30,y+30,name,326);
        screen.text(Sans(labelSize),507-plus_font::MeasureText(Sans(labelSize),value.data(),value.size()).width,y+29,value,180);
        screen.button({12,y+33,72,65,"−"},false);
        screen.button({468,y+33,72,65,"+"},false);
        lightScale.draw(y+65,level,[&](int x,int top,int w,int h){ screen.fill(x,top,w,h); });
    };
    slider(107,"Brightness",brightness,brightness ? std::to_string(brightness)+"%" : "Off");
    slider(230,"Warmth",warmth,std::to_string(warmth)+"%");
    auto row=[&](int y,std::string label,std::string value) {
        screen.fill(18,y,516,1);
        screen.text(Serif(textSize),30,y+60,label,315);
        screen.text(Sans(labelSize),476-plus_font::MeasureText(Sans(labelSize),value.data(),value.size()).width,y+57,value,212);
        for (int i=0;i<24;++i) screen.fill(501+std::min(i,23-i),y+36+i,4,2);
    };
    row(367,"Reading controls",immersive ? "Immersive" : "Standard");
    row(466,"Network",connection(network.stage));
#ifdef EEGO_A4_TRIAL
    row(565,"Open CrossPoint","");
#endif
    screen.fill(18,663,516,2);
    if (!note.empty()) screen.text(Sans(labelSize),18,730,note,516,true);
    else {
        screen.button({0,673,162,84,"Back"},false);
        screen.button({374,673,166,84,"Sleep"},false);
    }
}

void Desk::readingControls() {
    screen.heading("Reading controls");
    screen.text(Serif(textSize),28,139,"Immersive reading",350);
    screen.choice({391,91,134,69,immersive ? "On" : "Off"},immersive);
    screen.text(Sans(labelSize),28,184,"Tap the page to show controls.",496);
    screen.fill(20,218,512,1);
    for (int i=0;i<2;++i) {
        int y=226+131*i;
        screen.text(Serif(textSize),28,y+40,i ? "Swipe on the right" : "Swipe on the left",490);
        for (int j=0;j<3;++j)
            screen.choice({edgeStart[j],y+54,edgeStart[j+1]-edgeStart[j],65,assignments[j]},(i ? right : left)==Edge(j));
    }
    screen.fill(20,508,512,1);
    screen.text(Serif(textSize),28,558,"Full refresh",220);
    screen.text(Sans(labelSize),251,556,interval==1 ? "Every change" : "Every "+std::to_string(interval)+" changes",278,true);
    for (int i=0;i<5;++i)
        screen.choice({18+i*103,576,103,70,std::to_string(intervals[i])},intervals[i]==interval);
    screen.fill(18,674,516,2);
    if (!note.empty()) screen.text(Sans(labelSize),18,730,note,516,true);
    else {
        screen.button({0,681,162,84,"Back"},false);
        screen.button({285,681,250,84,"Clear screen"},false);
    }
}

bool Desk::settingInput(Input tap) {
    if (!note.empty()) { note.clear(); return true; }
    int x=tap.x,y=tap.y;
    auto store=[&](const char* name,int value) {
        if (save(name,std::to_string(value))) return true;
        note="Could not save settings.";
        return false;
    };
    if (view==View::Reading) {
        if (y>=83 && y<218) {
            if (store("immersive",!immersive)) immersive=!immersive;
        } else if ((y>=275 && y<350) || (y>=406 && y<481)) {
            int choice=x<edgeStart[1] ? 0 : x<edgeStart[2] ? 1 : 2;
            bool first=y<350;
            if (store(first ? "leftEdge" : "rightEdge",choice)) (first ? left : right)=Edge(choice);
        } else if (y>=570 && y<655) {
            int value=intervals[std::clamp((x-18)/103,0,4)];
            if (store("refresh",value)) interval=value;
        } else if (y>=674 && x<182) back();
        else if (y>=674 && x>=285) clean=true;
        else return false;
        return true;
    }
    if ((y>=140 && y<215) || (y>=263 && y<338)) {
        bool first=y<215;
        auto& level=first ? brightness : warmth;
        int value=lightScale.select(x,level,!first);
        if (value==level) return false;
        if (store(first ? "lamp" : "warmth",value)) {
            level=value;
            light(brightness,warmth);
        }
    } else if (y>=367 && y<466) show(View::Reading);
    else if (y>=466 && y<565) show(View::Network);
#ifdef EEGO_A4_TRIAL
    else if (y>=565 && y<663) show(View::Restart);
#endif
    else if (y>=663 && x<185) back();
    else if (y>=663 && x>=360) sleep();
    else return false;
    return true;
}
}

namespace folio {
void Desk::restartPage() {
    screen.heading(title);
    screen.text(Serif(titleSize,true),20,160,"The A4 will restart.",512);
    screen.text(Serif(textSize),20,240,"To return, open Settings in",512);
    screen.text(Serif(textSize),20,284,"CrossPoint and choose",512);
    screen.text(Serif(textSize,true),20,328,"System  >  Open Distraction.",512);
    screen.fill(18,413,516,1);
    for (size_t i=0;i<items.size();++i)
        screen.button({16+int(i)*266,435,254,95,items[i].title},focus==i);
    if (!note.empty()) screen.text(Sans(labelSize),16,600,note,520,true);
}

void Desk::networks() {
    if (wire.readOnly()) {
        screen.heading("Mac connection");
        screen.text(Serif(textSize),22,151,"Edition and Evener are read-only.",508);
        screen.text(Sans(labelSize),22,214,"Using the Mac’s network.",508);
        screen.fill(18,689,516,2);
        screen.button({0,692,184,76,"Back"},false);
        return;
    }
    auto wifi=pocket::WifiConnectionSnapshot();
    screen.heading("Network");
    screen.button({332,3,204,58,wifi.scanning ? "Scanning" : "Scan again"},false);
    screen.text(Serif(textSize,true),18,122,"Wi-Fi",150);
    screen.text(Sans(labelSize),187,122,wifi.connected ? pocket::WifiSsidLabel(wifi.ssid) :
                wifi.connecting ? "Connecting" : "Disconnected",343);
    screen.text(Serif(textSize,true),18,174,"Tailscale",165);
    screen.text(Sans(labelSize),187,174,connection(network.stage),343);
    screen.fill(18,199,516,2);
    screen.text(Sans(labelSize,true),18,236,note.empty() ? "Nearby networks" : note,516);
    size_t count=items.size()-2;
    focus=std::min(focus,items.size()-1);
    size_t start=focus<count ? focus/5*5 : 0;
    for (size_t i=start;i<count && i<start+5;++i) {
        int y=249+int(i-start)*72;
        if (i!=start) screen.fill(18,y,516,1);
        if (i==focus) screen.fill(7,y+12,5,47);
        screen.text(Serif(textSize,true),20,y+46,items[i].title,366);
        screen.text(Sans(labelSize),392,y+45,items[i].detail,142,true);
    }
    if (!count) screen.text(Serif(textSize),18,310,wifi.scanning ? "Looking for Wi-Fi…" : "No networks found",516,true);
    screen.fill(18,612,516,1);
    screen.button({12,617,256,66,"Other network"},false);
    if (count>5) screen.button({274,617,254,66,std::to_string(start+1)+"–"+
        std::to_string(std::min(start+5,count))+" of "+std::to_string(count)},false);
    screen.fill(18,689,516,2);
    screen.button({0,692,184,76,"Back"},false);
    if (start) screen.button({184,692,184,76,"Earlier"},false);
    if (start+5<count) screen.button({368,692,184,76,"More"},false);
}

bool Desk::networkInput(Input tap) {
    if (wire.readOnly()) {
        if (tap.y<689 || tap.x>=184) return false;
        back();
        return true;
    }
    auto wifi=pocket::WifiConnectionSnapshot();
    if (wifi.revision!=scanVersion) return true;
    size_t count=items.size()-2;
    size_t start=focus<count ? focus/5*5 : 0;
    size_t index;
    if (tap.y<79 && tap.x>=322 && !wifi.scanning) index=count+1;
    else if (tap.y>=249 && tap.y<609) {
        index=start+(tap.y-249)/72;
        if (index>=count) return false;
    } else if (tap.y>=612 && tap.y<689 && tap.x<272) index=count;
    else if (tap.y>=689) {
        if (tap.x<184) back();
        else if (tap.x<368 && start) focus=start-5;
        else if (tap.x>=368 && start+5<count) focus=start+5;
        else return false;
        return true;
    } else return false;
    auto run=items[index].run;
    run();
    return true;
}
}
