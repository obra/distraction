#include "screen.h"
#include "sessions.h"
#include "edition_reader.h"
#include "panel_pixels.h"
#include "mono_frame.h"
#include "voice.h"
#include "typefaces.h"
#include "volume_key.h"
#include "generated/app_assets.h"
#include "revealed_page.h"
#include "evener_lists.h"
#include "reading_desk.h"
#include "generated/body/font.h"
#include <algorithm>
#include <fstream>
#include <set>
#include <cassert>
#include <cstring>
#include <iostream>

using namespace evener;

namespace {
int starts = 0;
bool canStart = true, drained = true;
Status report;
}

bool evener::startTunnel() {
    ++starts;
    return canStart;
}
bool evener::stopTunnel() { return drained; }
Status evener::tunnelStatus() { return report; }

static void saveOnlyTheNetworkThatJoined() {
    Profile candidate{"Workshop", "test-phrase"};
    pocket::WifiConnectionView wifi;
    assert(candidate.valid());
    wifi.ssid = "Workshop";
    assert(!candidate.joined(wifi));
    wifi.connected = true;
    assert(!candidate.joined(wifi));
    wifi.ip = "192.0.2.4";
    assert(candidate.joined(wifi));
    wifi.ssid = "Old network";
    assert(!candidate.joined(wifi));
    wifi.ssid = "Workshop";
    wifi.connecting = true;
    assert(!candidate.joined(wifi));
    assert(!Profile{}.valid());
    Profile open{"Guest", ""};
    assert(open.valid());
    std::memset(open.ssid, 'A', sizeof(open.ssid));
    assert(!open.valid());
    std::memset(candidate.password, 'A', sizeof(candidate.password));
    assert(!candidate.valid());
}

static void enrollmentAndReconnect() {
    Tailnet session;
    assert(session.update(0, false).stage == Stage::Offline);
    assert(session.update(1, false).stage == Stage::Clock);
    assert(starts == 0);
    report = {Stage::Login, "https://login.tailscale.com/a/example"};
    assert(session.update(1, true) == report);
    report = {Stage::Online, "100.65.2.3"};
    assert(session.update(1, true) == report);
    assert(starts == 1);
    drained = false;
    auto lost = session.update(0, true);
    assert(lost.stage == Stage::Stopping && lost.detail.empty());
    assert(session.update(1, true).stage == Stage::Stopping);
    assert(starts == 1);
    drained = true;
    report = {Stage::Connecting, {}};
    assert(session.update(1, true).stage == Stage::Connecting);
    assert(starts == 2);
    assert(session.update(0, true).stage == Stage::Offline);
    canStart = false;
    assert(session.update(1, true).stage == Stage::Failed);
    assert(session.update(1, true).stage == Stage::Failed);
    assert(starts == 3);
    canStart = true;
    assert(session.update(1, true, true).stage == Stage::Connecting);
    assert(starts == 4);
    // A fast disconnect/rejoin can complete between consecutive status polls.
    assert(session.update(2, true).stage == Stage::Connecting);
    assert(starts == 5);
}

static void requireAssignedWireGuardAddress() {
    constexpr uint32_t ip = 0x64410203;
    assert(wireGuardRoute(ip, ip, "wg", true, true) == RouteState::Ready);
    assert(wireGuardRoute(ip, ip, "st", true, true) == RouteState::Missing);
    assert(wireGuardRoute(ip, ip, "wg", true, false) == RouteState::LinkDown);
    assert(wireGuardRoute(ip, ip, "st", true, false) == RouteState::Missing);
    assert(wireGuardRoute(ip, ip, "wg", false, true) == RouteState::Missing);
    assert(wireGuardRoute(ip, ip + 1, "wg", true, true) == RouteState::Missing);
    assert(wireGuardRoute(0, 0, "wg", true, true) == RouteState::Missing);
    assert(wireGuardRoute(0xc0000204, 0xc0000204, "wg", true, true) == RouteState::Missing);
}

static void wakeOnlyTheSelectedHub() {
    constexpr uint32_t ip = 0x64410203, hub = 0x64420406, invitation = 0x64450907;
    const auto idle = wireGuardRoute(ip, ip, "wg", true, false);
    PeerHandshake handshake;
    assert(!handshake.target(idle, 0, false, 0));
    assert(!handshake.target(idle, 0xc0000204, false, 0));
    assert(!handshake.target(wireGuardRoute(ip, ip + 1, "wg", true, false), hub, false, 0));
    assert(handshake.target(idle, hub, false, 0) == hub);
    // Even a dropped queue request must wait for MicroLink's retry interval.
    assert(!handshake.target(idle, hub, false, 200));
    assert(!handshake.target(idle, hub, false, 4999));
    assert(handshake.target(idle, hub, false, 5000) == hub);
    assert(handshake.target(idle, invitation, false, 5200) == invitation);
    const auto linked = wireGuardRoute(ip, ip, "wg", true, true);
    assert(!handshake.target(linked, invitation, true, 10200));
    // A linked interface can belong to the Hub while Edition has no session.
    assert(handshake.target(linked, hub, false, 10201) == hub);
    assert(!handshake.target(linked, hub, false, 10500));
    assert(!handshake.target(linked, hub, true, 16000));
}

static void portraitOrientation() {
    std::vector<uint8_t> portrait(Screen::bytes), native(Screen::nativeBytes, 0xff);
    portrait[0] = 0x80;
    portrait[Screen::stride - 1] = 0x1f; // right edge followed by four padding bits
    portrait.back() = 0x10;
    assert(Screen::rotate(portrait.data(), native.data()));
    assert(!Screen::rotate(portrait.data(), native.data()));
    portrait[Screen::stride-1] ^= 0x0f;
    assert(!Screen::rotate(portrait.data(), native.data()));
    portrait.back() = 0;
    assert(Screen::rotate(portrait.data(), native.data()) && native[151] == 0);
    portrait.back() = 0x10;
    assert(Screen::rotate(portrait.data(), native.data()));
    assert(native.front() == 0x80 && native[151] == 1);
    assert(native[683 * 152] == 0x80);
    assert(std::count(native.begin(), native.end(), 0) == Screen::nativeBytes - 3);

    uint32_t sample = 3;
    for (auto& byte : portrait) {
        sample = sample*1664525u+1013904223u;
        byte = sample >> 24;
    }
    assert(Screen::rotate(portrait.data(), native.data()));
    for (int y=0; y<Screen::height; ++y) {
        for (int x=0; x<Screen::width; ++x) {
            bool expected = portrait[y*Screen::stride+x/8] & (128 >> (x%8));
            bool actual = native[(Screen::width-1-x)*(Screen::height/8)+y/8] & (128 >> (y%8));
            assert(actual == expected);
        }
    }
    std::vector<uint8_t> panel(native.size()*4), reference(panel.size());
    plus_hal_detail::ExpandMono(native.data(), Screen::height, Screen::width, reference.data());
    expandPanel(native.data(), panel.data(), native.size());
    assert(panel == reference);
}

static void powerScreens() {
    auto decode = [](const char* name, plus_assets::Descriptor descriptor) {
        std::ifstream file(name, std::ios::binary);
        std::vector<uint8_t> mono(std::istreambuf_iterator<char>(file), {});
        std::vector<uint8_t> gray(Screen::width * Screen::height / 2);
        assert(mono.size() == Screen::nativeBytes);
        assert(plus_assets::Decode(descriptor, mono.data(), mono.size(), gray.data(), gray.size()));
        assert(std::find(gray.begin(), gray.end(), 0) != gray.end());
        assert(std::count(gray.begin(), gray.end(), 0xff) > std::ssize(gray) / 2);
        return gray;
    };
    const auto locked = decode("main/assets/app_lockscreen.bin", app_assets::Lock);
    const auto sleeping = decode("main/assets/app_deep_sleep.bin", app_assets::Deep);
    assert(locked != sleeping);
}

void deviceSettings(const plus_font::Font& font);

