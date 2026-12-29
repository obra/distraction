#include "desk.h"
#include "books/typography.h"
#if FREEINK_DEVICE_EEGO_A4
#include "books/navigator.h"
#include "books/finder.h"
#include "settings_ui.h"
#include "session_deck.h"
#endif
#include "markdown.h"
#include "transcript.h"
#if FREEINK_DEVICE_EEGO_A4
#include "sessions.h"
#endif
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>

namespace folio {
using namespace evener;
using namespace pocketboard;

#if FREEINK_DEVICE_EEGO_A4
static const Hit parent{0,0,nav::parentWidth,nav::bar,{}};
static const Hit reply{364,0,112,66,"Reply"}, latest{184,686,184,82,"Latest"};
#endif

static std::string invitation() {
#if FREEINK_DEVICE_EEGO_A4
    return consumeInvitation("/sdcard");
#else
    auto file = fopen("/sdcard/evener.invite","rb");
    if (!file) return {};
    std::string text(2324,0);
    size_t n = fread(text.data(),1,text.size(),file);
    bool complete = feof(file) && !ferror(file);
    fclose(file);
    if (!complete) return {};
    text.resize(n);
    while (!text.empty() && (text.back()=='\r' || text.back()=='\n')) text.pop_back();
    return text;
#endif
}

static books::Format style(const char* key, books::Format f) {
    auto data = load(key);
    books::ReadingSettings prefs;
    if (data.size()==sizeof(prefs)) {
        std::copy(data.begin(),data.end(),reinterpret_cast<char*>(&prefs));
        prefs.restore(f);
    }
    return f;
}

#if FREEINK_DEVICE_EEGO_A4
static Hub selectHub(Operation op,const std::string& address) {
    Hubs hubs;
    if (!hubs.restore(load("hub"))) return {};
    bool changed=op==Operation::ForgetHub ? hubs.forget(address) : hubs.select(address);
    if (!changed || !save("hub",hubs.stored())) return {};
    return hubs.current();
}

static bool pairHub(const Hub& hub) {
    Hubs hubs;
    auto record=load("hub");
    if (!record.empty() && !hubs.restore(record)) return false;
    return hubs.pair(hub) && save("hub",hubs.stored());
}
#endif

Desk::Desk(Canvas canvas, std::string folder, Wire transport)
    : screen(canvas), root(std::move(folder)), bookType(style("bookType",{})),
      newsType(style("paperType",books::editionDefaults())),
      wire(std::move(transport)),
#if FREEINK_DEVICE_EEGO_A4
      reader(wire,invitation,pairHub,Follow::Manual,selectHub) {
    Hubs hubs;
    hubs.restore(load("hub"));
    reader.start(hubs.current());
    restoreDisplay();
#ifdef EEGO_A4_PREDICT
    bookType.smooth=newsType.smooth=true;
#endif
#else
      reader(wire,invitation,[](const Hub& hub) { return save("hub",hub.stored()); }) {
    reader.start(Hub::restore(load("hub")));
#endif
    pocketlink::prioritizeHub(reader.peerHost());
#ifdef EDITION_HOST
    Hub site{EDITION_HOST,8080,{}};
#ifdef A4_SIMULATOR
    if (wire.readOnly()) site=wire.liveEdition;
#endif
    auto saved = Hub::restore(load("edition"));
    if (saved.authority()==site.authority()) site.token=saved.token;
    edition = std::make_unique<Edition>(wire,site,EDITION_SITE,[](const Hub& hub) {
        return save("edition",hub.stored());
    });
#if !FREEINK_DEVICE_X4
    auto limit = load("budget");
    unsigned mib = limit=="16" || limit=="32" || limit=="64" || limit=="128" || limit=="256" ? std::atoi(limit.c_str()) : 0;
    edition->configure(card() ? root : "",mib,[](unsigned n){return save("budget",std::to_string(n));});
#endif
#endif
}

void Desk::updateReceiver() {
    bool ready=view==View::Files && !wire.readOnly() && pocketlink::online();
    if (ready!=receiverRequested && receive(ready)) receiverRequested=ready;
}

void Desk::show(View target) {
    if (target==View::Network || target==View::Files || target==View::Evener || target==View::Edition)
        pocketlink::begin();
    note.clear();
    if (view==View::Books && target!=View::Books) bookmark();
#if FREEINK_DEVICE_EEGO_A4
    screen.covered=0;
    if (target==View::Home && (view==View::Books || view==View::Library))
        resumeBook=view==View::Books && bookView.sheet;
    if (target==View::Edition && edition) {
        newspaper.opening=News::None;
        edition->openPaper();
    }
    if (view==View::Edition && target!=view && edition) edition->interrupt();
    if (edition && (target==View::Evener || target==View::Files || target==View::Network ||
                    target==View::Restart || target==View::Library)) edition->finishWork();
    if (view==View::Edition && target==View::Home) {
        // Keep the position without holding a second set of unpacked fonts while reading Books.
        newspaper.recent={};
        newspaper.prepared.reset();
        newspaper.layout={};
        newspaper.chapter={};
    }
#endif
    view=target;
#ifdef A4_SIMULATOR
    if (wire.readOnly() && view==View::Evener && !reader.view()->conversation &&
        reader.view()->section==Operation::Live && reader.view()->sessions.empty()) {
        session(Operation::Refresh);
        opening={};
    }
#endif
    updateReceiver();
    entry=Entry::None;
    focus=0;
    menu=false;
#if FREEINK_DEVICE_EEGO_A4
    revealed={};
    homeFocus=false;
    if (view==View::Network && !wire.readOnly() && network.stage!=Stage::Login && !pocket::WifiConnectionSnapshot().connecting)
        pocket::RequestWifiScan();
    if (view==View::Library) {
        recentBook.remember(bookView);
        bookAction(books::Op::Shelf);
    }
    if (view==View::Type) {
        drawer=books::Drawer::Type;
        if (origin==View::Books) bookAction(books::Op::Type);
    }
    if (view==View::Books && bookView.mode==books::Mode::Type) bookAction(books::Op::Read);
    if (view==View::Home) {
        recentBook.remember(bookView);
        bookView={};
        book.release();
    }
#endif
}

#if FREEINK_DEVICE_X4
void Desk::bookmark() {
    if (!name.empty()) save("book",std::to_string(offset)+"\n"+name);
}
#endif

void Desk::sleep() {
    if (view==View::Files) return;
    if (view==View::Books) bookmark();
    if (entry==Entry::Message || !draft.text.empty() || !draft.mutation.empty()) return;
#if FREEINK_DEVICE_EEGO_A4
    if (edition) {
        edition->cancelLoad();
        edition->finishWork();
    }
    newspaper.loading=false;
#endif
    clear();
    present(true);
    book = {};
    pocketboard::sleep();
}

void Desk::back() {
#if FREEINK_DEVICE_EEGO_A4
    if (view==View::Hubs) {
        if (hubPanel.removing.empty()) show(View::Settings);
        else hubPanel.removing.clear();
        return;
    }
    if (view==View::Turns) { show(View::Reading); return; }
    if (view==View::Restart || view==View::Network || view==View::Themes || view==View::Reading) { show(View::Settings); return; }
    if (view==View::Library && (bookView.index.active || !bookView.folder.empty())) { bookAction(books::Op::Parent); return; }
    if (bookList() && view==View::Type) { bookAction(books::Op::Type); return; }
    if (view==View::Books && (bookList() || bookView.mode==books::Mode::Illustration)) {
        bookAction(bookView.mode==books::Mode::Contents ? books::Op::Up : books::Op::Read);
        return;
    }
#endif
    if (view==View::Review && !menu) { menu=true;focus=0;return; }
    if (menu) { menu=false; focus=0; return; }
    if (!url.empty() && view==View::Edition) news(News::Cancel);
    if (view==View::Type) show(origin);
    else if (view==View::Books) show(View::Library);
    else if (view==View::Evener && (reader.view()->conversation || reader.view()->picker))
        session(Operation::Back);
    else if (view==View::Edition && edition && (edition->view()->article || edition->view()->storage || edition->view()->scope=="sources" ||
             edition->view()->grouped())) news(News::Back);
    else show(View::Home);
}

void Desk::add(std::string label, std::function<void()> action, std::string detail) {
    items.push_back({std::move(label),std::move(detail),std::move(action)});
}

#if FREEINK_DEVICE_X4
void Desk::openBook(std::string path) {
    if (!card()) { note="Insert a microSD card."; return; }
    auto folder=root+"/.distraction";
    mkdir(folder.c_str(),0700);
    name.clear();
    if (!book.open(path==":railway" ? path : root+"/"+path,folder)) { note=book.error(); return; }
    name=std::move(path);
    auto record=load("book");
    auto sep=record.find('\n');
    total=book.size();
    offset=sep!=record.npos && record.substr(sep+1)==name ? std::strtoul(record.c_str(),nullptr,10) : 0;
    if (offset>=total) offset=0;
    earlier.clear();
    show(View::Books);
}

void Desk::library() {
    title="Library";
    auto record=load("book");
    std::string recent=record.substr(record.find('\n')+1);
    std::vector<std::string> names{":railway"};
    auto dir=card() ? opendir(root.c_str()) : nullptr;
    if (dir) {
        while (auto file=readdir(dir)) {
            std::string path=file->d_name;
            if (path.size()>5 && path.front()!='.' && !strcasecmp(path.c_str()+path.size()-5,".epub"))
                names.push_back(path);
            if (names.size()>=96) break;
        }
        closedir(dir);
    }
    std::sort(names.begin()+1,names.end());
    auto found=std::find(names.begin(),names.end(),recent);
    if (found!=names.end()) std::rotate(names.begin(),found,found+1);
    for (auto& file:names)
        add(file==":railway" ? "The Tidal Railway" : file.substr(0,file.size()-5),
            [this,file]{openBook(file);},file==recent ? "Continue reading" : file==":railway" ? "Sample book" : "EPUB");
}

void Desk::type() {
    title="Reading style";
    auto& f=origin==View::Books ? bookType : newsType;
    auto option=[&](std::string label,std::string value,books::Op op,size_t i) {
        add(label,[this,op,i]{
            bool paper=origin!=View::Books;
            auto& selected=paper ? newsType : bookType;
            selected=books::adjusted(selected,{op,i},paper);
            auto stored=books::ReadingSettings(selected);
            if (!save(paper ? "paperType" : "bookType",std::string(reinterpret_cast<char*>(&stored),sizeof(stored))))
                note="Could not save style.";
        },value);
    };
    add("Continue",[this]{show(origin);});
    option("Typeface",f.font.empty() ? "Source Serif" : f.font,books::Op::Face,
           (books::faceIndex(f.font)+1)%books::readingFaces.size());
    const int sizes[]={1,2,4,0,3};
    option("Type size",std::to_string(f.pixels())+" px",books::Op::Size,sizes[f.size]);
    option("Ink",f.heavier ? "Darker" : "Regular",books::Op::Weight,!f.heavier);
    option("Line spacing",std::to_string(f.leading+1)+" / 3",books::Op::Leading,(f.leading+1)%3);
    option("Margins",std::to_string(f.margin+1)+" / 3",books::Op::Margin,(f.margin+1)%3);
    option("Alignment",f.justified ? "Justified" : "Left",books::Op::Justify,!f.justified);
    option("First line",std::to_string(f.indent+1)+" / 3",books::Op::Indent,(f.indent+1)%3);
    option("Paragraph gap",std::to_string(f.paragraph+1)+" / 3",books::Op::Paragraph,(f.paragraph+1)%3);
}
#else
void Desk::type() {
    using books::Op;
    const bool paper=origin==View::Edition;
    const auto& f=paper ? newsType : bookType;
    readingTargets.clear();
    if (!note.empty()) screen.text(Sans(labelSize),18,41,note,374);
    else screen.text(ui::title(screen.theme,titleSize),18,44,paper ? "Edition" : "Books",180);
    ui::rule(screen,18,63,516);
    auto page=paper ? newspaper.sheet(f) : bookView.sheet;
    if (page) {
        int first=paper ? books::Layout::contentTop(immersive,f.verticalMargin) : bookView.previewTop;
        if (paper && !newspaper.page && !newspaper.anchor.section) {
            first+=newspaper.imageHeight;
            for (const auto& line:newspaper.layout.pages.front().lines) {
                if (newspaper.chapter.blocks[line.block].style==books::Style::Subheading) continue;
                first=std::max(first,line.y-f.pixels());
                break;
            }
        }
        books::Typography::preview(screen,*page,first,false,drawer,f);
    }
    auto label=[&](books::Bounds b,const char* name) {
        screen.text(ui::title(screen.theme,labelSize),b.x,b.y+b.h/2+8,name,b.w);
    };
    auto choice=[&](Op op,size_t i,books::Bounds b,const std::string& name,bool selected) {
        Hit hit{b.x,b.y,b.w,b.h,name};
        if (!name.empty()) {
            if (op==Op::Read || (op==Op::Page && (drawer==books::Drawer::Quick || b.y<nav::bar)))
                ui::key(screen,b.x,b.y,b.w,b.h,name);
            else if (op==Op::Weight || op==Op::Smooth)
                nav::toggle(screen,b.x+9,b.y+b.h/2,b.w-18,name,selected);
            else nav::choice(screen,b.x,b.y,b.w-(op==Op::Fonts ? 26 : 0),b.h,name,selected);
        }
        readingTargets.push_back({std::move(hit),{op,i}});
    };
    books::Typography::draw(screen,f,paper,drawer,immersive,label,choice,f.sideInset());
}

bool Desk::styleInput(Input input) {
    if (input.key==Key::Back || input.key==Key::Confirm) { show(origin); return true; }
    books::Request request;
    if (input.key==Key::Tap) {
        for (auto& [hit,action]:readingTargets)
            if (hit.contains(input)) { request=action; break; }
    } else if (input.releaseY>=0 && drawer==books::Drawer::Margins) {
        int dx=input.releaseX<0 ? 0 : input.releaseX-input.x;
        request=books::Typography::drag(input.x,input.y,dx,input.releaseY-input.y,
                                        origin==View::Books ? bookType : newsType);
    }
    if (request.op!=books::Op::None) {
        if (request.op==books::Op::Read) show(origin);
        else if (request.op==books::Op::Page) drawer=books::Drawer(request.index);
        else if (origin==View::Books) bookAction(request.op,request.index);
        else {
            note.clear();
            newsType=books::adjusted(newsType,request,true);
            auto stored=books::ReadingSettings(newsType);
            if (!save("paperType",std::string(reinterpret_cast<char*>(&stored),sizeof(stored))))
                note="Could not save style.";
        }
        return true;
    }
    return false;
}
#endif

static std::string prose(const std::string& source) {
    std::vector<Line> blocks;
    if (source.size()>16384 || !parseMarkdown(source,blocks)) return source;
    std::string body;
    for (auto& block:blocks) body += block.text+"\n";
    return body;
}

void Desk::news(News action,size_t row) {
#if FREEINK_DEVICE_EEGO_A4
    newspaper.opening=action;
    if (action==News::Lead || action==News::Paper) newspaper.parts.clear();
#endif
    auto before=edition->view();
    edition->submit({action,row});
    if (before==edition->view()) {
#if FREEINK_DEVICE_EEGO_A4
        edition->service(pocketlink::online(),now);
#else
        edition->work(pocketlink::online(),now);
#endif
    }
    offset=focus=0;
    earlier.clear();
    menu=false;
    passage.clear();
}

void Desk::news() {
    title="Edition";
    if (!edition) { note="Configure the Edition server."; return; }
    auto issue=edition->view();
    note=issue->error;
    auto link=[&](const std::string& label,News action,size_t row=0,const std::string& detail={}) {
        if (wire.readOnly() && (action==News::ReadNext || action==News::Save || action==News::Pair)) return;
        add(label,[this,action,row]{news(action,row);},detail);
    };
    if (!issue->paired) {
        if (!issue->code.empty()) { code=issue->code; url=issue->url; link("Cancel",News::Cancel); }
        else link("Pair Edition",News::Pair,0,"Approve the QR on your phone");
        return;
    }
    if (issue->storage) {
#if FREEINK_DEVICE_EEGO_A4
        newspaper.sync(screen,*issue,wire.readOnly());
#else
        auto& info=issue->offline;
        title="Sync";
        link("Done",News::Back);
        link("Sync now",info.budget ? News::Sync : News::Refresh,0,std::to_string(info.available)+" posts");
        if (note.empty()) note=info.message;
#endif
        return;
    }
#if FREEINK_DEVICE_EEGO_A4
    if (menu || Newspaper::visible(*issue)) return;
    if (issue->front) {
        if (note.empty()) note=issue->paper ? "No edition published yet" :
            pocketlink::online() ? "Opening the paper..." : "Waiting for connection";
        return;
    }
#else
    if (issue->article) {
        const auto& a=*issue->article;
        title=a.title;
        total=a.text.size();
        if (!menu) return;
        link("Back to list",News::Back);
        link(a.saved ? "Unsave" : "Save",News::Save);
        link(a.read ? "Next article" : "Read & next",News::ReadNext);
        return;
    }
    if (issue->front && issue->contents==News::None && issue->brief()) {
        const auto& s=*issue->brief();
        title=s.title;
        if (passage.empty()) passage=prose(s.text);
        total=passage.size();
        if (!menu) return;
        for (size_t i=0;i<s.credits.size();++i)
            link(s.credits[i].title,News::Citation,i,s.credits[i].outlet);
        if (s.topicID) link("Open section",News::Topic,issue->section,std::to_string(s.unread)+" unread");
        if (issue->topic) link("Back to section",News::TopicBack);
        auto& sections=issue->publication()->sections;
        auto next=issue->section+1;
        if (next<sections.size()) link("Next section",sections[next].kind=="article" ? News::Single : News::Section,next);
    }
    link("Paper",News::Paper);
    link("Stories",News::Stories);
    link("Sections",News::Topics);
    link("Inbox",News::Inbox);
    link("Feeds",News::Feeds);
    link("Saved",News::Saved);
    link("Sync",News::Storage);
    size_t nav=items.size();
    if (issue->front && issue->paper && issue->contents!=News::None) {
        auto& sections=issue->publication()->sections;
        if (issue->topic) title=issue->paper->sections[issue->topicIndex].title;
        for (size_t i=0;i<sections.size();++i) {
            auto& s=sections[i];
            if (!issue->topic && s.kind!=(issue->contents==News::Topics ? "topic" : "story")) continue;
            auto detail=s.topicID ? std::to_string(s.unread)+" unread" : s.topic;
            link(s.title,s.kind=="article" ? News::Single : News::Section,i,detail);
        }
        if (issue->topic && !issue->topic->next.empty()) link("More",News::TopicNext);
        if (issue->topic && !issue->pages.empty()) link("Previous",News::TopicPrevious);
    } else if (!issue->front) {
        auto start=issue->offset;
        if (issue->directory) {
            for (size_t i=start;i<issue->feeds.size() && i<start+Issue::feedRows;++i)
                link(issue->feeds[i].name,News::Open,i,std::to_string(issue->feeds[i].unread)+" unread");
        } else {
            for (size_t i=start;i<issue->rows().size() && i<start+Issue::pageSize;++i)
                link(issue->rows()[i].title,News::Open,i,issue->rows()[i].source);
        }
        if (issue->later()) link("More",News::Next);
        if (issue->earlier()) link("Previous",News::Previous);
    }
    std::rotate(items.begin(),items.begin()+nav,items.end());
#endif
}

#if FREEINK_DEVICE_EEGO_A4
void Desk::openTranscript(const Reading& state,Operation op) {
    messages={};
    if (!state.conversation || state.conversation->starting()) {
        transcriptLayout={};
        return;
    }
    auto& chat=*state.conversation;
    if (chat.partial) messages.blocks.emplace_back().text="[Some messages omitted by Hub]";
    for (auto& message:chat.messages) {
        auto& speaker=messages.blocks.emplace_back();
        speaker.text=message.user ? "You" : "Agent";
        speaker.style=books::Style::Subheading;
        auto body=prose(message.text);
        for (size_t start=0;start<body.size();) {
            auto end=std::min(body.size(),body.find('\n',start));
            if (end>start) {
                auto& block=messages.blocks.emplace_back();
                block.text=body.substr(start,end-start);
                if (message.user) block.style=books::Style::Quote;
            }
            start=end+1;
        }
    }
    if (messages.blocks.empty())
        messages.blocks.emplace_back().text=chat.emptyText(state.history,state.active);
    auto format=newsType;
    format.smooth=false;
    transcriptLayout.compose(messages,format);
    bool updating=holding && op==Operation::Open;
    transcript.open(transcriptLayout.pages.size(),op,state,updating);
}

void Desk::conversationPage() {
    books::Publication book;
    screen.sheet(*transcriptLayout.render(book,messages,transcript.page));
    nav::parent(screen,"Sessions");
    nav::menu(screen);
    auto& chat=*reader.view()->conversation;
    bool snow=screen.theme==Theme::SnowCrash;
    if (snow) deck::transport(screen,transcript,reader.view()->updates);
    else screen.button(latest,false);
    if (snow && note.empty()) {
        ui::plate(screen,154,5,205,53,9);
        activity::mask(screen,chat.session,163,14,3,false);
        screen.text(Sans(labelSize,true),209,39,title,144,false,true);
    } else screen.text(Sans(labelSize,!note.empty()),154,41,note.empty() ? title : note,207,true);
    screen.fill(18,63,516,1);
    if (!snow) screen.fill(18,685,516,1);
    if (!snow && !transcript.partial()) screen.fill(18,683,int(516*(transcript.page+1)/transcript.count),4);
    if (!snow && transcript.previous()) screen.button({0,686,184,82,transcript.backLabel()},false);
    if (wire.readOnly() && !chat.previewOnly && !chat.messages.empty()) {
        screen.button({reply.x,reply.y,reply.w,reply.h,"Remix"},false);
    } else if (wire.readOnly() || chat.previewOnly) {
        bool split=transcript.partial() && transcript.count>1;
        if (split) screen.text(Sans(labelSize),reply.x,26,transcript.window(),reply.w,true);
        screen.text(Sans(labelSize),reply.x,split ? 51 : 41,transcript.counter(true),reply.w,true);
    } else screen.button(reply,false);
    if (!snow && transcript.next()) screen.button({368,686,184,82,transcript.forwardLabel()},false);
}

bool Desk::conversationInput(Input input) {
    auto k=input.key;
    if (k==Key::Tap) {
        if (parent.contains(input)) { back(); return true; }
        if (latest.contains(input)) { session(Operation::Refresh); return true; }
        if (reply.contains(input)) {
            auto chat=reader.view()->conversation;
            if (chat->previewOnly) return false;
            if (wire.readOnly()) {
                if (chat->messages.empty()) return false;
                writing.excerpt(*chat);
                entry=Entry::Remix;
            } else edit(Entry::Message);
            return true;
        }
        if (input.y<nav::bar && input.x<nav::menuLeft) return false;
        if (input.x<184) k=Key::Up;
        else if (input.y>=nav::bar && input.x>=368) k=Key::Down;
    }
    bool previous=k==Key::Up || k==Key::Left || k==Key::SwipeRight;
    if (previous || k==Key::Down || k==Key::Right || k==Key::SwipeLeft) {
        auto before=transcript.page;
        auto action=transcript.turn(previous ? 1 : -1);
        if (action==Operation::None) return before!=transcript.page;
        session(action);
        return true;
    }
    menu=true;
    focus=0;
    return true;
}
#endif

void Desk::session(Operation op,std::string ref) {
    if (!draft.text.empty() || !draft.mutation.empty()) {
        checkDraft();
        return;
    }
#if FREEINK_DEVICE_EEGO_A4
    if (hubRead.valid()) return;
    auto previous=reader.view()->conversation;
    opening={op,ref};
#endif
    reader.submit({op,std::move(ref)});
#if FREEINK_DEVICE_EEGO_A4
    bool window=op==Operation::Open || op==Operation::Older || op==Operation::Newer ||
                (op==Operation::Refresh && previous);
    if (window || (wire.readOnly() && (op!=Operation::Back || !reader.view()->project.key.empty()))) {
        auto resident=reader.view();
        if (resident->busy && loadingTranscript(op,*resident)) {
            if (op==Operation::Open) openTranscript(*resident,op);
            holding=resident;
        }
        bool started=hubRead.start([this,previous,time=now,online=pocketlink::online()] {
            reader.work(online,time);
            return reader.view()->conversation!=previous;
        });
        if (!started) {
            reader.failRead();
            if (holding && !previous) openTranscript(*reader.view(),op);
            holding.reset();
            opening={};
        }
        menu=false;
        return;
    }
#endif
    reader.work(pocketlink::online(),now);
#if FREEINK_DEVICE_EEGO_A4
    // Failed reads keep the same immutable window and its local page.
    auto state=reader.view();
    if (state->conversation!=previous) openTranscript(*state,op);
#endif
    pocketlink::prioritizeHub(reader.peerHost());
    offset=focus=0;
    menu=false;
    earlier.clear();
    passage.clear();
}

void Desk::sessions() {
    auto state=reader.view();
    title="Evener";
    note=state->problem;
    auto link=[&](std::string label,Operation op,std::string ref={},std::string detail={}) {
        add(label,[this,op,ref]{session(op,ref);},detail);
    };
    if (!state->comparison.empty()) {
#if FREEINK_DEVICE_EEGO_A4
        title="Compare with Hub";
#else
        title="Check "+state->comparison;
#endif
        link("Cancel",Operation::Cancel,{},state->address);
        return;
    }
    if (!state->paired) {
#if FREEINK_DEVICE_EEGO_A4
        link("Pair with Hub",Operation::Pair,{},"Send evener.invite by Taildrop or use the card");
#else
        link("Pair with Hub",Operation::Pair,{},"Use evener.invite on the card");
#endif
        return;
    }
    if (state->picker) {
        const auto& picker=*state->picker;
        bool models=picker.kind==Operation::Models || picker.kind==Operation::Providers;
        title=models ? "Model" : "Directory";
        if (models) {
            if (picker.kind==Operation::Models) link("Hub default",Operation::Choose);
            link("All models",Operation::Models);
            link("Providers",Operation::Providers);
        } else {
            link("Recent",Operation::Locations);
            link("Projects",Operation::LaunchProjects);
            link("Browse",Operation::Folders);
            if (picker.kind==Operation::Folders) {
                link("Use folder",Operation::UseFolder,{},picker.folder);
                if (picker.folder!="/")
                    link("Up one level",Operation::Folders,picker.folder.substr(0,std::max<size_t>(1,picker.folder.rfind('/'))));
            }
        }
        for (size_t i=picker.page;i<picker.choices.size() && i<picker.page+LaunchMenu::rows;++i) {
            auto& row=picker.choices[i];
            link(row.name.empty() ? row.target.model : row.name,Operation::Choose,row.target.key(),
                 models ? row.target.provider : row.target.cwd);
        }
        if (picker.later()) link("More",Operation::Next);
        if (picker.earlier()) link("Previous",Operation::Previous);
        return;
    }
    if (state->conversation) {
        const auto& chat=*state->conversation;
        title=chat.session.title;
        if (!chat.starting() && !menu) {
#if FREEINK_DEVICE_X4
            if (passage.empty()) {
                for (const auto& message:chat.messages) {
                    passage += message.user ? "YOU\n" : "AGENT\n";
                    passage += prose(message.text)+"\n";
                }
            }
            total=passage.size();
#endif
            return;
        }
        if (!wire.readOnly() && !chat.previewOnly)
            add(chat.starting() ? "Write first prompt" : "Reply",[this]{edit(Entry::Message);},chat.session.project);
        if (chat.starting()) {
            link("Directory",Operation::Locations,{},chat.target.cwd);
            link("Model",Operation::Models,{},chat.target.model.empty() ? "Hub default" : chat.target.model);
            link("Sessions",Operation::Back);
        } else conversationActions(*state,link);
        return;
    }
#if FREEINK_DEVICE_EEGO_A4
    sessionList(*state);
#else
    if (state->project.key.empty()) link("New session",Operation::NewSession);
    for (const auto& row:state->sessions) link(row.title,Operation::Open,row.ref,row.project);
    for (const auto& project:state->projects) link(project.name,Operation::Project,project.key);
    if (state->more) link("More",Operation::Next);
    if (state->offset) link("Previous",Operation::Previous);
    if (!state->project.key.empty()) {
        link("Start here",Operation::NewSession,{},state->project.name);
        link("Current",Operation::Current);
        link("Recent",Operation::Recent);
        link("Archived",Operation::Archived);
    }
    link("Live",Operation::Live);
    link("Needs you",Operation::Attention);
    link("Working",Operation::Working);
    link("Waiting",Operation::Waiting);
    link("Idle",Operation::Idle);
    link("Projects",Operation::Projects);
#endif
}

void Desk::edit(Entry target) {
    if (target==Entry::Message) {
        auto chat=reader.view()->conversation;
        if (!chat || chat->instance.empty()) { note="Open the session again."; return; }
        if (draft.instance!=chat->instance || draft.ref!=chat->session.ref) {
            if (!draft.text.empty()) { note="Finish the other draft first."; return; }
            draft={};
            draft.ref=chat->session.ref;
            draft.instance=chat->instance;
            draft.target=chat->target;
        }
        if (!draft.mutation.empty()) { checkDraft(); return; }
        typed=draft.text;
    } else typed.clear();
#if FREEINK_DEVICE_EEGO_A4
    if (target==Entry::Message) writing.open(std::move(typed),1024);
    typewriter={};
#else
    keyboard={};
#endif
    entry=target;
}

#if FREEINK_DEVICE_EEGO_A4
size_t Desk::entryLimit() const {
    return entry==Entry::Ssid ? 32 : entry==Entry::Message ? 1024 : 64;
}
#endif

void Desk::checkDraft() {
    show(View::Review);
    earlier.clear();
    offset=0;
    passage.clear();
    auto chat=reader.view()->conversation;
    if (chat && chat->starting()) {
        const auto& target=chat->target;
        passage=target.source+"\n"+target.cwd+"\n"+
            (target.model.empty() ? "Hub default" : target.provider+" / "+target.model)+"\n\n";
    } else if (chat) passage=chat->session.title+"\n\n";
    passage+=draft.text;
    total=passage.size();
}

void Desk::review() {
    title=draft.target.source.empty() ? "Review reply" : "Review prompt";
    auto chat=reader.view()->conversation;
    if (!chat || chat->session.ref!=draft.ref || chat->instance!=draft.instance) {
        note="Session changed. Draft held.";
        return;
    }
    if (!menu) return;
    add("Review from start",[this]{checkDraft();});
    if (draft.mutation.empty()) add("Edit",[this]{edit(Entry::Message);});
    if (!draft.text.empty() && next>=total)
        add(!draft.mutation.empty() ? "Retry delivery" : chat->starting() ? "Start session" : "Send reply",
            [this]{send();},draft.mutation.empty() ? chat->session.title : "May resend with the same ID");
    add(draft.mutation.empty() ? "Discard draft" : "Forget receipt",[this]{
        draft={};
        show(View::Evener);
        offset=0;
        earlier.clear();
        passage.clear();
    });
}

void Desk::send() {
    if (!pocketlink::online()) { note="Reconnect first."; return; }
    auto chat=reader.view()->conversation;
    if (!chat || chat->session.ref!=draft.ref || chat->instance!=draft.instance) return;
    if (draft.mutation.empty() && !draft.prepare(wire,reader.pairedHub())) {
        note="Could not confirm destination.";
        return;
    }
    auto result=draft.deliver(wire,reader.pairedHub());
    if (result==Delivery::Unknown || result==Delivery::Storage || result==Delivery::Refused) {
        note=result==Delivery::Refused ? "Hub refused. Draft kept." : "Delivery uncertain. Draft kept.";
        focus=0;
        return;
    }
    auto started=draft.startedRef;
    draft={};
    show(View::Evener);
    session(started.empty() ? Operation::Refresh : Operation::Started,started);
}

void Desk::list() {
    items.clear();
    code.clear();
    url.clear();
#if FREEINK_DEVICE_EEGO_A4
    sessionHits.clear();
    if (bookList()) { library(); return; }
#endif
    switch (view) {
        case View::Hubs: break;
        case View::Home:
#if FREEINK_DEVICE_EEGO_A4
            home();
            break;
        case View::Settings: case View::Themes: case View::Reading: case View::Turns: break;
#else
            title="Distraction";
            add("Books",[this]{show(View::Library);},"Library and recent book");
            add("Edition",[this]{show(View::Edition);offset=0;passage.clear();earlier.clear();},"Paper, stories and feeds");
            add("Evener",[this]{show(View::Evener);offset=0;passage.clear();earlier.clear();},"Projects and sessions");
            add("Network",[this]{show(View::Network);},pocketlink::online() ? "Tailscale connected" : "Wi-Fi and Tailscale");
            add("Receive files",[this]{show(View::Files);},"Taildrop");
            add("Sleep",[this]{sleep();});
            break;
        case View::Settings: case View::Themes: case View::Reading: case View::Turns:
            break;
#endif
        case View::Restart:
#ifdef EEGO_A4_TRIAL
            title="Open CrossPoint?";
            add("Cancel",[this]{back();},"Stay in Distraction");
            add("Restart",[this]{
                if (!draft.text.empty() || !draft.mutation.empty()) {
                    note="Finish the Evener draft first.";
                    return;
                }
                if (!restartReader()) note="Could not restart safely.";
            },"Return to CrossPoint");
#endif
            break;
        case View::Network:
            title="Network";
            if (network.stage==Stage::Login && network.detail.starts_with("https://login.tailscale.com/")) {
                url=network.detail;
                code="Scan to sign in";
                add("Done",[this]{back();});
                break;
            }
#if FREEINK_DEVICE_EEGO_A4
            networkList();
#else
            add("Join Wi-Fi",[this]{edit(Entry::Ssid);},network.stage==Stage::Online ? "Tailscale online" :
                network.detail.empty() ? "Enter the network name" : network.detail);
#endif
            break;
        case View::Library: library(); break;
        case View::Books:
#if FREEINK_DEVICE_X4
            title=name==":railway" ? "The Tidal Railway" : name;
            if (menu) add("Back to library",[this]{show(View::Library);});
#else
            bookMenu();
#endif
            break;
        case View::Type: type(); break;
        case View::Review: review(); break;
        case View::Edition: news(); break;
        case View::Evener: sessions(); break;
        case View::Files: {
            title="Taildrop";
            std::string detail="Waiting for Tailscale";
            if (wire.readOnly()) detail="Available on the physical reader";
            else if (receiverRequested) {
                receiver=transfer();
                detail=receiver.text;
            }
            else if (!card()) detail="Insert a microSD card";
            else if (network.stage==Stage::Login || network.stage==Stage::Denied ||
                     network.stage==Stage::Offline || network.stage==Stage::Failed)
                detail="Connect in Settings > Network";
#if FREEINK_DEVICE_EEGO_A4
            nav::heading(screen,"Home","Receive files");
            screen.text(Sans(21,true),20,236,"TAILDROP",512,true);
            if (receiverRequested && receiver.ready) {
                screen.text(Serif(34,true),20,303,"Ready to receive",512,true);
                screen.text(Sans(24),20,365,detail,512,true);
            } else screen.text(Serif(26,true),20,303,detail,512,true);
            return;
#else
            add("Done",[this]{back();},detail);
#endif
            break;
        }
    }
#if FREEINK_DEVICE_X4
    if (menu && (view==View::Books || (view==View::Edition && (edition->view()->article || edition->view()->contents==News::None)))) {
        Item style{"Reading style","Aa",[this]{origin=view;show(View::Type);}};
        items.insert(items.begin(),std::move(style));
    }
    if (menu && view!=View::Review) add("Continue reading",[this]{back();});
#endif
}

bool Desk::reading() {
    if (menu || entry!=Entry::None) return false;
#if FREEINK_DEVICE_EEGO_A4
    if (bookList()) return false;
#endif
    if (view==View::Books || view==View::Review) return true;
    if (view==View::Evener) {
        auto live=reader.view();
        return !live->picker && live->conversation && !live->conversation->starting();
    }
    if (view!=View::Edition || !edition) return false;
    auto issue=edition->view();
    return !issue->storage && (issue->article || (issue->front && issue->brief() && issue->contents==News::None));
}

void Desk::page() {
#if FREEINK_DEVICE_EEGO_A4
    if (view==View::Evener) { conversationPage(); return; }
#endif
    if (view==View::Books) {
#if FREEINK_DEVICE_X4
        auto buffer=book.read(offset,4096);
        next=offset+screen.passage(title,buffer,bookType,total ? 100*uint64_t(offset)/total : 0);
#else
        bookPage();
        return;
#endif
    } else {
        std::string_view body=passage;
        if (view==View::Edition && edition->view()->article) body=edition->view()->article->text;
        if (offset>body.size()) offset=0;
        body.remove_prefix(offset);
        next=offset+screen.passage(title,body,newsType,total ? 100*uint64_t(offset)/total : 0);
    }
    int y=screen.height-80;
    screen.fill(16,y-1,screen.width-32,1);
#if FREEINK_DEVICE_X4
    const char* action=view!=View::Review ? "OK for menu" : next<total ? "OK for next" : "OK for options";
    screen.text(Sans(labelSize),16,y+49,"Up / Down to turn",screen.width/2+18);
    screen.text(Sans(labelSize,true),screen.width/2+36,y+49,action,screen.width/2-42,true);
#else
    int w=screen.width/3;
    if (view==View::Review) {
        screen.button({0,y,w,78,"Earlier"},false);
        if (draft.mutation.empty()) screen.button({w,y,w,78,"Edit"},false);
        screen.button({2*w,y,w,78,next<total ? "Next" : "Options"},true);
        return;
    }
    screen.button({0,y,w,78,"Menu"},false);
    screen.button({w,y,w,78,"Aa"},false);
    screen.button({2*w,y,w,78,next<total ? "Next" : "Options"},false);
#endif
}

void Desk::draw() {
    drawPage();
#if FREEINK_DEVICE_EEGO_A4
    if (screen.covered) drawSettings(false);
    else finishPage(switcherTab());
#endif
}

#if FREEINK_DEVICE_EEGO_A4
void Desk::finishPage(bool tab) {
    if (tab) settings_ui::switcherTab(screen,view==View::Home);
#ifdef EEGO_A4_TURN_SETTINGS
    // The switcher and the page must have the same polarity on both staged and visible turns.
    if (screen.night) invertReadingPage();
#endif
}
#endif

void Desk::drawPage() {
    clear();
#ifdef EEGO_A4_TURN_SETTINGS
    screen.night=turnSettings.waveform==a4::Waveform::DirectBlack && paging();
#endif
#if FREEINK_DEVICE_EEGO_A4
    if (hubRead.valid()) {
        if (holding) {
            books::Publication book;
            screen.sheet(*transcriptLayout.render(book,messages,transcript.page));
            deck::loading(screen,transcript,loadingTranscript(opening.op,*holding));
            return;
        }
        auto state=reader.view();
        bool chat=opening.op==Operation::Open || (opening.op!=Operation::Back && state->conversation);
        nav::waiting(screen,chat ? "Opening conversation…" : "Opening sessions…");
        if (opening.op==Operation::Open) {
            if (auto selected=state->session(opening.ref)) sessionPreview(screen,*selected);
        }
        return;
    }
#endif
#if FREEINK_DEVICE_EEGO_A4
    // Remove traces of the password or pairing codes even when a successful
    // background sign-in changes the page without another tap.
    bool compare=view==View::Evener && !reader.view()->comparison.empty();
    clean |= (passwordVisible && entry!=Entry::Password) || (comparing && !compare);
    passwordVisible=entry==Entry::Password;
    comparing=compare;
    auto previousCode=std::move(url);
    if (!previousCode.empty() && entry!=Entry::None) clean=true;
    if (entry==Entry::OpenNetwork) {
        Stations::openNetwork(screen,ssid);
        return;
    }
#endif
    if (entry!=Entry::None) {
#if FREEINK_DEVICE_EEGO_A4
        if (entry==Entry::Message || entry==Entry::Remix) {
            writing.draw(screen,draft.target.source.empty() ? "Reply" : "First prompt");
            return;
        }
        bool password=entry==Entry::Password, practice=entry==Entry::Practice;
        nav::heading(screen,"Wi-Fi",practice ? "Try keys" : password ? "Password" : "Name");
        const char* confirm=practice ? "Done" :
                            typed.empty() && (secured || !password) ? "" : password ? "Join" : "Next";
        keycaps.clear();
        typewriter.draw<Slug>(screen,typed,entryLimit(),practice ? "Practice only   /   Nothing sent" :
            password ? pocket::WifiSsidLabel(ssid) : "Network name",
            confirm,[&](Slug item,int x,int y,int w,int h,int value) {
                keycaps.push_back({item,x,y,w,h,value});
            });
#else
        keyboard.draw(screen,entry==Entry::Ssid ? "Network name" : entry==Entry::Password ? "Wi-Fi password" :
                      draft.target.source.empty() ? "Reply" : "First prompt",typed,"Done");
#endif
        return;
    }
    list();
#if FREEINK_DEVICE_EEGO_A4
    clean |= !previousCode.empty() && previousCode!=url;
    if (!sessionHits.empty() || view==View::Files) return;
    if (view==View::Edition && edition && edition->view()->storage) return;
    if (view==View::Type && !bookList()) return;
    if (view==View::Home) return;
    if (view==View::Hubs || view==View::Settings || view==View::Themes) { settings(); return; }
    if (view==View::Reading || view==View::Turns) { readingControls(); return; }
    if (view==View::Restart) { restartPage(); return; }
    if (view==View::Network && url.empty()) { networks(); return; }
    if (view==View::Evener && !reader.view()->comparison.empty()) {
        auto live=reader.view();
        auto value=live->comparison;
        screen.heading(title);
        screen.text(Serif(textSize),20,160,"Check all eight groups before",512,true);
        screen.text(Serif(textSize),20,201,"approving this reader.",512,true);
        screen.text(Sans(titleSize,true),18,318,value.substr(0,19),516,true);
        screen.text(Sans(titleSize,true),18,382,value.substr(20),516,true);
        screen.text(Sans(labelSize),18,476,live->address,516,true);
        screen.text(Sans(labelSize,true),18,548,!live->problem.empty() ? "Reconnecting to Hub" :
                    live->pending ? "Waiting for approval" : "Contacting Hub",516,true);
        screen.fill(18,686,516,1);
        screen.button({0,691,552,76,"Cancel"},false);
        return;
    }
    if (view==View::Edition && edition && edition->view()->paired) {
        auto issue=edition->view();
        if (menu) {
            newspaper.menu(screen,*issue,pocketlink::online(),wire.readOnly());
            return;
        }
        if (Newspaper::visible(*issue)) {
            newspaper.draw(screen,*issue,newsType,pocketlink::online(),immersive,revealed);
            return;
        }
        if (newspaper.loading || (issue->front && !issue->paper && issue->error.empty() && pocketlink::online())) {
            nav::waiting(screen,edition_ui::loadingText(newspaper.opening));
            if (issue->front) return;
        } else nav::menu(screen);
        if (!issue->front) newspaper.feeds(screen,*issue);
        else if (!newspaper.loading) {
            nav::heading(screen,"Home",title);
            screen.text(Serif(textSize),18,350,note,516,true);
        }
        return;
    }
#endif
    if (reading()) { page(); return; }
#if FREEINK_DEVICE_EEGO_A4
    auto bookTarget=[&](books::Op op,int x,int y,int w,int h,size_t i) {
        readingTargets.push_back({Hit{x,y,w,h,{}},{op,i}});
    };
    if (view==View::Library && bookView.index.active) {
        readingTargets.clear();
        books::Finder::catalog(screen,bookView,bookTarget);
        return;
    }
    if (view==View::Books && bookView.mode==books::Mode::Contents) {
        readingTargets.clear();
        books::PageImages::contents(screen,bookView,bookTarget);
        return;
    }
    if (menu && !bookList()) {
        bool held=view==View::Books && !bookView.held.empty();
        nav::heading(screen,view==View::Review ? "Draft" : "Home",held ? "" : view==View::Books ? "Books" : view==View::Evener ? "Evener" : title);
        if (held) ui::key(screen,nav::parentWidth,0,400-nav::parentWidth,nav::bar,"End swap");
        ui::key(screen,400,0,152,nav::bar,"Close");
    } else {
        auto from = view==View::Library ? (bookView.folder.empty() ? "Home" : "Up") :
                    view==View::Books ? "Book" : view==View::Type ? "Type" :
                    view==View::Network ? "Settings" : view==View::Evener && reader.view()->picker ? "Back" : "Home";
        nav::heading(screen,from,view==View::Library ? "Books" : title);
    }
#else
    screen.heading(title);
#endif
#if FREEINK_DEVICE_EEGO_A4
    if (view==View::Library) {
        readingTargets.clear();
        if (bookView.card) books::Finder::entrance(screen,bookTarget);
        books::Finder::draw(screen,bookView,bookTarget);
        if (!note.empty()) screen.text(Sans(labelSize),16,685,note,screen.width-32,true);
    } else
#endif
    if (!url.empty()) {
        screen.qr(url);
        screen.text(Sans(textSize,true),14,screen.height-122,code,screen.width-28,true);
    } else {
        focus=std::min(focus,items.empty() ? size_t(0) : items.size()-1);
        size_t begin=focus/6*6;
        for (size_t i=begin;i<items.size() && i<begin+6;++i) {
            auto& row=items[i];
            int y=92+int(i-begin)*94;
            bool active=focus==i;
#if FREEINK_DEVICE_EEGO_A4
            if (row.book==books::Op::ToggleMark) ui::rocker(screen,screen.width-90,y+47,80,"",bookView.marked);
            else if (menu || bookList()) nav::chevron(screen,screen.width-42,y+47,true);
            if (active && (!menu || focus)) screen.fill(9,y+13,5,65);
            if (i>begin) ui::separator(screen,24,y-1,screen.width-48);
            active=false;
            auto& rowFace=ui::title(screen.theme,textSize);
#else
            auto& rowFace=Serif(textSize,true);
            if (active) screen.fill(12,y,screen.width-24,91);
#endif
            int left=25, right=screen.width-25;
#if FREEINK_DEVICE_EEGO_A4
            if (menu || bookList()) right-=30;
            if (row.book!=books::Op::None) {
                books::menuIcon(screen,row.book,left,y+47);
                left+=48;
                if (row.book==books::Op::ToggleMark) right-=44;
            } else if (view==View::Library) {
                books::spine(screen,left,y+47,bookView.rows[i]);
                left+=62;
            }
#endif
            screen.text(rowFace,left,y+(row.detail.empty() ? 56 : 38),row.title,right-left,false,active);
            screen.text(Sans(labelSize),left,y+73,row.detail,right-left,false,active);
        }
#if FREEINK_DEVICE_EEGO_A4
        if (menu && view==View::Books && !bookList()) {
            books::PageDial::draw(screen,bookView);
            return;
        }
#endif
        if (!note.empty()) screen.text(Sans(labelSize),16,687,note,screen.width-32,true);
    }
    int y=screen.height-76,w=screen.width/3;
#if FREEINK_DEVICE_X4
    screen.fill(15,y,screen.width-30,1);
    if (!url.empty() && !items.empty()) screen.button({0,y,screen.width,76,"OK   "+items.front().title},false);
    else if (!items.empty()) {
        auto count=std::to_string(focus+1)+" / "+std::to_string(items.size());
        screen.text(Sans(labelSize),16,y+47,"Up / Down",w);
        screen.button({w,y,w,76,count},false);
        screen.button({2*w,y,w,76,"OK selects"},false);
    }
#else
    screen.fill(15,y,screen.width-30,1);
    if (bookList() || items.size()>6) {
        bool previous=bookList() ? bookView.previous : focus>=6;
        bool more=bookList() ? bookView.next : (focus/6+1)*6<items.size();
        if (previous) screen.button({0,y,w,76,"Previous"},false);
        if (more) screen.button({2*w,y,w,76,"Next"},false);
        if (previous || more) {
            auto current=bookList() ? bookView.offset : focus;
            auto count=bookList() ? bookView.total : items.size();
            auto capacity=bookList() ? bookView.perPage() : 6;
            screen.text(Sans(labelSize),w,y+47,std::to_string(current/capacity+1)+" / "+
                        std::to_string((count+capacity-1)/capacity),w,true);
        }
    } else if (menu && (view==View::Books || view==View::Evener)) {
        screen.text(Sans(labelSize),24,y+47,title,screen.width-48,true);
    } else if (!url.empty()) screen.button({2*w,y,w,76,items.front().title},false);
#endif
}

bool Desk::turn(bool forward) {
#if FREEINK_DEVICE_EEGO_A4
    if (view==View::Books) return bookMore(forward);
#endif
    if (forward) {
        if (next<=offset || next>=total) return false;
        if (earlier.size()==128) earlier.erase(earlier.begin());
        earlier.push_back(offset);
        offset=next;
    } else {
        if (!offset) return false;
        if (!earlier.empty()) {
            offset=earlier.back();
            earlier.pop_back();
        } else {
            // After reopening, find the last page ending at the saved anchor.
            size_t start=offset>4096 ? offset-4096 : 0;
            std::string before;
#if FREEINK_DEVICE_X4
            if (view==View::Books) before=book.read(start,offset-start);
            else
#endif
            if (view==View::Edition && edition->view()->article)
                before=edition->view()->article->text.substr(start,offset-start);
            else before=passage.substr(start,offset-start);
            if (before.empty()) return false;
            size_t cursor=0;
            while (cursor<before.size()) {
                size_t n=screen.passage("",std::string_view(before).substr(cursor),view==View::Books ? bookType : newsType,0);
                if (!n || cursor+n>=before.size()) break;
                cursor+=n;
            }
            offset=start+cursor;
        }
    }
    return true;
}

#if FREEINK_DEVICE_EEGO_A4
bool Desk::canSwitch() {
    if (hubRead.valid()) return false;
    return edition && !menu && entry==Entry::None && url.empty() && note.empty() &&
        (view==View::Home || view==View::Library || paging() ||
         (view==View::Edition && edition->view()->paired && !edition->view()->storage && !edition->navigating()) ||
         (view==View::Evener && (!sessionHits.empty() || reading())));
}

bool Desk::switcherTab() {
    return canSwitch() && (view==View::Home || view==View::Library || (paging() && bars().header));
}

bool Desk::paging() {
    if (screen.covered) return false;
    if (view==View::Books) return reading() && bookView.mode==books::Mode::Reading && bookView.sheet;
    return view==View::Edition && reading() && !edition->navigating() && Newspaper::visible(*edition->view());
}
#endif

bool Desk::input(Input input) {
#if FREEINK_DEVICE_EEGO_A4
    if (hubRead.valid()) {
        if (input.key==Key::Back || (input.key==Key::Tap && nav::cancelAt(input.x,input.y))) {
            reader.cancelRead();
            if (opening.op==Operation::None) show(View::Home);
        } else if (holding) {
            auto k=input.key;
            if (input.releaseX>=0 && deck::shuttle(transcript,input.x,input.y,input.releaseX-input.x,input.releaseY-input.y))
                return true;
            if (k==Key::Tap && input.y>=deck::transportTop) {
                if (input.x<184) k=Key::Up;
                if (input.x>=368) k=Key::Down;
            }
            if (k==Key::Up || k==Key::Left || k==Key::SwipeRight) return transcript.moveWithin(1);
            if (k==Key::Down || k==Key::Right || k==Key::SwipeLeft) return transcript.moveWithin(-1);
        }
        return false;
    }
#endif
#if FREEINK_DEVICE_EEGO_A4
    // A light slide owns the contact through lift. Its end point also
    // serves the keyboard, but must never drag a socket or turn a dial.
    if (entry!=Entry::None || input.key==Key::Slide || input.key==Key::Release)
        return dispatch(input);
    if (view==View::Network && url.empty() && (survey || !wire.readOnly())) {
        if (input.key==Key::Up || input.key==Key::Down) return dial.step(input.key==Key::Up ? -1 : 1);
        if (input.releaseX>=0 && input.y>=Stations::top && input.y<Stations::base) return networkInput(input);
        if (input.key==Key::Confirm) return dial.count && !wire.readOnly() && networkInput({Key::Tap,240,Stations::base+40});
    }
    if (view==View::Hubs) {
        if (input.key==Key::Up || input.key==Key::Down)
            return hubPanel.step(input.key==Key::Down ? 1 : -1);
        if (input.releaseY>=0 && hubPanel.pull(input.y,input.releaseY)) return true;
        if (input.releaseX>=0) return hubPanel.patch(input.y,input.releaseX);
    }
    if (view==View::Evener && reading() && screen.theme==Theme::SnowCrash && input.releaseX>=0 &&
        deck::shuttle(transcript,input.x,input.y,input.releaseX-input.x,input.releaseY-input.y))
        return true;
    if (view==View::Evener && !sessionHits.empty() && screen.theme==Theme::SnowCrash &&
        input.releaseY>=0) {
        auto move=deck::drag(input.x,input.y,input.releaseX<0 ? 0 : input.releaseX-input.x,
                             input.releaseY-input.y,[&](int x,int y) {
            for (const auto& [cell,request]:sessionHits)
                if (cell.contains({Key::Tap,x,y})) return request;
            return evener::Request{};
        });
        if (move.op==Operation::Previous || move.op==Operation::Next)
            return sessionInput({move.op==Operation::Previous ? Key::Up : Key::Down});
        if (move.op!=Operation::None) {
            session(move.op,move.ref);
            return true;
        }
    }
    if (view==View::Themes) {
        if (input.key==Key::Up || input.key==Key::Down) {
            themeSplit=settings_ui::splitAt(themeSplit+(input.key==Key::Down ? 1 : -1)*screen.height/6);
            return true;
        }
        if (input.releaseY>=0 && input.y>=nav::bar && input.y<settings_ui::proofEnd) {
            themeSplit=settings_ui::splitAt(input.releaseY);
            return true;
        }
    }
    if (input.releaseY>=0 && (view==View::Settings || screen.covered)) {
        for (const auto& t:settingTargets)
            if (t.item==Setting::Sky && input.y>=t.y && input.y<t.y+t.h &&
                input.x>=t.x && input.x<t.x+t.w) return settingInput(input);
    }
    if (view==View::Reading && !screen.covered) {
        if (input.key==Key::Down || input.key==Key::Up) {
            samplePage=settings_ui::turnSample(samplePage,input.key==Key::Down);
            return true;
        }
        for (const auto& t:settingTargets) {
            if (input.x<t.x || input.x>=t.x+t.w || input.y<t.y || input.y>=t.y+t.h) continue;
            if ((t.item==Setting::LeftEdge || t.item==Setting::RightEdge) && input.releaseY>=0)
                return settingInput({Key::Tap,input.x,std::clamp(input.releaseY,
                    settings_ui::sampleTop+36,settings_ui::sampleBottom-5)});
            if (t.item==Setting::RefreshEvery && input.releaseX>=0)
                return settingInput({Key::Tap,std::clamp(input.releaseX,nav::inset,screen.width-nav::inset-1),input.y});
            if (input.releaseX>=0 && input.y>=settings_ui::sampleTop && input.y<settings_ui::sampleBottom &&
                std::abs(input.releaseX-input.x)>=80) {
                samplePage=settings_ui::turnSample(samplePage,input.releaseX<input.x);
                return true;
            }
        }
    }
    if (screen.covered && thumb.lift(input.x,input.y,input.releaseY)) return previewItem();
    if (input.key==Key::Place) return false;
    if (screen.covered) {
        if (thumb.open && (input.key==Key::Up || input.key==Key::Down))
            return thumb.turn(input.key==Key::Up ? -1 : 1) && previewItem();
        if (thumb.open && input.x>=ThumbIndex::edge && input.y>=nav::bar &&
            input.y<ThumbIndex::bottom && input.releaseY>=0) {
            thumb.touch(input.x,std::clamp(input.releaseY,nav::bar,ThumbIndex::bottom-1));
            return previewItem();
        }
        if (input.key==Key::Back || input.key==Key::SwipeUp) {
            screen.covered=0;
            return true;
        }
        if (input.key==Key::Tap || input.releaseX>=0) return settingInput(input);
        if (input.key!=Key::Power) return false;
        screen.covered=0;
    }
    if ((input.key==Key::SwipeDown && input.y<nav::bar && canSwitch()) ||
        (input.key==Key::Tap && switcherTab() &&
         settings_ui::tabAt(input.x,input.y,view==View::Books && !bookView.held.empty()))) {
        thumb.pull(input.releaseY);
        screen.covered=settings_ui::switcherHeight;
        return true;
    }
    if (view==View::Type && !bookList() && drawer==books::Drawer::Margins &&
        input.y>=books::Typography::sampleTop && input.y<books::Typography::sampleBottom &&
        input.releaseY>=0) return styleInput(input);
    // A track owns horizontal motion from press to lift. A short drag
    // outside a track is neither a tap nor a page turn.
    if (input.releaseX>=0) {
        if (view==View::Settings) return settingInput(input);
        if (view==View::Books && menu && !bookList() && input.y>=books::PageDial::top) {
            input.x=input.releaseX;
            input.key=Key::Tap;
        }
    }
    if (input.key==Key::Drag) return false;
    if (input.key==Key::SwipeUp || input.key==Key::SwipeDown ||
        input.key==Key::SwipeLeft || input.key==Key::SwipeRight) {
        if (view==View::Type && !bookList()) {
            if (input.key==Key::SwipeDown) { show(origin); return true; }
            auto next=books::slide(drawer,input.key==Key::SwipeLeft ? books::Pull::Left :
                                   input.key==Key::SwipeRight ? books::Pull::Right : books::Pull::Up);
            if (next==drawer) return false;
            drawer=next;
            return true;
        }
        if (input.key==Key::SwipeDown) return false;
        if (input.key==Key::SwipeUp) {
            if (!paging()) return false;
            origin=view;
            show(View::Type);
            drawer=books::Drawer::Quick;
            return true;
        }
        if (view==View::Evener && reading()) return conversationInput(input);
        const bool list=bookList() || !sessionHits.empty() ||
                        (view==View::Edition && edition && edition->view()->paired &&
                         !edition->view()->storage && !edition->navigating());
        if (!paging() && (!list || menu || entry!=Entry::None)) return false;
        input.key=input.key==Key::SwipeLeft ? Key::Down : Key::Up;
    }
    if (input.turns.count) {
        if (!paging() || input.turns.count>PageTurns::capacity) return false;
        if (input.turns.count>1) {
            bool changed;
            if (view==View::Books) {
                bool steps[PageTurns::capacity];
                for (unsigned i=0;i<input.turns.count;++i) steps[i]=input.turns.forward(i);
                size_t section=bookView.section, page=bookView.page;
                bookAction(steps[0] ? books::Op::Next : books::Op::Previous,0,{steps,input.turns.count});
                changed=view!=View::Books || section!=bookView.section || page!=bookView.page;
            } else changed=newspaper.turn(input.turns,*edition->view());
            if (changed) revealed={};
            return changed;
        }
    }
    bool cancelTap=input.key==Key::Tap && nav::cancelAt(input.x,input.y);
    if (view==View::Edition && edition && !menu && (cancelTap || input.key==Key::Back)) {
        auto issue=edition->view();
        if (issue->front && issue->paired && !issue->storage && !issue->paper && issue->error.empty() && pocketlink::online()) {
            show(View::Home);
            return true;
        }
    }
    if (view==View::Edition && edition && edition->navigating()) {
        if (input.key==Key::Power) { sleep(); return true; }
        if (input.key==Key::Back && edition->openingPaper()) {
            show(View::Home);
            return true;
        }
        if (!edition->canCancelLoad()) return false;
        bool cancel=newspaper.loading && cancelTap;
        if (!cancel && input.key!=Key::Back) return false;
        edition->cancelLoad();
        newspaper.loading=false;
        return true;
    }
    if (input.key==Key::Tap && paging()) {
        auto visible=bars();
        bool number=view==View::Books ?
            visible.footer && books::ReadingPage::number.contains(input.x,input.y) :
            visible.footer && input.y>=visible.end() && input.x>=176 && input.x<376;
        if (number) {
            // A same-mode refresh can leave unchanged gray edges untouched.
            // Seed from white, then redraw the identical page and controls.
            if ((view==View::Books ? bookType : newsType).smooth) {
                clear();
                present(true);
            }
            clean=true;
            return true;
        }
    }
    if (immersive && input.key==Key::Tap && reading() &&
        ((view==View::Books && bookView.mode==books::Mode::Reading) ||
         (view==View::Edition && Newspaper::visible(*edition->view())))) {
        bool link=view==View::Books ? bookHit(input,false) :
            std::any_of(newspaper.links.begin(),newspaper.links.end(),
                        [&](const auto& target){return target.first.contains(input);});
        if (revealed.tap(input.x,input.y,link)) return true;
    }
    bool preview=view==View::Books && bookView.enlarged();
    bool changed=dispatch(input);
    if (changed) revealed={preview && bookView.mode==books::Mode::Reading && !bookView.held.empty(),false};
    if (view==View::Edition && edition && edition->navigating()) {
        loadHeaderAt=0;
        return false;
    }
    return changed;
#else
    return dispatch(input);
#endif
}

bool Desk::dispatch(Input input) {
    auto k=input.key;
    if (k==Key::None) return false;
    if (k==Key::Power) { sleep(); return false; }
#if FREEINK_DEVICE_EEGO_A4
    if (k==Key::Slide || k==Key::Release) {
        if (entry==Entry::None) return adjustLight(input);
        if (k==Key::Slide || input.releaseY<0) return false;
    }
    if ((view==View::Hubs || view==View::Settings || view==View::Themes || view==View::Reading || view==View::Turns) && k==Key::Tap) return settingInput(input);
    if (view==View::Evener && !reader.view()->comparison.empty()) {
        if (k!=Key::Back && (k!=Key::Tap || input.y<686)) return false;
        session(Operation::Cancel);
        return true;
    }
    if (view==View::Restart && k==Key::Tap) {
        if (input.y<435 || input.y>=530) return false;
        focus=input.x<276 ? 0 : 1;
        k=Key::Confirm;
    }
    if (view==View::Network && entry==Entry::None && url.empty() && k==Key::Tap)
        return networkInput(input);
#endif
    if (entry!=Entry::None) {
        Edit outcome=Edit::Idle;
#if FREEINK_DEVICE_EEGO_A4
        if (entry==Entry::Message || entry==Entry::Remix) {
            auto result=k==Key::Back ? writing.back() :
                        k==Key::Up || k==Key::Down ? writing.step(k==Key::Up ? -1 : 1) :
                        k==Key::Tap || input.releaseY>=0 ? writing.touch(input.x,input.y,input.releaseX,input.releaseY) :
                        Manuscript::Idle;
            if (result==Manuscript::Idle) return false;
            if (result==Manuscript::Changed) return true;
            if (entry==Entry::Message) typed=std::move(writing.text);
            writing={};
            outcome=result==Manuscript::Review ? Edit::Done : Edit::Cancel;
        } else if (k==Key::Back || (k==Key::Tap && parent.contains(input))) outcome=Edit::Cancel;
        else if (entry==Entry::OpenNetwork) {
            if (k==Key::Confirm || (k==Key::Tap && input.y>=Stations::connectTop)) outcome=Edit::Done;
        } else if (k==Key::Up || k==Key::Down) {
            return typewriter.step(typed,k==Key::Up ? -1 : 1);
        } else for (const auto& cap:keycaps) {
            if (input.x<cap.x || input.x>=cap.x+cap.w || input.y<cap.y || input.y>=cap.y+cap.h) continue;
            if (input.releaseY>=0)
                return typewriter.drag(typed,entryLimit(),cap.item,cap.value,
                                       input.releaseX<0 ? 0 : input.releaseX-input.x,input.releaseY-input.y);
            if (k!=Key::Tap) return false;
            if (cap.item!=Slug::Join) return typewriter.apply(typed,entryLimit(),cap.item,cap.value);
            outcome=Edit::Done;
            break;
        }
#else
        outcome=keyboard.press(screen,input,typed,entry==Entry::Ssid ? 32 : entry==Entry::Password ? 64 : 1024);
#endif
        if (outcome==Edit::Idle) return false;
        if (outcome==Edit::Changed) return true;
        if (outcome==Edit::Done && entry==Entry::Ssid) {
            ssid=typed;
            edit(Entry::Password);
            return true;
        }
        if (outcome==Edit::Done && (entry==Entry::Password || entry==Entry::OpenNetwork)) {
            note=pocketlink::join(ssid,typed) ? "Joining Wi-Fi" : "Check network and password.";
        } else if (entry==Entry::Message) {
            draft.text=typed;
            draft.cursor=typed.size();
            if (outcome==Edit::Done || !draft.text.empty()) checkDraft();
        }
        std::fill(typed.begin(),typed.end(),0);
        typed.clear();
        entry=Entry::None;
        return true;
    }
#if FREEINK_DEVICE_EEGO_A4
    if (view==View::Files) {
        if (k!=Key::Back && k!=Key::Confirm && !(k==Key::Tap && parent.contains(input))) return false;
        back();
        return true;
    }
    if (view==View::Books && menu && !bookList() && k==Key::Tap && input.y>=books::PageDial::top) {
        if (!books::PageDial::enabled(bookView)) return false;
        menu=false;
        thumb.previewPage(books::PageDial::destination(input.x,bookView.pages),bookView.pages);
        screen.covered=settings_ui::switcherHeight;
        return previewItem();
    }
    if (view==View::Evener && !sessionHits.empty()) return sessionInput(input);
    if (view==View::Type && !bookList()) return styleInput(input);
    if (view==View::Edition && edition && edition->view()->storage) {
        if (k==Key::Back) { news(News::Back); return true; }
        for (auto& [hit,request]:newspaper.links) {
            if (hit.contains(input)) {
                news(request.action,request.row);
                return true;
            }
        }
        return false;
    }
    if (view==View::Edition && edition && edition->view()->paired) {
        if (menu || !edition->view()->front || Newspaper::visible(*edition->view())) return paperInput(input);
        if (k==Key::Tap && input.y<66 && input.x>=476) {
            menu=true;
            return true;
        }
    }
#endif
    if (k==Key::Back) { back(); return true; }
    if (reading()) {
#if FREEINK_DEVICE_EEGO_A4
        if (view==View::Evener) return conversationInput(input);
        if (view==View::Books && (bookView.mode==books::Mode::Illustration || k==Key::Tap))
            return bookHit(input);
#endif
        if (view==View::Review) {
            if (k==Key::Up || k==Key::Left || (k==Key::Tap && input.x<screen.width/3)) return turn(false);
            if (k==Key::Tap && input.x<2*screen.width/3) {
                if (draft.mutation.empty()) edit(Entry::Message);
                return true;
            }
            if (next<total) return turn(true);
            menu=true;
            focus=0;
            return true;
        }
        if (k==Key::Tap) {
            if (input.y>=screen.height-80) {
                if (input.x>=2*screen.width/3) {
                    if (next<total) return turn(true);
                } else if (input.x>=screen.width/3) {
#if FREEINK_DEVICE_X4
                    if (view==View::Evener) edit(Entry::Message);
                    else
#endif
                    {origin=view; show(View::Type);}
                    return true;
                }
            } else if (input.x<screen.width/3) return turn(false);
            else if (input.x>=2*screen.width/3) return turn(true);
        }
        if (k==Key::Down || k==Key::Right) return turn(true);
        if (k==Key::Up || k==Key::Left) return turn(false);
        menu=true;
        focus=0;
        return true;
    }
#if FREEINK_DEVICE_EEGO_A4
    if (view==View::Home && (k==Key::Up || k==Key::Down)) homeFocus=true;
    if (view==View::Home && k==Key::Tap) {
        auto hit=std::find_if(homeHits.begin(),homeHits.end(),[&](auto& target){return target.first.contains(input);});
        if (hit==homeHits.end()) return false;
        focus=hit->second;
        k=Key::Confirm;
    }
#endif
#if FREEINK_DEVICE_EEGO_A4
    if (k==Key::Tap && ((view==View::Books && bookView.mode==books::Mode::Contents) ||
        (view==View::Library && (bookView.index.active || (input.y<nav::bar && input.x>=screen.width-nav::parentWidth))))) {
        for (auto [hit,request]:readingTargets) if (hit.contains(input)) {
            bookAction(request.op,request.index);
            return true;
        }
        return false;
    }
    if (k==Key::Tap && input.y<nav::bar) {
        if (parent.contains(input)) {
            if (menu && view!=View::Review && !bookList()) show(View::Home);
            else back();
            return true;
        }
        if (menu && !bookList() && input.x>=400) { back(); return true; }
        if (menu && view==View::Books && !bookList() && !bookView.held.empty()) {
            bookAction(books::Op::Release);
            return true;
        }
        return false;
    }
    if (k==Key::Tap && input.y>=screen.height-76) {
        if (!url.empty()) {
            if (input.x<368) return false;
            k=Key::Confirm;
        } else if (input.x<184) k=Key::Left;
        else if (input.x>=368) k=Key::Right;
        else return false;
    }
    if (view==View::Library && k==Key::Tap) {
        for (const auto& [hit,request]:readingTargets) if (hit.contains(input)) {
            bookAction(request.op,request.index);
            return true;
        }
        return false;
    }
    if (bookList()) {
        // The A4 selects rows by touch. Its two side keys page the list.
        if (k==Key::Left || k==Key::Up) return bookMore(false);
        if (k==Key::Right || k==Key::Down) return bookMore(true);
    }
#endif
    if (items.empty()) return false;
    if (k==Key::Tap) {
        if (input.y<92 || input.y>=92+6*94 || !url.empty()) return false;
        auto row=focus/6*6+(input.y-92)/94;
        if (row>=items.size()) return false;
        focus=row;
    } else if (k!=Key::Confirm) {
        auto prior=focus;
        if (k==Key::Up && focus) --focus;
        if (k==Key::Down && focus+1<items.size()) ++focus;
        if (k==Key::Left && focus>=6) focus=(focus/6-1)*6;
        if (k==Key::Right && (focus/6+1)*6<items.size()) focus=(focus/6+1)*6;
        return prior!=focus;
    }
    auto run=items[focus].run;
    run();
    return true;
}

void Desk::pollNetwork() {
#if FREEINK_DEVICE_EEGO_A4
    if (hubRead.valid() || reader.prefetching()) return;
    // Edition borrows the live tunnel. Poll the route only between
    // steps, after the socket is closed and the worker has joined.
    if (edition && (edition->working() || edition->canCancelLoad())) return;
#endif
    pocketlink::tick();
}

bool Desk::tick(int64_t time) {
    now=time;
#ifdef A4_SIMULATOR
    if (livePanel.update(wire,reader,screen.covered && !hubRead.valid() &&
                         thumb.followsLive(screen.theme))) return true;
#endif
#if FREEINK_DEVICE_EEGO_A4
    if (view==View::Library && bookView.index.scanning) {
        auto count=bookView.total;
        bookAction(books::Op::ScanMore);
        return bookView.index.progress(count,bookView.total);
    }
    if (!hubRead.valid())
        reader.prefetch(time,view==View::Evener && pocketlink::online() && !screen.covered && !sessionHits.empty());
    if (hubRead.valid()) {
        if (!hubRead.ready()) return false;
        if (hubRead.get()) openTranscript(*reader.view(),opening.op);
        pocketlink::prioritizeHub(reader.peerHost());
        holding.reset();
        opening={};
        focus=offset=0;
        earlier.clear();
        passage.clear();
        return true;
    }
#endif
#if FREEINK_DEVICE_EEGO_A4
    if (saveAt && now>=saveAt) bookmark();
    if (edition && (edition->working() || edition->navigating())) {
        auto old=edition->view();
        bool requested=edition->navigating();
        edition->service(pocketlink::online(),time);
        if (view!=View::Edition) return false;
        if (edition->navigating()) {
            if (!loadHeaderAt) loadHeaderAt=time+250;
            if (!edition->canCancelLoad() || newspaper.loading || time<loadHeaderAt) return false;
            newspaper.loading=true;
            return true;
        }
        if (old->paper!=edition->view()->paper) passage.clear();
        newspaper.loading=false;
        return requested || old!=edition->view();
    }
#endif
    auto status=pocketlink::status();
    bool dirty=(view==View::Home || view==View::Network || view==View::Settings || view==View::Hubs) && status!=network;
#if FREEINK_DEVICE_EEGO_A4
    if (view==View::Network && !wire.readOnly() && entry==Entry::None && time-lastWork>=250 && status.stage!=Stage::Login) {
        dirty |= scanVersion!=pocket::WifiConnectionSnapshot().revision;
        if (status!=network) note.clear();
    }
#endif
    if (view==View::Files && status.stage!=network.stage) dirty=true;
    network=status;
    if (entry!=Entry::None || time-lastWork<250) return dirty && entry==Entry::None;
    lastWork=time;
    auto online=pocketlink::online();
    if (view==View::Evener) {
        auto old=reader.view();
        reader.work(online,time);
        dirty |= reader.view()!=old;
    } else if (view==View::Edition && edition) {
        auto old=edition->view();
#if FREEINK_DEVICE_EEGO_A4
        edition->service(online,time);
#else
        edition->work(online,time);
#endif
        if (edition->view()!=old) {
            if (old->paper!=edition->view()->paper) passage.clear();
            dirty=true;
        }
    } else if (view==View::Files) {
        bool active=receiverRequested;
        updateReceiver();
        dirty |= active!=receiverRequested || (receiverRequested && receiver!=transfer());
    }
    return dirty;
}
}
