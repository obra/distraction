#pragma once
#include "wire.h"
#include "network.h"
#include <sstream>
#include "reader.h"
#include "manuscript.h"
#include "edition.h"
#include "books/library.h"
#include <cstdlib>
#include <filesystem>
#include <unistd.h>
#include <iostream>
#include <algorithm>
#include <SDL.h>

// Drive the actual reader controls over a private, disposable excerpt.
// Only check identities and outcomes. Never print live message text.
inline bool checkRemix(const evener::Manuscript& page,auto tap,auto drag) {
    using Editor=evener::Manuscript;
    using Part=Editor::Part;
    if (!page.local || page.mode!=Editor::Words || page.parts.empty()) return false;
    auto saved=page.text;
    auto find=[&](Part part,int value=-1) {
        for (auto hit:page.hits)
            if (hit.part==part && (value<0 || hit.value==value)) return hit;
        return Editor::Hit{};
    };
    auto press=[&](Part part,int value=-1) {
        auto hit=find(part,value);
        return hit.w && tap(hit.x+hit.w/2,hit.y+hit.h/2);
    };
    if (page.after>=2) {
        auto a=find(Part::Piece,0), b=find(Part::Piece,1);
        auto first=page.piece(0),second=page.piece(1);
        if (first!=second && (!drag(a.x+a.w/2,a.y+a.h/2,b.x+b.w/2,b.y+b.h/2) ||
            page.piece(0)!=second || page.piece(1)!=first || !press(Part::Undo) || page.text!=saved)) return false;
    }
    if (!press(Part::Proof) || !page.rewriting || !press(Part::Clear) || !press(Part::Key,'x') ||
        !press(Part::Join) || page.rewriting || page.piece(0)!="x") return false;
    if (page.text!=saved && (!press(Part::Undo) || page.text!=saved)) return false;
    if (!press(Part::Tab,Editor::Sentences) || page.mode!=Editor::Sentences) return false;
    if (page.after>=2 && page.piece(0)!=page.piece(1)) {
        auto second=page.piece(1);
        if (!press(Part::Piece,1) || !press(Part::Piece,0) || page.piece(0)!=second ||
            !press(Part::Undo) || page.text!=saved) return false;
    }
    auto sentences=page.parts.size();
    if (!press(Part::Blank) || !page.local || page.mode!=Editor::Type || !page.text.empty()) return false;
    for (char key:std::string("one. two.")) if (!press(Part::Key,key)) return false;
    if (!press(Part::Tab,Editor::Sentences) || !press(Part::Piece,1) || !press(Part::Piece,0) ||
        page.text!="two. one." || !press(Part::Undo) || page.text!="one. two.") return false;
    std::cout<<"Remix: "<<sentences<<" sentence pieces. Proof, blank composition, reorder and undo passed.\n";
    return true;
}

// Replay only signal strength and access type, with anonymous station
// names. An absent RSSI is different from a weak measured signal.
inline pocket::WifiConnectionView radioSurvey() {
    pocket::WifiConnectionView wifi;
    wifi.connected=wifi.ready=wifi.startup_complete=true;
    const char* survey=std::getenv("DISTRACTION_SIM_WIFI");
    std::istringstream data(survey ? survey : "-48 -54 -61 67 -70 -82 -85 89");
    int level;
    while (data>>level && wifi.access_points.size()<64) {
        if (level< -127 || level>127) continue;
        auto name=std::string(survey ? "Signal " : "Sample ")+std::to_string(wifi.access_points.size()+1);
        wifi.access_points.push_back({name,-std::abs(level),level<=0});
    }
    return wifi;
}

// Any indexes and reading positions belong to the test, never to the source directory.
struct SimulatorCard {
    char root[64]="/tmp/distraction-card.XXXXXX";

    SimulatorCard() = default;
    SimulatorCard(const SimulatorCard&)=delete;
    bool mounted=false;
    ~SimulatorCard() {
        if (mounted) {
            std::error_code error;
            std::filesystem::remove_all(root,error);
        }
    }
    bool mount(bool live) {
        if (!mkdtemp(root)) return false;
        mounted=true;
        auto file=live ? std::getenv("DISTRACTION_SIM_EPUB") : nullptr;
        if (!file) return true;
        auto shelf=std::filesystem::path(root)/"Shelf";
        std::error_code error;
        if (std::filesystem::create_directory(shelf,error) &&
            std::filesystem::copy_file(file,shelf/"book.epub",error)) return true;
        std::cerr<<"Cannot copy DISTRACTION_SIM_EPUB onto the temporary card.\n";
        return false;
    }
};

