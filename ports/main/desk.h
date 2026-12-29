#pragma once
#include "folio.h"
#if FREEINK_DEVICE_X4
#include "volume.h"
#endif
#include "link.h"
#include "reader.h"
#include "edition.h"
#if FREEINK_DEVICE_EEGO_A4
#include "newspaper.h"
#include "read_job.h"
#include "reading_drawer.h"
#include "app_index.h"
#include "stations.h"
#include "patchbay.h"
#include "manuscript.h"
#include "transcript.h"
#endif
#include "draft.h"
#include <functional>
#ifdef A4_SIMULATOR
#include "live_panel.h"
#endif

namespace folio {
std::string load(const char* name);
bool save(const char* name, const std::string& bytes);
bool receive(bool enable);
struct TransferStatus {
    std::string text;
    bool ready=false;
    bool operator==(const TransferStatus&) const = default;
};
TransferStatus transfer();
#if FREEINK_DEVICE_EEGO_A4
books::Arrivals takeArrivals();
#endif
std::string connection(evener::Stage stage);
#ifdef EEGO_A4_TRIAL
bool restartReader();
#endif

class Desk {
public:
    Desk(Canvas screen, std::string cardRoot, evener::Wire transport = {});
    bool input(pocketboard::Input input);
    void pollNetwork();
    bool tick(int64_t now);
    void draw();
    void drawPage();
    bool reading();
#ifdef A4_SIMULATOR
    bool checkLive();
    const books::View& volume() const { return bookView; }
    const auto& pendingRead() const { return hubRead; }
    bool switcherVisible() const { return screen.covered!=0; }
    bool homeVisible() const { return view==View::Home; }
#endif
#if FREEINK_DEVICE_EEGO_A4
    bool paging();
    void prepareTurn(bool textOnly=false);
    bool prepareAhead(size_t distance,bool (*stop)()=nullptr);
    bool warmCover(bool (*stop)()) {
        return view==View::Library && !screen.covered && book.warmCover(stop);
    }
    bool flushPicture() {
        return book.flushPicture() || warmCover(pocketboard::interruptLookahead) ||
               (view==View::Books && !screen.covered && book.warmOpening(pocketboard::interruptLookahead));
    }
    bool drawPrediction();
    void refresh(bool full);
    void reportState();
#ifdef EEGO_A4_USB_TOUCH
    bool awaitingNews() const { return edition && edition->navigating(); }
#endif
    int refreshEvery() const { return interval; }
    bool takeClear() { bool requested=clean; clean=false; return requested; }
#endif
    void sleep();
#ifdef DISTRACTION_NATIVE
    bool timeSample(const char* label);
#endif
#ifdef EEGO_A4_PICTURE_CHECK
    void pictureCheck();
#endif
#ifdef EEGO_A4_PANEL_CHECK
    void panelCheck();
#endif

private:
    enum class View { Home, Library, Books, Edition, Evener, Network, Type, Review, Files, Settings, Themes, Reading, Turns, Restart, Hubs };
    enum class Entry { None, Ssid, Password, Message, OpenNetwork, Practice, Remix };
    struct Item {
        std::string title, detail;
        std::function<void()> run;
#if FREEINK_DEVICE_EEGO_A4
        books::Op book=books::Op::None;
#endif
    };
    Canvas screen;
    std::string root, title, note, ssid, typed, name, passage;
    View view = View::Home, origin = View::Home;
    Entry entry = Entry::None;
    std::vector<Item> items;
#if FREEINK_DEVICE_EEGO_A4
    enum class Slug { Pick, Flip, Insert, End, Key, Shift, Symbols, Erase, Join };
    struct Keycap { Slug item; int x,y,w,h,value; };
    evener::Manuscript writing;
    evener::Typewriter typewriter;
    std::vector<Keycap> keycaps;
    size_t entryLimit() const;
#else
    Keyboard keyboard;
#endif
    size_t focus = 0;
    bool menu = false;
    std::string code, url;
#if FREEINK_DEVICE_X4
    pocketbooks::Volume book;
#else
    books::Library book;
    books::View bookView;
    int64_t saveAt = 0;
#endif
    std::vector<size_t> earlier;
    size_t offset = 0, next = 0, total = 0;
    books::Format bookType, newsType;
    evener::Wire wire;
    evener::Reader reader;
#ifdef A4_SIMULATOR
    LivePanel livePanel;
#endif
#if FREEINK_DEVICE_EEGO_A4
    evener::ReadJob<bool> hubRead;
    evener::Request opening;
    std::shared_ptr<const evener::Reading> holding;
#endif
    std::unique_ptr<evener::Edition> edition;
    evener::Draft draft;
    evener::Status network{};
    int64_t now = 0, lastWork = -1000;
    bool receiverRequested=false;
    TransferStatus receiver;
    void updateReceiver();
    void show(View target);
    bool dispatch(pocketboard::Input input);
    void back();
    void add(std::string label, std::function<void()> action, std::string detail = {});
    void list();
    void library();
#if FREEINK_DEVICE_X4
    void openBook(std::string path);
#else
    void bookAction(books::Op action, size_t index = 0, std::span<const bool> turns = {});
    bool bookList() const;
    bool bookMore(bool forward);
    void bookMenu();
    void bookPage(const books::View* forecast=nullptr);
    void bookControl(books::Request request);
    bool bookHit(pocketboard::Input tap, bool activate=true);
#endif
    void bookmark();
    void type();
#if FREEINK_DEVICE_EEGO_A4
    enum class Edge { Off, Brightness, Warmth };
    Edge left=Edge::Warmth, right=Edge::Brightness, dragging=Edge::Off;
    int brightness=0, warmth=50, initial=0;
    bool immersive=false;
    Bars revealed;
    bool canSwitch();
    bool switcherTab();
    void finishPage(bool tab);
    Bars bars() const { return immersive ? revealed : Bars{true,true}; }
    int interval=10;
#ifdef EEGO_A4_TURN_SETTINGS
    a4::Turns turnSettings;
#endif
    evener::ThumbIndex thumb;
    evener::Stations dial;
    bool secured=false;
    evener::Patchbay hubPanel;
    bool survey=false;
    bool previewItem();
    bool preciseLight=false;
    int samplePage=0, themeSplit=0;
    enum class Setting { Sky, Scales, SampleBack, SampleNext, Peek, Jump, Home, Settings, Reveal, Books, Edition, Evener, Themes, Compare, ChooseTheme, Brightness, Warmth, ReadingControls, Network, Survey, Scan, Previous, Next, Select, Other, Tune, TuneRow, Practice, Hubs, HubPreview, Socket, Reel, Live, Line, PairHub, SwitchHub, RemoveHub, ForgetHub, MacConnection, CrossPoint, Standby,
                         Immersive, LeftEdge, RightEdge, RefreshEvery, CleanScreen, PageTurns, Waveform, ManualClear };
    struct SettingTarget { Setting item; int x,y,w,h,value; evener::Shortcut link{}; };
    std::vector<SettingTarget> settingTargets;
    void drawSettings(bool reading);
    void launch(evener::Destination to);
    bool clean=false, passwordVisible=false, comparing=false;
    void settings();
    void readingControls();
    bool settingInput(pocketboard::Input input);
    void restoreDisplay();
    bool adjustLight(pocketboard::Input input);
    books::Drawer drawer=books::Drawer::Type;
    std::vector<std::pair<Hit,books::Request>> readingTargets;
    bool styleInput(pocketboard::Input input);
    void home();
    evener::Home::RecentBook recentBook;
    bool resumeBook=false;
    std::vector<std::pair<Hit,size_t>> homeHits;
    bool homeFocus=false;
    std::vector<std::pair<Hit,evener::Request>> sessionHits;
    void sessionList(const evener::Reading& state);
    books::Layout transcriptLayout;
    books::Chapter messages;
    evener::TranscriptPages transcript;
    void openTranscript(const evener::Reading& state, evener::Operation op);
    void conversationPage();
    bool conversationInput(pocketboard::Input input);
    bool sessionInput(pocketboard::Input input);
    void networkList();
    void networks();
    bool networkInput(pocketboard::Input input);
    void restartPage();
    uint32_t scanVersion=0;
    Newspaper newspaper;
    int64_t loadHeaderAt=0;
    bool paperInput(pocketboard::Input input);
#endif
    void news();
    void news(evener::News action, size_t row = 0);
    void sessions();
    void session(evener::Operation op, std::string ref = {});
    void edit(Entry target);
    void checkDraft();
    void review();
    void send();
    void page();
    bool turn(bool forward);
};
}
