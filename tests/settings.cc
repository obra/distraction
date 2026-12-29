#include "screen.h"
#include "settings_ui.h"
#include <algorithm>
#include <cassert>
#include <fstream>

using namespace evener;

static void saveDeviceSettings() {
    SettingsUpdates<Appearance> themes;
    assert(themes.request({1}) && !themes.request({3}) && !themes.request({255}));
    Appearance chosen;
    themes.flush([&](Appearance saved) { chosen=saved; return true; });
    assert(chosen.theme()==Theme::SnowCrash && Appearance{254}.theme()==Theme::SnowCrash);
    SettingsUpdates<DeviceSettings> updates;
    std::vector<DeviceSettings> writes;
    auto save = [&](DeviceSettings settings) {
        writes.push_back(settings);
        return true;
    };
    updates.flush(save);
    assert(writes.empty() && !updates.failed());
    DeviceSettings off{0,0,0,0};
    DeviceSettings reading{60,80,10,1};
    assert(updates.request(reading));
    assert(updates.request(off));
    assert(!updates.request({200,0,0,0}));
    assert(writes.empty());
    updates.flush([&](DeviceSettings settings) {
        writes.push_back(settings);
        // A touch during the flash write must survive that write's completion.
        assert(updates.request(reading));
        return false;
    });
    assert(writes.size() == 1 && writes[0] == off && updates.failed());
    updates.flush(save);
    assert(writes.size() == 2 && writes[1] == reading && !updates.failed());
    assert(updates.request(off));
    updates.flush([](DeviceSettings) { return false; });
    updates.flush(save);
    assert(updates.failed() && writes.size() == 2);
}

