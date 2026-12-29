#include "screen.h"
#include "plus_touch.h"
#include "input.h"
#include "live_services.h"
#include "contents_check.h"
#include "live_input.h"
#include "live_panel.h"
#include "generated/body/font.h"
#include <SDL.h>
#include <atomic>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <sodium.h>
#include <thread>

using namespace evener;
std::string pocket::WifiSsidLabel(const std::string& raw) { return raw; }

namespace {
Hub profile;
bool save(const Hub& hub) {
    profile = Hub::restore(hub.stored());
    return profile.valid();
}

void capture(const std::filesystem::path& directory, std::string name, const std::vector<uint8_t>& pixels) {
    std::ofstream file(directory / ("sim-" + name + ".pbm"), std::ios::binary);
    file << "P4\n684 1216\n";
    file.write(reinterpret_cast<const char*>(pixels.data()), pixels.size());
}

// Automated runs feed the same mouse event queue as desktop clicks.
bool click(const Screen& screen, Action action, Operation op = Operation::None, int skip = 0,
           books::Op book = books::Op::None) {
    for (const auto& button : screen.controls()) {
        if (button.action != action || button.op != op || button.book.op != book || skip-- > 0) continue;
        SDL_Event event{};
        event.type = SDL_MOUSEBUTTONDOWN;
        event.button.button = SDL_BUTTON_LEFT;
        event.button.x = button.x + button.width/2;
        event.button.y = button.y + button.height/2;
        if (SDL_PushEvent(&event)!=1) return false;
        event.type=SDL_MOUSEBUTTONUP;
        return SDL_PushEvent(&event)==1;
    }
    return false;
}

void key(SDL_Keycode code, bool release = false) {
    SDL_Event event{};
    event.type = release ? SDL_KEYUP : SDL_KEYDOWN;
    event.key.keysym.sym = code;
    SDL_PushEvent(&event);
}

void present(SDL_Renderer* renderer, SDL_Texture* texture, const Screen& screen,
             const std::vector<uint8_t>& pixels, std::vector<uint32_t>& surface) {
    const auto& edges = screen.grayEdges();
    const auto gray = screen.display.night ? 0xff7d7d7d : 0xff8d8d8c;
    for (int y = 0; y < Screen::height; ++y)
        for (int x = 0; x < Screen::width; ++x) {
            int byte = y*Screen::stride+x/8, bit = 128>>(x%8);
            surface[y*Screen::width+x] = !edges.empty() && (edges[byte]&bit) ? gray :
                                         pixels[byte]&bit ? 0xff101010 : 0xfffafaf8;
        }
    SDL_UpdateTexture(texture, nullptr, surface.data(), Screen::width*4);
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, texture, nullptr, nullptr);
    SDL_RenderPresent(renderer);
}

// Books writes only the card caches. Reading positions live in this process.
// Resolve each contact once. A drag that reverses or falls short of the
// threshold must never click through to the link or setting under it.
struct Pointer {
    bool pressed=false, dragged=false;
    int x=0, y=0;

    Action read(Screen& screen,const SDL_Event& event,Profile& profile) {
        if (event.type==SDL_MOUSEBUTTONDOWN && event.button.button==SDL_BUTTON_LEFT) {
            x=event.button.x;
            y=event.button.y;
            pressed=true;
            dragged=false;
        }
        if (pressed && event.type==SDL_MOUSEMOTION)
            dragged |= std::abs(event.motion.x-x)>24 || std::abs(event.motion.y-y)>24;
        if (event.type==SDL_KEYDOWN || event.type==SDL_MOUSEWHEEL ||
            (event.type==SDL_WINDOWEVENT && event.window.event==SDL_WINDOWEVENT_FOCUS_LOST)) pressed=false;
        if (event.type==SDL_KEYDOWN && !event.key.repeat) {
            switch (event.key.keysym.sym) {
                case SDLK_HOME: return screen.touch(int(FrontKey::Home),frontRow,profile);
                case SDLK_PAGEUP: return screen.touch(int(FrontKey::Previous),frontRow,profile);
                case SDLK_PAGEDOWN: return screen.touch(int(FrontKey::Next),frontRow,profile);
            }
        }
        if (!pressed || event.type!=SDL_MOUSEBUTTONUP || event.button.button!=SDL_BUTTON_LEFT) return Action::None;
        pressed=false;
        int dx=event.button.x-x, dy=event.button.y-y;
        if (!dragged && std::abs(dx)<=24 && std::abs(dy)<=24) return screen.touch(x,y,profile);
        return screen.drag(x,y,dx,dy,profile);
    }
};

static bool scanBooks(books::Library& library,Snapshot& state) {
    auto next=library.act({books::Op::ScanMore});
    if (!next.index.progress(state.books->total,next.total)) return false;
    state.books=std::make_shared<books::View>(std::move(next));
    return true;
}