inline bool checkCover(const books::View& shelf) {
    if (shelf.folder!="Shelf/" || shelf.rows.size()!=1 || !shelf.icons) return false;
    auto& cover=shelf.rows.front().cover;
    if (!cover) {
        std::cout<<"No raster cover. Showing a bookplate.\n";
        return true;
    }
    std::cout<<"EPUB cover: "<<cover->width<<" x "<<cover->rows<<"\n";
    return cover->rows>0 && cover->rows<=books::Cover::height &&
           cover->ink.size()==size_t((cover->width+7)/8*cover->rows);
}

inline bool liveServices(evener::Wire& wire) {
    auto& hub=wire.liveHub;
    auto& site=wire.liveEdition;
    site.port=8080;
    if (!(std::cin>>hub.host>>hub.port>>hub.token>>site.host>>site.token) ||
        !hub.valid() || !site.valid() || hub.host==site.host || hub.token==site.token) return false;
    wire.loopbackPort=hub.port;
    return true;
}


// Inspect actual tap targets in order. Report counts without exposing any
// titles, identifiers or account data from the read-only services.
using EvenerTargets = std::vector<std::pair<std::string,int>>;
// Captured after drawing, before the simulator collects the worker reply.
struct WindowPaint {
    std::shared_ptr<const evener::Conversation> page;
    uint64_t elapsed = 0;
    bool turned = false;
};

// The full walkthrough requires every selected session to be available.
// A separate sweep checks the failure view and continues through the list.
inline bool checkSessionWindows() {
    auto mode=std::getenv("DISTRACTION_CHECK_SESSION_WINDOWS");
    return mode && std::string_view(mode)=="1";
}

