#include "screen.h"
#include "../trial/reading_check.h"
#include "generated/body/font.h"
#include "wire.h"
#include <cassert>
#include <iostream>

using namespace evener;
std::string pocket::WifiSsidLabel(const std::string& raw) { return raw; }

Hub saved;
bool store(const Hub& account) {
    saved = Hub::restore(account.stored());
    return saved.valid();
}

int main(int argc, char** argv) {
    assert(argc == 2);
    Wire wire{uint16_t(std::stoi(argv[1]))};
    Hub server{"100.64.0.8", 8080, {}};
    Edition app(wire, server, "edition.example", store);
    Screen screen;
    Snapshot state;
    state.wifi.connected = true;
    state.tailnet.stage = Stage::Online;
    plus_font::Font font;
    assert(font.Open(plus_font_data, plus_font_data_size));
    std::vector<uint8_t> pixels(Screen::bytes);
    auto draw = [&] {
        state.issue = app.view();
        screen.draw(font, pixels.data(), state);
    };
    auto tap = [&](Action action, News news = News::None, size_t row = 0) {
        draw();
        Profile profile;
        for (auto& b : screen.controls()) {
            if (action == b.action && b.news.action == news && b.news.row == row) {
                assert(screen.touch(b.x + b.width/2, b.y + b.height/2, profile) == action);
                return;
            }
        }
        assert(false && "Expected Edition action");
    };
    tap(Action::Edition);
    auto act = [&](News action, size_t row = 0) {
        if (action == News::Save || action == News::ReadNext) tap(Action::EditionMenu);
        if (action == News::Previous || action == News::Next) {
            draw();
            assert(screen.scroll(action == News::Next ? -1 : 1) == Action::News);
        } else tap(Action::News, action, row);
        assert(screen.news().action == action);
        if (action!=News::Previous && action!=News::Next) assert(screen.news().row==row);
        app.submit(screen.news());
        app.work(true, 0);
        auto view = app.view();
        if (!view->error.empty()) std::cerr << view->error << std::endl;
        assert(!view->busy && view->error.empty());
        return view;
    };
    auto start = act(News::Pair);
    assert(!start->code.empty() && start->url == "https://edition.example/device?code=" + start->code);
    app.work(true, 5000);
    assert(!saved.valid() && app.view() == start);
    std::cout << start->code << std::endl;
    std::string approval;
    std::cin >> approval;
    assert(approval == "approved");
    app.work(true, 10000);
    assert(saved.valid());
    assert(app.view()->front && app.view()->paper);
    tap(Action::EditionMenu);
    auto first = act(News::Inbox);
    draw();
    size_t articles=0;
    for (const auto& b:screen.controls()) {
        if (b.action!=Action::News) continue;
        if (b.news.action==News::Open) {
            assert(b.news.row==articles++ && b.y+b.height<=edition_ui::footer);
        } else assert(b.news.action==News::Unread || b.news.action==News::All || b.news.action==News::Next);
    }
    assert(articles>5 && articles<first->stories.size());
    assert(first->stories.size()==Issue::streamBatch && first->stories[0].sources.size()==2);
    assert(first->next.size() && first->code.empty());
    // Cached turns must work before a network worker runs. Article Back
    // and returning across a server cursor must both restore the same rows.
    assert(screen.scroll(-1)==Action::News);
    app.submit(screen.news());
    assert(app.view()->offset==articles && app.view()->pages.empty());
    draw();
    auto later=pixels;
    assert(act(News::Open,articles+1)->article);
    act(News::Back);
    draw();
    assert(pixels==later);
    auto followingBatch=act(News::Next);
    assert(followingBatch->pages.size()==1 && !followingBatch->offset);
    assert(followingBatch->stories.front().id!=first->stories.back().id);
    // The server can publish newer headlines while the reader is on
    // the next batch. Return to the rows we saw without another request.
    draw();
    assert(screen.scroll(1)==Action::News && screen.news().action==News::Previous);
    app.submit(screen.news());
    assert(app.view()->pages.empty());
    draw();
    assert(pixels==later);
    assert(act(News::Previous)->offset==0);
    auto cluster = act(News::Open);
    assert(cluster->rows().size() == 2 && !cluster->article);
    auto article = act(News::Open);
    assert(!article->article->read && article->article->text.size() > 4000);
    draw();
    assert(screen.scroll(-1) == Action::PageNext);
    tap(Action::EditionMenu);
    tap(Action::Home);
    tap(Action::Edition);
    draw();
    assert(screen.scroll(1) == Action::PageBack);
    assert(act(News::Save)->article->saved);
    auto next = act(News::ReadNext);
    assert(next->article && next->article->id != article->article->id && !next->article->read);
    act(News::Back);
    act(News::Back);
    tap(Action::EditionMenu);
    auto bookmarks = act(News::Saved);
    assert(bookmarks->stories.size() == 1 && bookmarks->stories.front().read);
    act(News::Open);
    assert(!act(News::Save)->article->saved);
    assert(act(News::Back)->stories.empty());
    tap(Action::EditionMenu);
    auto feeds = act(News::Feeds);
    assert(feeds->feeds.size() > Issue::feedRows);
    auto secondPage = act(News::Next);
    assert(secondPage->offset == Issue::feedRows);
    auto emptyFeed = act(News::Open, secondPage->offset);
    assert(emptyFeed->scope == "feed" && emptyFeed->stories.empty());
    draw();
    Profile profile;
    assert(screen.touch(45, 35, profile) == Action::News && screen.news().action == News::Feeds);
    app.submit(screen.news());
    app.work(false, 0);
    assert(app.view()->directory && app.view()->offset == secondPage->offset);
    assert(act(News::Previous)->offset == 0);
    size_t index = feeds->feeds.front().name == "Field Notes" ? 0 : 1;
    auto notes = act(News::Open, index);
    assert(notes->name == "Field Notes" && notes->stories.front().source == "Field Notes");
    app.submit({News::Feeds});
    app.work(false, 0);
    auto cached = app.view();
    assert(cached->directory && cached->feeds.size() == feeds->feeds.size() && cached->error.empty());
    assert(act(News::Open, index)->scope == "feed");
    assert(act(News::All)->stories.front().read);
    auto unread = act(News::Unread);
    auto id = unread->stories[1].id;
    act(News::Open);
    auto advanced = act(News::ReadNext);
    assert(advanced->article->id == id);
    // Continue through the fetched batch. Avoid a full stream query on every item.
    assert(advanced->stories.size()+1 == unread->stories.size());
    assert(advanced->stories.front().id == id);
    Edition restored(wire, saved, "edition.example", store);
    restored.submit({News::Inbox});
    restored.work(true, 0);
    // The other source keeps the cluster in the combined unread stream.
    assert(restored.view()->stories.front().sources.size() == 2);
    Screen boot;
    ReadingCheck check;
    bool opened = false, listed = false;
    for (unsigned revision = 1; revision < 12; ++revision) {
        state.issue = restored.view();
        boot.draw(font, pixels.data(), state);
        opened |= bool(state.issue->article);
        listed |= state.issue->directory;
        Profile profile;
        int x, y;
        if (!check.tap(boot, state, state.tailnet.stage, revision, x, y)) break;
        auto action = boot.touch(x, y, profile);
        if (action != Action::News) continue;
        auto request = boot.news();
        assert(request.action == News::Open || request.action == News::Back || request.action == News::Feeds);
        restored.submit(request);
        restored.work(true, 0);
    }
    assert(boot.homeVisible() && opened && listed);
    restored.submit({News::Feeds});
    restored.work(true, 0);
    restored.submit({News::Open, index});
    restored.work(true, 0);
    assert(restored.view()->stories.front().id == id);
    for (size_t i = 2; i < unread->stories.size(); ++i)
        assert(act(News::ReadNext)->article->id == unread->stories[i].id);
    auto refill = act(News::ReadNext);
    assert(refill->article && refill->stories.size()==10 && !refill->article->read);
    for (size_t i=0;i<refill->stories.size();++i) act(News::ReadNext);
    assert(!app.view()->article && app.view()->stories.empty());
    // At the end of All, Next should leave the last headline in view.
    act(News::All);
    size_t shown=0;
    for (;;) {
        draw();
        for (const auto& button:screen.controls()) {
            if (button.news.action!=News::Open) continue;
            assert(app.view()->pages.size()*Issue::streamBatch+button.news.row==shown++);
        }
        if (screen.scroll(-1)!=Action::News) break;
        act(News::Next);
    }
    assert(shown==29);
    auto endOfFeed=pixels;
    auto last=app.view()->rows().size()-1;
    assert(act(News::Open,last)->article);
    assert(!act(News::ReadNext)->article);
    draw();
    assert(pixels==endOfFeed);
    act(News::Unread);
    auto following = act(News::NextFeed);
    assert(following->scope == "feed" && following->name == "The Dispatch");
    assert(following->stories.size() == 1 && !following->stories.front().read);
    auto directory = act(News::Feeds);
    assert(directory->feeds[index].unread == 0 && cached->feeds[index].unread > 0);
    tap(Action::EditionMenu);
    act(News::Storage);
    auto refreshed = act(News::Refresh);
    for (auto& feed : refreshed->feeds)
        if (feed.id == cached->feeds[index].id) assert(feed.unread == 0);
}