int simulateBooks(SDL_Renderer* renderer, SDL_Texture* texture, const std::string& folder, bool test) {
    if (!folder.empty() && !std::filesystem::is_directory(folder)) return 1;
    Screen screen;
    plus_font::Font font;
    if (!font.Open(plus_font_data,plus_font_data_size)) return 1;
    std::vector<uint8_t> pixels(Screen::bytes);
    std::vector<uint32_t> surface(Screen::width*Screen::height);
    books::Library library;
    Snapshot state;
    SimulatorCard card;
    bool bookCheck=test && folder.empty() && std::getenv("DISTRACTION_SIM_EPUB");
    if (bookCheck && !card.mount(true)) return 1;
    state.books = std::make_shared<books::View>(library.catalog(bookCheck ? card.root : folder,{}));
    screen.draw(font,pixels.data(),state);
    Pointer pointer;
    if (bookCheck) {
        // Exercise the same header targets as a reader with the app switcher.
        state.reading=std::make_shared<Reading>();
        state.issue=std::make_shared<Issue>();
        Profile request;
        auto apply=[&](Action action) {
            if (action==Action::Book) state.books=std::make_shared<books::View>(library.act(screen.book()));
            else if (action!=Action::Books) return false;
            screen.draw(font,pixels.data(),state);
            present(renderer,texture,screen,pixels,surface);
            return true;
        };
        auto tap=[&](int x,int y) { return apply(screen.touch(x,y,request)); };
        auto booksTile=[&] {
            for (const auto& b:screen.controls())
                if (b.action==Action::Books) return tap(b.x+5,b.y+5);
            return false;
        };
        auto dot=[&](SDL_Keycode code) {
            SDL_Event event{};
            event.type=SDL_KEYDOWN;
            event.key.keysym.sym=code;
            return pointer.read(screen,event,request);
        };
        if (!booksTile() || !tap(613,164) || !tap(155,308) || !tap(155,308)) return 1;
        auto passage=pixels;
        if (dot(SDLK_HOME)!=Action::Home || !screen.homeVisible()) {
            std::cerr<<"Front Home did not reach the launcher\n";
            return 1;
        }
        screen.draw(font,pixels.data(),state);
        if (!booksTile() || pixels!=passage) {
            std::cerr<<"Books did not resume the same passage after Home\n";
            return 1;
        }
        return checkContents([&]() -> const auto& { return *state.books; },tap,
                             [&](bool next) { return apply(dot(next ? SDLK_PAGEDOWN : SDLK_PAGEUP)); },pixels,card.root) ? 0 : 1;
    }
    if (!click(screen,Action::Books)) return 1;
    int step = 0;
    auto start = SDL_GetTicks64();
    while (!test || SDL_GetTicks64()-start < 5000) {
        SDL_Event event;
        if (!SDL_WaitEventTimeout(&event,state.books->index.scanning ? 1 : 40)) {
            if (!pointer.pressed && screen.booksVisible() && !state.books->index.scanning)
                library.warmCover(readerInputPending);
            if (state.books->index.scanning && scanBooks(library,state)) {
                screen.draw(font,pixels.data(),state);
                present(renderer,texture,screen,pixels,surface);
            }
            continue;
        }
        if (event.type == SDL_QUIT) return test ? 1 : 0;
        Profile request;
        Action action=pointer.read(screen,event,request);
        if (event.type == SDL_KEYDOWN) {
            auto code = event.key.keysym.sym;
            if (code == SDLK_ESCAPE) return test ? 1 : 0;
            if (code == SDLK_UP) action = screen.scroll(1);
            if (code == SDLK_DOWN) action = screen.scroll(-1);
        }
        if (action == Action::Home) return test ? 1 : 0;
        if (action == Action::Book) state.books = std::make_shared<books::View>(library.act(screen.book()));
        if (action == Action::None && event.type != SDL_WINDOWEVENT) continue;
        if (!screen.booksVisible()) continue;
        screen.draw(font,pixels.data(),state);
        present(renderer,texture,screen,pixels,surface);
        library.prepare();
        if (!test || action == Action::None) continue;
        if (step == 0) {
            auto op = folder.empty() ? books::Op::Select : books::Op::Sample;
            if (!click(screen,Action::Book,Operation::None,0,op)) return 1;
        } else if (step == 1 && state.books->sheet && !state.books->sheet->pictures.empty()) {
            if (!click(screen,Action::Book,Operation::None,0,books::Op::Illustration)) return 1;
        } else if (step == 2 && state.books->mode == books::Mode::Illustration) {
            if (!click(screen,Action::Book,Operation::None,0,books::Op::Read)) return 1;
        } else if (step == 3 && state.books->mode == books::Mode::Reading && library.cached()) key(SDLK_DOWN);
        else if (step == 4 && state.books->page == 1 && library.cached()) {
            if (!click(screen,Action::Book,Operation::None,0,books::Op::Type)) return 1;
        } else if (step == 5 && screen.grayEdges().empty()) {
            if (!click(screen,Action::Book,Operation::None,0,books::Op::Smooth)) return 1;
        } else if (step == 6 && !screen.grayEdges().empty()) {
            if (!click(screen,Action::Book,Operation::None,0,books::Op::Read)) return 1;
        } else if (step == 7 && state.books->page == 1 && state.books->format.smooth && library.cached()) {
            // The text page needs an actual third tone in the SDL output.
            auto [dark,light]=std::minmax_element(surface.begin(),surface.end());
            if (std::none_of(surface.begin(),surface.end(),[&](auto pixel){
                return pixel!=*dark && pixel!=*light;
            })) return 1;
            key(SDLK_PAGEUP);
        } else if (step == 8 && state.books->page == 0 && library.cached()) {
            std::cout << "Books sample, full-screen illustration, Direct gray and cached turns passed" << std::endl;
            return 0;
        } else return 1;
        ++step;
    }
    return 1;
}

// Render ordinary Plus screens with the same two read-only transports as
// the A4 window. No invitation, audio recorder or draft dispatcher is started.
constexpr auto browseTitle = "Distraction  /  Metalio Plus  ·  Live  ·  Read-only";

Action backAction(Screen& screen, const Snapshot& state, Profile& unused) {
    if (screen.switcherVisible()) return screen.touch(60,40,unused);
    if (screen.writing()) return screen.touch(56,36,unused);
    if (screen.homeVisible()) return Action::None;
    if (screen.controlsHidden()) return screen.touch(Screen::width/2,Screen::height/2,unused);
    auto parent = [&](const Button& b) {
        if (screen.editionVisible()) {
            if (screen.editionMenuVisible()) return b.action==Action::EditionMenu;
            if (b.action==Action::Typography) return b.book.op==books::Op::Read;
            if (b.action==Action::Home) return true;
            // Only the parent control goes back. Tabs may carry the same
            // news request without being the parent of the current page.
            return b.action==Action::News && b.x==0 && b.y==0;
        }
        if (screen.booksVisible()) {
            using namespace books;
            switch (state.books->mode) {
            case Mode::Shelf: return b.book.op==Op::Parent || b.action==Action::Home;
            case Mode::Reading: return b.book.op==Op::Shelf || b.book.op==Op::Return;
            case Mode::Receive: return b.book.op==Op::Shelf || b.action==Action::Home;
            case Mode::Fonts: return b.book.op==Op::Type;
            default: return b.book.op==Op::Read;
            }
        }
        if (b.action==Action::Settings && b.x==0 && b.y==0) return true;
        if (b.action==Action::Sessions || b.action==Action::Back) return true;
        if (screen.sessionMenuVisible()) return b.action==Action::SessionMenu;
        if (screen.conversationVisible()) return b.op==Operation::Back;
        return state.reading->project.key.empty() ? b.action==Action::Home : b.op==Operation::Projects;
    };
    for (const auto& b : screen.controls()) {
        if (parent(b)) return screen.touch(b.x+b.width/2,b.y+b.height/2,unused);
    }
    return Action::None;
}

