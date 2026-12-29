#include "live_services.h"
#include "contents_check.h"
#include "live_input.h"
#include "archive.h"
#include "board_input.h"
#include "desk.h"
#include <SDL.h>
#include <cstdlib>
#include <unistd.h>
#include <filesystem>
#include <iostream>

void loadSurvey(pocket::WifiConnectionView scan);
using namespace folio;
using namespace pocketboard;

namespace {
constexpr int w=552,h=768;

bool seed(const std::string& root);
int run(Desk& app,bool check,const std::vector<uint8_t>& ink,const std::vector<uint8_t>& gray,
        const bool& awake,const int& restarts);

// Deliver Escape at the instant the Hub reply wakes the input loop.
// The waiting page must receive it before the new conversation is drawn.
bool cancelOnReply() {
    struct Reply {
        bool valid() const { return true; }
        void wait_for(std::chrono::milliseconds) const {
            SDL_Event cancel{};
            cancel.type=SDL_KEYDOWN;
            cancel.key.keysym.sym=SDLK_ESCAPE;
            SDL_PushEvent(&cancel);
        }
    };
    SDL_FlushEvents(SDL_FIRSTEVENT,SDL_LASTEVENT);
    auto event=readerInput(Reply{},16);
    return event.type==SDL_KEYDOWN && event.key.keysym.sym==SDLK_ESCAPE;
}

bool checkWindow(Desk& app,auto& step,const std::vector<uint8_t>& ink) {
    if (!cancelOnReply()) return false;
    auto tap=[&](int x,int y) {
        SDL_Event event{};
        event.button.button=SDL_BUTTON_LEFT;
        event.button.x=x;
        event.button.y=y;
        event.type=SDL_MOUSEBUTTONDOWN;
        step(event);
        event.type=SDL_MOUSEBUTTONUP;
        step(event);
    };
    auto wait=[&](auto ready) {
        auto end=SDL_GetTicks64()+4000;
        while (!ready() && SDL_GetTicks64()<end) {
            step(SDL_Event{});
            SDL_Delay(1);
        }
        return ready();
    };
    auto home=ink;
    tap(140,475);
    if (!wait([&]{return app.reading() && home!=ink;})) return false;
    auto paper=ink;
    SDL_Event event{};
    event.type=SDL_KEYDOWN;
    event.key.keysym.sym=SDLK_DOWN;
    step(event);
    if (!wait([&]{return ink!=paper;})) return false;
    event.key.keysym.sym=SDLK_UP;
    step(event);
    if (!wait([&]{return ink==paper;})) return false;
    event.key.keysym.sym=SDLK_ESCAPE;
    step(event);
    // Home can display the newly opened paper once its headline is available.
    if (!wait([&]{return app.homeVisible() && ink!=paper;})) return false;
    tap(140,280);
    tap(120,120);
    if (!app.reading()) return false;
    auto first=ink;
    tap(475,400);
    return app.reading() && first!=ink;
}
}