static void setupOnThePanel() {
    Screen screen;
    Snapshot state;
    Profile request;
    plus_font::Font font;
    assert(font.Open(plus_font_data, plus_font_data_size));
    deviceSettings(font);
    Reading projects;
    projects.section=Operation::Projects;
    projects.projects={{"a","Atlas",{{"laptop","/work/Atlas"}},2},
                       {"b","Atlas",{{"laptop","/personal/Atlas"}},1}};
    SessionList catalog{projects,true,true,0,{}};
    auto& projectFace=ui::title(Theme::SnowCrash,SessionList::title);
    auto work=catalog.row(0,620,projectFace), personal=catalog.row(1,620,projectFace);
    assert(work.name!=personal.name && !work.preview.empty() && !personal.preview.empty());
    Paper sections;
    for (int count : {12,50}) {
        auto& brief=sections.sections.emplace_back();
        brief.kind="topic";
        brief.title="Coast";
        for (int i=0;i<count;++i) brief.text+="An island crossing in a morning fog. ";
    }
    auto pages=edition_ui::paginate(sections);
    assert(pages.size()>1 && pages[0].size()==2);
    std::string text[2];
    for (const auto& page:pages) {
        int end=edition_ui::top;
        for (const auto& part:page) {
            assert((part.row==1)==(part.parts>1));
            assert(part.part>=1 && part.part<=part.parts);
            for (const auto& line:part.lines) text[part.row]+=line+" ";
            end+=part.height();
        }
        assert(end<=edition_ui::footer);
    }
    for (int i=0;i<2;++i) assert(text[i]==sections.sections[i].text);
    assert(edition_ui::indexStart(pages,pages.size()-1)==0);
    while (sections.sections.size()<=edition_ui::sectionsPerPage)
        sections.sections.push_back(sections.sections[1]);
    auto longPaper=edition_ui::paginate(sections);
    assert(edition_ui::indexStart(longPaper,longPaper.size()-1)==edition_ui::sectionsPerPage);
    EditionLayout layout;
    for (unsigned row=0;row<20;++row) layout.positions.emplace_back(row*60,20,0,0);
    layout.starts = {0,17};
    assert(layout.sampleStart()==0);
    layout.lines.resize(3);
    layout.lines[0].style=layout.lines[1].style=Style::Heading;
    assert(layout.sampleStart()==2);
    layout.anchor=16*60+31;
    auto excerpt=layout.sampleStart();
    assert(excerpt>=14 && excerpt<=16);
    layout.starts = {0,16};
    assert(layout.sampleStart()==excerpt);
    layout.anchor=17*60;
    assert(layout.sampleStart()<17);
    for (auto face : {Book, Italic, Bold, Label, Mono, Title}) {
        assert(face().valid());
        assert(!plus_font::MeasureText(face(), "A9.", 3).missing_glyphs);
    }
    assert(plus_font::MeasureText(Mono(), "ii", 2).width == plus_font::MeasureText(Mono(), "WW", 2).width);
    assert(plus_font::MeasureText(Book(), "ii", 2).width < plus_font::MeasureText(Book(), "WW", 2).width);
    std::vector<uint8_t> pixels(Screen::bytes);
    auto draw = [&] { screen.draw(font, pixels.data(), state); };
    auto tap = [&](Action action, std::string value = "") {
        draw();
        for (auto& b : screen.controls()) {
            if (b.action == action && (value.empty() || b.value == value))
                return screen.touch(b.x + b.width / 2, b.y + b.height / 2, request);
        }
        assert(false && "Control unavailable");
        return Action::None;
    };
    auto snapshot = [&](const std::string& name) {
        std::ofstream out("build-host/" + name + ".pbm", std::ios::binary);
        out << "P4\n684 1216\n";
        out.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
        assert(out.good());
    };
    auto grayPreview = [&](const std::string& name) {
        const auto& edges=screen.grayEdges();
        assert(edges.size()==Screen::bytes);
        std::ofstream out("build-host/" + name + ".pgm",std::ios::binary);
        out << "P5\n684 1216\n255\n";
        for (int y=0; y<Screen::height; ++y)
            for (int x=0; x<Screen::width; ++x) {
                int i=y*Screen::stride+x/8, bit=128>>(x%8);
                out.put(char(edges[i]&bit ? 136 : pixels[i]&bit ? 0 : 255));
            }
        assert(out.good());
    };
    auto preview = [&](const std::string& name) {
        draw();
        snapshot(name);
    };
    state.wifi.startup_complete = state.wifi.ready = true;
    state.wifi.connected = true;
    state.tailnet.stage = Stage::Online;
    auto paper = std::make_shared<Issue>();
    state.issue = paper;
    state.battery = 84;
    auto shelf = std::make_shared<books::View>(sampleShelf());
    state.books = shelf;
    preview("home");
    // Both readers present the same three apps above a persistent utility row.
    auto atHome = [&](int x, int y) {
        for (const auto& b : screen.controls())
            if (x>=b.x && x<b.x+b.width && y>=b.y && y<b.y+b.height) return b.action;
        return Action::None;
    };
    assert(atHome(80,370)==Action::Books);
    assert(atHome(80,810)==Action::Edition);
    assert(atHome(490,895)==Action::Evener);
    assert(atHome(98,1152)==Action::Settings);
    assert(atHome(510,1152)==Action::Book);
    assert(atHome(610,370)==Action::Books && atHome(110,810)==Action::Edition);
    {
        auto prior=state;
        ReadingDesk desk;
        state.books=std::make_shared<books::View>(desk.book);
        state.issue=std::make_shared<Issue>(desk.issue);
        state.reading=std::make_shared<Reading>(desk.hub);
        Home home{nullptr,&desk.issue,&desk.hub,"Online"};
        desk.hub.sessions.push_back({"two","Second page","Pier","waiting"});
        desk.hub.listAnchor="two";
        assert(home.currentSession()==&desk.hub.sessions.back());
        desk.issue.contents=News::Stories;
        assert(home.editionTitle()=="Stories");
        desk.issue.front=false;
        desk.issue.directory=true;
        desk.issue.offset=Issue::feedRows;
        desk.issue.feeds.resize(2*Issue::feedRows);
        assert(home.editionTitle()=="Feeds   /   2 of 2");
        for (uint8_t id:{2,1}) {
            screen.appearance.id=id;
            preview("theme-home-"+std::to_string(id));
            auto launcher=pixels;
            assert(tap(Action::Settings)==Action::Settings);
            assert(tap(Action::Themes)==Action::Themes);
            preview("themes-paper-"+std::to_string(id));
            assert(screen.touch(65,38,request)==Action::Settings);
            assert(tap(Action::Sessions)==Action::Sessions);
            draw();
            assert(pixels==launcher);
            assert(screen.drag(342,24,5,230,request)==Action::Reveal);
            preview("switcher-"+std::to_string(id));
            assert(screen.switcherVisible() && pixels!=launcher);
            assert(screen.scroll(-1)==Action::None);
            assert(screen.touch(501,1060,request)==Action::Reveal);
            draw();
            assert(!screen.switcherVisible() && pixels==launcher);
            assert(screen.touch(342,16,request)==Action::Reveal);
            draw();
            assert(screen.switcherVisible());
            assert(screen.touch(90,32,request)==Action::Reveal);
            draw();
            assert(pixels==launcher);
            assert(atHome(110,369)==Action::Books);
            if (id==int(Theme::SnowCrash)) {
                assert(atHome(126,810)==Action::Edition && atHome(555,810)==Action::Evener);
                assert(atHome(126,1032)==Action::News && atHome(555,1032)==Action::Reader);
            } else {
                assert(atHome(126,660)==Action::Edition && atHome(126,910)==Action::Evener);
                assert(atHome(560,566)==Action::News);
            }
        }
        screen.appearance.id=2;
        draw();
        assert(tap(Action::Edition)==Action::Edition);
        preview("press-plus");
        for (uint8_t id:{1,2}) {
            screen.appearance.id=id;
            draw();
            auto page=pixels;
            assert(screen.drag(341,45,4,215,request)==Action::Reveal);
            preview("paper-switch-"+std::to_string(id));
            assert(screen.touch(55,id==1 ? 294 : 310,request)==Action::Reveal);
            draw();
            assert(screen.switcherVisible());
            if (id==1) {
                assert(screen.touch(320,1030,request)==Action::Reveal);
                state.reading=std::make_shared<Reading>(sampleWork());
                draw();
                assert(screen.drag(342,15,0,488,request)==Action::Reveal);
                draw();
            }
            assert(screen.drag(600,174,0,id==1 ? 40 : 596,request)==Action::Reveal);
            preview("peek-"+std::to_string(id));
            assert(screen.switcherVisible());
            assert(screen.scroll(1)==Action::Reveal);
            draw();
            assert(screen.touch(340,1040,request)==Action::Reveal);
            state.reading=std::make_shared<Reading>(desk.hub);
            draw();
            assert(screen.touch(342,19,request)==Action::Reveal);
            draw();
            assert(screen.switcherVisible());
            assert(screen.touch(340,1040,request)==Action::Reveal);
            draw();
            assert(pixels==page);
        }
        state.immersive=true;
        draw();
        assert(screen.controlsHidden());
        assert(screen.touch(342,19,request)==Action::Reveal);
        draw();
        assert(!screen.controlsHidden() && !screen.switcherVisible());
        auto controls=pixels;
        assert(screen.touch(342,19,request)==Action::Reveal);
        draw();
        assert(screen.switcherVisible());
        assert(screen.touch(54,32,request)==Action::Reveal);
        draw();
        assert(pixels==controls);
        assert(screen.touch(342,620,request)==Action::Reveal);
        state.immersive=false;
        draw();
        assert(screen.touch(575,257,request)==Action::News && screen.news().action==News::Topics);
        size_t section=0;
        for (const auto& b:screen.controls()) {
            if (b.news.action!=News::Topic) continue;
            assert(b.news.row==++section && b.y+b.height<=edition_ui::footer);
            assert(screen.touch(b.x+b.width/2,b.y+b.height/2,request)==Action::News && screen.news().row==section);
        }
        assert(section==3);
        screen.openHome();
        screen.appearance.id=1;
        preview("home-active");
        assert(atHome(90,371)==Action::Books);
        assert(atHome(100,810)==Action::Edition);
        assert(atHome(560,801)==Action::Evener);
        assert(screen.touch(560,531,request)==Action::Book && screen.book().op==books::Op::Shelf);
        assert(screen.booksVisible());
        screen.openHome();
        draw();
        assert(screen.touch(120,1020,request)==Action::News && screen.news().action==News::Topics);
        assert(screen.editionVisible());
        screen.openHome();
        draw();
        assert(screen.touch(560,1020,request)==Action::Reader && screen.command().op==Operation::Projects);
        assert(!screen.homeVisible());
        screen.openHome();
        state=prior;
        draw();
    }
    assert(atHome(160,33)==Action::None);
    screen.waiting(font,pixels.data(),"Opening paper…",false);
    assert(screen.controls().empty());
    assert(nav::cancelAt(622,35) && !nav::cancelAt(300,40) && !nav::cancelAt(622,120));
    assert(std::none_of(pixels.begin()+nav::bar*Screen::stride,pixels.end(),[](uint8_t b){return b;}));
    state.readOnly=true;
    draw();
    assert(atHome(510,1152)==Action::None);
    state.readOnly=false;
    draw();
    assert(screen.touch(510,1152,request)==Action::Book);
    shelf->mode=books::Mode::Receive;
    draw();
    assert(screen.touch(52,34,request)==Action::Home);
    shelf->mode=books::Mode::Shelf;
    assert(tap(Action::Books) == Action::Books);
    preview("shelf");
    assert(screen.touch(600,165,request)==Action::Book && screen.book().op==books::Op::ShelfView && screen.book().index==1);
    shelf->icons=true;
    preview("finder-icons");
    for (size_t i=0;i<6;++i) {
        assert(screen.touch(114+int(i%3)*228,358+int(i/3)*396,request)==Action::Book);
        assert(screen.book().op==books::Op::Select && screen.book().index==i);
    }
    assert(screen.touch(460,165,request)==Action::Book && screen.book().op==books::Op::ShelfView && screen.book().index==0);
    shelf->rows.resize(2);
    shelf->total=2;
    auto& recent=shelf->rows[0];
    recent.folder=false;
    recent.recent=true;
    recent.detail="The long passage across the water";
    draw();
    // A wrapped chapter and the Continue key belong to the same jacket.
    assert(screen.touch(113,717,request)==Action::Book && screen.book().op==books::Op::Select && !screen.book().index);
    shelf->rows.resize(1);
    shelf->total=1;
    shelf->rows[0].folder=false;
    draw();
    assert(screen.touch(355,625,request)==Action::Book && screen.book().op==books::Op::Select && !screen.book().index);
    shelf->icons=false;
    draw();
    assert(screen.touch(111,300,request) == Action::Book && screen.book().op == books::Op::Select);
    shelf->title = "The Tidal Railway";
    shelf->chapter = "The last train";
    shelf->mode = books::Mode::Reading;
    shelf->pages = 2;
    shelf->sections = 3;
    shelf->bookLength=10;
    shelf->sectionEnd=2;
    shelf->next = true;
    auto image = std::make_shared<books::Sheet>();
    image->links.push_back({504,530,552,575,"note"});
    shelf->sheet = image;
    image->pictures.push_back({19,100,30,101,"test"});
    image->ink[100*Screen::stride+2] = 0x18;
    auto ink = image->ink;
    screen.display.night = 1;
    draw();
    assert(pixels[100*Screen::stride+2]==0xf8 && pixels[100*Screen::stride+3]==0x03);
    shelf->mode = books::Mode::Illustration;
    draw();
    assert(pixels[100*Screen::stride+2]==0xf8 && image->ink==ink);
    assert(screen.scroll(-1)==Action::Book && screen.book().op==books::Op::Next);
    screen.display.night = 0;
    shelf->mode = books::Mode::Reading;
    for (uint8_t id:{2,1}) {
        screen.appearance.id=id;
        draw();
        auto first=books::Layout::contentTop(false)*Screen::stride;
        assert(std::equal(ink.begin()+first,ink.begin()+100*Screen::stride,pixels.begin()+first));
    }
    // The chapter counter can reset but the book progress line cannot.
    auto widthRead = [&] {
        draw();
        int x=18;
        while (x<666 && pixels[1152*Screen::stride+x/8] & (128>>(x%8))) ++x;
        return x-18;
    };
    shelf->page=1;
    int endOfFirst=widthRead();
    shelf->sectionStart=2;
    shelf->sectionEnd=7;
    shelf->section=1;
    shelf->page=0;
    assert(endOfFirst>0 && widthRead()>endOfFirst);
    shelf->section=0;
    draw();
    assert(screen.scroll(-1) == Action::Book && screen.book().op == books::Op::Next);
    assert(screen.scroll(1) == Action::None);
    // The Plus bezel reports raw positions outside the logical display.
    assert(screen.touch(300,1600,request)==Action::Book && screen.book().op==books::Op::Next);
    assert(screen.touch(200,1600,request)==Action::None);
    assert(screen.touch(250,1600,request)==Action::None);
    assert(screen.touch(526,550,request) == Action::Book && screen.book().op == books::Op::Follow);
    assert(screen.touch(341,698,request) == Action::Book && screen.book().op == books::Op::Menu);
    auto pageTap = [&](int x, int y, books::Op op) {
        assert(screen.touch(x,y,request) == Action::Book && screen.book().op == op);
    };
    pageTap(55,32,books::Op::Shelf);
    pageTap(465,32,books::Op::ToggleMark);
    pageTap(539,32,books::Op::Type);
    pageTap(638,32,books::Op::Menu);
    assert(screen.touch(342,1182,request) == Action::CleanScreen);
    assert(screen.touch(85,1182,request) == Action::None);
    pageTap(590,1182,books::Op::Next);
    state.immersive=true;
    for (int y : {66,1152})
        for (int row=y-7; row<y+11; ++row) image->ink[row*Screen::stride+24]=0xf0;
    image->links.push_back({190,59,200,77,"crossing"});
    image->links.push_back({190,1145,200,1163,"footer"});
    draw();
    assert(pixels==image->ink);
    image->gray.resize(Screen::bytes);
    image->gray[500*Screen::stride+4]=0x60;
    draw();
    assert(screen.grayEdges()==image->gray);
    image->gray.clear();
    draw();
    assert(screen.grayEdges().empty());
    pageTap(270,1570,books::Op::Next);
    assert(screen.controlsHidden());
    assert(screen.touch(250,1600,request)==Action::None && screen.controlsHidden());
    screen.display.interval=refreshOff;
    assert(!screen.needsHomeClear(false));
    assert(screen.touch(100,1600,request)==Action::Home && screen.homeVisible());
    assert(screen.needsHomeClear(false) && !screen.needsHomeClear(true));
    screen.appearance.id=uint8_t(Theme::DiamondAge);
    assert(!screen.needsHomeClear(false));
    screen.appearance.id=uint8_t(Theme::SnowCrash);
    draw();
    assert(screen.touch(100,1600,request)==Action::None);
    assert(tap(Action::Books)==Action::Books);
    draw();
    assert(screen.controlsHidden());
    pageTap(644,36,books::Op::Next);
    pageTap(456,1215,books::Op::Next);
    assert(screen.touch(227,560,request)==Action::None);
    assert(screen.touch(455,36,request)==Action::Reveal);
    draw();
    assert(pixels!=image->ink);
    checkRevealedText(image->ink,pixels,66,1152);
    assert(screen.touch(195,70,request)==Action::None);
    assert(screen.touch(195,1147,request)==Action::None);
    assert(screen.touch(322,560,request)==Action::Reveal);
    draw();
    pageTap(195,70,books::Op::Follow);
    draw();
    pageTap(195,1147,books::Op::Follow);
    image->links.pop_back();
    image->links.pop_back();
    draw();
    assert(pixels==image->ink);
    image->links.push_back({26,18,92,46,"edge"});
    draw();
    pageTap(60,32,books::Op::Follow);
    image->links.push_back({300,18,330,46,"middle"});
    draw();
    assert(screen.touch(315,32,request)==Action::Reveal);
    draw();
    pageTap(315,32,books::Op::Follow);
    image->links.pop_back();
    image->links.pop_back();
    draw();
    assert(screen.scroll(-1)==Action::Book && screen.book().op==books::Op::Next);
    draw();
    assert(screen.touch(322,560,request)==Action::Reveal);
    draw();
    pageTap(539,32,books::Op::Type);
    state.immersive=false;
    shelf->canReturn = true;
    shelf->previous = true;
    shelf->next = false;
    shelf->page = 1;
    shelf->error = "Image unavailable";
    draw();
    pageTap(55,32,books::Op::Return);
    pageTap(539,32,books::Op::Type);
    pageTap(85,1182,books::Op::Previous);
    pageTap(230,1630,books::Op::Previous);
    assert(screen.touch(590,1182,request) == Action::None);
    assert(screen.pull(books::Pull::Up)==Action::Book && screen.book().op==books::Op::Type);
    shelf->mode=books::Mode::Type;
    preview("book-quick");
    assert(screen.touch(100,1600,request)==Action::None && screen.booksVisible());
    assert(screen.pull(books::Pull::Left)==Action::Reveal);
    draw();
    assert(screen.pull(books::Pull::Right)==Action::Reveal);
    draw();
    assert(screen.pull(books::Pull::Down)==Action::Book && screen.book().op==books::Op::Read);
    shelf->mode = books::Mode::Menu;
    shelf->error.clear();
    for (uint8_t id:{2,1}) {
        screen.appearance.id=id;
        preview("theme-menu-"+std::to_string(id));
        pageTap(100,470,books::Op::Type);
    }
    preview("book-menu");
    pageTap(100,570,books::Op::Contents);
    pageTap(100,680,books::Op::ToggleMark);
    pageTap(100,780,books::Op::Marks);
    pageTap(100,880,books::Op::Return);
    pageTap(100,980,books::Op::Shelf);
    pageTap(10,1150,books::Op::Inspect);
    assert(screen.book().index==0);
    draw();
    pageTap(670,1150,books::Op::Inspect);
    assert(screen.book().index==1);
    shelf->mode = books::Mode::Type;
    for (uint8_t id:{2,1}) {
        screen.appearance.id=id;
        preview("theme-type-"+std::to_string(id));
        pageTap(200,230,books::Op::Read);
    }
    preview("book-type");
    pageTap(500,990,books::Op::Smooth);
    assert(screen.book().index==1);
    pageTap(150,990,books::Op::Weight);
    assert(screen.book().index==1);
    shelf->mode = books::Mode::Shelf;
    assert(tap(Action::Home) == Action::Home);
    assert(tap(Action::Edition) == Action::Edition);
    state.tailnet.stage = Stage::Connecting;
    draw();
    assert(std::none_of(screen.controls().begin(), screen.controls().end(), [](const Button& b) {
        return b.news.action == News::Pair;
    }));
    state.tailnet.stage = Stage::Online;
    preview("edition-login");
    paper->code = "PD7F-X3K9";
    paper->url = "https://edition.example/device?code=" + paper->code;
    preview("edition-qr");
    auto code = pixels;
    screen.display.night = 1;
    preview("edition-qr-night");
    assert(pixels.front()!=code.front());
    for (int y=500; y<860; ++y) {
        auto start = y*Screen::stride+21;
        assert(std::equal(code.begin()+start,code.begin()+start+44,pixels.begin()+start));
    }
    screen.display.night = 0;
    assert(screen.showsLogin(state));
    assert(state.holdAwake());
    *paper = {};
    paper->paired = true;
    auto headline = [&](std::string title, std::string source) {
        Story story;
        story.title = title;
        story.source = source;
        story.date = "2026-12-23";
        paper->stories.push_back(story);
    };
    headline("The railway that runs on the tide", "Field Notes");
    headline("A new chapter for the city’s oldest print shop", "3 sources");
    paper->stories.back().sources.resize(3);
    headline("What happens when the lights go out at sea?", "Latitude");
    paper->stories.back().saved = true;
    headline("Inside the studio of a type designer", "The Dispatch");
    headline("A short history of the pocket notebook", "Paper Trail");
    paper->next = "NQ";
    preview("edition");
    assert(screen.scroll(-1) == Action::News && screen.news().action == News::Next);
    assert(screen.touch(300,1600,request)==Action::News && screen.news().action==News::Next);
    draw();
    for (const auto& control : screen.controls()) {
        if (control.news.action != News::Open || control.news.row != 2) continue;
        assert(screen.touch(control.x+5, control.y+5, request) == Action::News);
        break;
    }
    assert(screen.news().action == News::Open && screen.news().row == 2);
    auto sampleRows=paper->stories;
    for (int i=0;i<12;++i) headline("Dispatch "+std::to_string(i),"The Gazette");
    paper->stories[1].title="The new ferry service between the islands is delayed again as the western harbor closes for repairs";
    draw();
    std::vector<Button> headlines;
    for (const auto& b:screen.controls()) if (b.news.action==News::Open) headlines.push_back(b);
    assert(headlines[1].height>headlines[0].height && headlines.size()>5);
    int bottom=headlines.front().y;
    for (size_t i=0;i<headlines.size();++i) {
        auto& b=headlines[i];
        assert(b.y==bottom && b.news.row==i);
        bottom+=b.height;
        assert(bottom<=edition_ui::footer);
        assert(screen.touch(658,bottom-1,request)==Action::News &&
               screen.news().action==News::Open && screen.news().row==i);
    }
    assert(screen.scroll(-1)==Action::News && screen.news().row==headlines.size());
    paper->offset=headlines.size();
    draw();
    assert(screen.scroll(1)==Action::News && screen.news().action==News::Previous && !screen.news().row);
    paper->offset=0;
    paper->stories=sampleRows;
    paper->directory = true;
    paper->feeds = {{"1","The Dispatch","Design",11},{"2","Paper Trail","Design",4},
                    {"3","Latitude","Science",24},{"4","Field Notes","Travel",2}};
    preview("edition-feeds");
    paper->directory = false;
    auto article = std::make_shared<Story>(paper->stories.front());
    article->id = "123";
    article->text = "From the harbor, the island looks close enough to touch. At low tide a pair of silver rails runs straight out from the end of the pier, across the mud and into the mist.\n\n";
    article->text += "A little before noon the station master walks down the platform to read a second timetable. The first is printed on a card in the window. This one is written in the water.\n\n";
    article->text += article->text;
    article->text += article->text;
    paper->article = article;
    preview("edition-article");
    auto day = pixels;
    auto typography = [&](int x,int y) {
        assert(screen.touch(x,y,request)==Action::Typography);
        draw();
    };
    typography(540,36);
    typography(500,990);
    assert(screen.editionStyle.smooth && !shelf->format.smooth && !screen.grayEdges().empty());
    grayPreview("plus-gray-type");
    books::Format savedStyle;
    assert(books::ReadingSettings(screen.editionStyle).restore(savedStyle) && savedStyle.smooth);
    typography(580,54);
    assert(pixels==day && !screen.grayEdges().empty());
    grayPreview("plus-gray-page");
    typography(540,36);
    typography(500,990);
    typography(580,54);
    assert(pixels==day && !screen.editionStyle.smooth);
    std::vector<uint8_t> edges;
    assert(!screen.rotateEdges(edges));
    for (auto name:books::readingFaces) {
        screen.editionStyle.font=name;
        screen.editionStyle.smooth=true;
        draw();
        assert(!screen.grayEdges().empty());
        assert(screen.rotateEdges(edges));
        assert(std::any_of(edges.begin(),edges.end(),[](uint8_t v) { return v!=0; }));
        assert(!screen.rotateEdges(edges));
        auto regular=screen.grayEdges();
        auto body=pixels;
        screen.editionStyle.heavier=true;
        draw();
        assert(pixels==body && screen.grayEdges()!=regular);
        assert(screen.rotateEdges(edges) && !screen.rotateEdges(edges));
        for (size_t i=0; i<regular.size(); ++i) {
            assert(!(screen.grayEdges()[i]&~regular[i]));
            assert(!((regular[i]^screen.grayEdges()[i])&~body[i]));
        }
        screen.editionStyle.heavier=false;
        screen.editionStyle.smooth=false;
        draw();
        assert(screen.grayEdges().empty() && screen.rotateEdges(edges) && edges.empty());
    }
    screen.editionStyle=books::editionDefaults();
    screen.display.night = 1;
    preview("edition-article-night");
    for (int y=0; y<Screen::height; ++y) {
        for (int x=0; x<Screen::stride; ++x) {
            auto i = y*Screen::stride+x;
            assert((pixels[i]^day[i])==(x==Screen::stride-1 ? 0xf0 : 0xff));
        }
    }
    screen.display.night = 0;
    // The image width need not be a multiple of eight. Exercise both edge
    // pixels on the first row and the interior of the row below.
    auto photo = std::make_shared<InkImage>(InkImage{13,2,{0x80,0x08,0x7f,0xf0}});
    paper->image = photo;
    paper->front = true;
    paper->contents = News::Topic;
    auto stream = std::make_shared<Paper>();
    stream->sections.emplace_back().kind = "article";
    paper->topic = stream;
    draw();
    auto dot = [&](int x,int y) { return bool(pixels[y*Screen::stride+x/8] & (128>>(x%8))); };
    int left = (Screen::width-photo->width)/2;
    for (int x=0; x<13; ++x) {
        assert(dot(left+x,88)==(x==0 || x==12));
        assert(dot(left+x,89)==(x>0 && x<12));
    }
    // Both the image and its reserved space follow the article margins.
    // A temporary toolbar covers the image without repaginating the body.
    state.immersive = true;
    for (int vertical : {2,1,0}) {
        screen.editionStyle.verticalMargin = vertical;
        draw();
        int top = books::Layout::contentTop(true,vertical);
        assert(dot(left,top) && dot(left+1,top+1) && !dot(left,top-1));
    }
    screen.editionStyle.smooth=true;
    draw();
    auto fullArticle = pixels;
    assert(!screen.grayEdges().empty());
    assert(screen.touch(332,522,request)==Action::Reveal);
    preview("edition-immersive-controls");
    const auto& gray = screen.grayEdges();
    assert(!gray.empty());
    assert(std::all_of(gray.begin(),gray.begin()+80*Screen::stride,[](uint8_t v){return !v;}));
    assert(std::all_of(gray.begin()+1134*Screen::stride,gray.end(),[](uint8_t v){return !v;}));
    screen.editionStyle.smooth=false;
    assert(!dot(left,books::Layout::contentTop(true)));
    checkRevealedText(fullArticle,pixels,80,1134);
    assert(screen.touch(332,522,request)==Action::Reveal);
    // A photo may have a narrow strip just below the toolbar. Unlike a
    // partial line of text, that strip stays visible.
    paper->image=std::make_shared<InkImage>(InkImage{8,78,std::vector<uint8_t>(78,0xff)});
    draw();
    assert(screen.touch(332,522,request)==Action::Reveal);
    draw();
    assert(dot(342,80) && dot(342,89));
    assert(screen.touch(332,522,request)==Action::Reveal);
    paper->image=photo;
    state.immersive = false;
    screen.display.night = 1;
    draw();
    assert(dot(left-1,88) && dot(left+13,88));
    for (int x=0; x<13; ++x) {
        assert(dot(left+x,88)==(x==0 || x==12));
        assert(dot(left+x,89)==(x>0 && x<12));
    }
    screen.display.night = 0;
    assert(screen.scroll(-1)==Action::PageNext);
    draw();
    assert(!dot(left,88));
    assert(screen.scroll(1)==Action::PageBack);
    draw();
    assert(dot(left,88));
    photo->bits.clear();
    draw();
    assert(!dot(left,88));
    // Credits are reachable without adding pages to a one-paragraph story.
    paper->image.reset();
    paper->article.reset();
    paper->contents = News::None;
    auto issue = std::make_shared<Paper>();
    issue->sections.emplace_back().title = "Coast";
    paper->paper = issue;
    auto& report = stream->sections.front();
    report.kind = "story";
    report.title = "The island ferry returns";
    report.text = "The [harbor master](article:1) reopened the channel.";
    for (size_t i=1; i<=27; ++i) {
        report.credits.push_back({"Coast Review","Report "+std::to_string(i)});
        report.sources.push_back(std::to_string(i));
    }
    stream->sections.resize(5,report);
    state.immersive=true;
    draw();
    assert(screen.scroll(-1)==Action::News && screen.news().action==News::Full && screen.news().row==1);
    paper->section=1;
    draw();
    assert(screen.scroll(1)==Action::News && screen.news().action==News::Full && !screen.news().row);
    state.immersive=false;
    paper->section=0;
    draw();
    assert(screen.scroll(-1)==Action::News && screen.news().action==News::Full && screen.news().row==1);
    assert(std::count_if(screen.controls().begin(),screen.controls().end(),[](const Button& b) {
        return b.news.action==News::Citation;
    })==1);
    assert(tap(Action::EditionMenu)==Action::EditionMenu);
    preview("edition-menu");
    std::set<News> destinations;
    for (const auto& b : screen.controls()) {
        assert(b.y+b.height<=Screen::height);
        if (b.action==Action::News) {
            assert(screen.touch(b.x+20,b.y,request)==Action::News);
            assert(screen.news().action==b.news.action);
        }
        destinations.insert(b.news.action);
    }
    for (auto action : {News::Paper,News::Topics,News::Stories,News::Inbox,News::Feeds,News::Saved,News::Storage,News::Sources})
        assert(destinations.contains(action));
    paper->contents = News::Sources;
    size_t source = 0;
    for (;;) {
        draw();
        for (const auto& b : screen.controls()) {
            if (b.news.action!=News::Citation) continue;
            assert(b.news.row==source++);
            assert(b.y+b.height<=edition_ui::footer);
        }
        if (screen.scroll(-1)==Action::None) break;
        assert(screen.news().action==News::Next && screen.news().row==source);
        paper->offset = source;
    }
    assert(source==27);
    assert(screen.scroll(1)==Action::News && screen.news().action==News::Previous);
    paper->offset = 0;
    paper->contents = News::Topic;
    auto& longStory = stream->sections[2];
    longStory.title = "A second life for the old pier after the last ferry has left the harbor";
    longStory.text = "At dawn the names of a hundred sailors can be seen in the new timber. Each one was carved by a local boatbuilder.";
    longStory.credits = {{"Coast Review",{}},{"Coast Review",{}},{std::string(80,'W'),{}},{"Field Notes",{}}};
    auto credits = edition_ui::outlets(longStory,Sans(26,true));
    assert(credits.starts_with("Coast Review") && credits.ends_with("+2") && credits.find('/')==credits.npos);
    preview("edition-story-list");
    std::vector<int> heights;
    for (auto& b:screen.controls()) {
        if (b.news.action!=News::Section) continue;
        assert(b.y>=edition_ui::top && b.y+b.height<=edition_ui::footer);
        assert(b.news.row==heights.size());
        heights.push_back(b.height);
    }
    assert(heights.size()>=3 && heights[2]>heights[1]);
    auto leadOnly=std::make_shared<Paper>();
    leadOnly->sections.push_back(stream->sections.front());
    for (int n=0;n<20;++n) leadOnly->sections[0].text+=" The fishing fleet will sail at dawn.";
    paper->topic=leadOnly;
    draw();
    auto leadHeight=[&] {
        for (const auto& button:screen.controls())
            if (button.news.action==News::Section) return button.height;
        return 0;
    };
    assert(leadHeight()>6*edition_ui::line);
    auto compact=std::make_shared<Paper>();
    compact->sections.resize(12,stream->sections.front());
    paper->topic=compact;
    draw();
    assert(screen.scroll(-1)==Action::News && screen.news().action==News::Next);
    auto second=screen.news().row;
    assert(second>4);
    paper->section=paper->offset=second+1;
    draw();
    assert(screen.scroll(1)==Action::News && screen.news().action==News::Previous && !screen.news().row);
    assert(screen.touch(503,39,request)==Action::News);
    assert(screen.news().action==News::Full && screen.news().row==second+1);
    paper->section=paper->offset=0;
    paper->topic=stream;
    paper->article = article;
    paper->contents = News::None;
    state.readOnly = true;
    auto readOnlyControls = [&] {
        draw();
        for (const auto& b : screen.controls())
            assert(b.news.action!=News::ReadNext && b.news.action!=News::Save && b.news.action!=News::Sources);
    };
    readOnlyControls();
    assert(tap(Action::EditionMenu)==Action::EditionMenu);
    readOnlyControls();
    assert(tap(Action::EditionMenu)==Action::EditionMenu);
    state.immersive=true;
    draw();
    auto hidden=pixels;
    for (int y : {0,540,1215}) {
        assert(screen.touch(456,y,request)==Action::PageNext);
        draw();
        assert(pixels!=hidden);
        assert(screen.touch(227,y,request)==Action::PageBack);
        draw();
        assert(pixels==hidden);
    }
    assert(screen.touch(228,540,request)==Action::Reveal);
    draw();
    assert(pixels!=hidden);
    assert(screen.touch(332,522,request)==Action::Reveal);
    draw();
    assert(pixels==hidden);
    assert(screen.scroll(-1)==Action::PageNext);
    draw();
    assert(screen.scroll(1)==Action::PageBack);
    state.immersive=false;
    state.readOnly = false;
    auto pageArticle = [&] {
        draw();
        for (const auto& b : screen.controls())
            assert(b.news.action != News::ReadNext && b.news.action != News::Save);
        assert(screen.touch(340,1170,request)==Action::CleanScreen);
        assert(screen.touch(530,530,request)==Action::PageNext);
        draw();
        assert(screen.touch(80,530,request)==Action::PageBack);
        draw();
        assert(screen.touch(350,530,request)==Action::EditionMenu);
        assert(tap(Action::EditionMenu)==Action::EditionMenu);
        draw();
        assert(screen.touch(552,1170,request)==Action::PageNext);
        draw();
        assert(screen.scroll(1)==Action::PageBack);
        assert(tap(Action::EditionMenu)==Action::EditionMenu);
        draw();
        for (auto action : {News::ReadNext,News::Save})
            assert(std::any_of(screen.controls().begin(),screen.controls().end(),
                [=](const Button& b){ return b.news.action==action; }));
    };
    pageArticle();
    assert(tap(Action::EditionMenu)==Action::EditionMenu);
    paper->topic.reset();
    paper->paper.reset();
    paper->article = article;
    paper->front = false;
    paper->contents = News::None;
    pageArticle();
    assert(tap(Action::EditionMenu)==Action::EditionMenu);
    // A source remembers the originating report only. Selecting Paper
    // directly from a citation must start at the top of the lead.
    auto daily=std::make_shared<Paper>();
    auto& lead=daily->sections.emplace_back();
    lead.kind="lead";
    lead.title="Morning edition";
    lead.text=article->text+article->text;
    daily->sections.push_back(lead);
    daily->sections[1].kind="story";
    paper->paper=daily;
    paper->front=true;
    paper->section=1;
    paper->article.reset();
    draw();
    assert(screen.scroll(-1)==Action::PageNext);
    draw();
    auto beforeSource=pixels;
    paper->article=article;
    draw();
    paper->article.reset();
    draw();
    assert(pixels==beforeSource);
    assert(screen.touch(92,1170,request)==Action::PageBack);
    assert(screen.scroll(-1)==Action::PageNext);
    draw();
    paper->article=article;
    draw();
    paper->article.reset();
    paper->section=0;
    draw();
    assert(screen.scroll(1)!=Action::PageBack);
    assert(tap(Action::EditionMenu)==Action::EditionMenu);
    assert(tap(Action::Home) == Action::Home);
    state = {};
    screen = {};
    state.wifi.startup_complete = state.wifi.ready = true;
    state.wifi.ssid = "Workshop";
    state.wifi.failure = pocket::WifiFailure::Association;
    state.wifi.reason_code = 203;
    assert(tap(Action::Retry) == Action::Retry);
    assert(canRejoin(state.wifi));
    state.wifi.connecting = true;
    assert(!canRejoin(state.wifi));
    state.wifi.connecting = false;
    state.wifi.failure = pocket::WifiFailure::Authentication;
    assert(!canRejoin(state.wifi));
    state.wifi.failure = pocket::WifiFailure::NoIp;
    assert(canRejoin(state.wifi));
    state.wifi = {};
    state.wifi.startup_complete = state.wifi.ready = true;
    assert(!canRejoin(state.wifi));
    assert(tap(Action::Scan) == Action::Scan);
    state.wifi.access_points = {{"Workshop", -55, true}, {"Guest", -78, false}};
    auto pair=state.wifi.access_points;
    state.wifi.access_points.insert(state.wifi.access_points.end(),{{"Ferry",-48,true},{"Reading room",-54,true},
        {"Courtyard",-62,false},{"Gallery",-71,true},{"Studio",-79,true},{"Loft",-85,false}});
    preview("networks-full");
    assert(screen.drag(54,220,620,0,request)==Action::Reveal);
    draw();
    assert(screen.touch(227,411,request)==Action::Select);
    tap(Action::Join);
    assert(std::string(request.ssid)=="Loft");
    tap(Action::Scan);
    state.wifi.access_points=pair;
    preview("networks");
    const auto networks = pixels;
    tap(Action::Select, "Workshop");
    preview("keyboard");
    const auto emptyKeyboard = pixels;
    tap(Action::Key, "a");
    draw();
    auto firstLetter = pixels;
    tap(Action::Erase);
    tap(Action::Key, "b");
    draw();
    assert(firstLetter != pixels);
    tap(Action::Shift);
    tap(Action::Key, "Z");
    tap(Action::Symbols);
    tap(Action::Key, "@");
    for (int i = 0; i < 5; ++i) tap(Action::Key, "1");
    preview("password");
    // Lift Z from the printed row, replace it and restore it. The suffix
    // and the original length survive both edits.
    assert(screen.touch(71,222,request)==Action::Reveal);
    preview("keyboard-repair");
    tap(Action::Symbols);
    screen.appearance.id=2;
    preview("keyboard-diamond");
    screen.appearance.id=1;
    tap(Action::Symbols);
    tap(Action::Key,"2");
    draw();
    assert(screen.touch(71,222,request)==Action::Reveal);
    tap(Action::Symbols);
    draw();
    if (std::none_of(screen.controls().begin(),screen.controls().end(),[](auto& b) {
        return b.action==Action::Key && b.value=="Z";
    })) tap(Action::Shift);
    tap(Action::Key,"Z");
    assert(screen.showsPassword());
    assert(tap(Action::Join) == Action::Join);
    assert(!screen.showsPassword());
    assert(std::string(request.ssid) == "Workshop");
    assert(std::string(request.password) == "bZ@11111");
    tap(Action::Scan);
    tap(Action::Select, "Workshop");
    draw();
    assert(pixels == emptyKeyboard);
    tap(Action::Symbols);
    for (int i = 0; i < 64; ++i) tap(Action::Key, "@");
    preview("password-long");
    auto full = pixels;
    assert(screen.touch(71,222,request)==Action::Reveal);
    tap(Action::Key,"1");
    draw();
    assert(full!=pixels);
    assert(screen.touch(71,222,request)==Action::Reveal);
    tap(Action::Key,"@");
    draw();
    assert(full==pixels);
    tap(Action::Erase);
    tap(Action::Key, "1");
    draw();
    assert(full != pixels);
    tap(Action::Back);
    draw();
    assert(!screen.showsPassword());
    assert(pixels == networks);
    tap(Action::Select, "Workshop");
    draw();
    assert(pixels == emptyKeyboard);
    tap(Action::Back);
    tap(Action::Select, "Guest");
    preview("join-open");
    assert(screen.touch(63,37,request)==Action::Back);
    tap(Action::Select, "Guest");
    assert(tap(Action::Join) == Action::Join);
    assert(std::string(request.ssid) == "Guest" && !request.password[0]);
    state.wifi.connected = true;
    state.wifi.ssid = "Workshop";
    state.wifi.ip = "192.0.2.3";
    state.tailnet = {Stage::Login, "https://login.tailscale.com/a/example"};
    preview("pairing");
    auto login = pixels;
    assert(screen.showsLogin(state));
    tap(Action::Scan);
    assert(!screen.showsLogin(state));
    tap(Action::Select, "Workshop");
    assert(!screen.showsLogin(state));
    tap(Action::Back);
    tap(Action::Back);
    assert(screen.showsLogin(state));
    state.tailnet.detail = "https://login.tailscale.com.example.org/a/example";
    draw();
    auto untrusted = pixels;
    assert(untrusted != login);
    state.tailnet.detail = "";
    draw();
    assert(pixels == untrusted);
    state.tailnet = {Stage::Online, "100.65.2.3"};
    preview("online");
    assert(!screen.showsLogin(state));
    assert(pixels != login);
    auto reading = std::make_shared<Reading>();
    state.reading = reading;
    Desktop desktop;
    desktop.liveHub = "100.64.1.2:9180";
    state.desktop = &desktop;
    assert(tap(Action::Listen) == Action::Listen);
    for (const auto& button : screen.controls())
        assert(button.action != Action::Chirp && button.action != Action::Play && button.action != Action::Approve);
    desktop.listening = true;
    assert(tap(Action::CancelAudio) == Action::CancelAudio);
    state.desktop = nullptr;
    preview("sound");
    assert(tap(Action::Listen) == Action::Listen);
    for (auto stage : {Sound::Starting, Sound::Listening}) {
        state.sound = stage;
        const auto prompt = state;
        ++state.wifi.revision;
        ++state.battery;
        assert(!state.needsRefresh(prompt));
        state.sound = Sound::Interrupted;
        assert(state.needsRefresh(prompt));
        state.sound = stage;
        preview(stage == Sound::Starting ? "starting" : "listening");
        assert(screen.controls().size() == 1);
        assert(tap(Action::CancelAudio) == Action::CancelAudio);
    }
    state.sound = Sound::Timeout;
    assert(tap(Action::Listen) == Action::Listen);
    state.sound = Sound::Idle;
    const auto idle = state;
    for (int i = 1; i <= 80; ++i) {
        ++state.wifi.revision;
        state.wifi.signal_bars = i % 4;
        state.battery = 76 + i % 2;
        assert(!state.needsRefresh(idle));
    }
    state.wifi.connected = !idle.wifi.connected;
    assert(state.needsRefresh(idle));
    state = idle;
    state.wifi.scanning = !idle.wifi.scanning;
    assert(state.needsRefresh(idle));
    state = idle;
    state.wifi.access_points.push_back({"guest", -55, true});
    assert(state.needsRefresh(idle));
    auto scan = state;
    state.wifi.access_points.back().rssi = -50;
    assert(!state.needsRefresh(scan));
    state.wifi.access_points.back().secured = false;
    assert(state.needsRefresh(scan));
    state = idle;
    auto choose = [&](Operation op) {
        draw();
        for (const auto& b : screen.controls()) {
            if (b.op != op) continue;
            assert(screen.touch(b.x + 5, b.y + 5, request) == Action::Reader);
            assert(screen.command().op == op);
            return;
        }
        assert(false && "Missing reader command");
    };
    choose(Operation::Pair);
    reading->address = "100.64.1.2:9180";
    reading->comparison = "3fbd-36e7-4601-5d62-b208-c844-f7fd-cf38";
    reading->pending = true;
    preview("approval");
    auto poll = state;
    auto repeat = std::make_shared<Reading>(*reading);
    poll.reading = repeat;
    assert(!poll.needsRefresh(state));
    repeat->problem = "Connection lost";
    assert(poll.needsRefresh(state));
    choose(Operation::Cancel);
    reading->comparison.clear();
    reading->pending = false;
    state.battery = 76;
    reading->paired = reading->more = true;
    reading->sessions = {{"local:x","The first word","Metalio","idle","The screen is part of the delay."},
                         {"local:y","Release notes","Evener","running","Who should we write these for?", "Question"},
                         {"local:z","Saved drafts","Playdate","idle","The draft stays on the device."},
                         {"local:a","Reader battery life","Metalio","running","Measuring power during a page turn."},
                         {"local:b","Review the migration plan","Evener","idle","Write outside the workspace", "Approval"},
                         {"local:c","Restore the session list","Evener","running","Checking the recovered sessions."}};
    reading->sessions[1].group = Operation::Attention;
    reading->sessions[3].group = reading->sessions[5].group = Operation::Working;
    reading->sessions[4].group = Operation::Attention;
    preview("sessions");
    auto loaded = pixels;
    state.readOnly = true;
    state.issue = paper;
    assert(tap(Action::Evener) == Action::Evener);
    preview("sessions-read-only");
    screen.appearance.id=1;
    preview("console");
    auto roster=*reading;
    *reading=sampleWork();
    preview("work-plus");
    // Pull a queue cable across the sockets without opening the row below.
    assert(screen.drag(58,133,303,0,request)==Action::Reader);
    assert(screen.command().op==Operation::Working);
    // The end of the roller addresses the last loaded session in one stroke.
    assert(screen.drag(620,310,0,742,request)==Action::Reader);
    assert(screen.command().op==Operation::Locate && screen.command().ref==reading->sessions.back().ref);
    reading->listAnchor=screen.command().ref;
    preview("deck-end-plus");
    assert(std::any_of(screen.controls().begin(),screen.controls().end(),[&](const auto& button) {
        return button.op==Operation::Open && button.value==reading->listAnchor;
    }));
    reading->listAnchor.clear();
    // Drag the strips themselves to turn one screen without entering
    // any of the conversations under the contact.
    draw();
    assert(screen.drag(202,683,0,-202,request)==Action::Reader);
    assert(screen.command().op==Operation::Next && !screen.command().ref.empty());
    draw();
    reading->byProject=true;
    preview("grouped-plus");
    auto order=reading->projectOrder();
    size_t rows=0;
    for (auto& b:screen.controls()) {
        if (b.op!=Operation::Open) continue;
        assert(screen.touch(b.x+b.width/2,b.y+b.height/2,request)==Action::Reader);
        assert(screen.command().op==Operation::Open && screen.command().ref==reading->sessions[order[rows++]].ref);
    }
    assert(rows>=3);
    *reading=roster;
    draw();
    for (const auto& button : screen.controls()) assert(button.op != Operation::NewSession);
    choose(Operation::Projects);
    auto liveSessions = *reading;
    for (auto section : {Operation::Live, Operation::Projects}) {
        *reading = sampleList(section);
        if (section==Operation::Live) for (uint8_t id:{2,1}) {
            screen.appearance.id=id;
            preview("theme-sessions-"+std::to_string(id));
            assert(screen.scroll(-1)==Action::Reader && screen.command().op==Operation::Next);
        }
        preview(section==Operation::Live ? "live-rows" : "project-rows");
        auto op = section==Operation::Live ? Operation::Open : Operation::Project;
        std::vector<Button> rows;
        for (const auto& b : screen.controls()) if (b.op==op) rows.push_back(b);
        assert(rows.size()>6 && rows.size()<12);
        assert(rows[1].height>rows[0].height);
        if (op==Operation::Open) {
            assert(rows[2].height<rows[0].height);
            screen.waiting(font,pixels.data(),"Opening conversation…",false,reading->session(rows[1].value));
            assert(screen.controls().empty());
            assert(std::any_of(pixels.begin()+nav::bar*Screen::stride,pixels.end(),[](uint8_t b){return b;}));
            snapshot("conversation-opening");
            draw();
        }
        assert(screen.scroll(-1)==Action::Reader && screen.command().op==Operation::Next);
        assert(screen.command().ref==std::to_string(rows.size()));
        for (const auto& row : rows) {
            draw();
            assert(screen.touch(row.x+row.width/2,row.y+row.height-1,request)==Action::Reader);
            assert(screen.command().op==op && screen.command().ref==row.value);
        }
    }
    *reading = liveSessions;
    reading->section = Operation::Projects;
    reading->sessions.clear();
    reading->more = false;
    reading->projects = {{"one", "Evener", {{"local","/Books/Evener"}}, 6},
                         {"two", "Evener", {{"local","/Archive/Evener"}}, 6}};
    reading->projects[0].working = 3;
    reading->projects[0].attention = 1;
    preview("projects-read-only");
    for (const auto& button : screen.controls()) assert(button.op != Operation::NewSession);
    choose(Operation::Project);
    assert(screen.command().ref == "one");
    *reading = liveSessions;
    draw();
    reading->offset = 6;
    reading->problem = "Could not refresh.";
    choose(Operation::Previous);
    choose(Operation::Refresh);
    choose(Operation::Next);
    assert(tap(Action::Home) == Action::Home);
    screen = {};
    state.issue.reset();
    reading->offset = 0;
    reading->problem.clear();
    state.readOnly = false;
    auto connected = state.tailnet;
    state.tailnet = {Stage::Connecting, {}};
    draw();
    auto disconnected = pixels;
    assert(disconnected != loaded);
    state.tailnet = connected;
    reading->busy = reading->restoringList = true;
    draw();
    assert(pixels == disconnected);
    reading->restoringList = false;
    draw();
    assert(pixels != disconnected && pixels != loaded);
    reading->busy = false;
    choose(Operation::NewSession);
    auto inbox = pixels;
    reading->address = "100.65.7.23:9177";
    draw();
    assert(inbox == pixels);
    reading->sessions[1].preview = "Who is the audience?";
    draw();
    assert(inbox != pixels);
    reading->canTranscribe = true;
    repeat = std::make_shared<Reading>(*reading);
    poll.reading = repeat;
    assert(!poll.needsRefresh(state));
    repeat->sessions.back().state = "idle";
    assert(poll.needsRefresh(state));
    for (const auto& button : screen.controls()) {
        if (button.action != Action::Settings) continue;
        for (int y = button.y; y < button.y + button.height; ++y)
            for (int x = button.x - 8; x < button.x; ++x)
                assert(!(pixels[y * Screen::stride + x / 8] & (0x80 >> (x % 8))));
    }
    tap(Action::Settings);
    tap(Action::Network);
    assert(tap(Action::Listen) == Action::Listen);
    state.tailnet = {Stage::Login, "https://login.tailscale.com/a/example"};
    reading->problem = "Disconnected";
    draw();
    for (const auto& button : screen.controls()) assert(button.action != Action::Listen);
    assert(std::equal(login.begin()+Screen::stride*400, login.begin()+Screen::stride*925,
                      pixels.begin()+Screen::stride*400));
    tap(Action::Sessions);
    state.tailnet = {Stage::Online, "100.65.2.3"};
    reading->problem.clear();
    choose(Operation::Attention);
    assert(screen.scroll(1) == Action::None);
    assert(screen.scroll(-1) == Action::Reader && screen.command().op == Operation::Next);
    reading->offset = 6;
    reading->more = false;
    draw();
    assert(screen.scroll(-1) == Action::None);
    assert(screen.scroll(1) == Action::Reader && screen.command().op == Operation::Previous);
    reading->offset = 0;
    reading->more = true;
    choose(Operation::Next);
    choose(Operation::Open);
    assert(screen.command().ref == "local:x");
    auto firstRow = *std::find_if(screen.controls().begin(), screen.controls().end(),
                                  [](const Button& b) { return b.op == Operation::Open; });
    auto beforeOpen = pixels;
    reading->busy = true;
    draw();
    assert(screen.scroll(-1) == Action::None);
    assert(!std::equal(pixels.begin()+Screen::stride*firstRow.y,
                       pixels.begin()+Screen::stride*(firstRow.y+firstRow.height),
                       beforeOpen.begin()+Screen::stride*firstRow.y));
    reading->busy = false;
    choose(Operation::Working);
    choose(Operation::Waiting);
    choose(Operation::Idle);
    choose(Operation::Projects);
    auto liveList = *reading;
    reading->section = Operation::Projects;
    reading->sessions.clear();
    reading->projects = {{"one", "Evener", {{"local","/Books/Evener"}}, 6},
                         {"two", "Evener", {{"local","/Archive/Evener"}}, 6}};
    reading->more = false;
    draw();
    auto inactive = pixels;
    reading->projects[0].working = 3;
    reading->projects[0].attention = 1;
    preview("projects");
    assert(pixels!=inactive);
    auto beforeMove = pixels;
    reading->projects[1].targets[0].cwd = "/Library/Evener";
    draw();
    assert(pixels != beforeMove);
    beforeMove = pixels;
    reading->projects[1].targets[0].source = "studio";
    draw();
    assert(pixels != beforeMove);
    reading->projects[1].targets[0].cwd = "/Library/evener";
    draw();
    beforeMove = pixels;
    reading->projects[1].targets[0].cwd = "/Archive/evener";
    draw();
    assert(pixels != beforeMove);
    choose(Operation::Project);
    assert(screen.command().ref == "one");
    reading->section = Operation::Current;
    reading->project = reading->projects.front();
    reading->projects.clear();
    reading->sessions = liveList.sessions;
    preview("project");
    reading->project.targets.push_back({"studio","/Archive/Evener"});
    reading->sessions[0].host = "local";
    draw();
    auto localProject = pixels;
    reading->sessions[0].host = "studio";
    draw();
    assert(pixels != localProject);
    choose(Operation::Recent);
    choose(Operation::Archived);
    choose(Operation::NewSession);
    choose(Operation::Projects);
    choose(Operation::Open);
    assert(screen.command().ref == "local:x");
    reading->project.targets.clear();
    draw();
    for (const auto& b : screen.controls()) assert(b.op != Operation::NewSession);
    *reading = liveList;
    choose(Operation::Open);
    auto render = [&](std::string text) {
        auto sample = std::make_shared<Conversation>();
        sample->session = reading->sessions.front();
        sample->messages = {{false, std::move(text)}};
        reading->conversation = sample;
        draw();
        return pixels;
    };
    auto plain = render("Check status");
    auto strong = render("Check **status**");
    assert(strong != plain && strong == render("Check __status__"));
    auto emphasis = render("Check *status*");
    assert(emphasis != plain && emphasis != strong && emphasis == render("Check _status_"));
    auto link = render("[Check status](https://example.org/jobs)");
    assert(link != plain && link == render("[Check status](https://example.org/other)"));
    assert(plain == render("Check\nstatus"));
    assert(plain != render("Check  \nstatus"));
    assert(render("A &amp; B") == render("A & B"));
    assert(render("~~~text\n**source**\n~~~") == render("```\n**source**\n```"));
    assert(render("```\n**source**\n```") != render("```\nsource\n```"));
    assert(render("- **one**\n- two") == render("* __one__\n* two"));
    assert(render("3. first\n1. second") == render("3. first\n4. second"));
    assert(render("|A|B|\n|---|---|\n|1|2|") == render("A | B\n--- | ---\n1 | 2"));
    std::string longLabel;
    for (int i = 0; i < 24; ++i) longLabel += "café ";
    assert(render("**" + longLabel + "end**") == render("__" + longLabel + "end__"));
    render(R"(## Field test
The **reader** is ready for *one* more test.

- Open the [deployment notes](https://example.org/notes).
- Run `make test` on the Mac.

> Keep the original image available.

1. Verify the saved connection.
2. Check the microphone.

Signal | Result
--- | ---
Wi-Fi | **Connected**
Audio | ~~Pending~~ Ready

```sh
echo "**literal**"
```)");
    preview("markdown");
    render("The microphone and the panel compete for time.\n\n## Keep the conversation visible\n"
           "Prepare the audio board with recording off. Start capture when you press **AI**.\n\n"
           "> Try saying “Check the build” and listen for the first word.\n\n"
           "Run `make test` to verify the controls.");
    preview("reading");
    auto listeningContext = pixels;
    state.sound = Sound::Recording;
    preview("recording");
    assert(std::equal(pixels.begin(), pixels.begin()+Screen::stride*1020, listeningContext.begin()));
    state.sound = Sound::Idle;
    reading->canTranscribe = false;
    draw();
    assert(pixels != listeningContext);
    reading->canTranscribe = true;
    auto conversation = std::make_shared<Conversation>();
    conversation->session = reading->sessions.front();
    conversation->instance = "instance1";
    conversation->older = "turn_3";
    conversation->messages = {{true, "Can we roll this out in stages?"},
                              {false, std::string(1500, 'a') + R"(

Yes. Start with one test device and verify that it reconnects after sleep.

Then compare the stored profile on a cold boot.)"}};
    reading->conversation = conversation;
    preview("conversation");
    auto latest = pixels;
    // The transport scans only pages already on the device. A drag
    // starting on Latest must not ask the Hub for a fresh window.
    assert(screen.drag(345,1148,-319,0,request)==Action::Reveal);
    draw();
    assert(!screen.earlierPage() && screen.laterPage() && pixels!=latest);
    assert(screen.drag(63,1148,588,0,request)==Action::Reveal);
    draw();
    assert(pixels==latest);
    assert(screen.touch(632,30,request)==Action::SessionMenu);
    draw();
    assert(!screen.conversationVisible() && screen.scroll(1)==Action::None);
    assert(screen.touch(619,38,request)==Action::SessionMenu);
    draw();
    assert(pixels==latest && screen.conversationVisible());
    assert(screen.touch(300,560,request)==Action::SessionMenu);
    assert(tap(Action::SessionMenu)==Action::SessionMenu);
    draw();
    assert(screen.touch(76,526,request)==Action::PageBack);
    draw();
    assert(screen.touch(572,530,request)==Action::PageNext);
    draw();
    assert(pixels==latest);
    assert(screen.touch(90,1160,request)==Action::PageBack);
    draw();
    assert(screen.touch(590,1160,request)==Action::PageNext);
    state.readOnly = true;
    state.desktop = &desktop;
    choose(Operation::Refresh);
    // A local cut-up of the last message never exposes a send control.
    auto original=conversation->messages.back().text;
    auto prior=pixels;
    assert(screen.touch(555,1080,request)==Action::Reveal);
    draw();
    assert(pixels!=prior && !screen.conversationVisible());
    assert(screen.touch(590,1156,request)==Action::Reveal);
    draw();
    assert(screen.writing()->local && screen.writing()->text.empty() && screen.writing()->mode==Manuscript::Type);
    assert(screen.touch(105,601,request)==Action::Reveal);
    assert(screen.writing()->text=="w");
    for (auto& b:screen.controls()) assert(b.action!=Action::Send && b.action!=Action::Reader);
    assert(screen.touch(64,31,request)==Action::Reveal);
    draw();
    assert(pixels==prior && conversation->messages.back().text==original);
    for (const auto& button : screen.controls()) {
        assert(button.action != Action::Compose && button.action != Action::Talk);
        assert(button.action != Action::Send && button.action != Action::ResumeDraft);
    }
    assert(screen.touch(90,1160,request)==Action::PageBack);
    draw();
    assert(screen.touch(590,1160,request)==Action::PageNext);
    state.desktop = nullptr;
    state.readOnly = false;
    assert(screen.conversationVisible());
    tap(Action::SessionMenu);
    tap(Action::Settings);
    tap(Action::Hubs);
    draw();
    assert(!screen.conversationVisible());
    reading->comparison = "3fbd-36e7-4601-5d62-b208-c844-f7fd-cf38";
    draw();
    assert(!screen.conversationVisible());
    assert(!reading->canDictate());
    choose(Operation::Cancel);
    reading->comparison.clear();
    draw();
    assert(reading->canDictate() && screen.conversationVisible() && pixels == latest);
    // Resubscribing can republish a page without changing anything on the panel.
    auto restored = std::make_shared<Reading>(*reading);
    auto samePage = state;
    samePage.reading = restored;
    assert(!samePage.needsRefresh(state) && state.matchesReading(restored));
    restored->address = "100.64.9.10:9180";
    assert(samePage.needsRefresh(state) && !state.matchesReading(restored));
    restored->address = reading->address;
    restored->conversation = std::make_shared<Conversation>(*conversation);
    assert(samePage.needsRefresh(state) && !state.matchesReading(restored));
    for (auto stage : {Sound::Preparing, Sound::Recording, Sound::Transcribing}) {
        state.sound = stage;
        auto before = state;
        ++state.wifi.revision;
        if (stage == Sound::Recording) {
            state.tailnet.detail += " ";
            assert(!state.needsRefresh(before));
            state.tailnet = before.tailnet;
        }
        assert(tap(Action::CancelAudio) == Action::CancelAudio);
        assert(screen.controls().size() == 1);
        assert(screen.scroll(1) == Action::None);
    }
    state.sound = Sound::Idle;
    auto review = std::make_shared<DraftView>();
    review->cloud = true;
    review->draft = "Try the same test with the microphone. Make sure we catch the first word.";
    review->message = "Tap a word to correct it. Hold AI to append.";
    review->cursor = review->draft.size();
    state.review = review;
    auto opening = std::make_shared<Conversation>();
    opening->session = {"project-draft", "New session", "Field notes", ""};
    opening->instance = "local folder";
    opening->target = {"local", "/home/test/git/field-notes"};
    reading->conversation = opening;
    reading->project = {"project", "Field notes", {opening->target, {"workbench", "/src/notes"}}};
    state.review.reset();
    preview("start");
    assert(reading->canDictate() && screen.conversationVisible());
    assert(screen.scroll(1) == Action::None);
    for (auto& button : screen.controls()) {
        assert(button.op != Operation::Refresh && button.action != Action::Send);
    }
    choose(Operation::NewSession);
    choose(Operation::Locations);
    choose(Operation::Models);
    auto menu = std::make_shared<LaunchMenu>();
    menu->kind = Operation::Folders;
    menu->source = "local";
    menu->folder = "/home/test/git";
    menu->more = true;
    for (auto name : {"atlas", "field-notes", "journal", "metalio", "reader", "type samples"})
        menu->choices.push_back({{"local", menu->folder + "/" + name}, name});
    reading->picker = menu;
    preview("folders");
    assert(!reading->canDictate() && !screen.conversationVisible());
    assert(screen.touch(83, 243, request) == Action::Reader);
    assert(screen.command().op == Operation::Folders && screen.command().ref == "/home/test");
    choose(Operation::Choose);
    assert(screen.command().ref == menu->choices.front().target.key());
    choose(Operation::LaunchProjects);
    choose(Operation::UseFolder);
    choose(Operation::Back);
    assert(screen.scroll(-1) == Action::Reader && screen.command().op == Operation::Next);
    menu->kind = Operation::Models;
    menu->choices.clear();
    menu->more = false;
    for (auto model : {"code-pro", "code-mini", "core/long-context", "fast", "small", "tools", "next"})
        menu->choices.push_back({{"local", opening->target.cwd, "Studio", model}, {}});
    opening->target = menu->choices[1].target;
    preview("models");
    choose(Operation::Providers);
    auto option = std::find_if(screen.controls().begin(), screen.controls().end(), [&](auto& b) {
        return b.op == Operation::Choose && b.value == menu->choices[2].target.key();
    });
    assert(option != screen.controls().end());
    assert(screen.touch(option->x + 4, option->y + 4, request) == Action::Reader);
    assert(screen.command().ref == menu->choices[2].target.key());
    assert(screen.scroll(-1) == Action::Reader && screen.command().op == Operation::Next);
    reading->picker.reset();
    reading->busy = reading->loadingModels = true;
    choose(Operation::CancelModels);
    assert(!reading->canDictate());
    reading->busy = reading->loadingModels = false;
    preview("selected-model");
    assert(screen.conversationVisible() && reading->canDictate());
    opening->target.cwd = "/elsewhere";
    draw();
    for (auto& button : screen.controls()) assert(button.op != Operation::NewSession);
    opening->target.cwd = menu->choices[1].target.cwd;
    state.review = review;
    preview("first-prompt");
    assert(tap(Action::Send) == Action::Send);
    for (auto& button : screen.controls()) assert(button.op != Operation::NewSession);
    reading->conversation = conversation;
    reading->project = {};
    preview("draft");
    assert(tap(Action::Arrange)==Action::Reveal);
    preview("press-words");
    assert(!screen.conversationVisible() && screen.writing()->text==review->draft);
    assert(screen.touch(559,124,request)==Action::Reveal);
    preview("press-sentences");
    assert(screen.writing()->parts.size()==2);
    auto pieceAt=[&](int which) {
        for (auto hit:screen.writing()->hits)
            if (hit.part==Manuscript::Part::Piece && hit.value==which) return hit;
        assert(false);
        return Manuscript::Hit{};
    };
    auto one=pieceAt(0),two=pieceAt(1);
    assert(screen.drag(145,two.y+33,0,one.y-two.y,request)==Action::Reveal);
    preview("press-moved");
    auto rearranged="Make sure we catch the first word. Try the same test with the microphone.";
    assert(screen.writing()->text==rearranged);
    assert(screen.touch(581,37,request)==Action::Revise);
    auto result=screen.takeRevision();
    assert(result && result->text==rearranged && result->source==review);
    assert(review->draft!=rearranged && !screen.takeRevision());
    struct {
        std::string ref,instance,text,mutation;
        ProjectTarget target;
        size_t cursor=0;
    } saved;
    saved.ref=conversation->session.ref;
    saved.instance=conversation->instance;
    saved.text=review->draft;
    auto other=std::make_shared<Conversation>(*conversation);
    other->instance="restarted";
    assert(!result->apply(other,review,saved));
    assert(!result->apply(conversation,std::make_shared<DraftView>(*review),saved));
    saved.mutation="unconfirmed";
    assert(!result->apply(conversation,review,saved) && saved.text==review->draft);
    saved.mutation.clear();
    assert(result->apply(conversation,review,saved) && saved.text==rearranged && saved.cursor==saved.text.size());
    draw();
    auto send = std::find_if(screen.controls().begin(), screen.controls().end(),
                             [](auto& b){ return b.action == Action::Send; });
    assert(send != screen.controls().end());
    int pendingX = send->x+8, pendingY = send->y+8;
    screen.beginTake();
    assert(screen.touch(pendingX, pendingY, request) == Action::None);
    assert(screen.scroll(1) == Action::None);
    assert(!screen.conversationVisible());
    draw();
    assert(screen.conversationVisible());
    assert(tap(Action::SelectWord) == Action::SelectWord && screen.replacement() == 0);
    preview("correction");
    for (const auto& b : screen.controls()) assert(b.action != Action::Send);
    assert(tap(Action::SelectWord) == Action::SelectWord && screen.replacement() == std::string::npos);
    draw();
    size_t lastWord = review->draft.find("word.");
    auto target = std::find_if(screen.controls().begin(), screen.controls().end(),
                               [&](auto& b){ return b.action == Action::SelectWord && b.word == lastWord; });
    assert(target != screen.controls().end());
    assert(screen.touch(target->x+3, target->y+15, request) == Action::SelectWord);
    assert(screen.replacement() == lastWord);
    assert(tap(Action::KeepDraft) == Action::KeepDraft);
    state.review.reset();
    state.kept = std::make_shared<DraftLocations>(DraftLocations{{"local:x", "instance1"}});
    assert(state.hasDraft() && tap(Action::ResumeDraft) == Action::ResumeDraft);
    state.kept = std::make_shared<DraftLocations>(DraftLocations{{"local:x", "instance2"}});
    draw();
    assert(!state.hasDraft());
    for (const auto& b : screen.controls()) assert(b.action != Action::ResumeDraft);
    state.kept.reset();
    state.review = review;
    review->retryAudio = true;
    draw();
    for (const auto& b : screen.controls())
        assert(b.action == Action::RetryAudio || b.action == Action::DropAudio);
    assert(tap(Action::RetryAudio) == Action::RetryAudio);
    assert(tap(Action::DropAudio) == Action::DropAudio);
    review->retryAudio = false;
    assert(tap(Action::Send) == Action::Send);
    assert(tap(Action::UndoWord) == Action::UndoWord);
    assert(tap(Action::CloseDraft) == Action::CloseDraft);
    state.review.reset();
    draw();
    assert(std::any_of(screen.controls().begin(), screen.controls().end(),
                       [](const Button& button){ return button.action == Action::PageBack; }));
    for (const auto& button : screen.controls()) {
        assert(button.action != Action::PageNext);
        assert(button.op != Operation::Older && button.op != Operation::Newer);
    }
    plus_hal_detail::VolumeKeyState keys;
    int64_t now = 0;
    auto sample = [&](bool up, bool down) {
        now += 20000;
        return screen.scroll(keys.Sample(up, down, false, 0, now));
    };
    auto release = [&] {
        for (int i = 0; i < 3; ++i) assert(sample(false, false) == Action::None);
    };
    release();
    for (int i = 0; i < 3; ++i) assert(sample(false, true) == Action::None);
    release();
    assert(sample(true, false) == Action::None);
    assert(sample(true, false) == Action::None);
    assert(sample(true, false) == Action::PageBack);
    draw();
    assert(pixels != latest);
    auto earlier = pixels;
    for (int i = 0; i < 20; ++i) assert(sample(true, false) == Action::None);
    assert(sample(true, false) == Action::PageBack);
    draw();
    assert(pixels != earlier);
    release();
    assert(sample(false, true) == Action::None);
    assert(sample(false, true) == Action::None);
    assert(sample(false, true) == Action::PageNext);
    draw();
    assert(pixels == earlier);
    reading->updates = true;
    draw();
    assert(earlier != pixels);
    assert(std::equal(earlier.begin()+Screen::stride*194, earlier.begin()+Screen::stride*920,
                      pixels.begin()+Screen::stride*194));
    reading->updates = false;
    choose(Operation::Back);
    reading->conversation.reset();
    choose(Operation::Open);
    reading->conversation = std::make_shared<Conversation>(*conversation);
    draw();
    assert(pixels == earlier);
    assert(screen.scroll(-1) == Action::PageNext);
    draw();
    assert(pixels == latest);
    assert(screen.scroll(12) == Action::PageBack);
    draw();
    assert(screen.scroll(1) == Action::Reader && screen.command().op == Operation::Older);
    auto current=pixels;
    assert(loadingTranscript(Operation::Refresh,*reading));
    assert(!loadingTranscript(Operation::Open,*reading));
    screen.waiting(font,pixels.data(),"Earlier messages…",true);
    assert(screen.controls().empty());
    assert(std::equal(current.begin()+Screen::stride*210,current.begin()+Screen::stride*1024,
                      pixels.begin()+Screen::stride*210));
    reading->history = true;
    reading->conversation = std::make_shared<Conversation>(*conversation);
    draw();
    assert(screen.scroll(-1) == Action::Reader && screen.command().op == Operation::Newer);
    reading->busy = true;
    draw();
    // While the newer batch is in flight, the current window is still
    // on its last page. Reaching either end must not start another read.
    assert(screen.earlierPage() && !screen.laterPage());
    assert(screen.scroll(-1) == Action::None);
    auto waiting=pixels;
    assert(screen.scroll(1) == Action::Reveal);
    draw();
    assert(waiting!=pixels);
    assert(screen.scroll(-1) == Action::Reveal);
    draw();
    assert(waiting==pixels);
    for (auto& button:screen.controls())
        assert(button.action==Action::PageNext || button.action==Action::PageBack || button.op==Operation::CancelRead);
    choose(Operation::CancelRead);
    reading->busy = false;
    choose(Operation::Back);
}

int main() {
    assert(speechFailure(429) == SpeechFailure::Busy);
    assert(speechFailure(503) == SpeechFailure::Unavailable);
    assert(speechFailure(401) == SpeechFailure::Pairing);
    for (int code : {0, 200, 502, 504}) assert(speechFailure(code) == SpeechFailure::Unknown);
    TalkKey key;
    assert(!key.press(true, true)); // Never start on a held boot key.
    assert(!key.press(false, true));
    assert(!key.press(true, false));
    assert(!key.press(true, true));
    assert(!key.press(true, true));
    assert(!key.press(false, true));
    assert(!key.press(true, true));
    assert(key.press(true, true));
    assert(!key.press(true, true));
    assert(!key.press(false, true));
    int32_t slots[] = {INT32_MIN, 0, -4096, 4096, 8192, INT32_MIN, INT32_MAX, INT32_MAX};
    int16_t samples[4];
    voiceSamples(slots, samples, 4);
    assert(samples[0] == INT16_MIN && samples[1] == -1 && samples[2] == 2 && samples[3] == INT16_MAX);
    // Feed longer than the driver's queue can hold without polling the capture.
    int16_t recording[33]{};
    VoiceTake take(recording, 32);
    for (int i = 0; i < 9; ++i) take.receive(slots, sizeof(slots));
    assert(take.count() == 32 && !take.failed());
    for (int i = 0; i < 32; ++i) assert(recording[i] == samples[i%4]);
    assert(recording[32] == 0);
    VoiceTake interrupted(recording, 32);
    interrupted.receive(slots, sizeof(slots)-1);
    assert(interrupted.failed() && interrupted.count() == 0);
    powerScreens();
    portraitOrientation();
    setupOnThePanel();
    saveOnlyTheNetworkThatJoined();
    enrollmentAndReconnect();
    requireAssignedWireGuardAddress();
    wakeOnlyTheSelectedHub();
    std::cout << "Network checks passed\n";
}

// The device implementation escapes non-displayable SSID bytes before rendering.
std::string pocket::WifiSsidLabel(const std::string& raw) { return raw; }