int browse(SDL_Window* window, SDL_Renderer* renderer, SDL_Texture* texture, bool check) {
    Wire wire;
    if (!liveServices(wire)) return 1;
    Reader reader(wire,nullptr,nullptr);
    reader.start(wire.liveHub);
    LivePanel live;
    Edition paper(wire,wire.liveEdition,{},nullptr);
    SimulatorCard card;
    if (!card.mount(true)) return 1;
    books::Library library;
    Snapshot state;
    state.readOnly = true;
    state.wifi = radioSurvey();
    state.tailnet.stage = Stage::Online;
    state.books = std::make_shared<books::View>(library.catalog(card.root,{}));
    plus_font::Font font;
    if (!font.Open(plus_font_data,plus_font_data_size)) return 1;
    Screen screen;
    std::vector<uint8_t> pixels(Screen::bytes);
    std::vector<uint32_t> surface(Screen::width*Screen::height);
    bool passage=false;
    auto updatePanel=[&] {
        return live.update(wire,reader,screen.followsLive());
    };
    auto paint = [&](bool resident=false) {
        if (!resident) state.reading = reader.view();
        state.issue = paper.view();
        screen.draw(font,pixels.data(),state);
        passage=screen.editionVisible() && !screen.editionMenuVisible() &&
                state.issue->front && !state.issue->storage && state.issue->paper;
        present(renderer,texture,screen,pixels,surface);
    };
    paint();
    std::future<void> pending;
    Action loading = Action::None;
    uint64_t showWaitAt=0;
    bool waiting=false,holding=false;
    auto finish = [&] {
        if (pending.valid()) pending.get();
        loading = Action::None;
        waiting=holding=false;
        SDL_SetWindowTitle(window,browseTitle);
        paint();
    };
    auto step = [&](Action action) {
        if (!screen.switcherVisible()) live.update(wire,reader,false);
        if (action == Action::Immersive) {
            state.immersive=!state.immersive;
            library.immersive(state.immersive);
        } else if (action == Action::Books && state.books->sheet) {
            state.books=std::make_shared<books::View>(library.act({books::Op::Read}));
        } else if (action == Action::Book) {
            auto op = screen.book();
            if (op.op == books::Op::Receive) {
                auto files = std::make_shared<books::View>();
                files->mode = books::Mode::Receive;
                state.books = files;
            } else state.books = std::make_shared<books::View>(library.act(op));
        } else if (action == Action::Home) {
            if (state.books->mode==books::Mode::Receive)
                state.books=std::make_shared<books::View>(library.act({books::Op::Shelf}));
            paper.interrupt();
        } else if (action == Action::Evener || action == Action::Reader) {
            if (action == Action::Reader) {
                reader.submit(screen.command());
                auto resident=reader.view();
                if (resident->busy && loadingTranscript(screen.command().op,*resident)) {
                    holding=waiting=true;
                    paint();
                }
            } else if (!state.reading->conversation && state.reading->section==Operation::Live &&
                     state.reading->sessions.empty()) reader.submit({Operation::Refresh});
            pending = std::async(std::launch::async,[&]{ reader.work(true,SDL_GetTicks64()); });
        } else if (action == Action::Edition || action == Action::News) {
            if (action == Action::News) paper.submit(screen.news());
            pending = std::async(std::launch::async,[&]{ paper.work(true,SDL_GetTicks64()); });
        }
        if (pending.valid()) {
            loading=action;
            showWaitAt=SDL_GetTicks64()+200;
        } else paint();
    };
    Profile unused;
    if (check) {
        WindowPaint resident;
        auto inspect=[&](uint64_t started) {
            resident={};
            if (!holding) return true;
            resident={state.reading->conversation,SDL_GetTicks64()-started};
            if (screen.earlierPage() || screen.laterPage()) {
                auto step=screen.earlierPage() ? 1 : -1;
                if (screen.scroll(step)!=Action::Reveal) return false;
                paint(true);
                if (screen.scroll(-step)!=Action::Reveal) return false;
                paint(true);
                resident.turned=true;
            }
            return true;
        };
        auto choose = [&](Action action, Operation op = Operation::None, News news = News::None,
                          const std::string& ref = "") {
            for (auto button : screen.controls()) {
                if (button.action!=action || button.op!=op || button.news.action!=news) continue;
                if (!ref.empty() && button.value!=ref) continue;
                auto started=SDL_GetTicks64();
                auto selected = screen.touch(button.x+button.width/2,button.y+button.height/2,unused);
                if (selected!=action) return false;
                step(selected);
                if (!inspect(started)) return false;
                finish();
                return true;
            }
            return false;
        };
        auto back = [&](Action expected) {
            auto action=backAction(screen,state,unused);
            if (action!=expected) return false;
            step(action);
            finish();
            return true;
        };
        auto failed = [&](const char* step) {
            std::cerr<<"Plus walkthrough failed at "<<step
                     <<". Hub error: "<<!state.reading->problem.empty()
                     <<", Edition error: "<<!state.issue->error.empty()<<"\n";
            return 1;
        };
        if (std::getenv("DISTRACTION_SIM_EPUB")) {
            auto tapBook=[&](int x,int y) {
                if (screen.touch(x,y,unused)!=Action::Book) return false;
                step(Action::Book);
                return true;
            };
            if (!choose(Action::Books) || !tapBook(613,164) || !state.books->icons ||
                !tapBook(155,308) || !checkCover(*state.books) ||
                !tapBook(155,308) || !state.books->sheet || state.books->mode!=books::Mode::Reading)
                return failed("Finder");
            auto sheet=state.books->sheet;
            if (screen.touch(342,17,unused)!=Action::Reveal) return failed("switcher tab");
            paint();
            if (!screen.switcherVisible() || screen.touch(60,708,unused)!=Action::Sky ||
                screen.settings.brightness!=50) return failed("light adjustment");
            paint();
            auto until=SDL_GetTicks64()+15000;
            while (reader.view()->sessions.empty() && SDL_GetTicks64()<until) {
                if (updatePanel()) paint();
                SDL_Delay(10);
            }
            if (reader.view()->sessions.empty()) return failed("background activity");
            if (screen.touch(52,296,unused)!=Action::Reveal) return failed("inspect agent");
            paint();
            if (!screen.switcherVisible() || state.books->sheet!=sheet ||
                screen.drag(600,108,0,490,unused)!=Action::Reveal) return failed("scan live sessions");
            paint();
            if (!tapBook(80,906) || !state.books->sample || state.books->sample->ink.empty() || state.books->sample->page!=state.books->page ||
                screen.drag(600,141,0,900,unused)!=Action::Book) return failed("book edge");
            step(Action::Book);
            if (!state.books->sample || state.books->sample->ink.empty() || state.books->sample->page+1!=state.books->pages ||
                state.books->sheet!=sheet || screen.touch(580,906,unused)!=Action::Reveal)
                return failed("book preview");
            paint();
            if (!screen.followsLive()) return failed("switch back to live");
            std::cout<<"Plus: inspected the chapter end without turning the book.\n";
            std::cout<<"Plus: Hub activity arrived and scrubbed over the open book.\n";
            if (!back(Action::Reveal) || screen.switcherVisible() || state.books->sheet!=sheet)
                return failed("return to the page");
            updatePanel();
            std::cout<<"Plus: light adjustment returned to the same sheet.\n";
            for (int i=0; i<12 && state.books->pages==1 && state.books->next; ++i) {
                if (screen.scroll(-1)!=Action::Book) return failed("book next");
                step(Action::Book);
            }
            if (state.books->pages>1) {
                sheet=state.books->sheet;
                if (!tapBook(642,36) || !tapBook(670,1148) || !screen.switcherVisible() ||
                    !state.books->sample) return failed("chapter ruler");
                if (state.books->sample->minis.empty() && !tapBook(65,836)) return failed("minis button");
                int i=(state.books->pages-1)%books::PageSample::group;
                int columns=std::min(3,i+1);
                if (state.books->sample->minis.size()!=size_t(i+1) ||
                    !tapBook((2*(i%3)+1)*ThumbIndex::edge/(2*columns),
                             ThumbIndex::gridTop+(i<3 ? ThumbIndex::gridStep : 3*ThumbIndex::gridStep/2)) ||
                    !state.books->sample || state.books->sample->ink.empty() ||
                    state.books->sample->page+1!=state.books->pages || state.books->sheet!=sheet ||
                    !back(Action::Reveal) || screen.switcherVisible() || state.books->sheet!=sheet)
                    return failed("chapter ruler");
                std::cout<<"Plus: enlarged the last mini from Jump in chapter and cancelled.\n";
            }
            std::cout<<"Plus: Finder List, Covers, folder and supplied EPUB opened.\n";
            screen.openHome();
            paint();
        }
        if (!choose(Action::Settings)) return failed("Settings");
        if (!choose(Action::Survey) || screen.drag(95,205,567,0,unused)!=Action::Reveal)
            return failed("tune radio");
        paint();
        for (auto& b:screen.controls()) {
            if (b.action==Action::Scan || b.action==Action::Select || b.action==Action::Join)
                return failed("read-only survey");
        }
        if (!choose(Action::Practice) || !choose(Action::Key,Operation::None,News::None,"q") ||
            screen.drag(99,600,0,-75,unused)!=Action::Reveal) return failed("scratch type");
        paint();
        if (screen.touch(41,220,unused)!=Action::Reveal) return failed("lift a letter");
        paint();
        if (!choose(Action::Key,Operation::None,News::None,"e") || !screen.showsPassword())
            return failed("correct a letter");
        for (auto& b:screen.controls()) if (b.action==Action::Join) return failed("scratch permissions");
        if (!back(Action::Back) || screen.showsPassword() || !back(Action::Back)) return failed("leave survey");
        std::cout<<"Plus: flicked, corrected and discarded scratch type.\n";
        if (!choose(Action::HubPreview) || screen.drag(84,420,175,0,unused)!=Action::Reveal)
            return failed("preview second socket");
        paint();
        for (auto& b:screen.controls())
            if (b.action==Action::SwitchHub || b.action==Action::RemoveHub || b.action==Action::Listen ||
                b.action==Action::Evener || b.op==Operation::Pair) return failed("read-only Hub preview");
        if (state.reading->address!=wire.liveHub.authority() || !back(Action::Settings))
            return failed("leave Hub preview");
        std::cout<<"Plus: previewed a second socket with the live Hub unchanged.\n";
        std::cout<<"Plus: tuned "<<state.wifi.access_points.size()<<" Wi-Fi signals, read-only.\n";
        for (int id:{2,1}) {
            auto prior=screen.appearance.id;
            if (!choose(Action::Themes)) return failed("open theme proof");
            auto proof=pixels;
            if (screen.drag(321,536,0,280,unused)!=Action::Reveal) return failed("split theme");
            paint();
            if (proof==pixels || screen.appearance.id!=prior ||
                !choose(Action::ChooseTheme,Operation::None,News::None,std::to_string(id)) ||
                screen.appearance.id!=id) return failed("Theme selection");
        }
        if (screen.drag(190,295,308,-103,unused)!=Action::Sky ||
            screen.settings.brightness<70 || screen.settings.warmth<70 ||
            !choose(Action::Scales) || !choose(Action::Scales)) return failed("place the sun");
        auto day=screen.settings;
        if (!choose(Action::NightMode) || !screen.display.night || !choose(Action::NightMode) ||
            screen.display.night || screen.settings!=day) return failed("day and night light recall");
        std::cout<<"Plus: set brightness and warmth together and exposed the fine controls.\n";
        if (!choose(Action::ReadingControls)) return failed("reading model");
        auto model=pixels;
        if (screen.touch(444,340,unused)!=Action::Reveal) return failed("turn sample");
        paint();
        if (pixels==model || screen.scroll(1)!=Action::Reveal) return failed("return sample");
        paint();
        if (pixels!=model || screen.drag(60,680,265,0,unused)!=Action::RefreshEvery ||
            screen.display.interval!=10 || !choose(Action::RefreshEvery,Operation::None,News::None,"0") ||
            screen.drag(90,920,490,0,unused)!=Action::Timeout || screen.settings.sleepMinutes)
            return failed("paper strip and moon");
        std::cout<<"Plus: tried the sample page, refresh strip and sleep sky.\n";
        if (!choose(Action::Immersive) || !state.immersive || !choose(Action::Immersive) || state.immersive ||
            !back(Action::Settings) || !choose(Action::MacConnection) || !back(Action::Settings) ||
            !back(Action::Sessions) || !screen.homeVisible()) return failed("Reading controls, Mac connection and Home");
        if (!checkSessionWindows() && !state.reading->sessions.empty()) {
            if (!choose(Action::Settings) || !choose(Action::MacConnection) || !choose(Action::Evener) ||
                !back(Action::Home)) return failed("open the Hub from Mac connection");
            std::cout<<"Plus: opened the Hub from the Mac connection.\n";
            if (screen.touch(342,16,unused)!=Action::Reveal) return failed("open console");
            paint();
            std::string ref;
            for (auto& hit:screen.controls()) if (hit.op==Operation::Open) ref=hit.value;
            if (ref.empty() || !choose(Action::Reader,Operation::Open,News::None,ref) ||
                !state.reading->conversation || state.reading->conversation->session.ref!=ref ||
                state.reading->conversation->previewOnly || !back(Action::Reader) ||
                !back(Action::Home)) return failed("command panel conversation");
            std::cout<<"Plus: command panel opened the exact highlighted session.\n";
            if (!choose(Action::Settings) || !choose(Action::HubPreview)) return failed("open patch panel");
            std::vector<std::string> lines;
            for (auto& session:state.reading->sessions)
                if (!session.offline && !session.ref.empty()) lines.push_back(session.ref);
            int pin=lines.size()>=3 ? 2 : 0;
            if (lines.empty()) return failed("empty live reel");
            if (pin && screen.drag(235,930,0,-184,unused)!=Action::Reveal) return failed("jog live reel");
            paint();
            auto reel=screen.controls();
            if (std::none_of(reel.begin(),reel.end(),[&](const Button& b) {
                    return b.op==Operation::Open && b.value==lines[pin] && b.y<=826 && 826<b.y+b.height;
                })) return failed("center live session");
            if (state.reading->conversation || !choose(Action::Reader,Operation::Open,News::None,lines[pin]) ||
                !state.reading->conversation || state.reading->conversation->session.ref!=lines[pin] ||
                state.reading->conversation->previewOnly || !back(Action::Reader) || !back(Action::Home))
                return failed("open centered conversation");
            std::cout<<"Plus: centered and opened the matching live conversation from "<<lines.size()<<" lines.\n";
        }
        if (!choose(Action::Evener) || state.reading->sessions.empty()) return failed("Live sessions");
        for (const auto& b : screen.controls()) if (b.op==Operation::NewSession) return failed("read-only session controls");
        auto targets=[&](Operation op) {
            EvenerTargets rows;
            for (const auto& b:screen.controls())
                if (b.op==op) rows.emplace_back(b.value,b.height);
            return rows;
        };
        auto navigate=[&](Operation op,const std::string& ref="") {
            if (op==Operation::Older) {
                if (screen.drag(338,1150,-338,0,unused)!=Action::Reveal) return false;
                paint();
                auto started=SDL_GetTicks64();
                if (screen.scroll(1)!=Action::Reader || screen.command().op!=op) return false;
                step(Action::Reader);
                if (!inspect(started)) return false;
                finish();
                return state.reading->problem.empty();
            }
            bool moved=op==Operation::Back ? back(Action::Reader) : choose(Action::Reader,op,News::None,ref);
            return moved && state.reading->problem.empty();
        };
        auto slide=[&](int x,int y,int u,int v) {
            if (screen.drag(x,y,u-x,v-y,unused)!=Action::Reader) return false;
            step(Action::Reader);
            finish();
            return state.reading->problem.empty();
        };
        auto scan=[&] {
            auto chat=state.reading->conversation;
            bool multiple=screen.earlierPage() || screen.laterPage();
            if (screen.drag(338,1150,-338,0,unused)!=Action::Reveal) return false;
            paint();
            if (screen.earlierPage() || state.reading->conversation!=chat ||
                screen.drag(74,1150,609,0,unused)!=Action::Reveal) return false;
            paint();
            std::cout<<"Plus: scanned both ends of a "<<(multiple ? "multi-page" : "single-page")<<" window.\n";
            return !screen.laterPage() && state.reading->conversation==chat;
        };
        if (!checkEvenerList(reader,targets,navigate,slide,scan,resident)) return failed("Live paging");
        if (checkSessionWindows()) return 0;
        // A live session can be waiting for its first message.
        for (const auto& [ref,height]:targets(Operation::Open)) {
            if (!choose(Action::Reader,Operation::Open,News::None,ref) ||
                !state.reading->conversation || state.reading->conversation->session.ref!=ref ||
                !state.reading->problem.empty()) return failed("open conversation");
            if (!state.reading->conversation->messages.empty()) break;
            std::cout<<"Plus: empty conversation opened. Checking the next row.\n";
            if (!back(Action::Reader) || state.reading->conversation) return failed("return from empty conversation");
        }
        if (!state.reading->conversation) return failed("find a conversation with messages");
        auto chat=state.reading->conversation;
        auto messages=chat->messages.size();
        if (!messages) return failed("Remix source");
        auto original=chat->messages.back().text;
        auto tapPaper=[&](int x,int y) {
            if (screen.touch(x,y,unused)!=Action::Reveal) return false;
            paint();
            return screen.writing()!=nullptr;
        };
        if (!tapPaper(557,1080) || !checkRemix(*screen.writing(),tapPaper,[&](int x,int y,int u,int v) {
            if (screen.drag(x,y,u-x,v-y,unused)!=Action::Reveal) return false;
            paint();
            return screen.writing()!=nullptr;
        }) || !back(Action::Reveal) || screen.writing() || state.reading->conversation!=chat ||
            original!=chat->messages.back().text) return failed("Remix, undo and discard");
        if (screen.laterPage() || !choose(Action::SessionMenu) || !back(Action::SessionMenu) ||
            !screen.conversationVisible()) return failed("conversation menu");
        if (!scan()) return failed("scan transcript");
        if (screen.earlierPage() && (!choose(Action::PageBack) || !screen.laterPage() ||
            !choose(Action::Reader,Operation::Refresh) || screen.laterPage() || !state.reading->problem.empty()))
            return failed("return to latest");
        if (!back(Action::Reader) || state.reading->conversation ||
            !choose(Action::Reader,Operation::Projects) || state.reading->section!=Operation::Projects) return failed("Projects");
        if (!checkEvenerList(reader,targets,navigate,slide,scan,resident)) return failed("project paging and return");
        std::cout<<"Plus: "<<messages<<" messages. Latest and return paths passed.\n";
        if (!back(Action::Home) || !choose(Action::Reader,Operation::Live) ||
            state.reading->section!=Operation::Live) return failed("Home to Live");
        if (!back(Action::Home) || !choose(Action::Settings) || !choose(Action::Themes) ||
            !choose(Action::ChooseTheme,Operation::None,News::None,"2") || !back(Action::Sessions) ||
            screen.drag(342,32,0,230,unused)!=Action::Reveal) return failed("switcher");
        paint();
        if (!screen.switcherVisible() || !choose(Action::Edition) || screen.switcherVisible() ||
            !state.issue->paper) return failed("Diamond Age lead");
        auto savedLead=state.issue;
        if (screen.drag(342,22,0,570,unused)!=Action::Reveal) return failed("deep pull");
        paint();
        if (screen.drag(580,906,0,-845,unused)!=Action::Reveal) return failed("Live from Paper");
        paint();
        if (!screen.followsLive() || screen.touch(342,906,unused)!=Action::Reveal)
            return failed("Paper from Live");
        paint();
        if (screen.touch(600,101,unused)!=Action::Reveal) return failed("first exposed tab");
        paint();
        if (std::none_of(screen.controls().begin(),screen.controls().end(),[](auto& b){
                return b.news.action==News::Topic && b.news.row>0;
            }) || !back(Action::Reveal) || state.issue!=savedLead) return failed("return from section preview");
        if (screen.touch(342,16,unused)!=Action::Reveal) return failed("paper over lead");
        paint();
        if (screen.touch(61,296,unused)!=Action::Reveal) return failed("inspect paper");
        paint();
        if (!choose(Action::News,Operation::None,News::Topic) || !state.issue->topic ||
            !back(Action::News) || state.issue->contents!=News::Topics ||
            !back(Action::News) || state.issue->contents!=News::None) return failed("open inspected section");
        std::cout<<"Plus: leafed through briefs in place and entered the inspected section.\n";
        if (screen.touch(342,16,unused)!=Action::Reveal) return failed("open illustrated index");
        paint();
        if (!screen.switcherVisible() || !choose(Action::News,Operation::None,News::Topics) ||
            screen.switcherVisible() || state.issue->contents!=News::Topics ||
            !back(Action::News) || state.issue->contents!=News::None) return failed("Diamond Age tab");
        std::cout<<"Plus: Diamond Age sections and return to the front page passed.\n";
        // Short leads often fit the entire Plus panel at the default size.
        auto format=screen.editionStyle;
        screen.editionStyle.size=4;
        state.immersive=true;
        paint();
        auto lead=pixels;
        auto drag=[&](int x,int y,int endX,int endY) {
            Pointer pointer;
            SDL_Event mouse{};
            mouse.type=SDL_MOUSEBUTTONDOWN;
            mouse.button.button=SDL_BUTTON_LEFT;
            mouse.button.x=x;
            mouse.button.y=y;
            if (pointer.read(screen,mouse,unused)!=Action::None) return false;
            mouse.type=SDL_MOUSEBUTTONUP;
            mouse.button.x=endX;
            mouse.button.y=endY;
            auto action=pointer.read(screen,mouse,unused);
            if (action==Action::None) return false;
            step(action);
            finish();
            return true;
        };
        if (!drag(342,1150,342,710) || pixels==lead || !drag(540,970,100,970) ||
            screen.touch(414,50,unused)!=Action::Typography) return failed("open layout");
        paint();
        auto style=screen.editionStyle;
        if (!drag(60,141,130,141) || !drag(342,159,342,230) || !drag(342,414,342,478) ||
            screen.editionStyle.margin!=1 || screen.editionStyle.verticalMargin!=1 ||
            screen.editionStyle.leading!=2) return failed("drag printed area");
        if (!drag(603,141,669,141) || !drag(342,644,342,713) || !drag(342,414,342,340) ||
            screen.editionStyle!=style || screen.touch(414,50,unused)!=Action::Typography)
            return failed("restore printed area");
        paint();
        std::cout<<"Plus: dragged the live paper's side, top, line spacing and bottom back to the original layout.\n";
        if (!drag(100,630,540,630) || !drag(342,442,342,900) || pixels!=lead)
            return failed("reading drawer and immersive return");
        std::cout<<"Plus: quick drawer, both tabs and immersive return passed.\n";
        auto corner=screen.touch(676,12,unused);
        if (corner==Action::PageNext) {
            paint();
            if (!screen.controlsHidden() || pixels==lead || screen.touch(8,1204,unused)!=Action::PageBack)
                return failed("immersive lead turn");
            paint();
            if (pixels!=lead) return failed("immersive lead return");
            std::cout<<"Plus: immersive lead turned and returned at the corners.\n";
        } else if (corner!=Action::News) return failed("end of lead");
        for (bool hidden:{false,true}) {
            if (screen.touch(342,610,unused)!=Action::Reveal) return failed("immersive controls");
            paint();
            if (screen.controlsHidden()!=hidden) return failed("toggle immersive controls");
        }
        state.immersive=false;
        screen.editionStyle=format;
        paint();
        if (!back(Action::Home) || !choose(Action::News,Operation::None,News::Topics) ||
            state.issue->contents!=News::Topics || !back(Action::News)) return failed("Home to Sections");
        std::cout<<"Plus: Home shortcuts to Live and Sections passed.\n";
        if (!choose(Action::EditionMenu) || !back(Action::EditionMenu) || screen.editionMenuVisible() ||
            !choose(Action::Typography) || !back(Action::Typography) ||
            !choose(Action::EditionMenu) || !choose(Action::News,Operation::None,News::Topics) ||
            !back(Action::News) || state.issue->contents!=News::None ||
            !choose(Action::EditionMenu) || !choose(Action::News,Operation::None,News::Topics) ||
            !choose(Action::News,Operation::None,News::Topic) || !state.issue->topic ||
            !choose(Action::News,Operation::None,News::Full) || !state.issue->error.empty()) return failed("Edition paper, type and story");
        if (!back(Action::News) || !state.issue->topic || state.issue->contents!=News::Topic)
            return failed("return to story list");
        auto stories=state.issue->topic->sections.size();
        size_t second=0;
        if (std::any_of(screen.controls().begin(),screen.controls().end(),
                        [](const Button& b){return b.news.action==News::Next;})) {
            if (!drag(490,580,110,580)) return failed("story list swipe");
            second=state.issue->offset;
            if (!second || second>=stories || !drag(110,580,490,580) ||
                state.issue->offset) return failed("story list paging");
        }
        if (!back(Action::News) || state.issue->contents!=News::Topics) return failed("return to sections");
        if (!choose(Action::EditionMenu) || !choose(Action::News,Operation::None,News::Inbox) ||
            state.issue->front || state.issue->scope!="all" || !state.issue->error.empty()) return failed("Inbox");
        std::cout<<"Plus: "<<stories<<" section stories, "<<(second ? second : stories)
                 <<" on page one.\n";
        auto visible=[&] {
            InboxTargets rows;
            for (const auto& button:screen.controls())
                if (button.news.action==News::Open) rows.emplace_back(button.news.row,button.height);
            return rows;
        };
        auto drive=[&](News action) {
            bool moved=action==News::Back ? back(Action::News) : choose(Action::News,Operation::None,action);
            return moved && state.issue->error.empty();
        };
        if (!checkInbox(paper,visible,drive)) return failed("Inbox paging and article return");
        if (!choose(Action::EditionMenu) || !choose(Action::News,Operation::None,News::Feeds) ||
            !state.issue->directory || !state.issue->error.empty()) return failed("feed directory");
        if (!state.issue->feeds.empty()) {
            auto directory=state.issue;
            if (!choose(Action::News,Operation::None,News::Open) || state.issue->feed!=directory->feeds.front().id ||
                !choose(Action::News,Operation::None,News::All) || !state.issue->all || !state.issue->error.empty() ||
                !choose(Action::News,Operation::None,News::Unread) || state.issue->all || !state.issue->error.empty() ||
                !back(Action::News) || !state.issue->directory || state.issue->offset!=directory->offset)
                return failed("filter and return to feeds");
        }
        std::cout<<"Plus: "<<state.issue->feeds.size()<<" feeds, paper, type, section, story and return paths rendered.\n";
        return 0;
    }

    Pointer pointer;
    auto pageInput=[&](const SDL_Event& event) {
        auto action=pointer.read(screen,event,unused);
        if (event.type==SDL_MOUSEWHEEL && event.wheel.y)
            action=screen.scroll(event.wheel.y>0 ? 1 : -1);
        else if (event.type==SDL_KEYDOWN) {
            auto code=event.key.keysym.sym;
            if (code==SDLK_UP || code==SDLK_LEFT) action=screen.scroll(1);
            if (code==SDLK_DOWN || code==SDLK_RIGHT) action=screen.scroll(-1);
        }
        return action;
    };
    while (true) {
        bool indexing=screen.booksVisible() && state.books->index.scanning;
        auto event=readerInput(pending,indexing ? 1 : 40);
        if (event.type==SDL_QUIT) break;
        bool back = (event.type==SDL_KEYDOWN && event.key.keysym.sym==SDLK_ESCAPE) ||
                    (event.type==SDL_MOUSEBUTTONDOWN && event.button.button==SDL_BUTTON_RIGHT);
        bool tapped=event.type==SDL_MOUSEBUTTONDOWN && event.button.button==SDL_BUTTON_LEFT;
        if (pending.valid() && pending.wait_for(std::chrono::milliseconds(0))==std::future_status::ready) {
            bool wasWaiting=waiting;
            if (wasWaiting) pointer={};
            finish();
            // Never pass a tap on Cancel through to the just-arrived page.
            if (wasWaiting && (tapped || back)) continue;
        }
        if (pending.valid()) {
            if (back || (waiting && tapped && nav::cancelAt(event.button.x,event.button.y))) {
                if (loading==Action::News || loading==Action::Edition) paper.interrupt();
                if (loading==Action::Edition || loading==Action::Evener) screen.openHome();
                if (loading==Action::Reader || loading==Action::Evener) reader.cancelRead();
                SDL_SetWindowTitle(window,"Returning…  /  Metalio Plus  ·  Read-only");
            } else if (holding) {
                if (pageInput(event)==Action::Reveal || event.type==SDL_WINDOWEVENT) paint(true);
            } else if (!waiting && SDL_GetTicks64()>=showWaitAt) {
                auto message=loading==Action::News ? edition_ui::loadingText(screen.news().action) :
                             loading==Action::Edition ? "Opening paper…" :
                             loading==Action::Evener || (!reader.view()->conversation &&
                             screen.command().op!=Operation::Open) ? "Opening sessions…" : "Opening conversation…";
                auto selected = loading==Action::Reader && screen.command().op==Operation::Open ?
                                state.reading->session(screen.command().ref) : nullptr;
                screen.waiting(font,pixels.data(),message,loading==Action::News && passage,selected);
                waiting=true;
                present(renderer,texture,screen,pixels,surface);
            } else if (event.type==SDL_WINDOWEVENT) present(renderer,texture,screen,pixels,surface);
            continue;
        }
        if (!event.type && screen.booksVisible() && !pointer.pressed && !indexing)
            library.warmCover(readerInputPending);
        if (indexing && !pointer.pressed && !tapped && scanBooks(library,state)) paint();
        if (!pointer.pressed && !tapped && updatePanel()) paint();
        if (!pointer.pressed && !tapped) reader.prefetch(SDL_GetTicks64(),screen.sessionListVisible());
        Action action=Action::None;
        if (back) {
            pointer={};
            action=backAction(screen,state,unused);
        } else action=pageInput(event);
        if (action==Action::Standby) break;
        if (action==Action::Taildrop) state.taildrop=!state.taildrop;
        if (action!=Action::None) step(action);
        else if (event.type==SDL_WINDOWEVENT) paint();
    }
    reader.cancelRead();
    paper.interrupt();
    return 0;
}

