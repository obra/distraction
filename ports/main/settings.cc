#include "desk.h"
#include "settings_ui.h"
#include "navigation.h"
#include <algorithm>
#include <cstdlib>

namespace folio {
using namespace pocketboard;
using namespace evener;
namespace {
int setting(const char* name,int fallback,int high) {
    auto value=load(name);
    if (value.empty()) return fallback;
    char* end=nullptr;
    long n=std::strtol(value.c_str(),&end,10);
    return *end || n<0 || n>high ? fallback : int(n);
}
}

void Desk::restoreDisplay() {
    screen.theme=Appearance{uint8_t(setting("theme",1,int(Theme::DiamondAge)))}.theme();
    brightness=setting("lamp",0,100);
    warmth=setting("warmth",50,100);
    light(brightness,warmth);
    left=Edge(setting("leftEdge",int(Edge::Warmth),2));
    right=Edge(setting("rightEdge",int(Edge::Brightness),2));
    immersive=setting("immersive",0,1);
    int cadence=setting("refresh",10,20);
    for (int n:refreshOptions) if (cadence==n) interval=n;
#ifdef EEGO_A4_TURN_SETTINGS
#ifdef EEGO_A4_DIRECT_BLACK_TRIAL
    // Trial startup leaves the reader's saved waveform available to normal builds.
    turnSettings.waveform=a4::Waveform::DirectBlack;
#else
    turnSettings.waveform=a4::Waveform(setting("waveform",int(turnSettings.waveform),int(a4::Waveform::DarkDeep)));
#endif
    turnSettings.manual=setting("manualGray",0,1);
    if (!setPageTurns(turnSettings)) {
        turnSettings.waveform=a4::Waveform::Standard;
        setPageTurns(turnSettings);
        note="Not enough memory for this waveform.";
    }
    bookType.darkText=newsType.darkText=a4::darkText(turnSettings.waveform);
#endif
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

void Desk::settings() { drawSettings(false); }
void Desk::readingControls() { drawSettings(true); }

void Desk::drawSettings(bool reading) {
    settingTargets.clear();
    auto target=[&](Setting item,int x,int y,int w,int h,int value=0) {
        settingTargets.push_back({item,x,y,w,h,value});
    };
#ifdef EEGO_A4_TURN_SETTINGS
    if (view==View::Turns) {
        nav::heading(screen,"Reading","Gray refresh");
        screen.text(Sans(labelSize),30,103,"For reading in Books and Edition.",492);
        int y=116;
        auto option=[&](a4::Waveform waveform,const char* label,const char* detail) {
            bool selected=turnSettings.waveform==waveform;
            screen.fill(18,y,516,1);
            screen.text(Serif(textSize,true),30,y+32,label,241);
            screen.text(Sans(labelSize),292,y+31,detail,239);
            if (selected) screen.fill(30,y+39,nav::measure(Serif(textSize,true),label),4);
            target(Setting::Waveform,0,y,552,48,int(waveform));
            y+=48;
        };
        option(a4::Waveform::DirectGray,"Direct gray","Default");
        option(a4::Waveform::DarkText,"Dark text","Darker letter edges");
        option(a4::Waveform::DeepInk,"Deep ink","Split black pulse");
        option(a4::Waveform::DarkDeep,"Dark text + Deep ink","Both adjustments");
        option(a4::Waveform::ShortInk,"Short ink","Shorter black pulses");
        option(a4::Waveform::GrayEdges,"Gray edges","Lift old ink first");
        option(a4::Waveform::WideStart,"Wide start","Thicker type first");
        option(a4::Waveform::Steady,"Steady","Settle edges early");
        option(a4::Waveform::SoftStart,"Soft start","Softer letter edges");
        option(a4::Waveform::Standard,"Black preview","Refine edges later");
        option(a4::Waveform::DirectBlack,"Direct black","Night, may ghost");
        screen.fill(18,y,516,2);
        if (interval) {
            nav::toggle(screen,30,679,492,"Skip scheduled clears while reading",turnSettings.manual);
            target(Setting::ManualClear,0,y,552,75);
        } else screen.text(Sans(labelSize),30,687,"Full refresh is set to Never.",492);
        screen.text(Sans(labelSize),30,745,note.empty() ? "Tap the page count to clear old ink." : note,492);
        return;
    }
#endif
    if (screen.covered) {
        auto current=view==View::Home ? Setting::Home : view==View::Evener ? Setting::Evener :
                     view==View::Edition ? Setting::Edition : Setting::Books;
        auto recent=recentBook;
        recent.remember(bookView);
        auto issue=edition ? edition->view() : nullptr;
        auto reading=reader.view();
        Home page{&recent,issue.get(),reading.get(),{}, {},wire.readOnly(),resumeBook || view==View::Books};
        if (view==View::Books) page.volume=&bookView;
        settings_ui::switcher<Setting>(screen,[&](Setting item,int x,int y,int w,int h) {
            target(item==current ? Setting::Reveal : item,x,y,w,h);
        },brightness,warmth,current,page,[&](Shortcut link,int x,int y,int w,int h) {
            settingTargets.push_back({Setting::Jump,x,y,w,h,0,std::move(link)});
        },thumb);
    } else if (view==View::Hubs) {
        auto state=reader.view();
        hubPanel.draw<Setting>(screen,*state,pocketlink::online(),wire.readOnly(),note,
            [&](Setting item,int x,int y,int w,int h,int value) {
                if (item==Setting::Live) settingTargets.push_back({Setting::Jump,x,y,w,h,0,
                    {Destination::Evener,Operation::Live}});
                else if (item==Setting::Line) settingTargets.push_back({Setting::Jump,x,y,w,h,0,
                    {Destination::Evener,Operation::Open,hubPanel.lines[value]}});
                else target(item,x,y,w,h,value);
            });
    } else if (view==View::Themes) {
        auto issue=edition ? edition->view() : nullptr;
        auto state=reader.view();
        Home sample{&recentBook,issue.get(),state.get(),connection(network.stage),{},wire.readOnly(),resumeBook};
        settings_ui::themes<Setting>(screen,target,sample,themeSplit);
    } else if (reading) {
        settings_ui::Reading values{immersive,wire.readOnly(),interval,note,int(left),int(right)};
        values.sample=samplePage;
        settings_ui::reading<Setting>(screen,target,values);
#ifdef EEGO_A4_TURN_SETTINGS
        if (note.empty()) {
            screen.text(Sans(labelSize,true),30,728,"Gray refresh",180);
            nav::chevron(screen,188,720,true);
            target(Setting::PageTurns,0,674,260,94);
        }
#endif
    } else {
        settings_ui::Settings values{brightness,warmth,immersive,wire.readOnly(),connection(network.stage),note};
#ifdef EEGO_A4_TRIAL
        values.crosspoint=true;
#endif
        auto hub=reader.view();
        values.hub=hub->paired ? hub->address : "Pair a Hub";
        values.precise=preciseLight;
        settings_ui::root<Setting>(screen,target,values,"Home");
    }
}

bool Desk::previewItem() {
    if (thumb.pages()) bookView=book.act(thumb.inspect());
    return true;
}

bool Desk::settingInput(Input tap) {
    if (!note.empty()) { note.clear(); return true; }
    if (!screen.covered && tap.y<nav::bar && tap.x<nav::parentWidth) { back(); return true; }
    auto store=[&](const char* name,int value) {
        if (save(name,std::to_string(value))) return true;
        note="Could not save settings.";
        return false;
    };
    for (const auto& t:settingTargets) {
        if (tap.x<t.x || tap.x>=t.x+t.w || tap.y<t.y || tap.y>=t.y+t.h) continue;
        if (tap.releaseX>=0 && t.item!=Setting::Sky) {
            if (t.item!=Setting::Brightness && t.item!=Setting::Warmth) return false;
            auto scale=settings_ui::lightScale;
            if (!scale.onTrack(tap.x)) return false;
            tap.x=scale.clamp(tap.releaseX);
        }
        switch (t.item) {
        case Setting::Scales: preciseLight=!preciseLight; break;
        case Setting::Sky: {
            int level=Sky::brightness((tap.releaseY>=0 ? tap.releaseY : tap.y)-t.y+Sky::top);
            int heat=tap.x<Sky::scale ? warmth : Sky::warmth(tap.releaseX>=0 ? tap.releaseX : tap.x);
            if (brightness!=level && store("lamp",level)) brightness=level;
            if (warmth!=heat && store("warmth",heat)) warmth=heat;
            light(brightness,warmth);
            break;
        }
        case Setting::Peek:
            if (thumb.commitPage(tap.x,tap.y)) {
                screen.covered=0;
                bookAction(books::Op::Seek,thumb.at);
                return true;
            }
            thumb.touch(tap.x,tap.y);
            return previewItem();
        case Setting::Jump: {
            auto link=t.link;
            if (view!=View::Home) show(View::Home);
            launch(link.to);
            if (link.news.action!=News::None) news(link.news.action,link.news.row);
            if (link.op!=Operation::None) session(link.op,std::move(link.ref));
            break;
        }
        case Setting::Reveal: screen.covered=0; break;
        case Setting::Home: show(View::Home); break;
        case Setting::Settings:
        case Setting::Books:
        case Setting::Edition:
        case Setting::Evener: {
            auto to=t.item==Setting::Settings ? Destination::Settings : t.item==Setting::Books ?
                Destination::Books : t.item==Setting::Edition ? Destination::Edition : Destination::Evener;
            if (view!=View::Home) show(View::Home);
            launch(to);
            break;
        }
        case Setting::Immersive:
            if (store("immersive",!immersive)) immersive=!immersive;
            break;
        case Setting::LeftEdge:
        case Setting::RightEdge: {
            bool first=t.item==Setting::LeftEdge;
            if (store(first ? "leftEdge" : "rightEdge",t.value)) (first ? left : right)=Edge(t.value);
            break;
        }
        case Setting::RefreshEvery:
            if (store("refresh",t.value)) interval=t.value;
            break;
        case Setting::CleanScreen: clean=true; break;
        case Setting::PageTurns: show(View::Turns); break;
        case Setting::Waveform:
        case Setting::ManualClear:
#ifdef EEGO_A4_TURN_SETTINGS
        {
            bool mode=t.item==Setting::Waveform;
            auto next=turnSettings;
            if (mode) next.waveform=a4::Waveform(t.value);
            else next.manual=!next.manual;
            if (mode && next.waveform==turnSettings.waveform) return false;
            if (!setPageTurns(next)) note="Not enough memory for this waveform.";
            else if (store(mode ? "waveform" : "manualGray",mode ? t.value : next.manual)) {
                turnSettings=next;
                bookType.darkText=newsType.darkText=a4::darkText(next.waveform);
            } else setPageTurns(turnSettings);
        }
#endif
            break;
        case Setting::Brightness:
        case Setting::Warmth: {
            bool first=t.item==Setting::Brightness;
            auto& level=first ? brightness : warmth;
            int value=settings_ui::lightScale.select(tap.x,level,!first);
            if (value==level) return false;
            if (store(first ? "lamp" : "warmth",value)) {
                level=value;
                light(brightness,warmth);
            }
            break;
        }
        case Setting::Themes: themeSplit=settings_ui::proofMiddle; show(View::Themes); break;
        case Setting::Compare: themeSplit=settings_ui::splitAt(tap.y); break;
        case Setting::ChooseTheme:
            if (screen.theme!=Theme(t.value)) {
                if (!store("theme",t.value)) {
                    show(View::Settings);
                    note="Could not save theme.";
                    break;
                }
                screen.theme=Theme(t.value);
                clean=true;
            }
            show(View::Settings);
            break;
        case Setting::ReadingControls: samplePage=0; show(View::Reading); break;
        case Setting::SampleBack:
        case Setting::SampleNext:
            samplePage=settings_ui::turnSample(samplePage,t.item==Setting::SampleNext);
            break;
        case Setting::HubPreview:
        case Setting::Hubs: {
            Hubs saved;
            hubPanel={};
            if (wire.readOnly()) hubPanel.load({reader.view()->address});
            else {
                saved.restore(load("hub"));
                hubPanel.load(saved.addresses());
            }
            show(View::Hubs);
            break;
        }
        case Setting::Live: case Setting::Line: return false;
        case Setting::Reel: return hubPanel.browse(t.value);
        case Setting::Socket: return hubPanel.choose(t.value);
        case Setting::RemoveHub: hubPanel.removing=hubPanel.selected(); break;
        case Setting::SwitchHub:
        case Setting::ForgetHub:
        case Setting::PairHub: {
            if (wire.readOnly()) return false;
            if (!draft.text.empty() || !draft.mutation.empty()) {
                note="Finish your Evener draft first.";
                break;
            }
            if (t.item==Setting::PairHub) {
                show(View::Evener);
                session(Operation::Pair);
                break;
            }
            auto host=hubPanel.selected();
            hubPanel.removing.clear();
            bool forget=t.item==Setting::ForgetHub;
            session(forget ? Operation::ForgetHub : Operation::SwitchHub,host);
            Hubs saved;
            saved.restore(load("hub"));
            hubPanel.load(saved.addresses());
            if (!forget && reader.view()->address==host) show(View::Evener);
            break;
        }
        case Setting::Survey:
        case Setting::MacConnection:
        case Setting::Network:
            survey=t.item==Setting::Survey;
            dial={};
            show(View::Network);
            break;
        case Setting::CrossPoint: show(View::Restart); break;
        case Setting::Standby: sleep(); break;
        case Setting::Practice: case Setting::Tune: case Setting::TuneRow: case Setting::Select: case Setting::Scan:
        case Setting::Other: case Setting::Previous: case Setting::Next:
            return networkInput(tap);
        }
        return true;
    }
    return false;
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
    if (wire.readOnly() && !survey) {
        settings_ui::macConnection(screen,reader.view().get(),edition->view().get());
        return;
    }
    auto wifi=pocket::WifiConnectionSnapshot();
    auto status=wire.readOnly() ? "Signal preview   /   No changes" :
                !note.empty() ? note : (wifi.connected ? pocket::WifiSsidLabel(wifi.ssid) :
                wifi.connecting ? "Joining Wi-Fi" : "Wi-Fi offline")+std::string("   /   Tailscale ")+connection(network.stage);
    settingTargets.clear();
    dial.draw<Setting>(screen,wifi,status,wire.readOnly(),[&](Setting item,int x,int y,int w,int h,int i=0){
        settingTargets.push_back({item,x,y,w,h,i});
    });
}

bool Desk::networkInput(Input tap) {
    if (tap.y<nav::bar && tap.x<nav::parentWidth) { back(); return true; }
    if (wire.readOnly() && !survey) {
        int y=tap.y-settings_ui::serviceTop;
        if (y<0 || y>=2*settings_ui::serviceHeight) return false;
        bool hub=y>=settings_ui::serviceHeight;
        if (!(hub ? reader.view()->paired : edition->view()->paired)) return false;
        launch(hub ? Destination::Evener : Destination::Edition);
        return true;
    }
    auto wifi=pocket::WifiConnectionSnapshot();
    if (wifi.revision!=scanVersion) return true;
    size_t count=survey ? 0 : items.size()-2;
    size_t index=items.size();
    for (const auto& hit:settingTargets) {
        if (tap.x<hit.x || tap.x>=hit.x+hit.w || tap.y<hit.y || tap.y>=hit.y+hit.h) continue;
        switch (hit.item) {
        case Setting::Tune: dial.tune(tap.releaseX>=0 ? tap.releaseX : tap.x); return true;
        case Setting::Practice:
            if (!wire.readOnly()) return false;
            edit(Entry::Practice);
            return true;
        case Setting::TuneRow: dial.at=hit.value; return true;
        case Setting::Previous: dial.at=dial.first()-Stations::rows; return true;
        case Setting::Next: dial.at=dial.first()+Stations::rows; return true;
        case Setting::Select: index=hit.value; break;
        case Setting::Other: index=count; break;
        case Setting::Scan: index=count+1; break;
        default: return false;
        }
    }
    if (wire.readOnly() || index>=items.size() || (wifi.scanning && index<count)) return false;
    auto run=items[index].run;
    run();
    return true;
}
}
