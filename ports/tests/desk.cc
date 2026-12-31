#include "desk.h"
#include "board_input.h"
#include "archive.h"
#include "../../tests/revealed_page.h"
#if FREEINK_DEVICE_EEGO_A4
#include "../../tests/evener_lists.h"
#include "../../tests/reading_desk.h"
#include "books/finder.h"
#include "settings_ui.h"
#include "sessions.h"
#endif
#include <cassert>
#include <fstream>
#include <functional>
#include <filesystem>
#include <map>
#include <iostream>
#include <thread>
#include <sodium.h>

using namespace folio;
using namespace pocketboard;
static std::vector<uint8_t> pixels;
static int width;
static std::filesystem::path renderFolder;

static void snapshot(const std::string& name) {
    std::ofstream out(renderFolder/(name+".pbm"),std::ios::binary);
    out << "P4\n" << width << ' ' << pixels.size()*8/width << "\n";
    out.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
    assert(out);
}
static int restarts=0;
static bool canRestart=true;
namespace folio { bool restartReader() { if (canRestart) ++restarts; return canRestart; } }
static std::map<std::string,std::string> records;
void pocketboard::pixel(int x,int y,bool black) {
    assert(x>=0 && y>=0 && x<width && y<(width==480 ? 800 : 768));
    auto& cell = pixels[(width*y+x)/8];
    if (black) cell |= 128>>(x%8);
    else cell &= ~(128>>(x%8));
}
static int whiteClears=0;
void pocketboard::present(bool full,int,void (*)(void*),void*,bool) {
    if (full && std::all_of(pixels.begin(),pixels.end(),[](uint8_t byte){return !byte;})) ++whiteClears;
}
#if FREEINK_DEVICE_EEGO_A4
static std::vector<uint8_t> overlay;
void pocketboard::pagePixels(const uint8_t* base,const uint8_t* mask,int first,int y,int rows) {
    assert(first>=0 && y>=0 && rows>0);
    overlay.clear();
    rows=std::min({rows,768-first,768-y});
    for (int i=0;i<rows*69;++i) pixels[y*69+i]|=base[first*69+i];
    if (mask) {
        overlay.resize(pixels.size());
        std::copy_n(mask+first*69,rows*69,overlay.begin()+y*69);
    }
}
#endif
void pocketboard::clear() {
    std::fill(pixels.begin(),pixels.end(),0);
#if FREEINK_DEVICE_EEGO_A4
    overlay.clear();
#endif
}
static int brightness, warmth;
#if FREEINK_DEVICE_EEGO_A4
void pocketboard::invertReadingPage() {
    for (auto& b:pixels) b=~b;
}
static a4::Turns chosenTurns;
static bool allowTurns=true;
bool pocketboard::setPageTurns(a4::Turns next) {
    if (!allowTurns) return false;
    chosenTurns=next;
    return true;
}
#endif
void pocketboard::light(int value,int temperature) { brightness=value; warmth=temperature; }
static bool expectSleep=false;
void pocketboard::sleep() { assert(expectSleep); expectSleep=false; }
static bool mounted=true;
bool pocketboard::card() { return mounted; }
static int networkPolls=0;
void pocketlink::tick() { ++networkPolls; }
void pocketlink::begin() {}
void pocketlink::prioritizeHub(const std::string&) {}
static pocket::WifiConnectionView nearby;
static std::string chosenNetwork,chosenPassword;
#ifdef A4_SIMULATOR
void loadSurvey(pocket::WifiConnectionView scan) { nearby=std::move(scan); }
#endif
bool pocket::RequestWifiScan() {
    nearby.access_points={{"Workshop",-50,true},{"Guest",-66,false},{"Studio",-74,true},
                          {"Library",-78,true},{"Café",-81,true},{"Courtyard",-89,false}};
    ++nearby.revision;
    return true;
}
pocket::WifiConnectionView pocket::WifiConnectionSnapshot() { return nearby; }
std::string pocket::WifiSsidLabel(const std::string& raw) { return raw; }
bool pocketlink::join(const std::string& ssid,const std::string& password) {
    chosenNetwork=ssid;
    chosenPassword=password;
    return true;
}
static bool connected=false;
bool pocketlink::online() { return connected; }
evener::Status pocketlink::status() {
#ifdef A4_SIMULATOR
    if (connected) return {evener::Stage::Online,{}};
#endif
    return {};
}
std::string folio::load(const char* name) {
    auto it=records.find(name);
    return it==records.end() ? std::string{} : it->second;
}
static bool writable=true;
bool folio::save(const char* name,const std::string& data) {
    if (!writable) return false;
    records[name]=data;
    return true;
}
#if FREEINK_DEVICE_EEGO_A4
static books::Arrivals delivered;
books::Arrivals folio::takeArrivals() {
    books::Arrivals batch;
    std::swap(batch,delivered);
    return batch;
}
#endif
static bool listening=false;
bool folio::receive(bool enable) {
#ifdef A4_SIMULATOR
    if (connected) return false;
#endif
    if (enable && connected) assert(!listening);
    listening=enable && connected;
    return true;
}
TransferStatus folio::transfer() { return {listening ? "distraction-a4" : "Waiting",listening}; }
static void selectRow(const std::function<void(Input)>& press,int row) {
    if (FREEINK_DEVICE_X4) {
        for (int i=0;i<row;++i) press({Key::Down});
        press({Key::Confirm});
    } else press({Key::Tap,52,122+94*row});
}

static void openApp(const std::function<void(Input)>& press,int app) {
    if (FREEINK_DEVICE_X4) selectRow(press,app);
    else press({Key::Tap,app==2 ? 412 : 130,app ? 490 : 270});
}

// The lookahead turn belongs to the preceding page. Check every boundary in
// both directions so a smaller request cannot duplicate or hide a message.
static void checkHistory(evener::Reader& reader,const std::string& ref) {
    using namespace evener;
    auto page=[&](Operation op) {
        reader.submit({op,ref});
        reader.work(true,1800);
        auto state=reader.view();
        assert(state->problem.empty() && state->conversation);
        std::vector<std::string> prompts;
        for (auto& message:state->conversation->messages)
            if (message.user) prompts.push_back(message.text);
        assert(!prompts.empty());
        return prompts;
    };
    std::vector<std::vector<std::string>> pages{page(Operation::Open)};
    while (!reader.view()->conversation->older.empty()) {
        assert(pages.size()<10);
        pages.push_back(page(Operation::Older));
    }
    std::vector<std::string> expected{"Small screen test"}, actual;
    for (int i=1;i<=9;++i) expected.push_back("Read history "+std::to_string(i));
    while (!pages.empty()) {
        if (!actual.empty()) assert(page(Operation::Newer)==pages.back());
        actual.insert(actual.end(),pages.back().begin(),pages.back().end());
        pages.pop_back();
    }
    assert(actual==expected && !reader.view()->history);
}