struct Route {
    std::string ip;
    uint16_t hub = 0, voice = 0;
    bool cloud = false;
    std::vector<int16_t> chirp;
};

Route approve(std::vector<uint8_t> pixels) {
    std::cout << "approve\n";
    std::cout.write(reinterpret_cast<const char*>(pixels.data()), pixels.size()).flush();
    Route route;
    size_t bytes;
    if (!(std::cin >> route.ip >> route.hub >> route.voice >> route.cloud >> bytes) ||
        !bytes || bytes%2 || bytes > 2000000 || std::cin.get() != '\n') return {};
    route.chirp.resize(bytes/2);
    if (!std::cin.read(reinterpret_cast<char*>(route.chirp.data()), bytes)) return {};
    return route;
}

}

int main(int argc, char** argv) {
    const bool inspect = argc == 2 && std::string_view(argv[1]) == "--browse-check";
    const bool browsing = inspect || (argc == 2 && std::string_view(argv[1]) == "--browse");
    if (inspect) SDL_setenv("SDL_VIDEODRIVER","dummy",1);
    const bool live = argc == 2 && std::string_view(argv[1]) == "--live";
    const bool test = std::getenv("METALIO_CHECK");
    const bool library = (argc == 2 || argc == 3) && std::string_view(argv[1]) == "--books";
    if (((live || browsing) && test) || (!live && !library && !browsing && argc != 1)) return 1;
    if (test) SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    if (sodium_init() < 0 || SDL_Init(SDL_INIT_VIDEO) != 0) return 1;
    auto path = std::filesystem::path(argv[0]).parent_path();
    const char* title = live ? "Evener  /  Metalio Plus  /  LIVE HUB" : "Evener  /  Metalio Plus  /  Local test Hub";
    auto* window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED, test ? 684 : 456, test ? 1216 : 811, SDL_WINDOW_RESIZABLE);
    auto* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    auto* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                                      Screen::width, Screen::height);
    if (!texture || SDL_RenderSetLogicalSize(renderer, Screen::width, Screen::height)) {
        std::cerr << SDL_GetError() << std::endl;
        return 1;
    }

    if (library || browsing) {
        if (browsing && !inspect) positionReader(window,false);
        SDL_SetWindowTitle(window,browsing ? browseTitle :
                                             "Books  /  Metalio Plus  /  Home to close");
        auto result = browsing ? browse(window,renderer,texture,inspect) : simulateBooks(renderer,texture,argc == 3 ? argv[2] : "",test);
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return result;
    }

    std::string login;
    Wire wire{};
    Input input;
    auto& ui = input.ui;
    Hub speechAccess;
    if (live) {
        if (!(std::cin >> speechAccess.host >> wire.loopbackPort >> speechAccess.port >>
              ui.cloud >> speechAccess.token) || !speechAccess.valid() || !wire.loopbackPort) return 1;
        input.speech.loopbackPort = speechAccess.port;
        ui.liveHub = speechAccess.host + ":" + std::to_string(wire.loopbackPort);
        wire.expectedAuthority = ui.liveHub;
    } else if (!std::getline(std::cin, login)) return 1;
    std::vector<int16_t> phrase;
    if (test) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) || std::string(SDL_GetCurrentAudioDriver()) != "dummy") return 1;
        input.setup(Action::Listen);
        input.focusLost();
        if (!ui.listening) return 1;
        input.cancel();
        if (ui.listening || !input.invitation().empty()) return 1;
        ui.message.clear();
        auto pcm = path / "phrase.pcm";
        phrase.resize(std::filesystem::file_size(pcm)/2);
        std::ifstream file(pcm, std::ios::binary);
        if (phrase.empty() || !file.read(reinterpret_cast<char*>(phrase.data()), phrase.size()*2))
            return 1;
    }
    std::future<Route> route;
    Reader reader(wire, nullptr, save, Follow::All);
    reader.start({});
    Screen screen;
    plus_font::Font font;
    if (!font.Open(plus_font_data, plus_font_data_size)) return 1;
    std::vector<uint8_t> pixels(Screen::bytes);
    std::vector<uint32_t> surface(Screen::width * Screen::height);
    Snapshot state;
    state.wifi.connected = state.wifi.startup_complete = true;
    state.wifi.ssid = "Simulated Wi-Fi";
    state.wifi.ip = "192.0.2.6";
    state.tailnet = live ? Status{Stage::Online, ui.liveHub} : Status{Stage::Login, login};
    state.desktop = &ui;
    SDL_StopTextInput();
    if (!live) state.battery = 87;
    std::atomic<bool> running{true}, online{live};
    std::thread worker([&] {
        while (running) {
            reader.work(online, SDL_GetTicks64());
            SDL_Delay(40);
        }
    });
    int step = 0, row = 0;
    bool sent = false, dirty = true;
    bool partial = false, keyboardTalk = false;
    std::string submitted;
    auto claim = [&] {
        auto invitation = input.invitation();
        if (!invitation.empty()) reader.submit({.op = Operation::Pair, .invitation = std::move(invitation)});
    };
    while (running) {
        if (route.valid() && route.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            auto result = route.get();
            if (!result.hub || !result.voice) {
                std::cerr << "Test network unavailable" << std::endl;
                running = false;
                break;
            }
            wire.loopbackPort = result.hub;
            input.speech.loopbackPort = result.voice;
            input.chirp = std::move(result.chirp);
            ui.cloud = result.cloud;
            state.tailnet = {Stage::Online, result.ip};
            online = true;
            dirty = true;
        }
        bool listening = ui.listening;
        dirty |= input.update(live ? speechAccess : profile);
        if (!input.started.empty()) {
            reader.submit({Operation::Started, input.started});
            input.started.clear();
        }
        if (listening && !ui.listening) claim();
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            dirty = true;
            if (event.type == SDL_QUIT) running = false;
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
                input.focusLost();
            auto chat = state.reading ? state.reading->conversation : nullptr;
            if ((!keyboardTalk && event.type == SDL_MOUSEBUTTONUP && event.button.button == SDL_BUTTON_LEFT) ||
                (keyboardTalk && event.type == SDL_KEYUP && event.key.keysym.sym == SDLK_F5)) input.release();
            if (event.type == SDL_KEYDOWN || event.type == SDL_TEXTINPUT) {
                auto code = event.type == SDL_KEYDOWN ? event.key.keysym.sym : SDLK_UNKNOWN;
                if (code == SDLK_ESCAPE) {
                    if (ui.listening || ui.recording || ui.finishing) input.cancel();
                    else if (ui.composing) input.closeDraft();
                    else running = false;
                } else if (code == SDLK_F5 && chat && !event.key.repeat) {
                    // Start on this event so even a same-frame key-up ends capture.
                    if (std::any_of(screen.controls().begin(), screen.controls().end(),
                                    [](const auto& button){ return button.action == Action::Talk; })) {
                        keyboardTalk = true;
                        input.compose(*chat);
                        input.talk();
                    }
                } else if (ui.composing) input.key(event);
                else {
                    bool up = code == SDLK_UP || code == SDLK_PAGEUP || code == SDLK_VOLUMEUP;
                    bool down = code == SDLK_DOWN || code == SDLK_PAGEDOWN || code == SDLK_VOLUMEDOWN;
                    if (screen.scroll(up ? 1 : down ? -1 : 0) == Action::Reader) reader.submit(screen.command());
                }
            }
            if (event.type != SDL_MOUSEBUTTONDOWN || event.button.button != SDL_BUTTON_LEFT) continue;
            Profile request;
            auto action = screen.touch(event.button.x, event.button.y, request);
            switch (action) {
                case Action::Reader: reader.submit(screen.command()); break;
                case Action::Approve:
                    if (state.tailnet.stage != Stage::Login) break;
                    state.tailnet = {Stage::Connecting, ""};
                    route = std::async(std::launch::async, approve, pixels);
                    break;
                case Action::Chirp: case Action::Listen: case Action::Play:
                    input.setup(action);
                    if (!ui.listening) claim();
                    break;
                case Action::Talk: case Action::Compose:
                    if (!chat) break;
                    input.compose(*chat);
                    if (action == Action::Talk) {
                        keyboardTalk = false;
                        input.talk();
                    }
                    break;
                case Action::Send: input.send(wire, profile); break;
                case Action::CancelAudio: input.cancel(); break;
                case Action::CloseDraft: input.closeDraft(); break;
                default: break;
            }
        }
        auto view = reader.view();
        if (test && ui.recording && input.replayDone()) dirty = true;
        if (dirty || view != state.reading) {
            state.reading = view;
            screen.draw(font, pixels.data(), state);
            present(renderer,texture,screen,pixels,surface);
            dirty = false;
            if (!live && view->pending && !sent) {
                std::cout << view->comparison << std::endl;
                sent = true;
            }
            // A partial can finish after release while the final request waits.
            if (test && (step == 7 || step == 8)) partial |= !ui.caption.empty();
            if (test && !view->busy) {
                if (step == 0 && click(screen, Action::Approve)) {
                    step = -1;
                } else if (step == -1 && online && click(screen, Action::Chirp)) {
                    capture(path, "chirp", pixels);
                    step = 1;
                }
                else if (step == 1 && view->paired && view->sessions.size() >= 2) {
                    capture(path, "sessions", pixels);
                    if (click(screen, Action::Reader, Operation::Attention)) ++step;
                } else if (step == 2 && view->section == Operation::Attention && click(screen, Action::Reader, Operation::Live)) ++step;
                else if (step == 3 && view->section == Operation::Live && !view->conversation &&
                         click(screen, Action::Reader, Operation::Open, row)) ++step;
                else if (step == 4 && view->conversation) {
                    if (screen.earlierPage()) {
                        key(SDLK_VOLUMEUP);
                        capture(path, "latest", pixels);
                        ++step;
                    } else if (!row++ && click(screen, Action::Reader, Operation::Back)) --step;
                } else if (step == 5 && screen.laterPage()) {
                    capture(path, "earlier", pixels);
                    key(SDLK_VOLUMEDOWN);
                    ++step;
                } else if (step == 6) {
                    // A quick tap can deliver both edges before the next screen paint.
                    key(SDLK_F5);
                    key(SDLK_F5, true);
                    step = 60;
                } else if (step == 60 && ui.composing) {
                    if (ui.recording) {
                        std::cerr << "Missed release on quick tap" << std::endl;
                        running = false;
                    } else if (!ui.finishing) {
                        input.phrase = std::move(phrase);
                        key(SDLK_F5);
                        step = 7;
                    }
                } else if (step == 7 && ui.recording) {
                    if (input.replayDone()) {
                        key(SDLK_F5, true);
                        ++step;
                    }
                } else if (step == 8 && !ui.finishing && !ui.recording && partial &&
                           ui.draft.find("latest message") != std::string::npos && !view->updates) {
                    SDL_Event edit{};
                    edit.type = SDL_TEXTINPUT;
                    SDL_strlcpy(edit.text.text, " Edited.", sizeof(edit.text.text));
                    // SDL2-compat cannot synthesize SDL_TEXTINPUT through its SDL3 queue.
                    input.key(edit);
                    dirty = true;
                    ++step;
                } else if (step == 9 && ui.draft.ends_with(" Edited.") && click(screen, Action::CloseDraft)) {
                    submitted = ui.draft;
                    ++step;
                } else if (step == 10 && click(screen, Action::Compose)) ++step;
                else if (step == 11 && ui.draft == submitted && click(screen, Action::Send)) {
                    capture(path, "review", pixels);
                    ++step;
                } else if (step == 12 && !ui.sending && ui.draft.empty() && click(screen, Action::CloseDraft)) ++step;
                else if (step == 13 && view->updates && click(screen, Action::Reader, Operation::Refresh)) {
                    capture(path, "new", pixels);
                    ++step;
                } else if (step == 14 && view->conversation &&
                           std::count_if(view->conversation->messages.begin(), view->conversation->messages.end(),
                               [&](auto& item){return item.user && item.text == submitted;}) == 1 &&
                           click(screen, Action::Reader, Operation::Back)) {
                    capture(path, "sent", pixels);
                    ++step;
                } else if (step == 15 && !view->conversation && view->sessions.size() >= 2 &&
                           click(screen, Action::Reader, Operation::NewSession)) ++step;
                else if (step == 16 && view->picker && click(screen, Action::Reader, Operation::LaunchProjects)) ++step;
                else if (step == 17 && view->picker && view->picker->kind == Operation::LaunchProjects &&
                         click(screen, Action::Reader, Operation::Choose)) ++step;
                else if (step == 18 && view->conversation && view->conversation->starting() &&
                         click(screen, Action::Reader, Operation::Models)) ++step;
                else if (step == 19 && view->picker && click(screen, Action::Reader, Operation::Providers)) ++step;
                else if (step == 20 && view->picker && view->picker->kind == Operation::Providers &&
                         click(screen, Action::Reader, Operation::Choose)) ++step;
                else if (step == 21 && view->picker && view->picker->kind == Operation::Models &&
                         click(screen, Action::Reader, Operation::Choose, 1)) ++step;
                else if (step == 22 && !view->picker && view->conversation &&
                         view->conversation->target.model == "fake-test-model" && click(screen, Action::Compose)) ++step;
                else if (step == 23 && ui.composing) {
                    SDL_Event edit{};
                    edit.type = SDL_TEXTINPUT;
                    SDL_strlcpy(edit.text.text, "Check my selection", sizeof(edit.text.text));
                    input.key(edit);
                    dirty = true;
                    ++step;
                } else if (step == 24 && ui.draft == "Check my selection" && click(screen, Action::Send)) ++step;
                else if (step == 25 && view->conversation && !view->conversation->starting() &&
                         !view->conversation->instance.empty() && !ui.composing) {
                    ++step;
                    running = false;
                }
            }
        }
        if (test && SDL_GetTicks64() > 55000) {
            if (step == 8)
                std::cerr << "Replay partial=" << partial << " final=" << !ui.finishing
                          << " phrase=" << (ui.draft.find("latest message") != std::string::npos)
                          << " updates=" << view->updates << std::endl;
            std::cerr << "Simulator stalled at step " << step << " " << ui.message << " " << view->problem << std::endl;
            running = false;
        }
        SDL_Delay(16);
    }
    input.cancel();
    worker.join();
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    if (test && step != 26) return 1;
    if (test) std::cout << "SDL QR, chirp, lists, paging, partial and final speech, edit, draft recovery, send, live update and explicit project/model launch passed" << std::endl;
    return 0;
}
