#include "desk.h"
#include "sessions.h"
#include <algorithm>
#include <optional>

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

void Desk::home() {
    auto issue=edition ? edition->view() : nullptr;
    auto state=reader.view();
    Home page{&recentBook,issue.get(),state.get(),connection(network.stage),note,wire.readOnly(),resumeBook};
    homeHits.clear();
    std::optional<Destination> last;
    page.render([&](auto& face,int x,int y,const auto& label,int w){ screen.text(face,x,y,label,w); },
                screen,
                [&](Destination to,int x,int y,int w,int h) {
        // The preview and artwork share one stop for button navigation.
        if (last==to) {
            homeHits.emplace_back(Hit{x,y,w,h,{}},items.size()-1);
            return;
        }
        last=to;
        homeHits.emplace_back(Hit{x,y,w,h,{}},items.size());
        if (homeFocus && focus==items.size()) {
            bool dark=screen.theme==Theme::SnowCrash && y<screen.height-4*books::sizes[0];
            screen.fill(x+5,y+14,5,h-28,!dark);
        }
        add({},[this,to] {
            offset=0;
            passage.clear();
            earlier.clear();
            switch (to) {
            case Destination::Books:
                show(View::Library);
                if (resumeBook && !bookView.rows.empty() && bookView.rows.front().recent &&
                    bookView.rows.front().title==recentBook.title)
                    bookAction(books::Op::Select,0);
                break;
            case Destination::Edition: show(View::Edition); break;
            case Destination::Evener: show(View::Evener); break;
            case Destination::Library: show(View::Library); break;
            case Destination::Sections: show(View::Edition); news(News::Topics); break;
            case Destination::Projects: show(View::Evener); session(Operation::Projects); break;
            case Destination::Live: show(View::Evener); session(Operation::Live); break;
            case Destination::Settings: show(View::Settings); break;
            case Destination::Receive: show(View::Files); break;
            case Destination::Sleep: sleep(); break;
            }
        });
    });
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
    if (wire.readOnly()) {
        title="Mac connection";
        add("Back to Settings",[this]{back();},"Using the Mac’s network");
        return;
    }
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
