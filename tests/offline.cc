#include "edition_sync.h"
#include "edition_reader.h"
#include "screen.h"
#include "generated/body/font.h"
#include "wire.h"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <fstream>
#include <filesystem>
#include <sodium.h>
#include <sys/stat.h>

using namespace evener;
std::string pocket::WifiSsidLabel(const std::string& raw) { return raw; }
unsigned preference = 0;
bool storeBudget(unsigned value) { preference = value; return true; }

int main(int argc, char** argv) {
    assert(argc == 3 && sodium_init() >= 0);
    Wire wire{uint16_t(std::stoi(argv[1]))};
    Hub server{"100.64.0.8",8080,{}};
    std::string first, second, command;
    std::cin >> server.token >> first >> second;
    Archive card;
    EditionSync sync;
    std::atomic<bool> stop = false;
    auto pictureCount = [](const Archive& archive, const Paper& page) {
        return std::count_if(page.sections.begin(),page.sections.end(),
            [&](const Section& item) { return bool(archive.image(item)); });
    };
    auto run = [&] {
        sync.start();
        for (int i=0; i<400 && sync.running(); ++i)
            sync.step(card,wire,server,stop,{});
        if (!sync.error.empty()) std::cerr << sync.error << '\n';
        assert(!sync.running() && sync.error.empty());
    };
    assert(card.mount(argv[2],server,16));
    // A restart during discovery must extend the existing download without
    // waiting for the entire stream or fetching each short source separately.
    for (int pass = 0; pass < 2; ++pass) {
        auto before = card.posts.size();
        sync.start();
        // Restart as soon as a full batch of new bodies is available.
        // A faster first pass can otherwise consume most of the newspaper.
        for (int i = 0; i < 9 && sync.running() && card.posts.size()<before+16; ++i) {
            bool empty = card.posts.empty();
            sync.step(card,wire,server,stop,{});
            if (!pass && !i) {
                // A disconnect after the paper must still leave a readable lead.
                Archive reopened;
                assert(reopened.mount(argv[2],server,16));
                assert(reopened.paper && reopened.paper->sections.front().kind=="lead");
            }
            if (empty && !card.posts.empty()) {
                // The first text batch belongs to today's paper. Each page
                // gets a picture before Science downloads its other three.
                assert(card.feeds.empty() && card.find(second));
                auto science = card.topic(2,card.paper->sections[2].topicID);
                auto transport = card.topic(3,card.paper->sections[3].topicID);
                assert(science && transport && card.topic(4,card.paper->sections[4].topicID));
                assert(card.image(transport->sections.front()));
                assert(card.find(science->sections.front().sources.front()));
                assert(pictureCount(card,*science)==1);
            }
        }
        assert(sync.error.empty());
        assert(card.mount(argv[2],server,16));
        assert(card.posts.size() >= before+16 && !card.completed);
        for (auto& [id,p] : card.posts) assert(card.text(std::to_string(id)).size() == p.bytes);
    }
    run();
    assert(card.paper && card.paper->sections[3].topicID && card.paper->sections[4].topicID);
    auto transport = card.topic(3,card.paper->sections[3].topicID);
    auto arts = card.topic(4,card.paper->sections[4].topicID);
    assert(transport && transport->sections.size()==3 && arts && arts->sections.size()==3);
    auto science = card.topic(2,card.paper->sections[2].topicID);
    assert(science && pictureCount(card,*science)==4);
    auto image = card.image(transport->sections.front());
    assert(image && image->width==576 && image->height==180);
    auto standalone = card.image(transport->sections.back());
    assert(standalone && standalone->bits==image->bits);
    assert(card.feeds.size() == 2 && card.posts.size() == 132 && card.completed);
    assert(card.find(first)->saved && card.find(first)->headline == "Offshore weather");
    assert(card.text(first).size() == 22500 && card.text(second) == "A short dispatch.");
    auto owner = [](const Hub&) { return true; };
    {
        // A section of written stories still has full source articles.
        auto root = std::filesystem::path(argv[2])/"clusters";
        assert(std::filesystem::create_directory(root));
        Archive library;
        assert(library.mount(root,server,16) && library.identify("daily","issue"));
        Post post;
        post.id = "28";
        post.version = "harbor";
        std::string newsletter="Harbor report ";
        for (int i=0;i<200;++i) newsletter+="\u034f \u00ad";
        newsletter+=" High tide\n\nRe\u00adentry";
        post.bytes = newsletter.size();
        assert(library.append(post,0,newsletter) && library.commit());
        assert(library.updatePaper(R"({"library_id":"daily","generation":"issue","sections":[
            {"kind":"lead","title":"Today"},{"kind":"topic","topic_id":8,"title":"Local"}]})"));
        assert(library.topic(1,8,R"({"library_id":"daily","generation":"issue","topic_id":8,"sections":[
            {"kind":"story","title":"Harbor","sources":[19,20,21,22,23,24,25,26,27,28],
             "credits":[{},{},{},{},{},{},{},{},{},{}]}]})"));
        Edition opening(wire,server,"reader.invalid",owner);
        opening.configure(root,16,storeBudget);
        assert(opening.restorePaper());
        opening.readAhead();
        std::filesystem::rename(root,root.parent_path()/"clusters-away");
        opening.submit({News::Full,1});
        opening.readPending();
        assert(opening.view()->brief()->title=="Harbor" && !opening.view()->article);
        auto tidalSource=opening.view()->brief()->sources.size()-1;
        auto step=[&](News action,size_t row=0) {
            opening.submit({action,row});
            opening.readPending();
            return opening.view();
        };
        auto inlineSource=step(News::Citation,tidalSource);
        assert(inlineSource->article && inlineSource->article->text=="Harbor report\n\nHigh tide\n\nRe\u00adentry");
        assert(edition_ui::headingFor(*inlineSource).parent=="Story");
        assert(step(News::Back)->contents==News::None && !opening.view()->article);
        assert(step(News::Sources)->contents==News::Sources);
        auto list=step(News::Next,edition_ui::sourceRows);
        assert(list->offset && list->offset<=tidalSource && tidalSource<list->offset+edition_ui::sourceRows);
        auto source=step(News::Citation,tidalSource);
        assert(source->article && source->article->text=="Harbor report\n\nHigh tide\n\nRe\u00adentry");
        assert(edition_ui::headingFor(*source).parent=="Sources");
        auto returned=step(News::Back);
        assert(!returned->article && returned->contents==News::Sources && returned->offset==list->offset);
        assert(step(News::Back)->contents==News::None && opening.view()->brief()->title=="Harbor");
        std::filesystem::rename(root.parent_path()/"clusters-away",root);
    }
    Edition app(wire,server,"reader.invalid",owner);
    app.configure(argv[2],0,storeBudget);
    Screen screen;
    Snapshot state;
    plus_font::Font font;
    assert(font.Open(plus_font_data,plus_font_data_size));
    std::vector<uint8_t> pixels(Screen::bytes);
    auto draw = [&] {
        state.issue = app.view();
        screen.draw(font,pixels.data(),state);
    };
    auto preview = [&](const std::string& name) {
        if (!std::getenv("EDITION_PREVIEWS")) return;
        draw();
        std::ofstream out(std::string(std::getenv("EDITION_PREVIEWS"))+"/"+name+".pbm",std::ios::binary);
        out << "P4\n684 1216\n";
        out.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
        assert(out);
    };
    auto tap = [&](Action action, News news = News::None, size_t row = 0) {
        draw();
        Profile profile;
        for (auto& b : screen.controls()) if (b.action == action && b.news.action == news && b.news.row == row) {
            assert(screen.touch(b.x+b.width/2,b.y+b.height/2,profile) == action);
            if (action == Action::News) {
                auto old = app.view();
                app.submit(screen.news());
                if (news==News::Topics || news==News::Stories ||
                    (news==News::Section && old->publication()->sections[row].imageVersion.empty()))
                    assert(app.view() != old && app.view()->front);
                app.work(false,10);
                assert(app.view()->error.empty());
            }
            return;
        }
        assert(false && "Expected offline control");
    };
    {
        Edition live(wire,server,"reader.invalid",owner);
        live.submit({News::Paper});
        live.work(true,1);
        live.submit({News::Topics});
        live.submit({News::Topic,2});
        live.work(false,2);
        auto failed=live.view();
        assert(failed->contents==News::Topics && !failed->error.empty() && failed->topicIndex==2);
        Screen reader;
        reader.openEdition();
        state.issue=failed;
        reader.draw(font,pixels.data(),state);
        auto& buttons=reader.controls();
        auto retry=std::find_if(buttons.begin(),buttons.end(),[](auto& b) {
            return b.news.action==News::Topic && b.news.row==2;
        });
        assert(retry!=buttons.end());
        Profile profile;
        assert(reader.touch(retry->x+10,retry->y+10,profile)==Action::News);
        live.submit(reader.news());
        live.work(true,3);
        assert(live.view()->topic && live.view()->topicIndex==2 && live.view()->error.empty());
    }
    tap(Action::Edition);
    tap(Action::EditionMenu);
    tap(Action::News,News::Storage);
    preview("edition-opt-in");
    tap(Action::News,News::Budget,16);
    preview("edition-limits");
    assert(preference == 16 && app.view()->offline.available == 132);
    tap(Action::News,News::Back);
    assert(app.view()->front && app.view()->paper && app.view()->paper->sections.size()==12);
    preview("newspaper");
    {
        // The first display has the same typeset lead as opening the mounted paper.
        draw();
        Edition opening(wire,server,"reader.invalid",owner);
        opening.configure(argv[2],0,storeBudget);
        assert(!opening.restorePaper());
        opening.configure(argv[2],16,storeBudget);
        assert(opening.restorePaper());
        Snapshot fresh;
        fresh.issue = opening.view();
        Screen launch;
        launch.openEdition();
        std::vector<uint8_t> firstFrame(Screen::bytes);
        launch.draw(font,firstFrame.data(),fresh);
        assert(launch.editionVisible() && pixels==firstFrame);
        auto lead = fresh.issue;
        opening.submit({News::Topics});
        auto sections = opening.view();
        assert(sections!=lead && sections->contents==News::Topics);
        opening.submit({News::Topic,3});
        opening.openCatalog();
        // The mount itself must have served the tap, with no network worker.
        assert(opening.view()->topic && opening.view()->topicIndex==3);
        Profile request;
        assert(launch.touch(55,39,request)==Action::Home);
        fresh.issue = opening.view();
        launch.draw(font,firstFrame.data(),fresh);
        assert(launch.homeVisible());
    }
    {
        Edition opening(wire,server,"reader.invalid",owner);
        opening.configure(argv[2],16,storeBudget);
        assert(opening.restorePaper());
        auto lead = opening.view();
        opening.readAhead();
        assert(opening.view()==lead);
        auto read = [&](News action, size_t row=0) {
            opening.submit({action,row});
            opening.readPending();
            auto page = opening.view();
            assert(page->local && page->error.empty() && !page->busy);
            return page;
        };
        // Only the warmed section and first article are available while
        // the card is away. Reading ahead must not change the visible lead.
        auto folder = std::filesystem::path(argv[2])/".edition";
        auto away = folder.parent_path()/"away";
        std::filesystem::rename(folder,away);
        auto warmed = read(News::Full,2);
        std::filesystem::rename(away,folder);
        assert(warmed->topicIndex==2 && warmed->article && warmed->article->text=="A short dispatch.");
        assert(warmed->article->id==science->sections.front().sources.front());
        read(News::Back);
        read(News::Topics);
        auto cluster = read(News::Full,3);
        assert(cluster->topicIndex==3 && cluster->image && cluster->image->bits==image->bits);
        auto citation = read(News::Citation);
        assert(citation->article && citation->article->text==card.text(cluster->brief()->sources[0]));
        assert(!read(News::Back)->article);
        assert(read(News::TopicBack)->contents==News::Topic);
        auto story = read(News::Single,2);
        assert(story->article && !story->article->read && story->image);
        assert(story->article->text==card.text(transport->sections[2].sources[0]));
        // A setting needs a complete library. Preserve the request and its
        // return page until the normal worker can service it.
        opening.submit({News::Storage});
        opening.readPending();
        opening.openCatalog();
        assert(opening.view()==story);
        opening.work(false,20);
        assert(opening.view()->storage && opening.view()->offline.available==card.posts.size());
        opening.submit({News::Back});
        opening.work(false,21);
        assert(!opening.view()->storage && opening.view()->article==story->article);
    }
    auto turn = [&](int step, News expected) {
        draw();
        assert(screen.scroll(step)==Action::News && screen.news().action==expected);
        app.submit(screen.news());
        draw();
    };
    draw();
    auto leadPixels = pixels;
    // The lead fits on one page in the default style. Sections immediately follow it.
    turn(-1,News::Topics);
    assert(app.view()->contents==News::Topics && !app.view()->offset);
    turn(1,News::Lead);
    assert(pixels==leadPixels);
    tap(Action::EditionMenu);
    preview("reading-menu");
    draw();
    assert(screen.scroll(-1)==Action::None);
    tap(Action::EditionMenu);
    draw();
    assert(pixels==leadPixels);
    auto style = [&](books::Op op, size_t index = 0) {
        draw();
        Profile profile;
        for (const auto& b : screen.controls()) {
            if (b.action != Action::Typography || b.book.op != op || b.book.index != index) continue;
            assert(screen.touch(b.x+b.width/2,b.y+b.height/2,profile) == Action::Typography);
            return;
        }
        assert(false && "Expected reading control");
    };
    assert(screen.pull(books::Pull::Up)==Action::Typography);
    draw();
    preview("edition-quick");
    auto quick=pixels;
    auto leadStyle=screen.editionStyle;
    for (uint8_t id:{2,1}) {
        screen.appearance.id=id;
        draw();
        preview("palette-"+std::to_string(id));
        style(books::Op::Leading,2);
        assert(screen.editionStyle.leading==2 && screen.editionStyle.size==leadStyle.size);
        style(books::Op::Size,4);
        assert(screen.editionStyle.leading==2 && screen.editionStyle.size==4);
        style(books::Op::Size,leadStyle.size);
        style(books::Op::Leading,leadStyle.leading);
        assert(screen.editionStyle==leadStyle);
    }
    style(books::Op::Size,4);
    draw();
    assert(screen.editionStyle.size==4 && pixels!=quick);
    style(books::Op::Size,leadStyle.size);
    assert(screen.pull(books::Pull::Down)==Action::Typography);
    draw();
    assert(screen.editionStyle==leadStyle && pixels==leadPixels);
    style(books::Op::Type);
    draw();
    auto previewPixels=pixels;
    for (uint8_t id:{2,1}) {
        screen.appearance.id=id;
        draw();
        preview("theme-paper-"+std::to_string(id));
        assert(std::equal(previewPixels.begin()+121*Screen::stride,previewPixels.begin()+385*Screen::stride,
                          pixels.begin()+121*Screen::stride));
    }
    preview("edition-type");
    style(books::Op::Size,4);
    style(books::Op::Read);
    tap(Action::PageNext);
    draw();
    auto endOfLead = pixels;
    turn(-1,News::Topics);
    turn(1,News::Lead);
    assert(pixels==endOfLead);
    assert(screen.scroll(1)==Action::PageBack);
    assert(screen.scroll(-1)==Action::PageNext);
    auto beforeStyle = app.view();
    style(books::Op::Type);
    // A tap learned in one reader should activate the same option in the other.
    Screen book;
    auto view = std::make_shared<books::View>();
    view->mode = books::Mode::Type;
    state.books = view;
    Profile profile;
    book.draw(font,pixels.data(),state);
    for (const auto& b : book.controls()) if (b.action == Action::Books)
        assert(book.touch(b.x+b.width/2,b.y+b.height/2,profile) == Action::Books);
    auto sameControls = [&] {
        draw();
        book.draw(font,pixels.data(),state);
        for (const auto& b : screen.controls()) {
            if (b.action != Action::Typography || b.book.op == books::Op::Page) continue;
            assert(book.touch(b.x+b.width/2,b.y+b.height/2,profile) == Action::Book);
            assert(book.book().op == b.book.op && book.book().index == b.book.index);
        }
    };
    sameControls();
    assert(screen.scroll(1)==Action::None);
    for (auto [index,name] : {std::pair{2,"Literata"},std::pair{3,"Atkinson"}}) {
        style(books::Op::Face,index);
        assert(screen.editionStyle.font==name);
        books::Format chosen;
        assert(books::ReadingSettings(screen.editionStyle).restore(chosen) && chosen==screen.editionStyle);
        preview(name);
    }
    style(books::Op::Size,4);
    style(books::Op::Weight,1);
    style(books::Op::Smooth,1);
    style(books::Op::Face,1);
    style(books::Op::Page,1);
    for (const auto& b : book.controls()) if (b.book.op == books::Op::Page && b.book.index == 1)
        assert(book.touch(b.x+b.width/2,b.y+b.height/2,profile) == Action::Typography);
    sameControls();
    style(books::Op::Justify,1);
    style(books::Op::Margin,2);
    style(books::Op::Paragraph,2);
    preview("edition-page");
    assert(std::none_of(screen.controls().begin(),screen.controls().end(),[](const Button& b) {
        return b.book.op==books::Op::VerticalMargin;
    }));
    state.immersive = true;
    sameControls();
    style(books::Op::VerticalMargin,1);
    style(books::Op::Page,size_t(books::Drawer::Margins));
    for (uint8_t id:{2,1}) {
        screen.appearance.id=id;
        style(books::Op::Margins,6);
        assert(screen.editionStyle.margin==0 && screen.editionStyle.verticalMargin==2);
        style(books::Op::Margins,5);
        draw();
        preview("margins-"+std::to_string(id));
        assert(screen.drag(92,141,2,4,profile)==Action::None);
        assert(screen.drag(92,141,-68,0,profile)==Action::Typography);
        draw();
        assert(screen.editionStyle.margin==1 && screen.editionStyle.verticalMargin==1);
        assert(screen.drag(342,193,0,-60,profile)==Action::Typography);
        draw();
        assert(screen.editionStyle.margin==1 && screen.editionStyle.verticalMargin==0);
        style(books::Op::Margins,5);
    }
    style(books::Op::Page,size_t(books::Drawer::Page));
    draw();
    preview("immersive-page");
    auto savedStyle = books::ReadingSettings(screen.editionStyle);
    books::Format restored;
    assert(savedStyle.restore(restored) && restored == screen.editionStyle);
    assert(restored.size==4 && restored.heavier && restored.smooth && restored.margin==2 && restored.justified);
    assert(restored.font=="Grotesk" && restored.paragraph==2 && restored.verticalMargin==1);
    savedStyle.size = 255;
    assert(!savedStyle.restore(restored));
    state.immersive = false;
    style(books::Op::Read);
    preview("edition-large");
    draw();
    assert(screen.scroll(1)==Action::PageBack);
    assert(app.view()==beforeStyle);
    style(books::Op::Type);
    style(books::Op::Preset,1);
    assert(screen.editionStyle.smooth && screen.editionStyle.heavier);
    style(books::Op::Weight,0);
    style(books::Op::Smooth,0);
    style(books::Op::Face,0);
    style(books::Op::Read);
    assert(screen.editionStyle == books::editionDefaults());
    tap(Action::News,News::Topics);
    preview("topics");
    auto checkTap = [&](int x, int y, News action, size_t row) {
        assert(screen.touch(x,y,profile)==Action::News);
        assert(screen.news().action==action && screen.news().row==row);
    };
    // The last words of a multi-page brief are part of the front page.
    auto finalBriefPage = [&](const std::string& closing) {
        auto longPaper = std::make_shared<Paper>(*app.view()->paper);
        longPaper->sections[1] = longPaper->sections[2];
        longPaper->sections.resize(2);
        auto& text = longPaper->sections[1].text;
        for (int i=0;i<36;++i) text += "\n\nFerries leave every hour from the northern shore.";
        text += "\n\n"+closing;
        auto issue = std::make_shared<Issue>(*app.view());
        issue->paper = longPaper;
        state.issue = issue;
        size_t turns = 0;
        for (;;) {
            screen.draw(font,pixels.data(),state);
            // Both the heading and the text on every continuation open the list.
            checkTap(36,120,News::Topic,1);
            checkTap(635,160,News::Topic,1);
            auto& controls = screen.controls();
            auto brief = std::find_if(controls.begin(),controls.end(),[](const Button& b) {
                return b.news.action==News::Topic;
            });
            assert(brief!=controls.end());
            int footer = brief->y+brief->height-30;
            checkTap(36,footer,News::Topic,1);
            checkTap(560,footer,News::Topic,1);
            if (screen.scroll(-1)==Action::None) break;
            assert(screen.news().action==News::Next && screen.news().row>issue->offset);
            issue->offset = screen.news().row;
            assert(++turns<10);
        }
        assert(turns>0);
        assert(screen.scroll(1)==Action::News && screen.news().action==News::Previous);
        return pixels;
    };
    auto last = finalBriefPage("The harbor is open.");
    assert(last!=finalBriefPage("The harbor is shut."));
    draw();
    assert(screen.scroll(-1) == Action::News);
    app.submit(screen.news());
    assert(app.view()->offset == 1);
    draw();
    assert(screen.scroll(1) == Action::News);
    app.submit(screen.news());
    assert(app.view()->offset == 0);
    auto rowsFor = [&](News action) {
        draw();
        std::vector<size_t> rows;
        for (const auto& b : screen.controls())
            if (b.news.action==action && (rows.empty() || rows.back()!=b.news.row))
                rows.push_back(b.news.row);
        return rows;
    };
    tap(Action::News,News::Index);
    auto indexTheme=screen.appearance.id;
    screen.appearance.id=uint8_t(Theme::DiamondAge);
    preview("section-index");
    assert(app.view()->contents==News::Index && rowsFor(News::JumpBrief).size()>1);
    tap(Action::News,News::JumpBrief,1);
    screen.appearance.id=indexTheme;
    assert(app.view()->contents==News::Topics && app.view()->offset==1);
    tap(Action::News,News::Index);
    tap(Action::News,News::Topics);
    assert(app.view()->offset==1);
    tap(Action::News,News::Previous);
    // World and Sport have cited sources but no ranked stream.
    assert(rowsFor(News::Section).empty());
    assert(rowsFor(News::Topic)==std::vector<size_t>({2,3,4}));
    assert(rowsFor(News::Full).empty());
    auto uncached = std::make_shared<Issue>(*app.view());
    uncached->local = false;
    state.issue = uncached;
    screen.draw(font,pixels.data(),state);
    assert(screen.touch(36,120,profile)==Action::None);
    for (const auto& b : screen.controls()) assert(b.news.action!=News::Sources);
    tap(Action::News,News::Sources,1);
    assert(app.view()->stories.size()==1 && app.view()->stories[0].id == first);
    tap(Action::News,News::Back);
    assert(app.view()->contents==News::Topics && !app.view()->offset);
    tap(Action::News,News::Topic,2);
    assert(app.view()->topic && app.view()->topic->sections.size()==50 && !app.view()->topic->next.empty());
    // Every single article must appear once, even when the last page
    // of the downloaded window has room for more rows.
    size_t seen=0;
    std::vector<size_t> lastPage;
    for (;;) {
        lastPage=rowsFor(News::Single);
        assert(!lastPage.empty());
        for (auto row:lastPage) assert(row==seen++);
        if (screen.scroll(-1)==Action::None) break;
        assert(screen.news().action==News::Next && screen.news().row==seen);
        app.submit(screen.news());
    }
    assert(seen==50);
    preview("science");
    draw();
    assert(screen.scroll(-1)==Action::None);
    state.tailnet.stage=Stage::Online;
    state.wifi.connected = true;
    draw();
    assert(screen.scroll(-1)==Action::News && screen.news().action==News::TopicNext);
    app.submit(screen.news());
    app.work(true,12);
    assert(app.view()->topic->sections.size()==15 && app.view()->pages.size()==1 && !app.view()->offset);
    auto firstUnseen = app.view()->topic->sections.front().sources.front();
    draw();
    assert(screen.scroll(1)==Action::News && screen.news().action==News::TopicPrevious);
    app.submit(screen.news());
    app.work(false,13);
    assert(app.view()->pages.empty() && rowsFor(News::Single)==lastPage);
    tap(Action::News,News::Single,49);
    assert(app.view()->article && !app.view()->article->read);
    draw();
    assert(screen.scroll(-1)==Action::News && screen.news().action==News::Full);
    app.submit(screen.news());
    app.work(true,15);
    assert(app.view()->pages.size()==1 && app.view()->section==0 && app.view()->article);
    assert(app.view()->article->id==firstUnseen);
    draw();
    assert(screen.scroll(1)==Action::News);
    app.submit(screen.news());
    app.work(true,15);
    assert(app.view()->pages.empty() && app.view()->section==49 && app.view()->article);
    draw();
    assert(screen.scroll(-1)==Action::News);
    app.submit(screen.news());
    app.work(true,15);
    assert(app.view()->article && app.view()->article->id==firstUnseen);
    tap(Action::News,News::Back);
    state.tailnet.stage=Stage::Offline;
    state.wifi.connected=false;
    tap(Action::News,News::Topics);
    tap(Action::News,News::Topic,3);
    preview("transport");
    tap(Action::News,News::Full,0);
    assert(app.view()->topicIndex==3 && app.view()->section==0);
    auto advance = [&] {
        draw();
        Action action;
        while ((action=screen.scroll(-1))==Action::PageNext) draw();
        auto request = screen.news();
        assert(action==Action::News && request.action==News::Full);
        app.submit(request);
        app.work(false,16);
    };
    for (size_t i=0;i<3;++i) {
        auto opened = app.view();
        assert(opened->topic && opened->section==i);
        bool single = opened->brief()->kind=="article";
        if (single) assert(opened->article && !opened->article->read);
        else assert(opened->contents==News::None && !opened->article);
        if (i==0 || single) assert(opened->image && opened->image->bits==image->bits);
        else assert(!opened->image);
        if (!i) preview("transport-full");
        tap(Action::News,single ? News::Back : News::TopicBack);
        assert(app.view()->contents==News::Topic && !app.view()->article);
        tap(Action::News,News::Full,i);
        assert(app.view()->section==i && bool(app.view()->article)==single);
        if (i<2) {
            advance();
            auto last=pixels;
            draw();
            assert(screen.scroll(1)==Action::News);
            app.submit(screen.news());
            app.work(false,16);
            draw();
            assert(app.view()->section==i && pixels==last);
            advance();
        }
        else tap(Action::News,single ? News::Back : News::TopicBack);
    }
    assert(app.view()->contents==News::Topic && app.view()->topic->sections.size()==3);
    preview("transport-resumed");
    auto topic = app.view()->topic;
    for (size_t i=0; i<topic->sections.size(); ++i) {
        auto& item = topic->sections[i];
        if (item.kind=="article") {
            tap(Action::News,News::Single,i);
            assert(app.view()->article && app.view()->article->id==item.sources[0]);
            tap(Action::News,News::Back);
        } else {
            tap(Action::News,News::Section,i);
            assert(app.view()->brief()->title==item.title);
            tap(Action::EditionMenu);
            tap(Action::News,News::Sources);
            assert(app.view()->contents==News::Sources && app.view()->section==i);
            tap(Action::News,News::Citation,0);
            assert(app.view()->article && app.view()->article->id==item.sources[0]);
            tap(Action::News,News::Back);
            assert(!app.view()->article && app.view()->contents==News::Sources);
            tap(Action::News,News::Back);
            tap(Action::News,News::TopicBack);
        }
        assert(app.view()->topic==topic && app.view()->contents==News::Topic && !app.view()->article);
    }
    tap(Action::News,News::Topics);
    tap(Action::News,News::Next,1);
    tap(Action::News,News::Sources,6);
    assert(app.view()->stories.size()==1 && app.view()->stories[0].id==second);
    tap(Action::News,News::Open,0);
    assert(app.view()->article && app.view()->article->id==second);
    tap(Action::News,News::Back);
    tap(Action::News,News::Back);
    assert(app.view()->contents==News::Topics && app.view()->offset==1);
    turn(1,News::Previous);
    tap(Action::News,News::Topic,4);
    assert(app.view()->contents==News::Topic && app.view()->topicIndex==4);
    assert(rowsFor(News::Section)==std::vector<size_t>({0,1,2}));
    tap(Action::News,News::Section,2);
    draw();
    assert(screen.scroll(-1)==Action::PageNext);
    draw();
    auto continued = pixels;
    tap(Action::News,News::TopicBack);
    tap(Action::News,News::Full,2);
    draw();
    assert(pixels==continued);
    tap(Action::News,News::TopicBack);
    tap(Action::News,News::Topics);
    assert(app.view()->offset==0);
    tap(Action::EditionMenu);
    tap(Action::News,News::Stories);
    assert(!app.view()->topic && app.view()->paper->sections[8].topic == "Transport");
    preview("stories");
    auto pageStories=rowsFor(News::Section);
    if (std::find(pageStories.begin(),pageStories.end(),11)==pageStories.end()) {
        turn(-1,News::Next);
        pageStories=rowsFor(News::Section);
    }
    tap(Action::News,News::Section,11);
    draw();
    assert(screen.scroll(-1) == Action::PageNext);
    draw();
    auto storyPixels = pixels;
    tap(Action::EditionMenu);
    tap(Action::News,News::Sources);
    preview("story-sources");
    tap(Action::News,News::Back);
    draw();
    assert(pixels==storyPixels);
    tap(Action::EditionMenu);
    tap(Action::News,News::Sources);
    tap(Action::News,News::Citation,0);
    assert(app.view()->article);
    tap(Action::News,News::Back);
    assert(!app.view()->article && app.view()->contents==News::Sources);
    tap(Action::News,News::Back);
    draw();
    assert(pixels==storyPixels);
    draw();
    assert(screen.scroll(1) == Action::PageBack);
    tap(Action::News,News::Stories);
    assert(rowsFor(News::Section)==pageStories);
    if (pageStories.front()!=8) turn(1,News::Previous);
    tap(Action::News,News::Section,8);
    assert(app.view()->image && app.view()->image->bits==image->bits);
    preview("overview");
    draw();
    size_t citations = 0;
    for (const auto& b : screen.controls()) {
        assert(b.news.action != News::Sources);
        if (b.news.action == News::Citation) ++citations;
    }
    // Only the direct link within the paragraph is present.
    assert(citations && rowsFor(News::Citation)==std::vector<size_t>({1}));
    // The same overview can be republished with a different source list.
    auto changed = std::make_shared<Issue>(*state.issue);
    auto paper = std::make_shared<Paper>(*changed->paper);
    paper->sections[changed->section].credits.clear();
    changed->paper = paper;
    state.issue = changed;
    screen.draw(font,pixels.data(),state);
    for (const auto& b : screen.controls()) assert(b.news.action != News::Citation);
    tap(Action::News,News::Citation,1);
    assert(app.view()->article && app.view()->article->id == first && !app.view()->article->read);
    preview("source");
    style(books::Op::Type);
    style(books::Op::Preset,0);
    style(books::Op::Read);
    preview("source-compact");
    auto longIssue = std::make_shared<Issue>(*state.issue);
    auto shortLines = std::make_shared<Story>(*longIssue->article);
    shortLines->text.clear();
    while (shortLines->text.size() < Archive::maxText) shortLines->text += "g\n";
    longIssue->article = shortLines;
    state.issue = longIssue;
    screen.draw(font,pixels.data(),state);
    auto firstPage = pixels;
    assert(screen.scroll(-1)==Action::PageNext);
    screen.draw(font,pixels.data(),state);
    assert(pixels != firstPage);
    assert(screen.scroll(1)==Action::PageBack);
    screen.draw(font,pixels.data(),state);
    assert(pixels == firstPage);
    assert(!app.view()->article->read);
    style(books::Op::Type);
    style(books::Op::Preset,1);
    style(books::Op::Read);
    tap(Action::News,News::Back);
    assert(app.view()->front && app.view()->section==8 && !app.view()->article && app.view()->contents==News::None);
    tap(Action::EditionMenu);
    tap(Action::News,News::Sources);
    tap(Action::News,News::Citation,0);
    assert(app.view()->article && app.view()->article->id == second);
    auto selected = app.view();
    app.submit({News::Citation,1});
    app.work(false,12);
    assert(app.view()==selected);
    tap(Action::News,News::Back);
    tap(Action::EditionMenu);
    tap(Action::News,News::Inbox);
    preview("edition-card");
    assert(app.view()->local && app.view()->stories.front().sources.size() == 2);
    tap(Action::News,News::Open);
    tap(Action::News,News::Open);
    draw();
    preview("edition-paper");
    assert(app.view()->article && app.view()->article->id == first && !app.view()->article->read);
    assert(screen.scroll(-1) == Action::PageNext);
    draw();
    auto passage = pixels;
    tap(Action::EditionMenu);
    tap(Action::News,News::Storage);
    tap(Action::News,News::Back);
    draw();
    assert(app.view()->article && pixels == passage);
    tap(Action::EditionMenu);
    tap(Action::News,News::ReadNext);
    assert(app.view()->article && app.view()->article->id == second);
    tap(Action::EditionMenu);
    tap(Action::News,News::ReadNext);
    assert(app.view()->article && app.view()->article->id != second);
    tap(Action::News,News::Back);
    tap(Action::EditionMenu);
    tap(Action::News,News::Feeds);
    preview("edition-sources");
    assert(app.view()->directory && app.view()->feeds.front().unread == 130);
    tap(Action::News,News::Open);
    draw();
    assert(screen.scroll(-1) == Action::News && screen.news().action == News::Next);
    auto nextRow=screen.news().row;
    app.submit(screen.news());
    assert(app.view()->pages.empty() && nextRow>5 && app.view()->offset==nextRow);
    draw();
    auto laterFeed=pixels;
    tap(Action::News,News::Open,nextRow+1);
    assert(app.view()->article);
    tap(Action::News,News::Back);
    draw();
    assert(pixels==laterFeed);
    // Mixed headline lengths can split a batch across several screens.
    size_t feedRow=nextRow;
    std::vector<std::vector<uint8_t>> feedPages;
    while (app.view()->pages.empty()) {
        auto rows=rowsFor(News::Open);
        assert(!rows.empty());
        for (auto row:rows) assert(row==feedRow++);
        feedPages.push_back(pixels);
        assert(screen.scroll(-1)==Action::News && screen.news().action==News::Next);
        app.submit(screen.news());
        app.work(false,20);
    }
    assert(feedRow==Issue::streamBatch && app.view()->pages.size()==1 && !app.view()->offset);
    draw();
    while (!feedPages.empty()) {
        assert(screen.scroll(1)==Action::News && screen.news().action==News::Previous);
        app.submit(screen.news());
        app.work(false,21);
        draw();
        assert(pixels==feedPages.back());
        feedPages.pop_back();
    }
    tap(Action::EditionMenu);
    tap(Action::News,News::Saved);
    assert(app.view()->stories.size() == 1 && app.view()->stories.front().read);
    tap(Action::News,News::Unread);
    assert(app.view()->scope=="saved" && app.view()->stories.empty());
    tap(Action::News,News::All);
    assert(app.view()->scope=="saved" && app.view()->stories.size()==1);
    Edition reboot(wire,server,"reader.invalid",owner);
    reboot.configure(argv[2],preference,storeBudget);
    reboot.work(false,899);
    assert(reboot.view()->front && reboot.view()->brief() && reboot.view()->brief()->kind == "lead");
    reboot.submit({News::Topic,3});
    reboot.work(false,900);
    // The shared cluster has both members marked read, including pending reads.
    assert(reboot.view()->topic && reboot.view()->topic->sections.size()==2);
    reboot.submit({News::Paper});
    reboot.submit({News::Inbox});
    reboot.work(false,25);
    assert(reboot.view()->local && reboot.view()->stories.front().sources.empty());
    reboot.submit({News::Open});
    reboot.work(false,30);
    auto page = reboot.view();
    assert(page->article && !page->article->text.empty());
    std::cout << "offline" << std::endl;
    std::cin >> command;
    assert(command == "reconnect");
    assert(card.mount(argv[2],server,16) && card.pending.size() == 2);
    for (int i = 0; i<60; ++i) reboot.work(true,100+i);
    assert(reboot.view() == page);
    reboot.submit({News::Back});
    reboot.work(false,200);
    assert(reboot.view()->stories.front().id == first);
    reboot.submit({News::Inbox});
    reboot.work(false,210);
    assert(reboot.view()->stories.front().id == first);
    assert(card.mount(argv[2],server,16) && card.pending.empty());
    assert(card.posts.size() == 131 && !card.find(first)->read && card.find(second)->read);
    assert(card.find(first)->revision == 1);
    bool edited = false, remoteRead = false;
    for (auto& entry : card.posts) {
        auto id = std::to_string(entry.first);
        auto p = card.find(id);
        if (p->title == "Article story-024") remoteRead = p->read;
        if (p->title == "Article story-026") edited = card.text(id) == "Second edition";
    }
    assert(edited && remoteRead);
    // A new pairing can fill an empty card directly from the settings page.
    Edition fresh(wire,server,"reader.invalid",owner);
    auto empty = std::string(argv[2])+"/new";
    assert(!mkdir(empty.c_str(),0700));
    fresh.configure(empty,0,storeBudget);
    fresh.submit({News::Storage});
    fresh.work(true,1);
    fresh.submit({News::Budget,32});
    fresh.work(true,2);
    assert(fresh.view()->offline.syncing);
    // Reading should be possible before enumerating the rest of the library.
    for (int i=0; i<12; ++i) fresh.work(true,100+i);
    assert(fresh.view()->offline.available > Issue::pageSize && fresh.view()->offline.syncing);
    for (int i=12; i<400 && fresh.view()->offline.syncing; ++i) fresh.work(true,100+i);
    Archive downloaded;
    assert(downloaded.mount(empty,server,32));
    assert(downloaded.find(second) && downloaded.find(second)->read);
    assert(fresh.view()->offline.available == 131 && fresh.view()->offline.completed);
    fresh.submit({News::Back});
    fresh.work(false,999);
    fresh.submit({News::Inbox});
    fresh.work(false,1000);
    assert(fresh.view()->local && fresh.view()->stories.front().id == first);
    // A decision made while discovery is underway must not wait for the
    // rest of the library. The in-flight scan still has to finish.
    sync.start();
    for (int i=0; i<3; ++i) sync.step(card,wire,server,stop,{});
    auto mark = std::find_if(card.posts.begin(),card.posts.end(),[&](const auto& pair) {
        return !pair.second.read && pair.first != Archive::keyOf(first);
    });
    assert(mark != card.posts.end());
    auto marked = std::to_string(mark->first);
    assert(card.mark(marked,card.find(marked)->revision));
    sync.step(card,wire,server,stop,{});
    assert(card.pending.empty() && sync.running() && mark->second.read);
    for (int i=0; i<40 && sync.running(); ++i) sync.step(card,wire,server,stop,{});
    assert(!sync.running() && sync.error.empty() && card.posts.size()==131);
    std::cout << "updated" << std::endl;
    std::cin >> command;
    assert(command == "arrivals");
    sync.start();
    for (int i=0; i<42 && sync.running(); ++i) sync.step(card,wire,server,stop,{});
    assert(sync.error.empty() && sync.running());
    Archive resumed;
    assert(resumed.mount(argv[2],server,16));
    size_t arrivals = 0;
    std::string full;
    for (int i=0; i<153; ++i) full += "Delivery ✓ ";
    for (auto& [id,post] : resumed.posts)
        if (resumed.text(std::to_string(id)) == full) ++arrivals;
    assert(arrivals >= 500);
    for (int i=0; i<60 && sync.running(); ++i) sync.step(card,wire,server,stop,{});
    assert(!sync.running() && sync.error.empty() && card.posts.size()==681);
    assert(card.mark(first,1));
    std::cout << "downloaded" << std::endl;
    std::cin >> command;
    assert(command == "long");
    // A paper made entirely of long sources should yield a readable article
    // before subscriptions and still let the rest of discovery proceed.
    Archive longForm;
    auto folder = std::string(argv[2])+"/long";
    assert(!mkdir(folder.c_str(),0700) && longForm.mount(folder,server,16));
    // Every image slot still belongs to the previous paper. New lead
    // pictures must wait for the ranked pages to release those slots.
    for (size_t i=0; i<Archive::maxImages; ++i) {
        auto version = std::to_string(i);
        version.insert(0,32-version.size(),'0');
        assert(longForm.saveImage(version,"{\"version\":\""+version+"\",\"width\":8,\"height\":1,\"bits\":\"AA==\"}"));
    }
    assert(longForm.mount(folder,server,16));
    assert(!longForm.imageRoom(transport->sections.front().imageVersion));
    sync.start();
    for (int i=0; i<15 && longForm.posts.empty(); ++i) sync.step(longForm,wire,server,stop,{});
    Archive checkpoint;
    assert(longForm.feeds.empty() && checkpoint.mount(folder,server,16));
    assert(checkpoint.text(first).size()==15000);
    assert(checkpoint.paper && checkpoint.paper->sections.size()>3);
    auto ferry = checkpoint.topic(3,checkpoint.paper->sections[3].topicID);
    auto sea = checkpoint.topic(2,checkpoint.paper->sections[2].topicID);
    assert(ferry && !ferry->sections.empty() && checkpoint.image(ferry->sections.back()));
    assert(ferry->sections.front().imageVersion!=ferry->sections.back().imageVersion);
    assert(checkpoint.image(ferry->sections.front()));
    assert(sea && pictureCount(checkpoint,*sea)==1);
    for (int i=0; i<15 && longForm.feeds.empty(); ++i) sync.step(longForm,wire,server,stop,{});
    assert(!longForm.feeds.empty() && longForm.posts.size()==1);
    std::cout << "lead" << std::endl;
    std::cin >> command;
    assert(command == "archive");
    std::string oldest, read;
    size_t additions;
    std::cin >> oldest >> read >> additions;
    const auto expected = card.posts.size()+additions;
    const auto library = std::string(argv[2])+"/archive";
    Archive large;
    assert(!mkdir(library.c_str(),0700) && large.mount(library,server,64));
    sync.start();
    bool unreadFirst = false;
    for (int i=0; i<600 && sync.running(); ++i) {
        sync.step(large,wire,server,stop,{});
        if (!unreadFirst && large.find(oldest)) unreadFirst = !large.find(read);
    }
    assert(!sync.running() && sync.error.empty() && large.completed);
    Archive reloaded;
    assert(reloaded.mount(library,server,64) && reloaded.completed);
    size_t allocated = 0;
    for (const auto& file : std::filesystem::recursive_directory_iterator(library))
        if (file.is_regular_file()) allocated += reloaded.cost(file.file_size());
    assert(allocated == reloaded.used() && allocated <= 64*1024*1024);
    if (reloaded.posts.size()!=expected)
        std::cerr << "Restored " << reloaded.posts.size() << " of " << expected << " articles in " << allocated << " bytes\n";
    assert(reloaded.posts.size()==expected);
    assert(unreadFirst);
    assert(reloaded.text(oldest)=="dispatch-0000" && reloaded.text(read)=="evening-roundup");
    assert(reloaded.find(read) && reloaded.find(read)->read);
    std::cout << "archived" << std::endl;
    std::cin >> command;
    assert(command == "sections");
    auto section = [&](size_t slot) {
        return reloaded.topic(slot,reloaded.paper->sections[slot].topicID);
    };
    auto original = section(2);
    assert(original && !original->version.empty());
    auto expanded = [&](size_t slot) {
        auto page = section(slot);
        return page && std::any_of(page->sections.begin(),page->sections.end(),
            [](const Section& story) { return story.text.size()==40000; });
    };
    sync.start();
    for (int i=0; i<12 && !expanded(4); ++i) sync.step(reloaded,wire,server,stop,{});
    assert(sync.error.empty() && expanded(3) && expanded(4) && section(2)->version==original->version);
    std::cout << "expanded" << std::endl;
    std::cin >> command;
    assert(command == "warm");
    assert(reloaded.mount(library,server,64));
    auto snapshots = [&] {
        std::map<std::string,std::filesystem::file_time_type> result;
        for (auto& file : std::filesystem::recursive_directory_iterator(library))
            if (file.path().filename().string().starts_with("topic-"))
                result.emplace(file.path().string(),file.last_write_time());
        return result;
    };
    auto written = snapshots();
    sync.start();
    for (int i=0; i<8; ++i) sync.step(reloaded,wire,server,stop,{});
    assert(sync.error.empty() && !written.empty() && snapshots()==written && expanded(3) && expanded(4));
    std::cout << "reused" << std::endl;
    std::cin >> command;
    assert(command == "slow");
    sync.start();
    for (int i=0; i<8 && sync.running(); ++i) sync.step(reloaded,wire,server,stop,{});
    assert(sync.error.empty() && snapshots()==written && expanded(3) && expanded(4));
    std::cout << "recovered" << std::endl;
    std::cin >> command;
    assert(command == "limited");
    // Fill a smaller card with newer unread articles. Saved sources can
    // displace them even if the final unread page exhausts the card.
    Archive limited;
    auto shelf = std::string(argv[2])+"/limited";
    assert(!mkdir(shelf.c_str(),0700) && limited.mount(shelf,server,16));
    assert(limited.identify(card.library,card.generation));
    Post newer;
    newer.feed = "1";
    newer.date = "2099-01-01";
    const std::string article(Archive::maxText,'n');
    newer.bytes = article.size();
    for (size_t i=0; i*newer.bytes<=16*1024*1024; ++i) {
        newer.id = std::to_string(100000+i);
        newer.version = "newer-"+newer.id;
        if (limited.required(newer)>0) break;
        assert(limited.append(newer,0,article));
    }
    assert(!limited.posts.empty() && limited.required(newer)>0 && limited.commit());
    sync.start();
    for (int i=0; i<100 && sync.running(); ++i) sync.step(limited,wire,server,stop,{});
    assert(!sync.running() && sync.error.empty());
    assert(limited.find(oldest) && limited.find(oldest)->saved);
    assert(limited.text(oldest)=="dispatch-0000" && limited.used()<=16*1024*1024);
    std::cout << "saved" << std::endl;
    std::cin >> command;
    assert(command == "revoked");
    sync.start();
    sync.step(card,wire,server,stop,{});
    assert(!sync.running() && sync.revoked && card.pending.size() == 1);
}