// Drive the same touch targets and background work as the window. Report
// only counts, never account names, article text or conversation contents.
bool Desk::checkLive() {
    if (!wire.readOnly() || !edition) return false;
    auto press=[&](Input event) {
        if (input(event)) draw();
    };
    auto wait=[&](auto ready) {
        auto until=SDL_GetTicks64()+25000;
        if (hubRead.valid()) until+=evener::Wire::conversationSeconds*1000;
        do {
            pollNetwork();
            if (tick(SDL_GetTicks64())) draw();
            if (ready()) return true;
            if (hubRead.valid()) hubRead.wait_for(std::chrono::milliseconds(10));
            else SDL_Delay(10);
        } while (SDL_GetTicks64()<until);
        return false;
    };
    draw();
    if (std::getenv("DISTRACTION_SIM_EPUB")) {
        press({Key::Tap,130,240});
        if (view!=View::Library) return false;
        press({Key::Tap,480,92});
        if (!bookView.icons) return false;
        press({Key::Tap,122,200});
        if (!checkCover(bookView)) return false;
        press({Key::Tap,122,200});
        if (!bookView.sheet || !reading()) return false;
        auto sheet=bookView.sheet;
        press({Key::Tap,276,15});
        if (!screen.covered || paging()) return false;
        int mix=warmth;
        press({Key::Tap,67,503});
        if (brightness!=50 || warmth!=mix || !screen.covered || !wait([&]{return !reader.view()->sessions.empty();})) return false;
        press({Key::Tap,50,227});
        if (!thumb.open || thumb.session.empty()) return false;
        press({Key::Tap,490,501});
        if (!thumb.open || thumb.session.empty() || bookView.sheet!=sheet) return false;
        press({Key::Tap,77,683});
        if (!thumb.pages() || !bookView.sample || bookView.sample->ink.empty() || bookView.sample->page!=bookView.page) return false;
        press({Key::Tap,490,evener::ThumbIndex::bottom-1});
        if (!bookView.sample || bookView.sample->ink.empty() || bookView.sample->page+1!=bookView.pages || bookView.sheet!=sheet) return false;
        press({Key::Tap,462,683});
        if (thumb.session.empty()) return false;
        std::cout<<"A4: inspected the chapter end without turning the book.\n";
        std::cout<<"A4: Hub activity arrived and scrubbed over the open book.\n";
        press({Key::Back});
        tick(SDL_GetTicks64());
        if (screen.covered || bookView.sheet!=sheet || !reading()) return false;
        std::cout<<"A4: light adjustment returned to the same sheet.\n";
        for (int i=0; i<12 && bookView.pages==1 && bookView.next; ++i) press({Key::Down});
        if (bookView.pages>1) {
            sheet=bookView.sheet;
            press({Key::Tap,512,32});
            press({Key::Tap,548,720});
            if (!screen.covered || !thumb.pages() || !bookView.sample) return false;
            if (!thumb.minis) press({Key::Tap,65,622});
            int i=(bookView.pages-1)%books::PageSample::group;
            int columns=std::min(3,i+1);
            if (!thumb.minis || bookView.sample->minis.size()!=size_t(i+1)) return false;
            press({Key::Tap,(2*(i%3)+1)*thumb.edge/(2*columns),thumb.gridOrigin()+(2*(i/3)+1)*thumb.gridStep/2});
            if (thumb.minis || !bookView.sample || bookView.sample->ink.empty() ||
                bookView.sample->page+1!=bookView.pages || bookView.sheet!=sheet) return false;
            press({Key::Back});
            if (screen.covered || bookView.sheet!=sheet) return false;
            std::cout<<"A4: enlarged the last mini from Jump in chapter and cancelled.\n";
        }
        std::cout<<"A4: Finder List, Covers, folder and supplied EPUB opened.\n";
        press({Key::Back});
        press({Key::Back});
        if (view!=View::Home) return false;
    }
    press({Key::Tap,100,719}); // Settings
    press({Key::Tap,120,558});
    if (view!=View::Network || !survey || !dial.count) return false;
    Contact tune;
    tune.update(1,{Key::Tap,122,165});
    tune.update(1,{Key::Tap,531,164});
    press(tune.update(0,{}));
    if (dial.at+1!=dial.count || entry!=Entry::None) return false;
    press({Key::Tap,180,280});
    if (entry!=Entry::None) return false;
    press({Key::Tap,481,32});
    if (entry!=Entry::Practice || !typed.empty()) return false;
    press({Key::Tap,28,398});
    Contact flick;
    flick.update(1,{Key::Tap,80,398});
    flick.update(1,{Key::Tap,80,323});
    press(flick.update(0,{}));
    if (typed!="qW") return false;
    press({Key::Tap,37,152});
    press({Key::Tap,133,398});
    if (typed!="eW") return false;
    press({Key::Tap,490,716});
    if (entry!=Entry::None || !typed.empty() || view!=View::Network) return false;
    std::cout<<"A4: flicked, corrected and discarded scratch type.\n";
    std::cout<<"A4: tuned "<<dial.count<<" Wi-Fi signals, read-only.\n";
    press({Key::Back});
    if (view!=View::Settings || input({Key::Tap,440,715})) return false;
    press({Key::Tap,376,621});
    if (view!=View::Hubs || hubPanel.selected()!=wire.liveHub.authority()) return false;
    Contact cable;
    cable.update(1,{Key::Tap,69,272});
    cable.update(1,{Key::Tap,207,272});
    press(cable.update(0,{}));
    if (!hubPanel.selected().empty() || hubPanel.slot!=1 || input({Key::Tap,420,718}) ||
        reader.view()->address!=wire.liveHub.authority()) return false;
    press({Key::Back});
    std::cout<<"A4: previewed a second socket with the live Hub unchanged.\n";
    for (int id:{2,1}) {
        press({Key::Tap,480,33});
        if (view!=View::Themes) return false;
        auto prior=screen.theme;
        int split=themeSplit;
        Contact compare;
        compare.update(1,{Key::Tap,250,350});
        compare.update(1,{Key::Tap,250,534});
        press(compare.update(0,{}));
        if (view!=View::Themes || screen.theme!=prior || themeSplit<=split) return false;
        press({Key::Up});
        if (themeSplit>=534) return false;
        press({Key::Tap,138+(id-1)*276,722});
        if (view!=View::Settings || int(screen.theme)!=id) return false;
    }
    Contact sun;
    sun.update(1,{Key::Tap,305,287});
    sun.update(1,{Key::Tap,425,182});
    press(sun.update(0,{}));
    if (brightness<70 || warmth<70) return false;
    press({Key::Tap,92,410});
    if (!preciseLight) return false;
    press({Key::Tap,92,410});
    if (preciseLight) return false;
    std::cout<<"A4: set brightness and warmth together and exposed the fine controls.\n";
    press({Key::Tap,376,410}); // Reading controls
    if (view!=View::Reading) return false;
    bool saved=immersive;
    press({Key::Tap,369,262});
    if (samplePage!=1 || immersive!=saved) return false;
    press({Key::Up});
    if (samplePage!=0) return false;
    Contact slider;
    auto edge=right;
    slider.update(1,{Key::Tap,480,210});
    slider.update(1,{Key::Tap,480,374});
    press(slider.update(0,{}));
    if (right!=Edge::Warmth) return false;
    press({Key::Tap,480,210+80*int(edge)});
    if (right!=edge) return false;
    std::cout<<"A4: turned the miniature, moved an edge assignment and restored it.\n";
    press({Key::Tap,276,260});
    if (immersive==saved) return false;
    press({Key::Tap,120,133});
    if (immersive!=saved) return false;
    press({Key::Back});
    if (view!=View::Settings) return false;
    press({Key::Tap,122,507}); // Mac connection
    if (view!=View::Network || items.size()!=1) return false;
    if (!reader.view()->sessions.empty()) {
        press({Key::Tap,350,537});
        if (view!=View::Evener) return false;
        press({Key::Back});
        std::cout<<"A4: opened the Hub from the Mac connection.\n";
    } else {
        press({Key::Tap,88,31});
        press({Key::Back});
    }
    press({Key::Tap,408,719}); // Receive files
    if (receiverRequested) return false;
    if (view!=View::Home) return false;
    if (!checkSessionWindows() && !reader.view()->sessions.empty()) {
        press({Key::Tap,276,15});
        auto jump=std::find_if(settingTargets.begin(),settingTargets.end(),[](auto& t) {
            return t.link.op==evener::Operation::Open;
        });
        if (jump==settingTargets.end()) return false;
        auto ref=jump->link.ref;
        press({Key::Tap,jump->x+jump->w/2,jump->y+jump->h/2});
        if (!wait([&]{return !hubRead.valid();}) || !reader.view()->conversation ||
            reader.view()->conversation->session.ref!=ref || reader.view()->conversation->previewOnly) return false;
        press({Key::Back});
        press({Key::Back});
        if (view!=View::Home) return false;
        std::cout<<"A4: command panel opened the exact highlighted session.\n";
        press({Key::Tap,100,719});
        press({Key::Tap,376,621});
        if (view!=View::Hubs || hubPanel.lines.empty()) return false;
        auto available=hubPanel.lines.size();
        int pin=available>=3 ? 2 : 0;
        auto wanted=hubPanel.lines[pin];
        if (available>1) {
            press({Key::Down});
            if (hubPanel.tuned!=hubPanel.lines[1]) return false;
            press({Key::Up});
            if (hubPanel.tuned!=hubPanel.lines[0]) return false;
        }
        if (pin) {
            Contact pull;
            pull.update(1,{Key::Tap,243,595});
            pull.update(1,{Key::Tap,243,439});
            press(pull.update(0,{}));
        }
        if (hubPanel.tuned!=wanted || reader.view()->conversation) return false;
        auto named=std::find_if(settingTargets.begin(),settingTargets.end(),[&](const auto& row) {
            return row.link.op==evener::Operation::Open && row.link.ref==wanted;
        });
        if (named==settingTargets.end() || named->y>519 || named->y+named->h<=519) return false;
        press({Key::Tap,named->x+named->w/2,named->y+named->h/2});
        if (!wait([&]{return !hubRead.valid();}) || !reader.view()->conversation ||
            reader.view()->conversation->session.ref!=wanted || reader.view()->conversation->previewOnly) return false;
        press({Key::Back});
        press({Key::Back});
        if (view!=View::Home) return false;
        std::cout<<"A4: centered and opened the matching live conversation from "<<available<<" lines.\n";
    }
    press({Key::Tap,400,498});
    if (!wait([&]{return !hubRead.valid();}) ||
        reader.view()->sessions.empty()) {
        std::cerr<<"Could not load a live Hub session list.\n";
        return false;
    }
    using evener::Operation;
    auto targets=[&](Operation op) {
        EvenerTargets items;
        for (const auto& [hit,request]:sessionHits)
            if (request.op==op) items.emplace_back(request.ref,hit.h);
        return items;
    };
    WindowPaint resident;
    auto navigate=[&](Operation op,const std::string& ref="") {
        resident={};
        auto started=SDL_GetTicks64();
        if (op==Operation::Older) {
            transcript.seek(0,screen.width);
            press({Key::Up});
        }
        else if (op==Operation::Back) press({Key::Back});
        else if (op==Operation::Next) press({Key::Down});
        else if (op==Operation::Previous) press({Key::Up});
        else {
            auto found=std::find_if(sessionHits.begin(),sessionHits.end(),
                                    [&](auto& row){return row.second.op==op && (ref.empty() || row.second.ref==ref);});
            if (found==sessionHits.end()) return false;
            auto hit=found->first;
            press({Key::Tap,hit.x+hit.w/2,hit.y+hit.h/2});
        }
        if (holding) {
            resident={holding->conversation,SDL_GetTicks64()-started};
            if (transcript.count>1) {
                auto original=transcript.page;
                press({original ? Key::Up : Key::Down});
                if (transcript.page==original) return false;
                press({original ? Key::Down : Key::Up});
                if (transcript.page!=original) return false;
                resident.turned=true;
            }
        }
        return wait([&]{return !hubRead.valid();}) && reader.view()->problem.empty();
    };
    auto slide=[&](int x,int y,int u,int v) {
        Contact drag;
        drag.update(1,{Key::Tap,x,y});
        drag.update(1,{Key::Tap,u,v});
        press(drag.update(0,{}));
        return wait([&]{return !hubRead.valid();}) && reader.view()->problem.empty();
    };
    auto scan=[&] {
        auto chat=reader.view()->conversation;
        if (!slide(276,710,0,710) || transcript.page || reader.view()->conversation!=chat ||
            !slide(75,710,551,710) || transcript.page+1!=transcript.count || reader.view()->conversation!=chat)
            return false;
        std::cout<<"A4: scanned both ends of a "<<transcript.count<<"-page window.\n";
        return true;
    };
    if (!checkEvenerList(reader,targets,navigate,slide,scan,resident)) return false;
    if (checkSessionWindows()) return true;
    auto rows=sessionHits;
    for (const auto& [hit,request]:rows) {
        if (request.op!=evener::Operation::Open) continue;
        press({Key::Tap,hit.x+hit.w/2,hit.y+hit.h/2});
        if (!wait([&]{return !hubRead.valid();})) return false;
        auto chat=reader.view()->conversation;
        if (!reading() || !chat || chat->session.ref!=request.ref || !reader.view()->problem.empty()) {
            std::cerr<<"Could not open the selected session.\n";
            return false;
        }
        if (!chat->messages.empty()) break;
        std::cout<<"A4: empty conversation opened. Checking the next row.\n";
        press({Key::Back});
        if (!wait([&]{return !hubRead.valid();}) || reader.view()->conversation) return false;
    }
    auto chat=reader.view()->conversation;
    if (!chat) {
        std::cerr<<"No conversation with messages on this page.\n";
        return false;
    }
    if (transcript.next()) return false;
    auto original=chat->messages.back().text;
    press({Key::Tap,420,34});
    if (entry!=Entry::Remix || !checkRemix(writing,[&](int x,int y) {
        press({Key::Tap,x,y});
        return entry==Entry::Remix;
    },[&](int x,int y,int u,int v) {
        Contact drag;
        drag.update(1,{Key::Tap,x,y});
        drag.update(1,{Key::Tap,u,v});
        press(drag.update(0,{}));
        return entry==Entry::Remix;
    })) {
        std::cerr<<"A4 Remix failed.\n";
        return false;
    }
    press({Key::Back});
    if (entry!=Entry::None || !writing.text.empty() || reader.view()->conversation!=chat ||
        original!=chat->messages.back().text || !draft.text.empty()) return false;
    press({Key::Tap,512,32});
    if (!menu) return false;
    press({Key::Tap,470,32});
    if (menu || !reading()) return false;
    if (!scan()) return false;
    if (transcript.page) {
        press({Key::Up});
        if (!transcript.next()) return false;
        press({Key::Tap,271,725}); // Latest
        if (!wait([&]{return !hubRead.valid();}) || transcript.next() || !reader.view()->problem.empty()) return false;
    }
    press({Key::Back});
    press({Key::Tap,342,35}); // Projects
    if (!wait([&]{return !hubRead.valid();})) return false;
    if (reader.view()->section!=Operation::Projects || !checkEvenerList(reader,targets,navigate,slide,scan,resident)) return false;
    std::cout<<"Evener: "<<chat->messages.size()<<" messages. Latest and return paths passed.\n";
    press({Key::Back});
    press({Key::Tap,405,636});
    if (!wait([&]{return !hubRead.valid();}) || view!=View::Evener ||
        reader.view()->section!=Operation::Live) return false;
    press({Key::Back});
    press({Key::Tap,100,719});
    press({Key::Tap,480,33});
    press({Key::Tap,414,722});
    press({Key::Back});
    if (view!=View::Home || screen.theme!=evener::Theme::DiamondAge) return false;
    press({Key::SwipeDown,276,23});
    if (!screen.covered) return false;
    press({Key::Tap,276,213});
    if (screen.covered || view!=View::Edition) return false;
    if (!wait([&]{return reading() || !edition->view()->error.empty();}) || !edition->view()->paper) {
        std::cerr<<"Could not open the live paper.\n";
        return false;
    }
    auto savedLead=edition->view();
    Contact pull;
    pull.update(1,{Key::Tap,276,22});
    pull.update(1,{Key::Tap,276,436});
    press(pull.update(0,{}));
    if (!thumb.open || !thumb.topic) return false;
    Contact stack;
    stack.update(1,{Key::Tap,462,683});
    stack.update(1,{Key::Tap,462,79});
    press(stack.update(0,{}));
    if (thumb.session.empty() || thumb.at!=0) return false;
    press({Key::Tap,276,683});
    if (!thumb.topic) return false;
    press({Key::Tap,490,95});
    if (!thumb.open || !thumb.topic) return false;
    press({Key::Back});
    if (edition->view()!=savedLead || screen.covered) return false;
    press({Key::Tap,276,14});
    press({Key::Tap,56,218});
    if (!thumb.open) return false;
    press({Key::Tap,216,312});
    if (!wait([&]{return !edition->navigating();}) || !edition->view()->topic) return false;
    press({Key::Back});
    if (edition->view()->contents!=evener::News::Topics) return false;
    press({Key::Back});
    if (edition->view()->contents!=evener::News::None) return false;
    std::cout<<"A4: leafed through briefs in place and entered the inspected section.\n";
    press({Key::Tap,276,14});
    if (!screen.covered) return false;
    press({Key::Tap,470,213});
    if (screen.covered || view!=View::Edition || edition->view()->contents!=evener::News::Topics) return false;
    press({Key::Back});
    if (!reading() || edition->view()->contents!=evener::News::None) return false;
    std::cout<<"A4: Diamond Age sections and return to the front page passed.\n";
    immersive=true;
    draw();
    auto drag=[&](int x,int y,int endX,int endY) {
        Contact finger;
        finger.update(1,{Key::Tap,x,y});
        finger.update(1,{Key::Tap,endX,endY});
        press(finger.update(0,{}));
    };
    drag(276,720,276,450);
    if (view!=View::Type || drawer!=books::Drawer::Quick) return false;
    drag(400,600,100,600);
    if (drawer!=books::Drawer::Page) return false;
    press({Key::Tap,306,30});
    if (drawer!=books::Drawer::Margins) return false;
    auto settings=newsType;
    drag(60,82,120,82);
    drag(276,130,276,190);
    drag(276,230,276,292);
    if (newsType.margin!=1 || newsType.verticalMargin!=1 || newsType.leading!=2) return false;
    drag(464,82,524,82);
    drag(276,335,276,395);
    drag(276,230,276,170);
    if (newsType!=settings) return false;
    press({Key::Tap,306,30});
    std::cout<<"A4: dragged the live paper's side, top, line spacing and bottom back to the original layout.\n";
    drag(100,480,400,480);
    if (drawer!=books::Drawer::Type) return false;
    drag(276,232,276,570);
    if (!reading() || !revealed.hidden() || newspaper.page) return false;
    std::cout<<"A4: quick drawer, both tabs and immersive return passed.\n";
    if (newspaper.layout.pages.size()>1) {
        press({Key::Tap,540,12});
        if (!revealed.hidden() || newspaper.page!=1) return false;
        press({Key::Tap,12,750});
        if (!revealed.hidden() || newspaper.page) return false;
        std::cout<<"A4: immersive lead turned and returned at the corners.\n";
    }
    press({Key::Tap,276,380});
    if (revealed.hidden()) return false;
    press({Key::Tap,276,380});
    if (!revealed.hidden()) return false;
    immersive=saved;
    draw();
    press({Key::Back});
    if (view!=View::Home) return false;
    press({Key::Tap,440,392});
    if (view!=View::Edition || edition->view()->contents!=evener::News::Topics) return false;
    press({Key::Back});
    std::cout<<"A4: Home shortcuts to Live and Sections passed.\n";
    press({Key::Tap,510,32});
    press({Key::Tap,120,180}); // Sections
    if (edition->view()->contents!=evener::News::Topics) {
        std::cerr<<"Could not reach Sections from the paper menu.\n";
        return false;
    }
    press({Key::Tap,120,102});
    if (!wait([&]{return edition->view()->topic || !edition->view()->error.empty();}) ||
        !edition->view()->topic || edition->view()->topic->sections.empty()) {
        std::cerr<<"Could not open the first section.\n";
        return false;
    }
    press({Key::Tap,396,32});
    if (!wait([&]{return !edition->navigating();}) || !reading() || !edition->view()->topic ||
        !edition->view()->error.empty()) {
        std::cerr<<"Could not open a full story.\n";
        return false;
    }
    auto stories=edition->view()->topic->sections.size();
    auto loaded=[&] { return !edition->navigating(); };
    press({Key::Back});
    if (!wait(loaded) || reading() || edition->view()->contents!=evener::News::Topic) return false;
    size_t second=0;
    if (newspaper.forward.action==evener::News::Next) {
        second=newspaper.forward.row;
        drag(432,392,120,392);
        if (!wait(loaded) || !second || second>=stories || edition->view()->offset!=second) return false;
        drag(120,392,432,392);
        if (!wait(loaded) || edition->view()->offset) return false;
    }
    press({Key::Tap,510,32});
    press({Key::Tap,120,330}); // Inbox
    if (!wait(loaded) || edition->view()->front || edition->view()->scope!="all" ||
        !edition->view()->error.empty()) return false;
    std::cout<<"A4: "<<stories<<" section stories, "<<(second ? second : stories)
             <<" on page one.\n";
    auto visible=[&] {
        InboxTargets rows;
        for (const auto& [hit,request]:newspaper.links)
            if (request.action==evener::News::Open) rows.emplace_back(request.row,hit.h);
        return rows;
    };
    auto drive=[&](evener::News action) {
        if (action==evener::News::Next) press({Key::Down});
        else if (action==evener::News::Previous) press({Key::Up});
        else if (action==evener::News::Back) press({Key::Back});
        else {
            auto link=std::find_if(newspaper.links.begin(),newspaper.links.end(),
                [&](const auto& row){ return row.second.action==action; });
            if (link==newspaper.links.end()) return false;
            auto hit=link->first;
            press({Key::Tap,hit.x+hit.w/2,hit.y+hit.h/2});
        }
        return wait(loaded) && edition->view()->error.empty();
    };
    if (!checkInbox(*edition,visible,drive)) {
        std::cerr<<"Inbox paging or article return failed.\n";
        return false;
    }
    press({Key::Tap,510,32});
    press({Key::Tap,120,410}); // Feeds
    if (!wait([&]{return !edition->navigating();}) || !edition->view()->directory ||
        !edition->view()->error.empty()) {
        std::cerr<<"Could not open the feed directory.\n";
        return false;
    }
    if (!edition->view()->feeds.empty()) {
        auto directory=edition->view();
        press({Key::Tap,95,110});
        if (!wait(loaded) || edition->view()->feed!=directory->feeds.front().id) return false;
        press({Key::Tap,380,100}); // All
        if (!wait(loaded) || !edition->view()->all || !edition->view()->error.empty()) return false;
        press({Key::Tap,110,100}); // Unread
        if (!wait(loaded) || edition->view()->all || !edition->view()->error.empty()) return false;
        press({Key::Back});
        if (!wait(loaded) || !edition->view()->directory || edition->view()->offset!=directory->offset) return false;
    }
    std::cout<<"Edition: "<<edition->view()->feeds.size()<<" feeds, paper, "<<stories
             <<" items in the first section window and full story rendered.\n";
    return true;
}