inline bool checkEvenerList(evener::Reader& reader,auto visible,auto drive,auto drag,auto scan,
                            const WindowPaint& resident) {
    using evener::Operation;
    constexpr bool small=evener::nav::compact;
    bool sweep=checkSessionWindows();
    if (!sweep && reader.view()->section==Operation::Live) {
        if (!drag(50,small ? 132 : 166,small ? 288 : 358,small ? 132 : 166) || reader.view()->section!=Operation::Working ||
            !drive(Operation::Live) || reader.view()->section!=Operation::Live) return false;
        auto batch=reader.view();
        const auto& sessions=batch->sessions;
        if (sessions.empty() || !drive(Operation::ByProject) || !reader.view()->byProject) return false;
        auto order=batch->projectOrder();
        if (order.size()!=sessions.size()) return false;
        size_t i=0, groups=0, screens=0;
        while (i<order.size()) {
            if (screens++ && !drive(Operation::Next)) return false;
            auto rows=visible(Operation::Open);
            if (rows.empty()) return false;
            for (const auto& row:rows) {
                if (i>=order.size() || row.first!=sessions[order[i]].ref) return false;
                if (!i || !sessions[order[i]].sameProject(sessions[order[i-1]])) ++groups;
                ++i;
            }
        }
        while (--screens)
            if (!drive(Operation::Previous)) return false;
        auto first=visible(Operation::Open);
        if (first.empty() || first.front().first!=sessions.front().ref) return false;
        if (!drive(Operation::Open,sessions.front().ref) || !reader.view()->conversation ||
            reader.view()->conversation->session.ref!=sessions.front().ref ||
            !drive(Operation::Back) || !reader.view()->byProject || visible(Operation::Open)!=first ||
            !drive(Operation::ByStatus) || reader.view()->byProject) return false;
        std::cout<<"Snow Crash: "<<sessions.size()<<" sessions in "<<groups
                 <<" groups. Paging, direct open and return to status order passed.\n";
    }
    auto batch=reader.view();
    bool projects=batch->section==Operation::Projects;
    auto exhaustive=std::getenv("DISTRACTION_CHECK_ALL_SESSIONS");
    bool all=!projects && (sweep || (exhaustive && std::string_view(exhaustive)=="1"));
    size_t reopened=0, unavailable=0, missing=0;
    auto op=projects ? Operation::Project : Operation::Open;
    size_t total=projects ? batch->projects.size() : batch->sessions.size();
    auto stops=visible(Operation::Locate);
    if (stops.size()!=(total>1 ? total : 0)) return false;
    for (size_t i=0;i<stops.size();++i)
        if (stops[i].first!=(projects ? batch->projects[i].key : batch->sessions[i].ref)) return false;
    if (total>1) {
        int x=evener::nav::width-(small ? 68 : 64);
        int y=projects ? (small ? 99 : 119) : (small ? 210 : 262);
        int bottom=small ? 677 : 1087;
        if (!drag(x,y,x,bottom) || reader.view()->listAnchor!=stops.back().first ||
            reader.view()->conversation || !reader.view()->project.key.empty()) return false;
        auto last=visible(op);
        if (last.empty() || last.back().first!=stops.back().first) return false;
        if (all && !sweep && reader.prefetch(SDL_GetTicks64()+300)) {
            if (!drive(op,last.back().first) || !reader.view()->conversation ||
                reader.view()->conversation->session.ref!=last.back().first ||
                !drive(Operation::Back) || visible(op)!=last) return false;
            std::cout<<"Prefetch: opened the focused session and restored its list.\n";
        }
        if (!drive(Operation::Locate,stops.front().first) || reader.view()->listAnchor!=stops.front().first)
            return false;
        std::cout<<(projects ? "Projects" : "Sessions")<<": scrubbed to the last record and tapped back to first.\n";
    }
    std::vector<EvenerTargets> pages;
    size_t position=0;
    bool history=false;
    auto failed=[&](const char* step) {
        std::cerr<<(projects ? "Projects" : "Live")<<" failed at "<<step<<" after "<<position
                 <<" records. Hub error: "<<!reader.view()->problem.empty()<<"\n";
        return false;
    };
    while (position<total) {
        if (position && !drive(Operation::Next)) return failed("next screen");
        auto rows=visible(op);
        if (rows.empty()) return failed("empty screen");
        for (const auto& [ref,height]:rows) {
            if (position>=total || height<=0) return failed("row bounds");
            if (ref!=(projects ? batch->projects[position].key : batch->sessions[position].ref)) return failed("row identity");
            ++position;
        }
        pages.push_back(rows);
        // Return to a record beyond the first screen whenever possible.
        bool sample=pages.size()==2 || (projects && pages.size()==1 && position==total);
        if (!all && !sample) continue;
        for (const auto& row:rows) {
            auto started=SDL_GetTicks64();
            if (!drive(op,row.first)) {
                auto state=reader.view();
                auto chat=state->conversation;
                if (!sweep || projects || state->busy || !chat || !chat->previewOnly ||
                    chat->session.ref!=row.first || !chat->messages.empty() || !chat->instance.empty() ||
                    state->canDictate()) return failed("open row");
                if (state->problem=="Session unavailable") ++unavailable;
                else if (state->problem=="No Hub reply") ++missing;
                else return failed("unexpected read error");
                if (!drive(Operation::Back) || visible(op)!=rows) return failed("return after outage");
                std::cout<<"Preview: "<<state->problem<<", returned to same list."<<std::endl;
                continue;
            }
            auto state=reader.view();
            if (projects ? state->project.key!=row.first :
                !state->conversation || state->conversation->previewOnly || state->conversation->session.ref!=row.first)
                return failed("opened identity");
            if (all) {
                const auto& chat=*state->conversation;
                if (chat.latestReadMs<0) return failed("latest window");
                std::cout<<"Conversation opened in "<<SDL_GetTicks64()-started<<" ms (Hub read "
                         <<chat.latestReadMs<<" ms, "<<chat.messages.size()<<" messages)"<<std::endl;
            }
            if (!projects && !scan()) return failed("scan transcript");
            if (!drive(Operation::Back) || visible(op)!=rows) return failed("return to list");
            if (!all) break;
            auto reopen=SDL_GetTicks64();
            if (!drive(op,row.first) || resident.page!=state->conversation) return failed("cached first paint");
            auto fresh=reader.view()->conversation;
            if (!fresh || fresh==resident.page || fresh->previewOnly || fresh->latestReadMs<0 ||
                fresh->session.ref!=row.first || reader.view()->busy) return failed("refresh cached page");
            ++reopened;
            std::cout<<"Reopen: "<<resident.elapsed<<" ms cached, "<<SDL_GetTicks64()-reopen
                     <<" ms fresh, "<<resident.page->messages.size()<<" messages, reused="
                     <<fresh->reusedConnection<<", turned="<<resident.turned<<std::endl;
            if (!history && resident.turned && !fresh->older.empty()) {
                if (!drive(Operation::Older) || resident.page!=fresh || !resident.turned || !reader.view()->history ||
                    !reader.view()->conversation || reader.view()->conversation->session.ref!=row.first)
                    return failed("read during history");
                history=true;
                std::cout<<"History: turned resident pages while fetching earlier messages.\n";
            }
            if (!drive(Operation::Back) || visible(op)!=rows) return failed("return after refresh");
        }
    }
    for (size_t i=pages.size();i>1;--i)
        if (!drive(Operation::Previous) || visible(op)!=pages[i-2]) return failed("previous screen");
    if (sweep) {
        std::cout<<"Windows: "<<reopened<<" refreshed, "<<unavailable<<" unavailable, "
                 <<missing<<" without reply."<<std::endl;
        if (!reopened || missing || reopened+unavailable!=total) return false;
    }
    std::cout<<(projects ? "Projects" : "Live")<<": "<<total<<" records. Screen counts";
    for (const auto& page:pages) std::cout<<" "<<page.size();
    std::cout<<"\n";
    return true;
}

