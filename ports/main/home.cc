#include "desk.h"
#include "sessions.h"
#include <algorithm>

namespace folio {
using namespace evener;
std::string connection(Stage stage) {
    switch (stage) {
        case Stage::Online: return "Online";
        case Stage::Login: return "Sign in";
        case Stage::Clock: return "Syncing time";
        case Stage::Connecting: return "Connecting";
        case Stage::Denied: return "Access denied";
        case Stage::Failed: return "Check network";
        default: return "Offline";
    }
}

namespace {
void symbol(Canvas screen, int app, int y) {
    auto box=[&](int x,int top,int w,int h) {
        screen.fill(x,y+top,w,4);
        screen.fill(x,y+top+h-4,w,4);
        screen.fill(x,y+top,4,h);
        screen.fill(x+w-4,y+top,4,h);
    };
    if (app==0) {
        for (int i=0;i<48;++i) {
            int dy=std::min(i,47-i)/4;
            screen.fill(30+i,y+dy,1,4);
            screen.fill(30+i,y+dy+38,1,4);
        }
        for (int x : {30,52,74}) screen.fill(x,y+(x==52 ? 6 : 0),4,40);
    } else if (app==1) {
        box(30,0,48,46);
        screen.fill(38,y+8,32,7);
        for (int x : {38,56})
            for (int row=0;row<3;++row) screen.fill(x,y+20+7*row,14,3);
    } else {
        box(30,1,48,44);
        for (int i=0;i<18;++i) screen.fill(39+std::min(i,17-i),y+13+i,5,2);
        screen.fill(53,y+29,15,4);
    }
    for (int i=0;i<26;++i) screen.fill(502+std::min(i,25-i),y+10+i,5,2);
}
}

void Desk::home() {
    screen.heading(title);
    screen.text(Sans(labelSize,true),313,48,connection(network.stage),212,true);
    for (int i=0;i<3;++i) {
        int y=96+i*170;
        if (i) screen.fill(21,y,510,1);
        if (focus==size_t(i)) screen.fill(9,y+47,5,76);
        symbol(screen,i,y+63);
        screen.text(Serif(titleSize,true),107,y+79,items[i].title,380);
        screen.text(Sans(labelSize),107,y+119,items[i].detail,390);
    }
    screen.fill(21,606,510,3);
    if (!note.empty()) screen.text(Sans(labelSize),20,641,note,512,true);
    screen.fill(275,663,2,66);
    for (int i=0;i<2;++i) screen.button({12+264*i,653,264,92,items[i+3].title},focus==size_t(i+3));
}

void Desk::sessionList(const Reading& state) {
    SessionList list{state,wire.readOnly(),true,0,state.problem};
    list.draw(screen,[&](const auto& face,int x,int y,const auto& value,int w) {
        screen.text(face,x,y,value,w);
    },[&](int x,int y,int w,int h,Request request) {
        sessionHits.emplace_back(Hit{x,y,w,h,{}},std::move(request));
    });
}

bool Desk::sessionInput(pocketboard::Input input) {
    using pocketboard::Key;
    if (input.key==Key::Back) {
        if (reader.view()->project.key.empty()) back();
        else session(Operation::Projects);
        return true;
    }
    bool previous=input.key==Key::Left || input.key==Key::Up;
    bool next=input.key==Key::Right || input.key==Key::Down;
    for (const auto& [hit,request]:sessionHits) {
        if ((input.key==Key::Tap && hit.contains(input)) ||
            (previous && request.op==Operation::Previous) || (next && request.op==Operation::Next)) {
            if (request.op==Operation::None) back();
            else session(request.op,request.ref);
            return true;
        }
    }
    return false;
}

void Desk::networkList() {
    auto wifi=pocket::WifiConnectionSnapshot();
    scanVersion=wifi.revision;
    if (wifi.scanning) title="Finding networks";
    else if (network.stage==Stage::Online) title="Tailscale online";
    else if (network.stage==Stage::Connecting || network.stage==Stage::Clock) title=connection(network.stage);
    if (network.stage==Stage::Failed && !network.detail.empty()) note=network.detail;
    for (const auto& ap:wifi.access_points) {
        if (ap.ssid.empty()) continue;
        bool joined=wifi.connected && ap.ssid==wifi.ssid;
        add(pocket::WifiSsidLabel(ap.ssid),[this,id=ap.ssid]{
            ssid=id;
            edit(Entry::Password);
        },joined ? "Connected" : ap.secured ? "Secured" : "Open");
    }
    add("Other network",[this]{edit(Entry::Ssid);},"Enter a Wi-Fi name");
    add("Scan again",[this]{
        if (!pocket::RequestWifiScan()) note="Scan unavailable.";
        else focus=0;
    });
}
}