int simulateA4(bool live,bool check,const char* folder,const std::vector<uint8_t>& ink,const std::vector<uint8_t>& gray,
               const bool& awake,const int& restarts) {
    SimulatorCard card;
    bool bookCheck=!live && check && std::getenv("DISTRACTION_SIM_EPUB");
    if (!card.mount(live || bookCheck)) return 1;
    if (folder && !std::filesystem::is_directory(folder)) return 1;
    auto root=folder ? folder : card.root;
    int result=1;
    evener::Wire wire;
    if (live ? liveServices(wire) && save("hub",wire.liveHub.stored()) : folder || seed(root)) {
        if (live) loadSurvey(radioSurvey());
        Desk app({w,h},root,std::move(wire));
        if (bookCheck) {
            auto press=[&](Input input) {
                if (!app.input(input)) return false;
                app.draw();
                return true;
            };
            auto tap=[&](int x,int y) { return press({Key::Tap,x,y}); };
            app.draw();
            if (!tap(130,240) || !tap(480,92) || !tap(122,200) || !tap(122,200)) return 1;
            return checkContents([&]() -> const auto& { return app.volume(); },tap,
                                 [&](bool next) { return press({next ? Key::Down : Key::Up}); },ink,card.root) ? 0 : 1;
        }
        if (live && check) result=app.checkLive() ? 0 : 1;
        else result=run(app,check,ink,gray,awake,restarts);
    }
    return result;
}