// Only the isolated loopback Hub learns the synthetic prompt.
static void exerciseHub(uint16_t port) {
    using namespace evener;
    connected=true;
    Wire wire{port};
    std::string invite;
    std::getline(std::cin,invite);
    std::cin.ignore(10000000);
    Reader pairing(wire,nullptr,[](const Hub& h){return save("hub",h.stored());});
    pairing.start({});
    pairing.submit({.op=Operation::Pair,.invitation=invite});
    pairing.work(true,100);
    pairing.work(true,110);
    assert(pairing.view()->pending);
    std::cout<<pairing.view()->comparison<<std::endl;
    std::this_thread::sleep_for(std::chrono::milliseconds(1400));
    pairing.work(true,1600);
    assert(pairing.view()->paired);
    auto first=pairing.view()->sessions;
    assert(first.front().host=="local");
#if FREEINK_DEVICE_X4
    assert(first.size()==6 && pairing.view()->more);
    pairing.submit({Operation::Next});
    pairing.work(true,1700);
    auto second=pairing.view();
    assert(!second->more && second->sessions.size()+first.size()==8);
    for (auto& row:first) for (auto& other:second->sessions) assert(row.ref!=other.ref);
    pairing.submit({Operation::Previous});
    pairing.work(true,1750);
    assert(pairing.view()->sessions==first);
#else
    assert(first.size()==8 && !pairing.view()->more);
#endif
    auto ref=pairing.view()->sessions[0].ref;
    checkHistory(pairing,ref);
    width=FREEINK_DEVICE_X4 ? 480 : 552;
    int height=width==480 ? 800 : 768;
    Desk desk({width,height},".",wire);
    pixels.assign(width*height/8,0);
    desk.draw();
    auto press=[&](Input input) {
        assert(desk.input(input));
        desk.draw();
    };
    openApp(press,2);
    assert(desk.tick(2000));
    desk.draw();
#if FREEINK_DEVICE_EEGO_A4
    snapshot("a4-sessions");
    auto sessions=pixels;
    press({Key::Tap,346,39}); // Projects is always visible above the results.
    assert(!desk.reading() && pixels!=sessions);
    press({Key::Tap,202,38}); // Live
    assert(!desk.reading() && pixels==sessions);
    press({Key::Tap,76,232}); // First actual session, never New.
    assert(desk.reading() && !desk.input({Key::Down}));
    auto latestPage=pixels;
    snapshot("a4-conversation");
    auto shuttle=[&](int x,int end) {
        Contact drag;
        drag.update(1,{Key::Tap,x,713});
        drag.update(1,{Key::Tap,end,713});
        press(drag.update(0,{}));
    };
    shuttle(275,12);
    assert(pixels!=latestPage && desk.reading());
    shuttle(35,532);
    assert(pixels==latestPage);
    press({Key::Tap,510,32});
    assert(!desk.reading());
    press({Key::Tap,453,36});
    assert(desk.reading() && pixels==latestPage);
    press({Key::Tap,272,374});
    press({Key::Back});
    assert(desk.reading() && pixels==latestPage);
    press({Key::Up});
    assert(pixels!=latestPage);
    auto previous=pixels;
    connected=false;
    press({Key::Tap,276,723}); // Latest
    assert(std::equal(pixels.begin()+100*69,pixels.begin()+620*69,previous.begin()+100*69));
    connected=true;
    press({Key::Tap,276,723});
    assert(pixels==latestPage);
    press({Key::Tap,60,36}); // Sessions
    assert(!desk.reading() && pixels==sessions);
    connected=false;
    press({Key::Down});
    assert(!desk.reading() && pixels!=sessions);
    auto last=pixels;
    press({Key::Up});
    assert(pixels==sessions);
    press({Key::Tap,484,724});
    assert(pixels==last);
    press({Key::Tap,207,724}); // Previous follows the project grouping control.
    assert(pixels==sessions);
    connected=true;
    press({Key::Tap,76,232});
#else
    selectRow(press,1);
#endif
    assert(desk.reading());
    if (FREEINK_DEVICE_X4) {
        press({Key::Confirm});
        press({Key::Confirm});
        for (int i=0;i<165;++i) press({Key::Confirm});
        press({Key::Up});
        press({Key::Left});
        press({Key::Confirm});
    } else {
        press({Key::Tap,421,34});
        for (int i=0;i<165;++i) press({Key::Tap,32,height-390});
        // Add a second sentence at the end of a long draft. Move it
        // to the front using only the two visible strips, then review.
        for (int x:{130,258}) press({Key::Tap,x,715});
        press({Key::Tap,83,397});
        press({Key::Tap,130,715});
        press({Key::Tap,462,95});
        press({Key::Tap,153,293});
        press({Key::Tap,148,151});
        press({Key::Tap,468,32});
    }
    assert(desk.reading());
    auto latest=[&] {
        pairing.submit({Operation::Open,ref});
        pairing.work(true,3000);
        auto chat=pairing.view()->conversation;
        assert(chat && !chat->messages.empty());
        std::string last;
        for (auto& msg:chat->messages) if (msg.user) last=msg.text;
        return last;
    };
    std::string prompt(165,'q');
    if (FREEINK_DEVICE_EEGO_A4) prompt="w. "+prompt+".";
    assert(latest()!=prompt);
    while (desk.reading()) press(FREEINK_DEVICE_X4 ? Input{Key::Confirm} : Input{Key::Tap,width-55,height-40});
    assert(latest()!=prompt);
    selectRow(press,2);
    // The Hub acknowledges a queued turn before it is visible in the transcript.
    auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    while (latest()!=prompt) {
        assert(std::chrono::steady_clock::now()<deadline);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    std::cout<<(FREEINK_DEVICE_X4 ? "Button" : "Touch")<<" draft, full review and explicit send passed"<<std::endl;
}

#if FREEINK_DEVICE_EEGO_A4
static bool sampleMatches(const std::vector<uint8_t>& page) {
    // The drawer can skip the headline or the white space under a plate.
    // Match real rows on the active page regardless of the sample offset.
    auto first=pixels.begin()+66*width/8;
    auto end=pixels.begin()+180*width/8;
    if (std::none_of(first,end,[](uint8_t b){return b;})) return false;
    auto match=std::search(page.begin(),page.end(),first,end);
    return match!=page.end() && (match-page.begin())%(width/8)==0;
}

static books::Format savedStyle(const char* key) {
    books::ReadingSettings prefs;
    auto& data=records.at(key);
    assert(data.size()==sizeof(prefs));
    std::copy(data.begin(),data.end(),reinterpret_cast<char*>(&prefs));
    books::Format f;
    assert(prefs.restore(f));
    return f;
}

static void checkLongPaper() {
    using namespace evener;
    auto paper=std::make_shared<Paper>();
    paper->sections.resize(2);
    paper->sections[0].kind="lead";
    paper->sections[0].title="Morning news";
    paper->sections[0].text="A short lead.";
    auto& brief=paper->sections[1];
    brief.kind="topic";
    brief.topicID=7;
    brief.title="Weather";
    for (int i=0;i<175;++i) brief.text+="The wind has eased. ";
    Issue issue;
    issue.paper=paper;
    issue.paired=issue.front=true;
    issue.contents=News::Topics;
    Newspaper newspaper;
    Issue directory;
    directory.paired=directory.directory=true;
    for (int i=0;i<20;++i)
        directory.feeds.push_back({std::to_string(i),"Harbor report "+std::to_string(i),"Coast",i});
    for (size_t first=0;first<directory.feeds.size();first+=Issue::feedRows) {
        directory.offset=first;
        clear();
        newspaper.feeds({552,768},directory);
        size_t expected=first;
        for (const auto& [hit,request]:newspaper.links) {
            assert(request.action==News::Open && request.row==expected++);
            assert(hit.y>=66 && hit.y+hit.h<=686);
        }
        assert(expected==std::min(first+Issue::feedRows,directory.feeds.size()));
        assert((newspaper.previous.action==News::Previous)==(first>0));
        assert((newspaper.forward.action==News::Next)==(expected<directory.feeds.size()));
    }
    Issue inbox;
    inbox.paired=true;
    inbox.stories.resize(18);
    for (auto& story:inbox.stories) story.title="Today at sea";
    for (bool all:{false,true}) {
        inbox.all=all;
        clear();
        newspaper.feeds({552,768},inbox);
        assert(newspaper.links.size()>5+2);
        auto unread=newspaper.links[0], everything=newspaper.links[1];
        assert(unread.second.action==News::Unread && everything.second.action==News::All);
        assert(unread.first.x+unread.first.w<=everything.first.x);
        assert(unread.first.y+unread.first.h<=newspaper.links[2].first.y);
        assert(newspaper.links.back().first.y+newspaper.links.back().first.h<=686);
    }
    inbox.stories[1].title="The new ferry service between the islands is delayed again as the western harbor closes for repairs";
    clear();
    newspaper.feeds({552,768},inbox);
    assert(newspaper.links[3].first.h>newspaper.links[2].first.h);
    size_t seen=0;
    std::vector<size_t> starts;
    while (true) {
        starts.push_back(seen);
        for (const auto& [hit,request]:newspaper.links) {
            if (request.action!=News::Open) continue;
            assert(hit.y+hit.h<=686 && request.row==seen++);
        }
        if (newspaper.forward.action==News::None) break;
        assert(newspaper.forward.action==News::Next && newspaper.forward.row==seen);
        inbox.offset=seen;
        clear();
        newspaper.feeds({552,768},inbox);
    }
    assert(seen==inbox.stories.size());
    while (starts.size()>1) {
        starts.pop_back();
        assert(newspaper.previous.action==News::Previous && newspaper.previous.row==starts.back());
        inbox.offset=starts.back();
        clear();
        newspaper.feeds({552,768},inbox);
    }
    assert(newspaper.previous.action==News::None);
    auto draw=[&] {
        clear();
        newspaper.draw({552,768},issue,books::editionDefaults(),false);
    };
    std::string restored;
    for (;;) {
        draw();
        for (auto& part:newspaper.sections.at(issue.offset)) {
            assert(part.part==issue.offset+1 && part.parts==newspaper.sections.size());
            for (auto& line:part.lines) restored+=line+" ";
        }
        assert(newspaper.links.size()==2);
        assert(newspaper.links.front().second.action==News::Index);
        assert(newspaper.links.front().first.contains({Key::Tap,408,32}));
        auto& [hit,request]=newspaper.links.back();
        assert(request.action==News::Topic && request.row==1);
        assert(hit.contains({Key::Tap,450,hit.y+hit.h-16}));
        if (newspaper.forward.action==News::None) break;
        assert(newspaper.forward.row==issue.offset+1);
        issue.offset=newspaper.forward.row;
    }
    assert(issue.offset>1 && restored==brief.text);
    issue.contents=News::Index;
    issue.briefPage=issue.offset;
    issue.offset=0;
    draw();
    assert(newspaper.links.size()==1);
    assert(newspaper.links.front().second.action==News::JumpBrief && !newspaper.links.front().second.row);
    assert(newspaper.back.action==News::Topics);

    auto section=std::make_shared<Paper>();
    auto& report=section->sections.emplace_back();
    report.kind="story";
    report.title="The island ferry returns";
    report.text="The [harbor master](article:1) reopened the channel.";
    for (size_t i=1;i<=27;++i) {
        report.credits.push_back({"Coast Review","Report "+std::to_string(i)});
        report.sources.push_back(std::to_string(i));
    }
    section->sections.resize(12,report);
    issue.topic=section;
    issue.topicIndex=1;
    issue.contents=News::Topic;
    issue.offset=0;
    draw();
    assert(newspaper.forward.action==News::Next && newspaper.forward.row>3);
    size_t firstPage=newspaper.forward.row;
    assert(newspaper.links.size()==firstPage+1);
    issue.offset=issue.section=firstPage+1;
    draw();
    assert(newspaper.previous.action==News::Previous && !newspaper.previous.row);
    assert(newspaper.links.front().second.action==News::Full && newspaper.links.front().second.row==issue.section);
    assert(newspaper.links[1].second.row==firstPage);
    issue.offset=issue.section=0;
    issue.contents=News::None;
    draw();
    assert(newspaper.layout.pages.size()==1 && newspaper.forward.action==News::Full);
    assert(newspaper.links.size()==1 && newspaper.links.front().second.action==News::Citation);
    issue.contents=News::Sources;
    size_t source=0;
    for (;;) {
        draw();
        for (auto& [hit,request]:newspaper.links) {
            assert(request.action==News::Citation && request.row==source++);
            assert(hit.y>=66 && hit.y+hit.h<=686);
        }
        if (newspaper.forward.action==News::None) break;
        assert(newspaper.forward.action==News::Next && newspaper.forward.row==source);
        issue.offset=source;
    }
    assert(source==27 && newspaper.previous.action==News::Previous);
    auto listed=std::make_shared<Story>();
    listed->id=issue.brief()->sources.back();
    listed->title="Harbor report";
    listed->text="All clear.";
    issue.article=listed;
    draw();
    assert(newspaper.back.action==News::Back);
    assert(std::any_of(newspaper.links.begin(),newspaper.links.end(),[](const auto& link) {
        return link.first.contains({Key::Tap,470,725}) && link.second.action==News::Back;
    }));
    issue.offset=0;
    issue.contents=News::None;
    issue.article=std::make_shared<Story>();
    auto menuHas=[&](News action) {
        return std::any_of(newspaper.links.begin(),newspaper.links.end(),
            [&](const auto& link){return link.second.action==action;});
    };
    newspaper.menu({552,768},issue,true,false);
    assert(menuHas(News::ReadNext) && menuHas(News::Save));
    newspaper.menu({552,768},issue,true,true);
    assert(!menuHas(News::ReadNext) && !menuHas(News::Save) && !menuHas(News::Sources));
    assert(menuHas(News::Saved) && menuHas(News::Storage));
    issue.article.reset();
    issue.topic.reset();
    auto article=std::make_shared<Story>();
    article->id="47";
    article->title="Wind reports";
    for (int i=0;i<80;++i) article->text+="The wind has eased. ";
    article->text+="\n";
    while (article->text.size()<Archive::maxText) article->text+="w\n";
    issue.enterAtEnd=true;
    issue.contents=News::None;
    draw();
    issue.article=article;
    draw();
    assert(newspaper.page==0);
    auto first=pixels;
    auto current=newspaper.sheet(books::editionDefaults());
    assert(current && newspaper.sheet(books::editionDefaults())==current);
    auto standardPages=newspaper.layout.pages.size();
    newspaper.prepare();
    auto adjacent=newspaper.prepared;
    auto location=newspaper.anchor;
    auto links=newspaper.links.size();
    assert(newspaper.predict({552,768},issue,false));
    auto prediction=pixels;
    assert(newspaper.page==0 && newspaper.anchor==location && newspaper.links.size()==links);
    assert(adjacent && newspaper.turn(true));
    draw();
    assert(prediction==pixels);
    assert(newspaper.sheet(books::editionDefaults())==adjacent);
    assert(newspaper.turn(false));
    assert(newspaper.sheet(books::editionDefaults())==current);
    newspaper.prepare();
    assert(!newspaper.prepared && newspaper.turn(true));
    assert(newspaper.sheet(books::editionDefaults())==adjacent && newspaper.turn(false));
    clear();
    newspaper.draw({552,768},issue,books::editionDefaults(),false,true);
    assert(newspaper.layout.pages.size()<standardPages && !newspaper.prepared);
    assert(newspaper.sheet(books::editionDefaults())!=current);
    auto& lines=newspaper.layout.pages.front().lines;
    assert(lines.front().y<66 && lines.back().y>686);
    auto hidden=pixels;
    clear();
    newspaper.draw({552,768},issue,books::editionDefaults(),false,true,{true,true});
    checkRevealedText(hidden,pixels,66,686);
    draw();
    assert(first==pixels);
    // The repeated "w" paragraphs can produce identical frames on distinct
    // pages. Compare the actual anchor when reversing across a part.
    assert(standardPages>=2);
    auto beforeBoundary=newspaper.layout.pages[standardPages-2].start;
    size_t turns=0;
    while (!newspaper.anchor.section) {
        assert(++turns<64 && newspaper.turn(true));
        draw();
    }
    auto startOfPart=pixels;
    assert(turns>=2 && newspaper.turn({0,2},issue));
    draw();
    assert(newspaper.anchor==beforeBoundary && newspaper.page==standardPages-2);
    assert(newspaper.turn({3,2},issue));
    draw();
    assert(newspaper.anchor.section==1 && !newspaper.page && pixels==startOfPart);
    for (;turns;--turns) {
        assert(newspaper.turn(false));
        draw();
    }
    assert(first==pixels && !newspaper.turn(false));
}
#endif

static void exercisePaper(uint16_t port,const std::string& root) {
    std::string token;
    std::cin>>token;
    records["edition"]=evener::Hub{EDITION_HOST,8080,token}.stored();
    connected=true;
    width=FREEINK_DEVICE_X4 ? 480 : 552;
    int height=width==480 ? 800 : 768;
    pixels.assign(width*height/8,0);
    Desk desk({width,height},root,evener::Wire{port});
#if FREEINK_DEVICE_EEGO_A4
    // Service the same nonblocking input loop until the Edition worker
    // releases the route. Only the explicit stall checks leave it busy.
    auto settle=[&](Desk& app,int time) {
        auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        int before=networkPolls;
        bool changed=false;
        while (before==networkPolls) {
            assert(std::chrono::steady_clock::now()<deadline);
            app.pollNetwork();
            if (before!=networkPolls) break;
            changed |= app.tick(time);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return changed;
    };
    auto apply=[&](Desk& app,Input key,int time) {
        bool changed=app.input(key);
        if (!changed) changed=settle(app,time);
        assert(changed);
        app.draw();
    };
    auto press=[&](Input key) { apply(desk,key,2000); };
#else
    auto press=[&](Input key) {assert(desk.input(key));desk.draw();};
#endif
    desk.draw();
    openApp(press,1);
#if FREEINK_DEVICE_EEGO_A4
    assert(!desk.tick(2000) && settle(desk,2000));
#else
    assert(desk.tick(2000));
#endif
    desk.draw();
    assert(desk.reading());
    auto lead=pixels;
    press({Key::Down});
    assert(pixels!=lead);
    press({Key::Up});
    assert(pixels==lead);
#if FREEINK_DEVICE_EEGO_A4
    auto preview=[&](std::string name) {
        snapshot("a4-"+name);
    };
    preview("lead");
    press({Key::Tap,275,723});
    assert(desk.takeClear() && !desk.takeClear() && pixels==lead && desk.reading());
    press({Key::Confirm});
    assert(!desk.input({Key::Tap,52,330})); // Inbox with no card sync.
    std::string inbox;
    std::cin>>inbox;
    assert(inbox=="stalled");
    assert(!desk.tick(2000) && desk.tick(2250));
    desk.draw();
    assert(pixels!=lead);
    press({Key::Back});
    assert(pixels==lead);
    press({Key::Confirm});
    press({Key::Tap,52,180}); // Sections
    auto sections=pixels;
    Input transportRow{Key::Tap,450,590};
    auto stall=[&] {
        assert(!desk.input(transportRow));
        std::string signal;
        std::cin>>signal;
        assert(signal=="stalled");
    };
    desk.pollNetwork();
    int polls=networkPolls;
    stall();
    desk.pollNetwork();
    assert(networkPolls==polls);
    assert(!desk.tick(2050) && desk.tick(2300));
    desk.draw();
    preview("section-loading");
    auto sameRows=[&](int top,int bottom) {
        return std::equal(pixels.begin()+top*width/8,pixels.begin()+bottom*width/8,
                          sections.begin()+top*width/8);
    };
    auto sameList=[&] { return sameRows(evener::edition_ui::top,evener::edition_ui::footer); };
    assert(sameList() && pixels!=sections);
    assert(std::none_of(pixels.begin()+686*width/8,pixels.end(),[](uint8_t b){return b;}));
    auto waiting=pixels;
    assert(!desk.input(transportRow) && !desk.tick(2350));
    press({Key::Tap,480,30}); // Cancel
    desk.pollNetwork();
    assert(networkPolls==polls+1 && pixels==sections);
    auto complete=[&](int now) {
        auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(2);
        while (!desk.tick(now)) {
            assert(std::chrono::steady_clock::now()<deadline);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        desk.draw();
    };
    auto retry=[&] {
        assert(!desk.input(transportRow));
        complete(2400);
    };
    retry(); // Unavailable
    preview("section-retry");
    // Only the affected section's button changes inside the list. Its
    // original tap must take the reader into the requested section.
    constexpr int radius=evener::edition_ui::Brief::actionHeight/2;
    assert(sameRows(evener::edition_ui::top,transportRow.y-radius));
    assert(sameRows(transportRow.y+radius,evener::edition_ui::footer));
    assert(!sameList() && pixels!=waiting && !desk.reading());
    retry();
    assert(!sameList() && !desk.reading());
    preview("section-loaded");
    press({Key::Tap,76,120}); // First ranked cluster
    assert(desk.reading());
    auto cluster=pixels;
    press({Key::Confirm});
    press({Key::Tap,52,635}); // Sources
    auto credits=pixels;
    assert(!desk.reading());
    auto citation=[&] {
        assert(!desk.input({Key::Tap,52,120}));
    };
    citation();
    std::string signal;
    std::cin>>signal;
    assert(signal=="stalled");
    assert(!desk.tick(2420) && desk.tick(2680));
    desk.draw();
    press({Key::Tap,480,30});
    assert(pixels==credits);
    citation();
    complete(2690);
    assert(desk.reading() && pixels!=cluster);
    press({Key::Back});
    assert(!desk.reading() && pixels==credits);
    press({Key::Back});
    assert(pixels==cluster);
    press({Key::Back});
    press({Key::Back});
    assert(pixels==sections);
    stall();
    assert(!desk.tick(2700) && desk.tick(2950));
    desk.draw();
    expectSleep=true;
    press({Key::Power}); // The board may return if sleep fails.
    assert(!expectSleep && !desk.tick(3000));
    assert(pixels==sections);
    press({Key::Back});
    assert(pixels==lead);
    press({Key::Tap,431,30});
    assert(!desk.reading() && sampleMatches(lead));
    preview("edition-type");
    press({Key::Tap,436,640});
    assert(savedStyle("paperType").smooth && !savedStyle("paperType").heavier);
    press({Key::Tap,109,640});
    assert(savedStyle("paperType").smooth && savedStyle("paperType").heavier);
    press({Key::Tap,276,290});
    press({Key::Tap,450,360}); // Page
    press({Key::Tap,466,440}); // Wide margins
    assert(!sampleMatches(lead) && savedStyle("paperType").margin==2);
    press({Key::Tap,276,290}); // Classic
    assert(sampleMatches(lead) && savedStyle("paperType")==books::editionDefaults());
    press({Key::Tap,480,32});
    assert(desk.reading() && pixels==lead);
    press({Key::Confirm});
    press({Key::Tap,52,560}); // Sync
    press({Key::Tap,466,535}); // Off and every size fit on the first screen.
    assert(records["budget"]=="0");
    press({Key::Tap,55,465});
    assert(records["budget"]=="16");
    for (int i=0;i<160;++i) {
        desk.tick(3000+500*i);
        settle(desk,3000+500*i);
    }
    desk.draw();
    preview("sync");
    connected=false;
    evener::Archive card;
    assert(card.mount(root,evener::Hub::restore(records["edition"]),16));
    assert(card.completed && card.posts.size()==132 && card.paper);
    auto photo=card.image(card.paper->sections.at(8));
    assert(photo);
    records["immersive"]="1";
    {
        Desk quiet({width,height},root,evener::Wire{port});
        quiet.draw();
        auto read=[&](Input in) { assert(quiet.input(in)); quiet.draw(); };
        // The saved lead is collected by the same loop as a live read.
        // A Back key arriving before collection must leave us on Home.
        auto home=pixels;
        assert(!quiet.input({Key::Tap,130,490}));
        read({Key::Back});
        assert(pixels==home);
        settle(quiet,1000);
        openApp(read,1);
        assert(quiet.reading() && pixels!=lead);
        auto clean=pixels;
        read({Key::Tap,184,28});
        assert(pixels!=clean && pixels!=lead);
        checkRevealedText(clean,pixels,66,686);
        read({Key::Tap,250,410});
        assert(pixels==clean);
        read({Key::Tap,250,410}); // Reveal Aa
        read({Key::Tap,425,28});
        read({Key::Tap,450,360}); // Page
        read({Key::Tap,466,424}); // Wide sides
        read({Key::Tap,350,486}); // Normal top and bottom
        auto style=savedStyle("paperType");
        assert(style.margin==2 && style.verticalMargin==1 && !records.contains("bookType"));
        read({Key::Tap,276,290}); // Classic
        assert(savedStyle("paperType")==books::editionDefaults());
    }
    records.erase("immersive");
    {
        Desk syncing({width,height},root,evener::Wire{port});
        auto tap=[&](Input key) { assert(syncing.input(key)); syncing.draw(); };
        syncing.draw();
        openApp([&](Input key){ apply(syncing,key,1000); },1);
        connected=true;
        syncing.tick(2000);
        std::cin>>signal;
        assert(signal=="stalled");
        tap({Key::Down});
        assert(pixels!=lead);
        tap({Key::Up});
        assert(pixels==lead);
        tap({Key::Confirm});
        apply(syncing,{Key::Tap,52,560},2200); // Interrupt the blocked request via Sync.
        assert(!syncing.reading());
        connected=false;
    }
    Desk offline({width,height},root,evener::Wire{port});
    auto tap=[&](Input key) { apply(offline,key,81000); };
    offline.draw();
    openApp(tap,1);
    assert(pixels==lead);
    tap({Key::Confirm});
    tap({Key::Tap,52,330}); // Inbox
    auto firstBatch=pixels;
    preview("inbox");
    assert(!offline.input({Key::Up}));
    tap({Key::Tap,470,725}); // Next and the side keys follow the same measured pages.
    auto secondBatch=pixels;
    assert(secondBatch!=firstBatch);
    tap({Key::Up});
    assert(pixels==firstBatch);
    tap({Key::Down});
    assert(pixels==secondBatch);
    tap({Key::Tap,70,725});
    assert(pixels==firstBatch);
    tap({Key::Tap,510,32});
    tap({Key::Tap,52,406}); // Feeds
    auto directory=pixels;
    tap({Key::Tap,72,112});
    auto feed=pixels;
    assert(feed!=directory);
    tap({Key::Down});
    auto later=pixels;
    assert(later!=feed);
    tap({Key::Tap,72,180});
    assert(offline.reading());
    tap({Key::Back});
    assert(!offline.reading() && pixels==later);
    tap({Key::Tap,55,31});
    assert(pixels==directory);
    tap({Key::Tap,72,112});
    assert(pixels==feed);
    tap({Key::Back});
    assert(pixels==directory);
    tap({Key::Tap,510,32});
    tap({Key::Tap,52,250}); // Stories
    assert(!offline.reading());
    preview("stories");
    selectRow(tap,0);
    assert(offline.reading() && pixels!=lead);
    auto story=pixels;
    preview("story");
    tap({Key::Confirm});
    preview("story-menu");
    tap({Key::Tap,52,635}); // Sources
    assert(!offline.reading());
    auto sourceList=pixels;
    preview("story-sources");
    tap({Key::Tap,52,120}); // first listed citation
    assert(offline.reading() && pixels!=story);
    preview("source");
    tap({Key::Confirm});
    tap({Key::Tap,52,635}); // mark just this source
    assert(!offline.reading() && pixels==sourceList);
    tap({Key::Back});
    assert(pixels==story);
    tap({Key::Back});
    tap({Key::Back});
    assert(offline.reading());
    std::vector<uint8_t> last;
    for (int i=0;i<10 && offline.reading();++i) {
        last=pixels;
        tap({Key::Down});
    }
    assert(!offline.reading());
    preview("sections");
    auto first=pixels;
    tap({Key::Up});
    assert(offline.reading() && pixels==last);
    tap({Key::Down});
    assert(pixels==first);
    tap({Key::Down});
    preview("sections-2");
    auto second=pixels;
    tap({Key::Tap,40,120}); // Arts and letters
    assert(!offline.reading());
    preview("arts");
    tap({Key::Tap,48,530}); // the third story has multiple pages
    assert(offline.reading());
    tap({Key::Down});
    auto continued=pixels;
    tap({Key::SwipeRight});
    assert(offline.reading() && pixels!=continued);
    tap({Key::SwipeLeft});
    assert(offline.reading() && pixels==continued);
    tap({Key::Back});
    assert(!offline.reading());
    tap({Key::Tap,405,32}); // Full view
    assert(offline.reading() && pixels==continued);
    tap({Key::Back});
    tap({Key::Back});
    assert(pixels==second);
    tap({Key::Up});
    assert(pixels==first);
    tap({Key::Tap,450,590}); // The entire brief opens the same story list.
    assert(!offline.reading());
    tap({Key::Tap,405,32}); // Full view starts with the first story.
    auto full=pixels;
    assert(offline.reading());
    preview("full");
    tap({Key::Back});
    assert(!offline.reading());
    auto transport=pixels;
    preview("transport");
    tap({Key::Tap,72,120});
    assert(offline.reading() && pixels==full);
    tap({Key::Tap,140,326}); // linked harbor master citation
    assert(offline.reading() && pixels!=full);
    preview("citation");
    tap({Key::Back});
    assert(offline.reading() && pixels==full);
    tap({Key::Tap,510,32});
    tap({Key::Tap,52,635});
    auto clusterSources=pixels;
    tap({Key::Tap,95,120});
    assert(offline.reading() && pixels!=full);
    tap({Key::Tap,58,29}); // Sources
    assert(!offline.reading() && pixels==clusterSources);
    tap({Key::Tap,58,29}); // Story
    assert(offline.reading() && pixels==full);
    tap({Key::Down});
    auto nextStory=pixels;
    assert(offline.reading() && pixels!=full);
    tap({Key::Down});
    preview("post");
    assert(offline.reading() && pixels!=nextStory);
    auto post=pixels;
    // The footer crosses from a standalone post back into the cluster.
    // Both turns can need a card read before the passage is visible.
    tap({Key::Tap,77,720});
    assert(offline.reading() && pixels==nextStory);
    tap({Key::Down});
    assert(offline.reading() && pixels==post);
    tap({Key::Down});
    assert(!offline.reading());
    // Full view now points at the last article. Only the selection rail moves.
    auto selected=[&](const auto& page,int y) { return page[y*width/8] & (128>>5); };
    assert(selected(transport,130) && !selected(pixels,130));
    int lastMark=height-1;
    while (lastMark>0 && !selected(pixels,lastMark)) --lastMark;
    assert(lastMark>height/2 && lastMark<686 && !selected(transport,lastMark));
    for (int y=0;y<height;++y) {
        int start=y*width/8;
        assert(std::equal(pixels.begin()+start+2,pixels.begin()+start+width/8,transport.begin()+start+2));
    }
    tap({Key::Tap,80,lastMark-12});
    assert(offline.reading() && pixels==post);
    tap({Key::Tap,431,30}); // Aa
    assert(!offline.reading());
    preview("post-type");
    tap({Key::Tap,340,484}); // Literata
    assert(savedStyle("paperType").font=="Literata");
    tap({Key::Back});
    assert(offline.reading() && pixels!=post);
    assert(records.contains("paperType") && !records.contains("bookType"));
    connected=true;
    for (int i=0;i<160;++i) {
        offline.tick(90000+500*i);
        settle(offline,90000+500*i);
    }
#else
    press({Key::Confirm});
    selectRow(press,3);
    assert(!desk.reading());
    selectRow(press,0);
    assert(desk.reading() && pixels!=lead);
    auto story=pixels;
    press({Key::Confirm});
    selectRow(press,1);
    assert(desk.reading() && pixels!=story);
    press({Key::Confirm});
    selectRow(press,3);
    assert(desk.reading());
#endif
}

#if FREEINK_DEVICE_EEGO_A4
static void checkSessionLists() {
    using namespace evener;
    width=552;
    Canvas panel{width,768};
    // The grip can land partway through a title. Never print just its
    // descenders or the top of a line next to the grip.
    pixels.assign(width*768/8,0);
    settings_ui::Proof proof{panel,Theme::DiamondAge,100,240};
    auto blank=pixels;
    proof.text(Sans(26),30,104,"Reading",300);
    proof.text(Sans(26),30,239,"Reading",300);
    assert(pixels==blank);
    proof.text(Sans(26),30,160,"Reading",300);
    assert(pixels!=blank);
    for (auto theme:{Theme::SnowCrash,Theme::DiamondAge}) {
        panel.theme=theme;
        ReadingDesk desk;
        Home::RecentBook recent;
        recent.remember(desk.book);
        Home home{&recent,&desk.issue,&desk.hub,"Online",{},false,true};
        {
            Manuscript press;
            using Part=Manuscript::Part;
            auto id=std::to_string(int(theme));
            press.open("Meet at the pier by nine. Pack the red sail. Leave before the tide turns.",1024);
            auto render=[&](const std::string& name="") {
                pixels.assign(width*768/8,0);
                press.draw(panel,"Reply");
                if (!name.empty()) snapshot("552press-"+name+"-"+id);
            };
            auto tap=[&](Part item,int value=-1) {
                for (auto hit:press.hits) if (hit.part==item && (value<0 || hit.value==value)) {
                    auto result=press.touch(hit.x+hit.w/2,hit.y+hit.h/2);
                    assert(result==Manuscript::Changed);
                    render();
                    return;
                }
                assert(false && "Missing press control");
            };
            render();
            tap(Part::Tab,Manuscript::Words);
            render("words");
            // Reading the proof is a second way into a word, even when
            // its loose piece is on the next tray.
            assert(press.touch(85,Manuscript::foot-95)==Manuscript::Changed);
            assert(press.rewriting);
            assert(press.back()==Manuscript::Changed);
            render();
            tap(Part::Piece,press.lifted);
            tap(Part::Piece,8);
            render("lift");
            tap(Part::Rewrite);
            render("rewrite");
            tap(Part::Clear);
            for (char key:std::string("blue")) tap(Part::Key,key);
            tap(Part::Join);
            assert(press.text=="Meet at the pier by nine. Pack the blue sail. Leave before the tide turns.");
            tap(Part::Tab,Manuscript::Sentences);
            tap(Part::Piece,1);
            tap(Part::Piece,0);
            render("sentences");
            assert(press.text=="Pack the blue sail. Meet at the pier by nine. Leave before the tide turns.");
            tap(Part::Undo);
            tap(Part::Undo);
            assert(press.text=="Meet at the pier by nine. Pack the red sail. Leave before the tide turns.");
            Contact pull;
            pull.update(1,{Key::Tap,160,220});
            pull.update(1,{Key::Tap,160,154});
            auto drop=pull.update(0,{});
            assert(press.touch(drop.x,drop.y,drop.releaseX,drop.releaseY)==Manuscript::Changed);
            assert(press.text.starts_with("Pack the red sail. Meet at the pier by nine."));
            render();
            tap(Part::Tab,Manuscript::Words);
            tap(Part::Piece,2);
            tap(Part::Add);
            tap(Part::Key,'a');
            tap(Part::Join);
            assert(press.text.starts_with("Pack the a red sail."));
            tap(Part::Undo);
            assert(press.text.starts_with("Pack the red sail."));
            // A lifted word must be reachable in the proof even after
            // printable lines wider than the tray.
            auto longWord=std::string(60,'W')+" ";
            press.open(longWord+longWord+longWord+longWord+"target",1024);
            press.set(Manuscript::Words);
            render();
            tap(Part::Piece,4);
            tap(Part::Proof,4);
            assert(press.fragment=="target");
        }
        {
            auto calls=sampleWork();
            calls.address="100.64.9.10:9180";
            Patchbay patch;
            patch.load({calls.address,"100.64.9.11:9180","100.64.9.12:9180"});
            enum class Port {Reel,Live,Line,Socket,Hubs,PairHub,Reader,Listen,Evener,Network,SwitchHub,ForgetHub,RemoveHub};
            auto paintLines=[&] {
                pixels.assign(width*768/8,0);
                patch.draw<Port>(panel,calls,true,false,{},[](auto...){});
            };
            paintLines();
            assert(patch.browse(-1));
            paintLines();
            assert(patch.tuned==calls.sessions.back().ref);
            assert(patch.browse(1));
            paintLines();
            assert(patch.tuned==calls.sessions.front().ref);
            snapshot("552reel-"+std::to_string(int(theme)));
            calls.sessions.resize(2);
            paintLines();
            assert(patch.browse(1));
            paintLines();
            assert(patch.tuned==calls.sessions.back().ref);
        }
        pixels.assign(width*768/8,0);
        std::vector<Hit> hits;
        std::map<Destination,Hit> areas;
        home.render([&](auto& face,int x,int y,const auto& label,int w){panel.text(face,x,y,label,w);},
                    panel,[&](Destination to,int x,int y,int w,int h) {
            for (const auto& prior:hits)
                assert(x>=prior.x+prior.w || y>=prior.y+prior.h || x+w<=prior.x || y+h<=prior.y);
            if (to==Destination::Library || to==Destination::Sections || to==Destination::Projects)
                assert(w>=100 && h>=80);
            hits.push_back({x,y,w,h,{}});
            areas.insert({to,hits.back()});
        });
        assert(areas.size()==8);
        auto lands=[&](Destination to,int x,int y){return areas.at(to).contains({Key::Tap,x,y});};
        if (theme==Theme::SnowCrash) {
            assert(lands(Destination::Edition,126,501) && lands(Destination::Evener,400,501));
            assert(lands(Destination::Sections,126,635) && lands(Destination::Projects,400,635));
        } else {
            assert(lands(Destination::Books,90,281) && lands(Destination::Edition,130,400));
            assert(lands(Destination::Projects,440,553));
        }
        // Pulling the split to an edge must reveal the matching Home
        // rendering without turning the preview into app launch targets.
        auto launcher=pixels;
        enum class Choice { Compare,ChooseTheme };
        auto prove=[&](int y) {
            std::vector<Hit> cells;
            pixels.assign(width*768/8,0);
            settings_ui::themes<Choice>(panel,[&](Choice item,int x,int top,int w,int h,int=0) {
                for (auto& b:cells) assert(x+w<=b.x || b.x+b.w<=x || top+h<=b.y || b.y+b.h<=top);
                assert((item==Choice::Compare)==(top<settings_ui::proofEnd));
                cells.push_back({x,top,w,h,{}});
            },home,y);
            assert(cells.size()==3);
        };
        prove(theme==Theme::SnowCrash ? settings_ui::proofEnd : nav::bar);
        assert(std::equal(launcher.begin(),launcher.begin()+width*450/8,pixels.begin()+width*nav::bar/8));
        prove(settings_ui::proofMiddle);
        snapshot("552themes-paper-"+std::to_string(int(theme)));
        pixels=launcher;
        settings_ui::switcherTab(panel,true);
        snapshot("552theme-home-"+std::to_string(int(theme)));
        if (theme==Theme::SnowCrash) {
            snapshot("552home-active");
            auto shelf=sampleShelf();
            shelf.icons=true;
            books::Publication plates;
            assert(plates.open("build-host/illustrations/plates0.epub"));
            auto cover=books::Cover::read(plates,plates.jacket());
            // The 639 by 749 plate reaches the column limit before the height limit.
            assert(cover && cover->width==books::Cover::maxWidth);
            assert(cover->rows==749*cover->width/639 && cover->rows<=books::Cover::height);
            shelf.rows[2].title=plates.title;
            shelf.rows[2].cover=cover;
            plates.cover="missing.jpg";
            assert(!books::Cover::read(plates,plates.jacket()));
            pixels.assign(width*768/8,0);
            nav::heading(panel,"Home","Books");
            std::vector<Hit> grid;
            books::Finder::draw(panel,shelf,[&](books::Op op,int x,int y,int w,int h,size_t i) {
                if (op!=books::Op::Select) return;
                assert(i==grid.size() && y+h<=686);
                grid.push_back({x,y,w,h,{}});
            });
            assert(grid.size()==6);
            for (int i=0;i<6;++i)
                assert(grid[i].contains({Key::Tap,92+184*(i%3),244+270*(i/3)}));
            snapshot("finder-grid-a4");
        }
        if (theme==Theme::DiamondAge) {
            pixels.assign(width*768/8,0);
            Newspaper paper;
            paper.draw(panel,desk.issue,books::editionDefaults(),false);
            settings_ui::switcherTab(panel);
            snapshot("press-a4");
            enum class Control { Sky,Reveal,Home,Settings,Books,Edition,Evener,Peek };
            auto page=pixels;
            for (int id:{1,2}) {
                panel.theme=Theme(id);
                pixels=page;
                std::vector<Hit> switches;
                auto region=[&](auto,int x,int y,int w,int h) {
                    for (const auto& b:switches)
                        assert(x+w<=b.x || y+h<=b.y || b.x+b.w<=x || b.y+b.h<=y);
                    switches.push_back({x,y,w,h,{}});
                };
                std::vector<Shortcut> links;
                ThumbIndex thumb;
                auto unfold=[&]{ settings_ui::switcher<Control>(panel,region,65,35,Control::Edition,home,
                    [&](Shortcut link,int x,int y,int w,int h) {
                        links.push_back(link);
                        region(link,x,y,w,h);
                    },thumb); };
                unfold();
                if (id==1) assert(links.size()==4 && links.front().ref=="charts");
                else assert(links.size()==3 && links[1].to==Destination::Sections);
                snapshot("552paper-switch-"+std::to_string(id));
                links.clear();
                switches.clear();
                auto work=sampleWork();
                auto saved=home.reading;
                if (id==1) home.reading=&work;
                thumb.pull(id==1 ? 319 : 660);
                unfold();
                assert(thumb.open && !links.empty());
                if (id==1) assert(links.front().ref==work.sessions[1].ref);
                else assert(links.front().news.action==News::Topic && links.front().news.row==3);
                snapshot("552peek-"+std::to_string(id));
                if (id==1) {
                    auto ref=links.front().ref;
                    std::swap(work.sessions[1],work.sessions[3]);
                    switches.clear();
                    links.clear();
                    unfold();
                    assert(links.front().ref==ref && thumb.at==3);
                    work.sessions[3].offline=true;
                    switches.clear();
                    links.clear();
                    unfold();
                    assert(!thumb.open && links.front().ref!=ref);
                }
                home.reading=saved;
                books::Library railway;
                railway.catalog("",{});
                auto start=railway.act({books::Op::Sample});
                auto savedPlace=railway.progress();
                assert(start.sheet && start.pages>1);
                home.volume=&start;
                auto preview=[&] {
                    auto sample=railway.act(thumb.inspect());
                    assert(sample.sample && sample.sheet==start.sheet && sample.page==start.page);
                    assert(sample.sample->illustrated || !sample.sample->text.empty());
                    if (thumb.minis) assert(sample.sample->minis.size()==start.pages);
                    else assert(!sample.sample->ink.empty());
                    assert(savedPlace==railway.progress());
                    home.volume=&sample;
                    switches.clear();
                    links.clear();
                    unfold();
                    if (!thumb.minis) snapshot("552chapter-"+std::to_string(id)+"-"+std::to_string(sample.sample->page));
                    home.volume=&start;
                    return sample.sample->page;
                };
                thumb.touch(80,ThumbIndex::tabs+24);
                assert(preview()==start.page);
                thumb.touch(75,ThumbIndex::bottom-28);
                assert(thumb.inspect().op==books::Op::Minis && preview()==start.page);
                snapshot("552minis-"+std::to_string(id));
                assert(!thumb.commitPage(370,320));
                thumb.touch(370,320);
                assert(thumb.inspect().op==books::Op::Inspect && preview()==2);
                assert(thumb.lift(80,ThumbIndex::tabs+29,ThumbIndex::bottom-1));
                assert(preview()==start.pages-1 && thumb.at==int(start.pages-1));
                assert(thumb.commitPage(50,300) && !thumb.commitPage(510,300));
                pixels.assign(width*768/8,0);
                settings_ui::macConnection(panel,&work,home.issue);
                snapshot("552connection-"+std::to_string(id));
                auto sought=railway.act({books::Op::Seek,size_t(thumb.at)});
                assert(sought.page==start.pages-1 && savedPlace!=railway.progress());
                auto back=railway.act({books::Op::Return});
                assert(back.page==start.page && savedPlace==railway.progress());
                railway.release();
                railway.catalog("",{},books::Format{4,2,2});
                auto large=railway.act({books::Op::Sample});
                assert(large.pages>3);
                thumb.previewPage(0,large.pages);
                auto group=railway.act(thumb.inspect());
                assert(group.sample->minis.size()==std::min<size_t>(6,large.pages));
                home.volume=&group;
                switches.clear();
                links.clear();
                unfold();
                snapshot("552grid-"+std::to_string(id));
                if (large.pages>6) {
                    assert(thumb.turn(1) && thumb.at==6);
                    auto more=railway.act(thumb.inspect());
                    assert(more.sample->minis.size()==std::min<size_t>(6,large.pages-6));
                    assert(thumb.turn(-1) && thumb.at==0);
                }
                thumb.touch(84,220);
                auto enlarged=railway.act(thumb.inspect());
                assert(!thumb.minis && enlarged.sample->page==0 && !enlarged.sample->ink.empty());
                home.volume=&enlarged;
                switches.clear();
                links.clear();
                unfold();
                snapshot("552enlarged-"+std::to_string(id));
                home.volume=nullptr;
            }
            assert(std::any_of(paper.links.begin(),paper.links.end(),[](auto& link) {
                return link.second.action==News::Topics && link.first.contains({Key::Tap,449,202});
            }));
            pixels.assign(width*768/8,0);
            Issue index=desk.issue;
            index.contents=News::Index;
            paper.draw(panel,index,books::editionDefaults(),false);
            snapshot("552section-index");
            assert(std::any_of(paper.links.begin(),paper.links.end(),[](auto& link) {
                return link.second.action==News::JumpBrief && link.second.row==0 &&
                       link.first.contains({Key::Tap,536,98});
            }));
            pixels.assign(width*768/8,0);
            paper.draw(panel,desk.issue,books::editionDefaults(),false,true);
            assert(!paper.imageHeight);
            assert(paper.links.empty());
        }
    }
    for (auto section:{Operation::Live,Operation::Projects}) {
        auto state=sampleList(section);
        if (section==Operation::Live) {
            pixels.assign(width*768/8,0);
            nav::waiting(panel,"Opening conversation…");
            auto header=pixels;
            sessionPreview(panel,state.sessions[1]);
            assert(header!=pixels);
            assert(std::equal(header.begin(),header.begin()+nav::bar*width/8,pixels.begin()));
            snapshot("a4-conversation-opening");
            pixels.assign(width*768/8,0);
            panel.theme=Theme::SnowCrash;
            SessionList list{state,true,true,0,{}};
            std::map<Operation,Hit> controls;
            list.draw(panel,[&](auto& face,int x,int y,const auto& s,int w){panel.text(face,x,y,s,w);},
                [&](int x,int y,int w,int h,evener::Request req){controls.emplace(req.op,Hit{x,y,w,h,{}});});
            snapshot("console-a4");
            assert(controls.at(Operation::Working).contains({Key::Tap,287,140}));
            assert(controls.at(Operation::Open).y>=controls.at(Operation::Working).y+controls.at(Operation::Working).h);
            auto work=sampleWork();
            auto order=work.projectOrder();
            assert(order[0]==0 && order[2]==1);
            assert(work.sessions[0].sameProject(work.sessions[order[1]]));
            for (bool grouped:{false,true}) {
                pixels.assign(width*768/8,0);
                work.byProject=grouped;
                std::vector<Hit> cells;
                SessionList view{work,true,true,0,{}};
                size_t row=0;
                std::vector<std::string> stops;
                view.draw(panel,[&](auto& face,int x,int y,const auto& s,int w){panel.text(face,x,y,s,w);},
                    [&](int x,int y,int w,int h,evener::Request req){
                        for (const auto& b:cells) assert(x+w<=b.x || y+h<=b.y || b.x+b.w<=x || b.y+b.h<=y);
                        cells.push_back({x,y,w,h,{}});
                        if (req.op==Operation::Locate) {
                            // The moving grip must contrast in both polarities,
                            // clear of the 44-pixel frontlight strip.
                            int mid=(x+width-44)/2;
                            int changes=0;
                            for (int j=y+5;j<y+h-5;++j) {
                                int cell=(j*width+mid)/8;
                                if ((pixels[cell]^pixels[cell-width/8]) & (128>>(mid%8))) ++changes;
                            }
                            assert(changes>=2);
                            stops.push_back(req.ref);
                        }
                        if (req.op==Operation::Open) {
                            assert(req.ref==work.sessions[grouped ? order[row] : row].ref);
                            ++row;
                        }
                    });
                assert(row>=3);
                assert(stops.size()==work.sessions.size());
                for (size_t i=0;i<stops.size();++i)
                    assert(stops[i]==work.sessions[grouped ? order[i] : i].ref);
                snapshot(grouped ? "grouped-a4" : "work-a4");
            }
            // A short queue has room to read beyond one line of preview.
            auto single=work;
            single.sessions={work.sessions[1]};
            single.section=Operation::Working;
            single.byProject=false;
            single.sessions[0].activity={};
            auto singleStrip=[&](const char* summary) {
                single.sessions[0].preview=summary;
                pixels.assign(width*768/8,0);
                int extent=0;
                SessionList lane{single,true,true,0,{}};
                lane.draw(panel,[&](auto& face,int x,int y,const auto& s,int w){panel.text(face,x,y,s,w);},
                    [&](int,int,int w,int h,evener::Request req) {
                        assert(req.op!=Operation::Locate);
                        if (req.op==Operation::Open) {
                            assert(w==width);
                            extent=h;
                        }
                    });
                return extent;
            };
            int shortStrip=singleStrip("Last ferry at nine.");
            assert(singleStrip("Moved the last ferry to nine so passengers on the late train have time to reach the pier.")>shortStrip);
            snapshot("deck-preview-a4");
            auto projects=sampleList(Operation::Projects);
            pixels.assign(width*768/8,0);
            SessionList rack{projects,true,true,0,{}};
            auto summary=rack.row(1,369,ui::title(Theme::SnowCrash,SessionList::title));
            assert(nav::measure(Sans(SessionList::label,true),summary.preview)<=369);
            std::vector<std::string> positions;
            rack.draw(panel,[&](auto& face,int x,int y,const auto& s,int w){panel.text(face,x,y,s,w);},
                [&](int,int,int,int,evener::Request req) {
                    if (req.op==Operation::Locate) positions.push_back(req.ref);
                });
            assert(positions.size()==projects.projects.size() && positions.back()==projects.projects.back().key);
            snapshot("deck-projects-a4");
            panel.theme=Theme::DiamondAge;
        }
        auto op=section==Operation::Live ? Operation::Open : Operation::Project;
        unsigned index=0;
        do {
            pixels.assign(width*768/8,0);
            std::vector<int> heights;
            std::string next;
            SessionList list{state,true,true,0,{}};
            list.draw(panel,[&](auto& face,int x,int y,const auto& value,int w) {
                panel.text(face,x,y,value,w);
            },[&](int,int y,int w,int h,evener::Request request) {
                if (request.op==Operation::Next) next=request.ref;
                if (request.op!=op) return;
                assert(request.ref==std::to_string(index++) && w==width && y+h<=695);
                heights.push_back(h);
            });
            assert(!heights.empty());
            if (state.listAnchor.empty()) {
                snapshot(section==Operation::Live ? "a4-live-rows" : "a4-project-rows");
                assert(heights.size()>=4 && heights[1]>heights[0]);
                if (section==Operation::Live) assert(heights[2]<heights[0]);
            }
            state.listAnchor=next;
        } while (!state.listAnchor.empty());
        assert(index==12);
    }
}

static void checkInk() {
    using namespace books;
    for (auto face:readingFaces) {
        Format f;
        f.font=face;
        Library book;
        book.catalog("",{},f);
        book.act({Op::Sample});
        auto plain=book.act({Op::Next});
        assert(plain.sheet && plain.sheet->gray.empty());
        book.act({Op::Type});
        auto smooth=book.act({Op::Smooth,1});
        assert(smooth.format.smooth && smooth.page==plain.page && smooth.pages==plain.pages);
        assert(smooth.sheet->ink==plain.sheet->ink);
        auto& mask=smooth.sheet->gray;
        assert(mask.size()==plain.sheet->ink.size());
        assert(std::count_if(mask.begin(),mask.end(),[](uint8_t b){return b!=0;})>200);
        auto darker=book.act({Op::Weight,1});
        assert(darker.sheet->ink!=plain.sheet->ink && darker.sheet->gray!=mask);
        assert(darker.format.heavier && darker.format.smooth);
        Library reopened;
        assert(reopened.catalog("",book.progress()).format==darker.format);
        auto display=darker.format;
        display.darkText=true;
        assert(reopened.catalog("",book.progress(),Format{.darkText=true}).format==display);
        for (bool edition:{false,true}) for (size_t n=0;n<3;++n) {
            auto preset=adjusted(display,{Op::Preset,n},edition);
            assert(adjusted(preset,{Op::Smooth,1},edition).darkText);
        }
    }
}

static void checkRollingPages() {
    using namespace books;
    const std::string root="build-host/illustrations/window";
    std::filesystem::remove_all(root+"/.distraction");
    std::filesystem::create_directories(root);
    std::filesystem::copy_file("build-host/illustrations/plates0.epub",root+"/plates.epub",
                               std::filesystem::copy_options::overwrite_existing);
    Library reader,reference;
    auto open=[&](Library& lib) {
        lib.catalog(root,{},Format{.smooth=true},true);
        return lib.act({Op::Select,0});
    };
    auto start=open(reader);
    open(reference);
    assert(start.pages==1 && start.sections==7 && start.section==0 && start.sheet);
    auto saved=reader.progress();
    reader.prepare(true);
    assert(!reader.prediction().sheet);
    reader.prepare();
    auto ready=reader.prediction();
    assert(ready.sheet && ready.section==2);
    while (reader.flushPicture()) {}
    static unsigned rows;
    rows=0;
    auto interrupt=[] { return ++rows>=80; };
    assert(!reader.prepareAhead(2,interrupt) && rows>=80);
    assert(!reader.flushPicture() && reader.prediction().sheet==ready.sheet && reader.progress()==saved);
    assert(reader.prepareAhead(2) && reader.prepareAhead(3));
    assert(!reader.prepareAhead(4) && reader.progress()==saved);
    for (size_t section:{2,3,4}) {
        auto next=reader.prediction();
        auto wanted=reference.act({Op::Next});
        assert(next.sheet && next.section==section && next.chapter==wanted.chapter);
        assert(next.sheet->ink==wanted.sheet->ink && next.sheet->gray==wanted.sheet->gray);
        auto actual=reader.act({Op::Next});
        assert(reader.cached() && actual.sheet==next.sheet && reader.progress()==reference.progress());
    }
    assert(!reader.prediction().sheet);
    auto back=reader.act({Op::Previous});
    assert(reader.cached() && back.section==3);
    reader.prepare();
    auto hit=reader.prediction();
    assert(hit.section==4 && hit.sheet);
    reader.act({Op::Next});
    reader.act({Op::ToggleMark});
    reader.act({Op::Previous});
    reader.prepare();
    assert(reader.prediction().marked);
    bool steps[]={true,true,false};
    auto burst=reader.act({Op::Next},steps);
    assert(burst.section==4 && burst.marked);
    reader.prepare();
    reader.act({Op::Type});
    reader.act({Op::Smooth,0});
    reader.act({Op::Read});
    assert(!reader.prediction().sheet);
    reader.prepare();
    auto mono=reader.prediction();
    assert(mono.sheet && mono.sheet->gray.empty());
    reader.act({Op::Next});
    reader.prepare();
    auto last=reader.prediction();
    assert(last.section==6 && !last.next);
    reader.act({Op::Next});
    assert(!reader.prepareAhead(1) && !reader.prediction().sheet);
    reader.release();
    assert(!reader.prediction().sheet);
}

static void exercisePrediction() {
    width=552;
    pixels.assign(width*768/8,0);
    mounted=false;
    std::vector<uint8_t> day,dayEdges;
    using a4::Waveform;
    for (bool immersive:{false,true}) for (auto mode:{Waveform::DirectGray,Waveform::DarkText,
            Waveform::DeepInk,Waveform::DarkDeep,Waveform::DirectBlack}) {
        bool night=mode==Waveform::DirectBlack;
        records.clear();
        records["waveform"]=std::to_string(int(mode));
        records["immersive"]=immersive ? "1" : "0";
        auto type=books::Format{};
        type.smooth=true;
        auto saved=books::ReadingSettings(type);
        records["bookType"]=std::string(reinterpret_cast<const char*>(&saved),sizeof(saved));
        Desk reader({width,768},"");
        auto press=[&](Input key) { assert(reader.input(key)); reader.draw(); };
        reader.draw();
        openApp(press,0);
        selectRow(press,0);
        auto current=pixels, gray=overlay;
        auto progress=records;
        assert(!gray.empty() && reader.paging());
        reader.prepareTurn();
        assert(reader.drawPrediction());
        auto expected=pixels, edges=overlay;
        assert(expected!=current && records==progress);
        if (night) {
            if (!immersive) {
                snapshot("night-book");
                std::ofstream out(renderFolder/"night-book.pgm",std::ios::binary);
                out << "P5\n552 768\n255\n";
                for (size_t i=0;i<pixels.size();++i)
                    for (int bit=128;bit;bit>>=1)
                        out.put(char(overlay[i]&bit ? 144 : pixels[i]&bit ? 0 : 255));
                assert(out);
            }
            assert(edges==dayEdges);
            for (size_t i=0;i<day.size();++i) assert((expected[i]^day[i])==255);
        } else if (mode==Waveform::DirectGray) {
            day=expected;
            dayEdges=edges;
        } else {
            assert(expected==day);
            assert((edges!=dayEdges)==(mode==Waveform::DarkText || mode==Waveform::DarkDeep));
        }
        // The staged second page has a Previous target. The visible first page does not.
        assert(!reader.input({Key::Tap,18,400}));
        reader.draw();
        assert(pixels==current && overlay==gray);
        press({Key::Down});
        assert(pixels==expected && overlay==edges);
        reader.prepareTurn();
        reader.drawPrediction();
        press({Key::Up});
        assert(pixels==current && overlay==gray);
        press({Key::Confirm});
        assert(!reader.drawPrediction());
    }
}

static void checkHubSockets() {
    using namespace evener;
    records.clear();
    width=552;
    pixels.assign(width*768/8,0);
    connected=false;
    Hubs saved;
    for (int i=4;i>0;--i) assert(saved.pair({"100.64.6."+std::to_string(i),9180,"example"}));
    records["hub"]=saved.stored();
    Desk reader({width,768},"");
    reader.draw();
    auto press=[&](Input key) { assert(reader.input(key)); reader.draw(); };
    press({Key::Tap,100,714});
    press({Key::Tap,360,550});
    snapshot("552hubs");
    press({Key::Tap,207,272});
    snapshot("552hub-target");
    auto preview=pixels;
    Contact edge;
    edge.update(1,{Key::Tap,19,246});
    assert(!reader.input(edge.update(1,{Key::Tap,23,169})));
    assert(!reader.input(edge.update(0,{})));
    reader.draw();
    assert(pixels==preview && records.at("hub")==saved.stored());
    writable=false;
    press({Key::Tap,465,711});
    writable=true;
    assert(records.at("hub")==saved.stored());
    press({Key::Tap,108,710});
    snapshot("552forget-hub");
    press({Key::Tap,100,704});
    assert(records.at("hub")==saved.stored());
    press({Key::Tap,207,272});
    press({Key::Tap,107,714});
    press({Key::Tap,435,714});
    assert(saved.forget("100.64.6.2:9180") && records.at("hub")==saved.stored());
    press({Key::Down});
    press({Key::Tap,429,711});
    assert(saved.select("100.64.6.3:9180") && records.at("hub")==saved.stored());
}

static void exerciseBooks() {
    using books::Op;
    width=552;
    constexpr int height=768;
    pixels.assign(width*height/8,0);
    records.clear();
    mounted=false;
    for (int id:{1,2}) {
        records["theme"]=std::to_string(id);
        Desk reader({width,height},"");
        reader.draw();
        auto press=[&](Input key) { assert(reader.input(key)); reader.draw(); };
        openApp(press,0);
        selectRow(press,0);
        auto original=pixels;
        auto saved=records;
        press({Key::Tap,276,15});
        press({Key::Tap,77,683});
        press({Key::Tap,480,640});
        assert(!reader.paging() && saved==records);
        snapshot("552fan-"+std::to_string(id));
        press({Key::Tap,148,300});
        assert(reader.paging() && pixels!=original);
        press({Key::Tap,55,30});
        assert(pixels==original);
        records.clear();
    }
    {
        using books::Op;
        books::Library library;
        library.catalog("",{},books::Format{4,2,2});
        library.act({Op::Sample});
        library.act({Op::ToggleMark});
        library.act({Op::Next});
        library.act({Op::ToggleMark});
        library.act({Op::Preset,0});
        library.act({Op::Size,3});
        library.act({Op::Seek,0});
        records["books"]=library.progress();
        auto marks=library.act({Op::ToggleMark});
        assert(marks.removingMark && marks.rows.size()==2);
        Desk chooser({width,height},"");
        chooser.draw();
        auto tap=[&](Input key){assert(chooser.input(key)); chooser.draw();};
        openApp(tap,0);
        selectRow(tap,0);
        auto page=pixels;
        tap({Key::Tap,365,32});
        assert(!chooser.reading() && pixels!=page);
        tap({Key::Back});
        assert(chooser.reading() && pixels==page);
        tap({Key::Tap,365,32});
        selectRow(tap,0);
        assert(chooser.reading());
        books::Library saved;
        saved.catalog("",records.at("books"));
        saved.act({Op::Sample});
        auto remaining=saved.act({Op::Marks});
        assert(remaining.rows.size()==1 && remaining.rows.front().detail==marks.rows[1].detail);
        records.clear();
    }
    Desk reader({width,height},"");
    reader.draw();
    auto press=[&](Input key) { assert(reader.input(key)); reader.draw(); };
    auto row=[&](int n) { selectRow(press,n); };
    openApp(press,0);
    row(0);
    assert(reader.reading());

    // Use the actual book's hit boxes and compare the immutable body
    // against the renderer, leaving the device header and footer free.
    books::Library source;
    source.catalog("",{});
    auto page=source.act({Op::Sample});
    assert(page.pages>1);
    source.prepare(true);
    auto prepared=source.act({Op::Next});
    assert(source.cached() && prepared.sheet!=page.sheet);
    auto returned=source.act({Op::Previous});
    assert(source.cached() && returned.sheet==page.sheet);
    for (bool textOnly:{false,true}) {
        books::Library reverse;
        reverse.catalog("",{});
        auto start=reverse.act({Op::Sample});
        assert(!start.sheet->pictures.empty());
        auto away=reverse.act({Op::Next});
        while (away.section==start.section && away.next) away=reverse.act({Op::Next});
        assert(away.section!=start.section);
        while (away.previous) {
            reverse.prepare(textOnly);
            away=reverse.act({Op::Previous});
        }
        assert(reverse.cached() && away.sheet==start.sheet);
        reverse.act({Op::Type});
        auto gray=reverse.act({Op::Smooth,1});
        assert(gray.sheet!=start.sheet && !gray.sheet->gray.empty());
        auto reopened=reverse.act({Op::Sample});
        assert(reopened.sheet!=gray.sheet);
    }
    auto samePage=[&] {
        auto start=66*width/8, end=(height-90)*width/8;
        assert(page.sheet && page.sheet->ink.size()==pixels.size());
        assert(std::equal(pixels.begin()+start,pixels.begin()+end,page.sheet->ink.begin()+start));
    };
    auto touch=[&](const books::Hit& hit) {
        press({Key::Tap,(hit.left+hit.right)/2,(hit.top+hit.bottom)/2});
    };
    samePage();
    assert(!page.sheet->pictures.empty());
    auto first=pixels;
    auto white=whiteClears;
    press({Key::Tap,276,720});
    assert(reader.takeClear() && !reader.takeClear() && pixels==first && whiteClears==white);
    assert(!reader.input({Key::Tap,72,720}));
    press({Key::Tap,480,720});
    assert(reader.paging() && pixels!=first);
    press({Key::Tap,72,720});
    assert(pixels==first);
    press({Key::Tap,365,32});
    assert(reader.reading() && pixels!=first);
    press({Key::Tap,365,32});
    assert(pixels==first);
    press({Key::Tap,510,32});
    assert(!reader.reading());
    snapshot("552book-menu");
    press({Key::Tap,520,720});
    assert(reader.reading() && pixels!=first);
    press({Key::Tap,68,32});
    assert(reader.reading() && pixels==first);
    press({Key::Tap,510,32});
    auto unmarked=pixels;
    row(2);
    assert(!reader.reading() && pixels!=unmarked);
    row(2);
    assert(!reader.reading() && pixels==unmarked);
    press({Key::Back});
    assert(pixels==first);
    press({Key::Tap,68,32});
    assert(!reader.reading());
    row(0);
    assert(pixels==first);
    auto burst=[](Key direction,unsigned count) {
        PageKeys keys;
        for (unsigned t=0;t<60*count;t+=5)
            keys.sample(t%60<30 ? direction : Key::None,t);
        return keys.take();
    };
    assert(reader.paging() && !reader.input(burst(Key::Up,3)));
    auto skip=burst(Key::Down,8);
    press(skip);
    for (int i=0;i<8;++i) page=source.act({Op::Next});
    samePage();
    press(burst(Key::Up,10));
    assert(pixels==first);
    for (int i=0;i<8;++i) page=source.act({Op::Previous});
    PageKeys reverse;
    for (unsigned t=0;t<120;t+=5)
        reverse.sample(t%60>=30 ? Key::None : t<60 ? Key::Up : Key::Down,t);
    press(reverse.take());
    assert(pixels!=first);
    press({Key::Up});
    assert(pixels==first);
    press({Key::Confirm});
    assert(!reader.paging() && !reader.input(skip));
    assert(!reader.input({Key::SwipeLeft}));
    press({Key::Back});
    touch(page.sheet->pictures.front());
    assert(!reader.paging() && !reader.input(skip));
    assert(!reader.input({Key::SwipeLeft}));
    assert(pixels!=first && pixels==source.act({Op::Illustration}).sheet->ink);
    press({Key::Tap,width/2,height/2});
    assert(pixels==first);
    touch(page.sheet->pictures.front());
    press({Key::Down});
    page=source.act({Op::Next});
    samePage();
    press({Key::Up});
    assert(pixels==first);
    page=source.act({Op::Previous});
    while (page.sheet->links.empty()) {
        assert(page.next && page.section==0);
        press({Key::Down});
        page=source.act({Op::Next});
        samePage();
    }
    auto linked=pixels;
    press({Key::SwipeRight});
    assert(pixels!=linked);
    press({Key::SwipeLeft});
    assert(pixels==linked);
    touch(page.sheet->links.front());
    page=source.act({Op::Follow});
    assert(page.section==2 && page.canReturn);
    samePage();
    press({Key::Tap,68,32});
    page=source.act({Op::Return});
    assert(reader.reading() && pixels==linked);
    touch(page.sheet->links.front());
    press({Key::Confirm});
    row(4);
    assert(reader.reading() && pixels==linked);
    press({Key::Confirm});
    row(2);
    assert(!reader.reading());
    press({Key::Back});
    auto marked=pixels;
    assert(reader.reading() && marked!=linked);
    press({Key::Confirm});
    press({Key::Tap,50,30});
    assert(!reader.reading());
    openApp(press,0);
    assert(reader.reading() && pixels==marked);
    press({Key::Confirm});
    row(1);
    auto chapters=pixels;
    press({Key::Tap,273,164});
    assert(!reader.reading() && pixels!=chapters);
    auto pages=pixels;
    press({Key::Tap,94,167});
    assert(!reader.reading() && pixels!=pages);
    press({Key::Back});
    assert(pixels==pages);
    press({Key::Back});
    assert(pixels==chapters);
    press({Key::Tap,273,249});
    assert(!reader.reading() && pixels==pages);
    press({Key::Tap,469,32});
    assert(reader.reading() && pixels!=marked);
    press({Key::Back});

    mounted=true;
    auto root=std::filesystem::path("build-host/desk-books");
    std::filesystem::create_directories(root/"Shelf");
    for (int i=0;i<7;++i)
        std::filesystem::copy_file("main/generated/railway.epub",root/"Shelf"/(std::to_string(i)+".epub"),
                                   std::filesystem::copy_options::overwrite_existing);
    Desk reopened({width,height},root.string());
    reopened.draw();
    auto enter=[&](Input key) { assert(reopened.input(key)); reopened.draw(); };
    openApp(enter,0);
    selectRow(enter,0);
    assert(reopened.reading() && pixels!=marked);
    auto departure=pixels;
    enter({Key::Confirm});
    selectRow(enter,3);
    selectRow(enter,0);
    assert(reopened.reading());
    auto body=books::ReadingPage::header*books::Sheet::stride;
    assert(std::equal(pixels.begin()+body,pixels.end(),marked.begin()+body));
    enter({Key::Tap,55,30});
    assert(reopened.reading() && pixels==departure);
    enter({Key::Back});
    selectRow(enter,1);
    assert(!reopened.reading());
    snapshot("finder-list-a4");
    enter({Key::Tap,481,91});
    snapshot("finder-icons-a4");
    auto shelfPage=pixels;
    enter({Key::Down});
    auto more=pixels;
    assert(more!=shelfPage && !reopened.input({Key::Down}));
    enter({Key::Up});
    assert(pixels==shelfPage);
    enter({Key::Tap,width-50,height-40});
    assert(pixels==more);
    selectRow(enter,0);
    assert(reopened.reading() && pixels==first);
    enter({Key::Down});
    reopened.tick(2400);
    books::Library saved;
    auto shelf=saved.catalog(root.string(),records.at("books"));
    assert(shelf.rows.front().recent && saved.act({Op::Select}).page==1);
    assert(!std::filesystem::exists(root/".distraction"/"volume.txt"));

    enter({Key::Back});
    enter({Key::Tap,478,32});
    for (int i=0;i<15;++i) if (reopened.tick(2500+i)) reopened.draw();
    enter({Key::Down});
    assert(!reopened.input({Key::Down}));
    enter({Key::Up});
    enter({Key::Tap,200,88});
    enter({Key::Tap,170,232});
    enter({Key::Down});
    enter({Key::Tap,96,246});
    assert(reopened.reading());
    enter({Key::Back});
    assert(!reopened.input({Key::Down}));
    enter({Key::Up});
    enter({Key::Back});
    assert(!reopened.input({Key::Down}));

    // Several uploads may finish between UI polls. Only successfully
    // committed EPUBs enter the root shelf ahead of Continue.
    auto incoming=std::filesystem::path("build-host/desk-inbox");
    std::filesystem::create_directories(incoming);
    auto send=[&](std::string name) {
        books::Transfer state;
        state.file=name;
        state.saved=1;
        state.active=true;
        state.percent=75;
        assert(!delivered.receive(state));
        state.active=false;
        state.percent=100;
        return delivered.receive(state);
    };
    for (auto path:{"a.epub","b.epub","c.epub","z.EPUB"}) {
        std::filesystem::copy_file("main/generated/railway.epub",incoming/path,
                                   std::filesystem::copy_options::overwrite_existing);
        assert(send(path));
    }
    assert(!send("Literata.ttf") && !send("evener.invite"));
    books::Transfer failed;
    failed.file="a.epub";
    failed.saved=4;
    failed.percent=100;
    failed.error="Interrupted";
    assert(!delivered.receive(failed));
    assert((delivered.files==std::vector<std::string>{"z.EPUB","c.epub","b.epub"}));
    records.clear();
    Desk inbox({width,height},incoming.string());
    inbox.draw();
    auto open=[&](Input input) { assert(inbox.input(input)); inbox.draw(); };
    openApp(open,0);
    auto arrivals=pixels;
    assert(delivered.files.empty() && !records.count("books"));
    open({Key::Back});
    openApp(open,0);
    assert(pixels==arrivals);
    for (auto path:{"z.EPUB","c.epub","b.epub"}) {
        selectRow(open,0);
        assert(inbox.reading());
        assert(records.at("books").find(path)!=std::string::npos);
        open({Key::Back});
    }

}
#endif

int main(int argc,char** argv) {
    renderFolder=std::filesystem::absolute(argv[0]).parent_path();
    assert(sodium_init()>=0);
#ifdef A4_SIMULATOR
    bool booksWindow=argc==3 && std::string_view(argv[1])=="--books";
    if (argc==2 || booksWindow) {
        std::string_view mode=argv[1];
        connected=mode=="--live" || mode=="--live-check";
        if (!connected && !booksWindow && mode!="--window" && mode!="--check") return 1;
        extern int simulateA4(bool,bool,const char*,const std::vector<uint8_t>&,const std::vector<uint8_t>&,const bool&,const int&);
        width=552;
        pixels.assign(width*768/8,0);
        expectSleep=true;
        return simulateA4(connected,mode=="--check" || mode=="--live-check",booksWindow ? argv[2] : nullptr,
                          pixels,overlay,expectSleep,restarts);
    }
#endif
    if (argc==3) { exercisePaper(std::stoi(argv[1]),argv[2]); return 0; }
    if (argc==2) { exerciseHub(std::stoi(argv[1])); return 0; }
#if FREEINK_DEVICE_EEGO_A4
    checkInk();
    checkRollingPages();
    checkSessionLists();
    exercisePrediction();
    exerciseBooks();
    checkHubSockets();
#endif
    std::string root="build-host/desk-card";
    std::filesystem::create_directories(root);
    {
        int w=FREEINK_DEVICE_X4 ? 480 : 552;
        width=w;
        int height = w==480 ? 800 : 768;
        pixels.assign(w*height/8,0);
        records.clear();
#if FREEINK_DEVICE_EEGO_A4
        for (int size=0;size<5;++size) {
            int px=books::Format{size}.pixels();
            for (auto face:books::readingFaces)
                assert(evener::bodyFace(face,px).spec().pixels==px);
        }
        assert(books::Format{}.pixels()==28 && books::editionDefaults().pixels()==24);
        checkLongPaper();
#endif
        Desk desk({w,height},root);
        desk.draw();
        auto render = [&](const char* name) {
            snapshot(std::to_string(width)+name);
        };
        auto tap = [&](Input input) {
            assert(desk.input(input));
            desk.draw();
        };
        render("home");
#if FREEINK_DEVICE_EEGO_A4
        auto untouched=pixels;
        tap({Key::Down});
        assert(pixels!=untouched);
        tap({Key::Up});
#endif
#if EEGO_A4_TRIAL
        // Receive files may open before the tunnel finishes negotiating.
        tap({Key::Tap,409,706});
        auto waiting=pixels;
        assert(!listening);
        connected=true;
        assert(desk.tick(300) && listening);
        desk.draw();
        assert(pixels!=waiting && !desk.tick(600));
        connected=false;
        assert(desk.tick(900) && !listening);
        desk.draw();
        assert(pixels==waiting);
        connected=true;
        assert(desk.tick(1200) && listening);
        desk.draw();
        render("receive");
        assert(!desk.input({Key::Tap,269,313}) && listening);
        assert(!desk.input({Key::Tap,40,724}) && listening);
        tap({Key::Tap,74,34});
        assert(!listening && !desk.tick(1500));
        connected=false;
        auto home=pixels;
        tap({Key::Tap,105,710});
        render("settings");
        auto settings=pixels;
        for (int id:{2,1}) {
            tap({Key::Tap,480,33});
            render("themes");
            tap({Key::Tap,138+(id-1)*276,722});
            assert(records.at("theme")==std::to_string(id));
            snapshot("552theme-settings-"+std::to_string(id));
            for (int i=0;i<=100;++i) {
                assert(evener::Sky::brightness(evener::Sky::altitude(i))==i);
                assert(evener::Sky::warmth(evener::Sky::azimuth(i))==i);
            }
            assert((pixels==settings)==(id==1));
            assert(desk.takeClear());
            auto chosen=pixels;
            Desk reopened({w,height},root);
            reopened.draw();
            auto original=pixels;
            assert(reopened.input({Key::SwipeDown,276,24}));
            reopened.draw();
            snapshot("552switcher-"+std::to_string(id));
            assert(pixels!=original && !reopened.input({Key::Down}));
            assert(reopened.input({Key::Tap,276,720}));
            reopened.draw();
            assert(pixels==original);
            assert(reopened.input({Key::Tap,276,18}));
            reopened.draw();
            assert(pixels!=original);
            assert(reopened.input({Key::Tap,75,32}));
            reopened.draw();
            assert(pixels==original);
            assert(reopened.input({Key::Tap,105,710}));
            reopened.draw();
            assert(pixels==chosen);
            if (id==2) {
                tap({Key::Tap,62,485});
                tap({Key::Tap,133,378});
                for (int x:{28,83,137,193,246}) tap({Key::Tap,x,390});
                tap({Key::Tap,100,149});
                render("type-diamond");
                tap({Key::Back});
                tap({Key::Back});
                assert(chosenNetwork.empty() && pixels==chosen);
            }
        }
        assert(home!=settings);
        tap({Key::Tap,62,485});
        render("network");
        tap({Key::Tap,133,440}); // Guest is open. A tap on a letter must not enter a password.
        render("join-open");
        assert(!desk.input({Key::Tap,32,378}) && chosenNetwork.empty());
        tap({Key::Tap,63,36});
        assert(chosenNetwork.empty());
        tap({Key::Tap,133,440});
        tap({Key::Tap,388,714});
        assert(chosenNetwork=="Guest");
        chosenNetwork.clear();
        tap({Key::Tap,406,178});
        assert(chosenNetwork.empty());
        tap({Key::Down});
        tap({Key::Up});
        tap({Key::Tap,133,378});
        assert(!desk.input({Key::Tap,501,715}) && chosenNetwork.empty());
        render("join-secured");
        Contact edge;
        edge.update(1,{Key::Tap,32,398});
        assert(!desk.input(edge.update(1,{Key::Tap,32,319})));
        tap(edge.update(0,{}));
        render("join-typed");
        for (int x:{80,137,192,246}) tap({Key::Tap,x,398});
        // The enlarged middle slug is the last letter. Pull it two
        // positions to the right, flip e and insert a space before r.
        Contact strip;
        strip.update(1,{Key::Tap,276,249});
        strip.update(1,{Key::Tap,373,249});
        tap(strip.update(0,{}));
        render("lifted");
        tap({Key::Tap,212,328});
        tap({Key::Tap,215,249});
        tap({Key::Tap,350,328});
        tap({Key::Tap,269,719});
        tap({Key::Tap,484,329});
        assert(!desk.takeClear());
        tap({Key::Tap,501,715});
        assert(desk.takeClear() && !desk.takeClear());
        assert(chosenNetwork=="Workshop" && chosenPassword=="QwE rt");
        tap({Key::Back});
        assert(pixels==settings);
        tap({Key::Tap,82,630});
        assert(pixels!=settings && !restarts);
        render("restart");
        tap({Key::Confirm});
        assert(pixels==settings && !restarts);
        tap({Key::Tap,82,630});
        tap({Key::Back});
        assert(pixels==settings && !restarts);
        tap({Key::Tap,82,630});
        canRestart=false;
        assert(!desk.input({Key::Tap,82,630}));
        tap({Key::Tap,432,482});
        assert(!restarts && pixels!=settings);
        canRestart=true;
        tap({Key::Tap,432,482});
        assert(restarts==1);
        tap({Key::Back});
        tap({Key::Back});
        assert(pixels==home);
        assert(!desk.input({Key::Slide,541,200}));
        assert(brightness==50 && warmth==50 && !records.count("lamp"));
        assert(!desk.input({Key::Slide,520,240}));
        assert(brightness==60 && !records.count("lamp"));
        assert(!desk.input({Key::Release}));
        assert(records.at("lamp")=="60");
        assert(!desk.input({Key::Slide,10,108}));
        assert(!desk.input({Key::Release}));
        assert(warmth==77 && brightness==60 && pixels==home);
        tap({Key::Tap,101,700});
        render("lights");
        tap({Key::Tap,371,410});
        auto sample=pixels;
        tap({Key::Tap,369,268});
        assert(pixels!=sample && !records.count("immersive"));
        tap({Key::Up});
        assert(pixels==sample);
        tap({Key::Tap,85,209}); // disable left edge
        tap({Key::Tap,490,377}); // right edge controls warmth
        // Read the same page after toggling the setting from its row label.
        tap({Key::Tap,65,130});
        assert(records.at("immersive")=="1");
        tap({Key::Tap,488,133});
        assert(records.at("immersive")=="0");
        tap({Key::Tap,488,133}); // immersive
        tap({Key::Tap,497,612});
        assert(desk.refreshEvery()==0);
        tap({Key::Tap,415,703});
        assert(desk.takeClear() && !desk.takeClear());
        render("never");
        tap({Key::Tap,100,708});
        assert(!desk.input({Key::Tap,120,684}) && !chosenTurns.manual);
        tap({Key::Back});
        {
            Desk resumed({w,height},root);
            assert(resumed.refreshEvery()==0);
            assert(chosenTurns.waveform==a4::Waveform::DirectGray);
        }
        tap({Key::Tap,267,545});
        assert(desk.refreshEvery()==10);
        tap({Key::Tap,234,612});
        assert(desk.refreshEvery()==5);
        tap({Key::Tap,415,703});
        assert(desk.takeClear() && !desk.takeClear());
        render("display");
        assert(chosenTurns.waveform==a4::Waveform::DirectGray && !chosenTurns.manual);
        auto controls=pixels;
        tap({Key::Tap,100,708});
        assert(pixels!=controls);
        auto direct=pixels;
        render("default-turns");
        tap({Key::Tap,120,188});
        assert(chosenTurns.waveform==a4::Waveform::DarkText);
        tap({Key::Tap,120,236});
        assert(chosenTurns.waveform==a4::Waveform::DeepInk);
        tap({Key::Tap,120,284});
        assert(chosenTurns.waveform==a4::Waveform::DarkDeep);
        render("dark-deep");
        {
            Desk resumed({w,height},root);
            assert(chosenTurns.waveform==a4::Waveform::DarkDeep);
        }
        tap({Key::Tap,120,615});
        assert(chosenTurns.waveform==a4::Waveform::DirectBlack);
        {
            Desk resumed({w,height},root);
            assert(chosenTurns.waveform==a4::Waveform::DirectBlack);
        }
        render("black-turns");
        tap({Key::Tap,94,332});
        assert(chosenTurns.waveform==a4::Waveform::ShortInk && pixels!=direct);
        tap({Key::Tap,200,380});
        assert(chosenTurns.waveform==a4::Waveform::GrayEdges);
        tap({Key::Tap,410,428});
        assert(chosenTurns.waveform==a4::Waveform::WideStart);
        tap({Key::Tap,120,476});
        assert(chosenTurns.waveform==a4::Waveform::Steady);
        tap({Key::Tap,290,524});
        assert(chosenTurns.waveform==a4::Waveform::SoftStart);
        tap({Key::Tap,130,155});
        assert(chosenTurns.waveform==a4::Waveform::DirectGray && pixels==direct);
        tap({Key::Tap,170,572});
        assert(chosenTurns.waveform==a4::Waveform::Standard && pixels!=direct);
        allowTurns=false;
        tap({Key::Tap,94,332});
        assert(chosenTurns.waveform==a4::Waveform::Standard);
        allowTurns=true;
        tap({Key::Tap,70,720});
        tap({Key::Tap,94,332});
        tap({Key::Tap,120,684});
        assert(chosenTurns.manual);
        render("page-turns");
        writable=false;
        tap({Key::Tap,200,380});
        assert(chosenTurns.waveform==a4::Waveform::ShortInk && chosenTurns.manual);
        writable=true;
        tap({Key::Tap,70,720});
        tap({Key::Tap,120,684});
        assert(!chosenTurns.manual);
        tap({Key::Tap,120,684});
        tap({Key::Back});
        assert(desk.refreshEvery()==5);
        tap({Key::Tap,100,708});
        tap({Key::Tap,50,30});
        chosenTurns={};
        Desk quiet({w,height},root);
        assert(chosenTurns.waveform==a4::Waveform::ShortInk && chosenTurns.manual);
        quiet.draw();
        assert(quiet.refreshEvery()==5);
        assert(!quiet.input({Key::Slide,2,-60}));
        assert(!quiet.input({Key::Release}));
        assert(warmth==77);
        assert(!quiet.input({Key::Slide,546,-60}));
        assert(!quiet.input({Key::Release}));
        assert(warmth==62 && brightness==60);
        auto read=[&](Input in) { assert(quiet.input(in));quiet.draw(); };
        openApp(read,0);
        selectRow(read,0);
        assert(quiet.reading());
        auto content=pixels;
        read({Key::SwipeLeft});
        assert(pixels!=content);
        read({Key::SwipeRight});
        assert(pixels==content);
        render("immersive");
        auto blank=[](int from,int to) {
            return std::all_of(pixels.begin()+from*width/8,pixels.begin()+to*width/8,[](auto v){return !v;});
        };
        assert(!blank(0,62) && !blank(66,678) && blank(752,768));
        read({Key::Tap,368,767});
        assert(pixels!=content && quiet.reading());
        read({Key::Tap,183,32});
        assert(pixels==content);
        read({Key::Tap,367,32});
        assert(!quiet.takeClear());
        auto bars=pixels;
        read({Key::Tap,276,720});
        assert(quiet.takeClear() && pixels==bars);
        assert(pixels!=content && !blank(0,62) && !blank(686,768));
        // The opening illustration extends through the header cut.
        checkRevealedText(content,pixels,66,686,true);
        read({Key::Tap,240,330});
        assert(pixels==content);
        read({Key::Down});
        render("immersive-text");
        assert(pixels!=content && !blank(0,62) && !blank(686,768));
        auto text=pixels;
        // The first tap at the tab's location only reveals the header.
        read({Key::Tap,276,16});
        assert(quiet.paging());
        checkRevealedText(text,pixels,66,686);
        render("immersive-controls");
        auto revealedPage=pixels;
        read({Key::Tap,276,16});
        assert(!quiet.paging() && pixels!=revealedPage);
        read({Key::Tap,63,30});
        assert(quiet.paging() && pixels==revealedPage);
        read({Key::Tap,240,330});
        assert(pixels==text);
        read({Key::Up});
        assert(pixels==content);
        read({Key::Tap,250,410}); // Reveal Aa
        read({Key::Tap,431,32});
        read({Key::Tap,450,360}); // Page
        read({Key::Tap,220,424}); // Slim sides
        read({Key::Tap,466,486}); // Wide top and bottom
        render("immersive-page");
        read({Key::Tap,216,30}); // Open the picker from the miniature page.
        read({Key::Tap,450,550});
        assert(savedStyle("bookType").margin==2 && savedStyle("bookType").verticalMargin==0);
        Contact finger;
        auto dragPage=[&](int x,int y,int toX,int toY) {
            finger.update(1,{Key::Tap,x,y});
            finger.update(1,{Key::Tap,toX,toY});
            read(finger.update(0,{}));
        };
        dragPage(464,82,529,82);
        assert(savedStyle("bookType").margin==1);
        dragPage(276,106,276,233);
        assert(savedStyle("bookType").verticalMargin==2);
        dragPage(276,225,276,278);
        assert(savedStyle("bookType").leading==2);
        read({Key::Tap,104,718});
        render("margin-picker");
        read({Key::Tap,314,30});
        auto style=savedStyle("bookType");
        assert(style.margin==0 && style.verticalMargin==2 && !records.contains("paperType"));
        books::Library resumed;
        assert(resumed.catalog("",records.at("books")).format==style);
        read({Key::Tap,276,290}); // Classic
        assert(savedStyle("bookType")==books::Format{});
        tap({Key::Tap,488,133});
        tap({Key::Back});
        tap({Key::Back});
#endif
        tap({Key::Confirm});
        tap({Key::Confirm});
        assert(desk.reading());
        render("book");
        auto first = pixels;
#if FREEINK_DEVICE_EEGO_A4
        tap({Key::Tap,431,32});
        assert(!desk.reading());
        render("book-opening-type");
        tap({Key::Tap,480,32});
        assert(desk.reading() && pixels==first);
#endif
        tap({Key::Down});
        assert(pixels!=first);
        auto second = pixels;
        tap({Key::Up});
        assert(first==pixels);
        tap({Key::Down});
        tap({Key::Back});
#if FREEINK_DEVICE_EEGO_A4
        auto saved=records;
        for (int id:{1,2}) {
            records["theme"]=std::to_string(id);
            Desk themed({w,height},root);
            themed.draw();
            auto pick=[&](Input key){assert(themed.input(key));themed.draw();};
            pick({Key::Tap,96,261});
            pick({Key::Tap,40,125});
            assert(themed.reading());
            pick({Key::SwipeUp});
            snapshot("552palette-"+std::to_string(id));
            pick({Key::Tap,489,545});
            assert(savedStyle("bookType").size==4 && savedStyle("bookType").leading==1);
            pick({Key::Tap,449,651});
            assert(savedStyle("bookType").size==4 && savedStyle("bookType").leading==2);
            pick({Key::SwipeDown});
            assert(themed.reading());
            records=saved;
        }
#endif
        Desk next({w,height},root);
        next.draw();
        auto press=[&](Input key){assert(next.input(key));next.draw();};
        openApp(press,0);
        selectRow(press,0);
        assert(next.reading() && pixels==second);
        assert(next.input({Key::Confirm}));
        next.draw();
        assert(next.input({Key::Confirm}));
        next.draw();
        assert(!next.reading());
#if FREEINK_DEVICE_EEGO_A4
        assert(sampleMatches(second));
#endif
        assert(next.input({Key::Back}));
        next.draw();
        assert(next.reading() && pixels==second);
#if FREEINK_DEVICE_EEGO_A4
        press({Key::Tap,431,32}); // Aa
        press({Key::Tap,422,420}); // All typefaces
        selectRow(press,2);
        assert(!next.reading() && savedStyle("bookType").font=="Literata");
        press({Key::Tap,82,484}); // Serif
        assert(sampleMatches(second));
        render("book-type");
        press({Key::SwipeDown});
        assert(next.reading() && pixels==second);
        press({Key::SwipeUp});
        render("book-quick");
        auto quick=pixels;
        press({Key::SwipeLeft});
        assert(pixels!=quick && !next.reading());
        press({Key::SwipeRight});
        assert(sampleMatches(second));
        press({Key::Tap,276,231});
        assert(pixels==quick);
        press({Key::Tap,215,125});
        assert(next.reading() && pixels==second);
        press({Key::Tap,431,32});
        press({Key::Tap,494,560}); // Largest size
        press({Key::Tap,110,640}); // Darker fonts
        assert(savedStyle("bookType").heavier && !savedStyle("bookType").smooth);
        press({Key::Tap,454,640}); // Anti-aliasing
        assert(savedStyle("bookType").smooth);
        press({Key::Tap,480,32});
        auto grayPage=pixels, edges=overlay;
        int before=whiteClears;
        press({Key::Tap,276,720});
        assert(whiteClears==before+1 && next.takeClear() && !next.takeClear());
        assert(grayPage==pixels && edges==overlay);
        press({Key::Tap,431,32});
        assert(std::any_of(overlay.begin(),overlay.end(),[](uint8_t b){return b!=0;}));
        press({Key::Tap,459,720}); // Open line spacing
        auto enlarged=savedStyle("bookType");
        assert(enlarged.pixels()==39 && enlarged.heavier && enlarged.leading==2);
        assert(!sampleMatches(second));
        render("book-large-type");
        press({Key::Tap,276,290});
        press({Key::Tap,450,360}); // Page
        render("book-page");
        press({Key::Tap,248,502}); // Align left
        press({Key::Tap,218,576}); // No paragraph gap
        press({Key::Tap,454,644}); // Deep indent
        press({Key::Tap,240,720}); // Hyphens off
        auto layout=savedStyle("bookType");
        assert(!layout.justified && !layout.paragraph && layout.indent==2 && !layout.hyphens);
        press({Key::Tap,88,290}); // Compact
        assert(savedStyle("bookType").pixels()==24 && savedStyle("bookType").leading==0);
        press({Key::Tap,448,290}); // Open
        assert(savedStyle("bookType").pixels()==34 && savedStyle("bookType").paragraph==2);
        press({Key::Tap,276,290}); // Classic
        books::Format classic;
        classic.heavier=true;
        classic.smooth=true;
        assert(savedStyle("bookType")==classic);
        press({Key::Tap,100,360}); // Type
        press({Key::Tap,110,640}); // Regular
        press({Key::Tap,454,640}); // Monochrome
        assert(savedStyle("bookType")==books::Format{});
        press({Key::Tap,480,32});
        assert(next.reading() && pixels==second);
#endif
        auto prior=second;
        for (int i=1;i<=4;++i) {
            press({Key::Confirm});
            selectRow(press,0);
#if FREEINK_DEVICE_EEGO_A4
            press({Key::Tap,82+129*(i%4),484});
            assert(!sampleMatches(prior));
            auto sample=pixels;
#else
            selectRow(press,1);
#endif
            press({Key::Back});
#if FREEINK_DEVICE_EEGO_A4
            // Reflow can move the anchor onto the illustrated opening page.
            // The preview must be an exact run of complete rows from this page.
            auto preview=sample.begin()+66*width/8;
            auto text=std::search(pixels.begin(),pixels.end(),preview,preview+114*width/8);
            assert(text!=pixels.end() && (text-pixels.begin())%(width/8)==0);
#endif
            assert(next.reading() && pixels!=prior);
            assert((pixels==second)==(i==4));
            prior=pixels;
            assert(records.contains("bookType") && !records.contains("paperType"));
            Desk restored({w,height},root);
            restored.draw();
            assert(restored.input({Key::Confirm}));
            restored.draw();
            assert(restored.input({Key::Confirm}));
            restored.draw();
            assert(restored.reading() && pixels==prior);
        }
    }
}