void deviceSettings(const plus_font::Font& font) {
    saveDeviceSettings();
    {
        Manuscript page;
        auto sentence="Move red, blue and gold.  Make it 2.5 cm!\nKeep 日本語.";
        page.open(sentence,1024);
        page.set(Manuscript::Words);
        page.move(4,1);
        assert(page.text=="Move gold, red blue and.  Make it 2.5 cm!\nKeep 日本語.");
        page.undo();
        assert(page.text==sentence);
        page.set(Manuscript::Sentences);
        assert(page.parts.size()==3);
        page.move(2,0);
        assert(page.text=="Keep 日本語.  Move red, blue and gold.\nMake it 2.5 cm!");
        page.undo();
        page.cut(1);
        assert(page.text=="Move red, blue and gold.\nKeep 日本語.");
        page.undo();
        assert(page.text==sentence);
        page.open("One last word.",1024);
        page.set(Manuscript::Words);
        page.cut(2);
        assert(page.text=="One last.");
        page.open("One last word.  Next question?",1024);
        page.set(Manuscript::Words);
        page.cut(2);
        assert(page.text=="One last.  Next question?");
        page.cut(3);
        assert(page.text=="One last.  Next?");
        page.cut(2);
        assert(page.text=="One last.");
        page.open("Dr. Lane said, \"Check it!\" Then run v2.3.4 again.",1024);
        page.set(Manuscript::Sentences);
        assert(page.parts.size()==2);
        page.move(0,1);
        assert(page.text=="Then run v2.3.4 again. Dr. Lane said, \"Check it!\"");
    }
    {
        Typewriter keys;
        std::string draft="日a本";
        assert(keys.drag(draft,64,Action::Key,' ',-89,0));
        assert(keys.apply(draft,64,Action::Flip) && draft=="日A本");
        assert(keys.apply(draft,64,Action::Erase) && draft=="日A");
        assert(keys.step(draft,-2) && keys.apply(draft,64,Action::Insert));
        assert(keys.apply(draft,64,Action::Key,'!') && draft=="!日A");
        assert(keys.apply(draft,64,Action::Erase) && draft=="日A");
        assert(keys.apply(draft,64,Action::Insert) && keys.apply(draft,64,Action::Key,'b'));
        assert(draft=="bA");
    }
    for (auto track : {LightControl{552,90,9},settings_ui::lightScale}) {
        for (int i=0;i<=100;++i)
            assert(track.select(track.position(i),0,false)==i);
    }
    DisplaySettings display;
    DeviceSettings day{60,30,10,1};
    assert(display.valid() && display.active(day)==day);
    display.toggle(day);
    assert(display.night && display.active(day).brightness==15 && display.active(day).warmth==85);
    display.brightness = 4;
    display.warmth = 95;
    display.interval = 10;
    display.toggle(day);
    assert(display.active(day)==day);
    SettingsUpdates<DisplaySettings> saves;
    assert(saves.request(display));
    DisplaySettings restored;
    saves.flush([&](DisplaySettings choice) { restored = choice; return true; });
    restored.toggle(day);
    assert(restored.interval==10 && restored.active(day)==(DeviceSettings{4,95,10,1}));
    assert(!saves.request({2}) && !saves.request({1,1,255,0}) && !saves.request({5,2,5,95}));
    restored.interval = refreshOff;
    assert(saves.request(restored));
    saves.flush([&](DisplaySettings choice) { display = choice; return true; });
    assert(display == restored);
    assert(saves.request(DisplaySettings{refreshOff}));
    saves.flush([&](DisplaySettings choice) { display = choice; return true; });
    assert(display==DisplaySettings{refreshOff});
    DisplaySettings unlit;
    unlit.toggle(DeviceSettings{0,100,5,0});
    assert(!unlit.brightness && unlit.warmth==100);
    DeviceSettings defaults;
    assert(defaults.valid() && defaults.light().cool == 2 && defaults.light().warm == 0);
    for (int level = 0; level <= 100; ++level) {
        unsigned previousWarm = 0, previousCool = 102;
        for (int warmth = 0; warmth <= 100; ++warmth) {
            DeviceSettings chosen{uint8_t(level), uint8_t(warmth), 5, 1};
            auto light = chosen.light();
            assert(light.warm <= 102 && light.cool <= 102);
            assert(light.warm >= previousWarm && light.cool <= previousCool);
            if (!level) assert(!light.warm && !light.cool);
            if (warmth == 0) assert(!light.warm);
            if (warmth == 100) assert(!light.cool);
            if (warmth == 50) assert(light.cool == light.warm);
            previousWarm = light.warm;
            previousCool = light.cool;
        }
    }
    assert((!DeviceSettings{101,0,0,1}.valid()));
    assert((!DeviceSettings{80,255,0,1}.valid()));
    assert((!DeviceSettings{0,0,2,1}.valid()));
    assert((!DeviceSettings{40,40,5,9}.valid()));
    IdleTimer idle;
    constexpr uint64_t minute = 60000000;
    assert(!idle.expired(0, 0, 100*minute, false));
    assert(!idle.expired(5, minute, 6*minute-1, false));
    assert(idle.expired(5, minute, 6*minute, false));
    assert(!idle.expired(5, minute, 7*minute, true));
    assert(!idle.expired(5, minute, 12*minute-1, false));
    assert(idle.expired(5, minute, 12*minute, false));
    assert(!idle.expired(5, 13*minute, 12*minute, false));

    Screen screen;
    Snapshot state;
    auto reading = std::make_shared<Reading>();
    state.reading = reading;
    state.battery = 76;
    state.wifi.connected = true;
    state.wifi.ssid = "Workshop";
    state.tailnet = {Stage::Online, "100.65.2.3"};
    state.hubs = {"100.64.9.10:9180", "100.64.9.11:9180", "100.64.9.12:9180", "100.64.9.13:9180"};
    reading->address = state.hubs.front();
    reading->paired = true;
    Profile profile;
    std::vector<uint8_t> pixels(Screen::bytes);
    auto draw = [&] {
        screen.draw(font, pixels.data(), state);
        for (const auto& b : screen.controls()) {
            assert(b.x >= 0 && b.y >= 0 && b.x+b.width <= Screen::width && b.y+b.height <= Screen::height);
            for (const auto& c : screen.controls()) {
                if (&b == &c) continue;
                assert(b.x+b.width <= c.x || c.x+c.width <= b.x ||
                       b.y+b.height <= c.y || c.y+c.height <= b.y);
            }
        }
    };
    auto preview = [&](const std::string& name) {
        draw();
        std::ofstream out("build-host/" + name + ".pbm", std::ios::binary);
        out << "P4\n684 1216\n";
        out.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
        assert(out.good());
    };
    auto tap = [&](Action action, const std::string& value = "") {
        draw();
        for (auto& b : screen.controls()) {
            if (b.action != action || (!value.empty() && b.value != value)) continue;
            assert(screen.touch(b.x+b.width/2, b.y+b.height/2, profile) == action);
            return;
        }
        assert(false && "Missing settings action");
    };
    tap(Action::Settings);
    for (int i=0;i<=100;++i) {
        assert(Sky::brightness(Sky::altitude(i))==i);
        assert(Sky::warmth(Sky::azimuth(i))==i);
    }
    auto device=screen.settings;
    auto light=screen.display;
    std::vector<std::vector<uint8_t>> appearances;
    for (int id:{2,1}) {
        tap(Action::Themes);
        if (id==1) preview("theme-picker");
        draw();
        auto split=pixels;
        auto current=screen.appearance.id;
        assert(screen.touch(220,241,profile)==Action::Reveal);
        draw();
        assert(pixels!=split && current==screen.appearance.id);
        tap(Action::ChooseTheme,std::to_string(id));
        assert(screen.appearance.id==id && screen.settings==device && screen.display==light);
        preview("theme-settings-"+std::to_string(id));
        assert(std::find(appearances.begin(),appearances.end(),pixels)==appearances.end());
        appearances.push_back(pixels);
    }
    auto openReading = [&] {
        draw();
        for (const auto& button:screen.controls())
            assert(button.action!=Action::Immersive && button.action!=Action::RefreshEvery);
        assert(screen.touch(416,536,profile)==Action::ReadingControls);
        draw();
        assert(!screen.homeVisible());
    };
    draw();
    assert(screen.touch(Screen::width-68,Screen::height-32,profile)==Action::Standby);
    openReading();
    assert(screen.touch(Screen::width-92,Screen::height-32,profile)==Action::CleanScreen);
    auto specimen=pixels;
    assert(screen.touch(433,300,profile)==Action::Reveal);
    draw();
    assert(pixels!=specimen && !state.immersive);
    assert(screen.scroll(1)==Action::Reveal);
    draw();
    assert(pixels==specimen);
    assert(screen.drag(62,680,258,0,profile)==Action::RefreshEvery);
    assert(screen.display.interval==10);
    assert(screen.drag(90,920,490,0,profile)==Action::Timeout);
    assert(screen.settings.sleepMinutes==0);
    tap(Action::RefreshEvery,"0");
    tap(Action::Immersive);
    state.immersive=true;
    auto beforeMode = pixels;
    draw();
    assert(pixels!=beforeMode);
    tap(Action::Immersive);
    state.immersive=false;
    tap(Action::Settings);
    state.readOnly=true;
    draw();
    for (const auto& button:screen.controls())
        assert(button.action!=Action::Hubs && button.action!=Action::Network && button.action!=Action::Taildrop);
    for (const auto& button:screen.controls())
        assert(button.action!=Action::Standby && button.action!=Action::CleanScreen &&
               button.action!=Action::CrossPoint && button.action!=Action::Feedback);
    tap(Action::MacConnection);
    preview("mac-connection");
    for (const auto& b:screen.controls()) assert(b.action!=Action::Edition);
    assert(screen.touch(326,473,profile)==Action::None);
    tap(Action::Settings);
    openReading();
    for (const auto& button:screen.controls()) assert(button.action!=Action::CleanScreen);
    tap(Action::Settings);
    state.readOnly=false;
    auto adjust = [&](Action channel, int x) {
        draw();
        for (const auto& b : screen.controls()) {
            if (b.action != channel || x < b.x || x >= b.x+b.width) continue;
            assert(screen.touch(x,b.y+b.height/2,profile)==channel);
            return;
        }
        assert(false && "Missing light control");
    };
    draw();
    assert(screen.drag(345,220,300,-100,profile)==Action::Sky);
    assert(screen.settings.brightness==100 && screen.settings.warmth==100);
    assert(screen.touch(30,318,profile)==Action::Sky);
    assert(!screen.settings.brightness && screen.settings.warmth==100);
    assert(screen.touch(Sky::west,318,profile)==Action::Sky);
    assert(!screen.settings.brightness && !screen.settings.warmth);
    assert(screen.touch(92,536,profile)==Action::Scales);
    // The track spans x=142 to x=542, with fine adjustments on either side.
    draw();
    assert(screen.drag(142,192,300,0,profile)==Action::Brightness && screen.settings.brightness==75);
    assert(screen.drag(442,192,200,0,profile)==Action::Brightness && screen.settings.brightness==100);
    assert(screen.drag(620,192,-500,0,profile)==Action::None && screen.settings.brightness==100);
    adjust(Action::Brightness,242);
    assert(screen.settings.brightness==25);
    adjust(Action::Brightness,60);
    assert(screen.settings.brightness==24);
    adjust(Action::Brightness,382);
    adjust(Action::Warmth,402);
    adjust(Action::Warmth,600);
    openReading();
    tap(Action::Timeout, "10");
    tap(Action::Feedback);
    preview("settings-reading");
    tap(Action::Settings);
    tap(Action::Taildrop);
    auto on = pixels;
    state.taildrop = false;
    draw();
    assert(on != pixels);
    tap(Action::Taildrop);
    state.taildrop = true;
    assert((screen.settings == DeviceSettings{60,70,10,0}));
    preview("settings");
    auto original = pixels;
    auto daytime = screen.settings;
    assert(screen.touch(182,424,profile)==Action::None && !screen.display.night);
    tap(Action::NightMode);
    preview("sky-night");
    assert(screen.touch(492,424,profile)==Action::None && screen.display.night);
    assert(screen.display.night && screen.display.active(daytime).brightness==15);
    adjust(Action::Brightness,182);
    adjust(Action::Warmth,502);
    openReading();
    for (auto interval : refreshOptions) {
        tap(Action::RefreshEvery, std::to_string(interval));
        assert(screen.display.valid() && screen.display.interval==interval);
    }
    tap(Action::RefreshEvery, std::to_string(refreshOff));
    assert(screen.display.interval==refreshOff);
    tap(Action::RefreshEvery, "5");
    tap(Action::Settings);
    preview("settings-night");
    assert(screen.settings==daytime && pixels.front()==0xff);
    assert(screen.display.active(daytime)==(DeviceSettings{10,90,10,0}));
    tap(Action::NightMode);
    assert(!screen.display.night && screen.display.interval==5 && screen.display.active(daytime)==daytime);
    openReading();
    tap(Action::RefreshEvery, "0");
    tap(Action::Settings);
    draw();
    // Editing the night profile only changes its own readout in daylight.
    bool changed=false;
    for (size_t i=0;i<pixels.size();++i) {
        if (pixels[i]==original[i]) continue;
        size_t y=i/Screen::stride,x=i%Screen::stride*8;
        assert(x>=Screen::width/2 && y>=378 && y<478);
        changed=true;
    }
    assert(changed);
    auto saved = pixels;
    state.storageError = true;
    draw();
    assert(saved != pixels);
    state.storageError = false;
    draw();
    assert(saved == pixels);
    for (const auto& b : screen.controls()) {
        assert(b.action != Action::RestartCrossPoint);
#ifndef EVENER_TRIAL
        assert(b.action != Action::CrossPoint);
#endif
    }
#ifdef EVENER_TRIAL
    tap(Action::CrossPoint);
    assert(!screen.conversationVisible());
    preview("crosspoint");
    tap(Action::Settings);
    draw();
    assert(saved == pixels);
    tap(Action::CrossPoint);
    tap(Action::RestartCrossPoint);
    tap(Action::Settings);
#endif
    adjust(Action::Brightness,142);
    assert(screen.settings.brightness == 0);
    openReading();
    tap(Action::Timeout, "0");
    assert(!screen.settings.sleepMinutes);
    tap(Action::Settings);
    tap(Action::Network);
    tap(Action::Settings);
    tap(Action::Hubs);
    auto socket=[&](int slot) {
        draw();
        assert(screen.touch(slot*171+85,426,profile)==Action::Reveal);
        draw();
        for (auto& b:screen.controls())
            if (b.action==Action::SwitchHub) assert(b.value==state.hubs[slot]);
    };
    preview("hubs");
    // The center strip follows its session across a roster reorder.
    for (int i=0;i<10;++i) {
        auto& s=reading->sessions.emplace_back();
        s.ref="line"+std::to_string(i);
        static const char* projects[]={"Atlas","Weather","Harbor","Transit","Radio"};
        static const char* titles[]={"Redraw the coastline","Watch for storm warnings",
            "Check the ferry schedule for Sunday","Rebuild the island timetable","Retune the mast at dusk"};
        static const Operation groups[]={Operation::Working,Operation::Waiting,Operation::Attention,
            Operation::Working,Operation::Idle};
        s.project=projects[i%5];
        s.title=titles[i%5];
        s.group=groups[i%5];
    }
    auto center=[&] {
        for (const auto& b:screen.controls())
            if (b.op==Operation::Open && b.y<=826 && 826<b.y+b.height) return b.value;
        return std::string();
    };
    draw();
    assert(center()=="line0");
    assert(screen.scroll(-1)==Action::Reveal);
    draw();
    assert(center()=="line1");
    assert(screen.drag(235,841,0,-97,profile)==Action::Reveal);
    preview("jack-live");
    screen.appearance.id=2;
    preview("jack-diamond");
    screen.appearance.id=1;
    assert(center()=="line2" && screen.command().op==Operation::None);
    std::swap(reading->sessions[0],reading->sessions[2]);
    draw();
    assert(center()=="line2");
    reading->sessions.erase(reading->sessions.begin());
    draw();
    assert(center().empty());
    assert(screen.touch(213,826,profile)==Action::None);
    assert(screen.touch(631,1017,profile)==Action::Reveal);
    draw();
    assert(center()=="line1");
    reading->sessions.clear();
    draw();
    // A full reader can renew access without discarding another credential.
    assert(std::any_of(screen.controls().begin(),screen.controls().end(),[](const auto& b){
        return b.op==Operation::Pair;
    }));
    // Two services on the same machine must be distinguishable before tapping.
    auto ports=state.hubs;
    state.hubs[2]="100.64.9.11:9200";
    draw();
    auto twoServices=pixels;
    state.hubs[2]="100.64.9.11:9300";
    draw();
    assert(pixels!=twoServices);
    state.hubs=ports;
    draw();
    for (const auto& b : screen.controls())
        assert(b.action != Action::ForgetHub && (b.value.empty() || b.value != reading->address));
    socket(1);
    tap(Action::RemoveHub, state.hubs[1]);
    preview("forget-hub");
    tap(Action::Hubs);
    socket(2);
    tap(Action::RemoveHub, state.hubs[2]);
    tap(Action::ForgetHub);
    assert(screen.command().op == Operation::ForgetHub && screen.command().ref == state.hubs[2]);
    reading->busy = true;
    draw();
    for (const auto& b : screen.controls())
        assert(b.action != Action::SwitchHub && b.action != Action::RemoveHub &&
               b.action != Action::Listen && b.op != Operation::Pair);
    reading->busy = false;
    draw();
    assert(screen.drag(82,426,533,0,profile)==Action::Reveal);
    preview("hub-target");
    tap(Action::SwitchHub, state.hubs[3]);
    assert(screen.command().op == Operation::SwitchHub && screen.command().ref == state.hubs[3]);
    // Neither a deferred command nor a failed save should reveal the old session.
    draw();
    assert(!screen.conversationVisible());
    reading->problem = "Could not update saved Hubs.";
    tap(Action::SwitchHub, state.hubs[3]);
    reading->address = state.hubs[3];
    reading->problem.clear();
    draw();
    for (const auto& b : screen.controls()) assert(b.action != Action::SwitchHub);
    tap(Action::Settings);
    tap(Action::Hubs);
    socket(1);
    tap(Action::RemoveHub, state.hubs[1]);
    reading->address = state.hubs[1];
    draw();
    for (const auto& b : screen.controls()) assert(b.action != Action::ForgetHub);
    state.tailnet = {Stage::Offline, {}};
    draw();
    for (const auto& b : screen.controls())
        assert(b.action != Action::Listen && b.op != Operation::Pair);
    auto before = state;
    state.hubs.pop_back();
    assert(state.needsRefresh(before));
    for (auto sound : {Sound::Preparing, Sound::Recording, Sound::Transcribing, Sound::Listening, Sound::Starting}) {
        state.sound = sound;
        assert(state.holdAwake());
    }
    state.sound = Sound::Idle;
    auto draft = std::make_shared<DraftView>();
    state.review = draft;
    assert(!state.holdAwake());
    draft->sending = true;
    assert(state.holdAwake());
}