using InboxTargets = std::vector<std::pair<size_t,int>>;
inline bool checkInbox(evener::Edition& edition,auto visible,auto drive) {
    using evener::News;
    if (edition.view()->rows().empty() && !drive(News::All)) return false;
    auto batch=edition.view();
    if (batch->rows().empty()) return visible().empty();
    std::vector<InboxTargets> pages;
    size_t next=0;
    while (next<batch->rows().size()) {
        if (next && !drive(News::Next)) return false;
        auto rows=visible();
        if (rows.empty() || !edition.view()->pages.empty()) return false;
        for (auto [index,height]:rows) {
            if (index!=next || height<=0 || index>=batch->rows().size()) return false;
            ++next;
        }
        pages.push_back(rows);
        if (pages.size()==2) {
            auto& first=batch->rows()[rows.front().first];
            if (!drive(News::Open)) return false;
            if (!first.sources.empty() && (!edition.view()->grouped() || !drive(News::Open))) return false;
            auto story=edition.view()->article;
            if (!story || story->id!=(first.sources.empty() ? first.id : first.sources.front().id)) return false;
            if (!drive(News::Back) || (!first.sources.empty() && !drive(News::Back)) || visible()!=rows) return false;
        }
    }
    if (!batch->next.empty()) {
        if (!drive(News::Next) || edition.view()->pages.size()!=1 || edition.view()->offset ||
            visible().empty() || !drive(News::Previous) || !edition.view()->pages.empty()) return false;
    }
    std::cout<<"Inbox: "<<next<<" rows. Screen counts";
    for (auto& page:pages) std::cout<<" "<<page.size();
    std::cout<<"\n";
    auto returned=edition.view();
    bool sameRows=std::equal(batch->rows().begin(),batch->rows().end(),
                             returned->rows().begin(),returned->rows().end(),
                             [](const auto& a,const auto& b){ return a.id==b.id && a.title==b.title; });
    if (!sameRows) {
        std::cerr<<"The service returned different Inbox headlines across the cursor.\n";
        return false;
    }
    while (!pages.empty()) {
        if (visible()!=pages.back()) {
            std::cerr<<"Unexpected Inbox layout on screen "<<pages.size()
                     <<" at article "<<edition.view()->offset+1<<".\n";
            return false;
        }
        pages.pop_back();
        if (!pages.empty() && !drive(News::Previous)) return false;
    }
    return true;
}

// Reserve the left side for A4 and the right for Plus when comparing them.
inline void positionReader(SDL_Window* window, bool left) {
    SDL_Rect bounds;
    if (SDL_GetDisplayUsableBounds(0,&bounds)) return;
    int width,height;
    SDL_GetWindowSize(window,&width,&height);
    if (bounds.w < 1050) return;
    int middle=bounds.x+bounds.w/2+48;
    SDL_SetWindowPosition(window,left ? middle-width-12 : middle+12,
                          bounds.y+std::max(30,(bounds.h-height)/2));
}