namespace {
// Keep the sample entirely on the simulated card. The reader can mark
// stories read without a server, a real credential or a network route.
bool seed(const std::string& root) {
    evener::Archive archive;
    evener::Hub server{EDITION_HOST,8080,"offline-demo"};
    if (!archive.mount(root,server,16) || !archive.identify("harbor","morning")) return false;
    const char* titles[]={"The first ferry returns","A new path along the marsh","The lighthouse log goes online"};
    const char* articles[]={
        "The deck was still wet from the fog when the first bicycle rolled aboard. At the rail, a dozen commuters watched the old station clock climb toward seven.\n\nThe harbor has waited six months for this crossing. The replacement pier can rise with the tide, so wheelchairs and bicycles can board at either end of the day.",
        "The boardwalk begins at the end of the old freight line. Look down through the gaps and you can see small crabs at the roots of the reeds.\n\nAt high tide, walkers share the last hundred yards with the herons. The final stretch is open from dawn until dusk.",
        "A keeper recorded the color of the water every morning for thirty years. Now the island library has put the handwritten ledgers online.\n\nTwo volunteers spent a winter photographing each page beside a ruler and a color chart. The original volumes remain available by appointment."};
    archive.feeds.push_back({"1","The Harbor Light","Local",3});
    for (int i=0;i<3;++i) {
        evener::Post post;
        post.id=std::to_string(i+1);
        post.feed="1";
        post.version="local-"+post.id;
        post.title=titles[i];
        post.saved=i==2;
        std::string text=articles[i];
        post.bytes=text.size();
        if (!archive.append(post,0,text)) return false;
    }
    if (!archive.commit() || !archive.updatePaper(R"({
        "library_id":"harbor","generation":"morning","date":"Morning edition","sections":[
        {"kind":"lead","title":"Back across the bay","text":"The first ferry left at seven this morning. For the first time in six months, the shortest route to the island is over water.\n\nOn the mainland, a new boardwalk follows the old freight line into the marsh. And at the library, a keeper’s notebooks reveal a changing coast."},
        {"kind":"topic","topic_id":8,"title":"Along the coast","count":3,"unread_count":3,"text":"The crossing is back, the marsh trail is open, and three decades of lighthouse records are available to readers."},
        {"kind":"story","title":"The first ferry returns","topic":"Along the coast","text":"The island ferry now runs every half hour.","sources":[1],"credits":[{"outlet":"The Harbor Light","title":"The first ferry returns"}]}]})")) return false;
    if (!archive.topic(1,8,R"({"library_id":"harbor","generation":"morning","topic_id":8,"sections":[
        {"kind":"story","title":"New ways to reach the water","text":"Two projects opened this week. The island ferry has a new floating pier, and the old freight line has become a walking trail.","sources":[1,2],"credits":[{"outlet":"The Harbor Light","title":"The first ferry returns"},{"outlet":"The Harbor Light","title":"A new path along the marsh"}]},
        {"kind":"article","title":"The lighthouse log goes online","text":"A keeper’s notes on the color of the sea.","sources":[3],"credits":[{"outlet":"The Harbor Light","title":"The lighthouse log goes online"}]}]})")) return false;
    return save("edition",server.stored()) && save("budget","16");
}

Input key(SDL_Keycode code) {
    switch (code) {
    case SDLK_UP: case SDLK_PAGEUP: return {Key::Up};
    case SDLK_DOWN: case SDLK_PAGEDOWN: return {Key::Down};
    case SDLK_LEFT: return {Key::Left};
    case SDLK_RIGHT: return {Key::Right};
    case SDLK_SPACE: case SDLK_RETURN: return {Key::Confirm};
    case SDLK_ESCAPE: case SDLK_BACKSPACE: return {Key::Back};
    default: return {};
    }
}

Input eventInput(Contact& touch,const SDL_Event& e) {
    if (e.type==SDL_KEYDOWN) return key(e.key.keysym.sym);
    if (e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_RIGHT) return {Key::Back};
    if (e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT)
        return touch.update(1,{Key::Tap,e.button.x,e.button.y});
    if (e.type==SDL_MOUSEMOTION && (e.motion.state & SDL_BUTTON_LMASK))
        return touch.update(1,{Key::Tap,e.motion.x,e.motion.y});
    if (e.type==SDL_MOUSEBUTTONUP && e.button.button==SDL_BUTTON_LEFT)
        return touch.update(0,{});
    return {};
}

int run(Desk& app,bool check,const std::vector<uint8_t>& ink,const std::vector<uint8_t>& gray,
        const bool& awake,const int& restarts) {
    if (SDL_Init(SDL_INIT_VIDEO)) return 1;
    auto title=pocketlink::online() ? "Distraction  /  EEGO A4  ·  Live  ·  Read-only" :
                                      "Distraction  /  EEGO A4  ·  Offline sample";
    auto window=SDL_CreateWindow(title,SDL_WINDOWPOS_CENTERED,
                                 SDL_WINDOWPOS_CENTERED,w,h,check ? SDL_WINDOW_HIDDEN : SDL_WINDOW_SHOWN);
    if (!window) return 1;
    if (!check && pocketlink::online()) positionReader(window,true);
    auto surface=SDL_GetWindowSurface(window);
    if (!surface) return 1;
    auto paint=[&] {
        app.draw();
        std::vector<uint32_t> data(w*h);
        for (int i=0;i<w*h;++i) {
            uint8_t bit=128>>(i%8);
            data[i]=!gray.empty() && (gray[i/8]&bit) ? 0xff909090 : (ink[i/8]&bit) ? 0xff000000 : 0xffffffff;
        }
        SDL_ConvertPixels(w,h,SDL_PIXELFORMAT_ARGB8888,data.data(),w*4,surface->format->format,surface->pixels,surface->pitch);
        SDL_UpdateWindowSurface(window);
    };
    Contact contact;
    auto step=[&](const SDL_Event& event) {
        auto input=eventInput(contact,event);
        app.pollNetwork();
        bool changed=input.key!=Key::None && app.input(input);
        // A Hub notification must not move the target under a finger.
        if (contact.touching() && app.switcherVisible()) return;
        if (app.tick(SDL_GetTicks64()) || changed) paint();
    };
    paint();
    bool ok=true;
    if (check) ok=checkWindow(app,step,ink);
    else while (awake && !restarts) {
        auto e=readerInput(app.pendingRead(),app.volume().index.scanning ? 1 : 16);
        if (e.type==SDL_QUIT) break;
        if (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_EXPOSED)
            SDL_UpdateWindowSurface(window);
        step(e);
        if (!e.type && !contact.touching()) app.warmCover(readerInputPending);
    }
    SDL_DestroyWindow(window);
    SDL_Quit();
    return ok ? 0 : 1;
}
}
