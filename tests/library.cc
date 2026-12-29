#include "books/library.h"
#include "panel_pixels.h"
#include "../trial/reading_check.h"
#include "generated/body/font.h"
std::string pocket::WifiSsidLabel(const std::string& raw) { return raw; }
#include <algorithm>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace books;
namespace fs = std::filesystem;

static void enterBooks(evener::Screen& screen) {
    evener::Profile profile;
    for (auto& b : screen.controls()) if (b.action == evener::Action::Books) {
        assert(screen.touch(b.x+b.width/2,b.y+b.height/2,profile) == evener::Action::Books);
        return;
    }
    assert(false);
}

static void snapshot(const char* name,const std::vector<uint8_t>& pixels) {
    std::ofstream file(std::string("build-host/")+name+".pbm",std::ios::binary);
    file << "P4\n684 1216\n";
    file.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
    assert(file.good());
}

static void receiveControls(View shelf) {
    using namespace evener;
    Screen screen;
    Snapshot state;
    plus_font::Font font;
    assert(font.Open(plus_font_data,plus_font_data_size));
    std::vector<uint8_t> pixels(Screen::bytes);
    auto draw = [&](const char* preview) {
        state.books = std::make_shared<View>(shelf);
        screen.draw(font, pixels.data(), state);
        if (preview) snapshot(preview,pixels);
    };
    auto tap = [&](int x, int y, Action action, Op op) {
        Profile profile;
        assert(screen.touch(x,y,profile) == action);
        assert(screen.book().op == op);
    };
    draw(nullptr);
    enterBooks(screen);
    draw(nullptr);
    tap(510,1060,Action::None,Op::None);
    shelf.canReceive = true;
    draw("receive-shelf");
    tap(510,1060,Action::Book,Op::Receive);
    shelf.mode = Mode::Receive;
    draw("taildrop-offline");
    auto offline = pixels;
    state.tailnet.stage = Stage::Online;
    auto incoming = std::make_shared<Transfer>();
    incoming->port = 48488;
    incoming->device = "evener-metalio-3";
    incoming->address = "100.64.9.10";
    state.incoming = incoming;
    draw("taildrop-ready");
    assert(offline != pixels && !state.holdAwake());
    incoming->active = true;
    incoming->file = "The Tidal Railway.epub";
    incoming->percent = 50;
    draw("taildrop-active");
    assert(state.holdAwake());
    incoming->active = false;
    incoming->saved = 2;
    draw("taildrop-saved");
    assert(!state.holdAwake());
    tap(68,39,Action::Book,Op::Shelf);
}

static void panelTurns(const View& first, const View& next, const View& marked) {
    using namespace evener;
    Screen screen;
    Snapshot state;
    plus_font::Font font;
    assert(font.Open(plus_font_data,plus_font_data_size));
    std::vector<uint8_t> pixels(Screen::bytes), native(Screen::nativeBytes), reference(Screen::nativeBytes);
    state.books = std::make_shared<View>(first);
    screen.draw(font,pixels.data(),state);
    Profile profile;
    enterBooks(screen);

    auto check = [&](const View& view) {
        state.books = std::make_shared<View>(view);
        screen.draw(font,pixels.data(),state);
        bool changed = Screen::rotate(pixels.data(),reference.data());
        auto rotation = screen.rotateFrame(pixels.data(),native.data(),state);
        assert(rotation.changed == changed);
        if (view.mode == Mode::Reading && view.error.empty())
            assert(rotation.reused == (!screen.display.night || view.sheet->pictures.empty()));
        assert(native == reference);
        assert(!screen.rotateFrame(pixels.data(),native.data(),state).changed);
        return changed;
    };
    assert(first.panel && next.panel && marked.panel);
    // An opening illustration should leave a sample of the passage, so
    // a reader can compare typefaces without first turning the page.
    auto preview = first;
    preview.mode = Mode::Type;
    assert(check(preview));
    snapshot("book-opening-type",pixels);
    auto sample = pixels.begin()+121*Screen::stride;
    auto end = sample+165*Screen::stride;
    assert(std::any_of(sample,end,[](uint8_t byte) { return byte != 0; }));
    auto text = first.sheet->ink.begin()+first.sheet->pictures.front().bottom*Screen::stride;
    auto match = std::search(text,first.sheet->ink.end(),sample,end);
    assert(match != first.sheet->ink.end() && (match-text)%Screen::stride==0);
    for (bool night : {false,true}) {
        screen.display.night = night;
        assert(check(first));
        const auto& image = first.sheet->pictures.front();
        assert(screen.touch(image.left+1,image.top+1,profile) == Action::Book);
        assert(screen.book().op == Op::Illustration);
        assert(check(next));
        // A body overlay must take precedence over the prepared text.
        pixels[512*Screen::stride+7] ^= 1;
        assert(Screen::rotate(pixels.data(),reference.data()));
        auto overlay = screen.rotateFrame(pixels.data(),native.data(),state);
        assert(overlay.changed && !overlay.reused);
        assert(native == reference);
        assert(screen.touch(20,500,profile) == Action::Book);
        assert(screen.book().op == Op::Previous);
        assert(check(marked));
        auto error = marked;
        error.error = "All 32 bookmarks are in use";
        error.canReturn = true;
        assert(check(error));
        assert(screen.touch(20,30,profile) == Action::Book);
        assert(screen.book().op == Op::Return);
        error.mode = Mode::Type;
        assert(check(error));
    }
}

static void chapterPreview() {
    using namespace evener;
    plus_font::Font font;
    assert(font.Open(plus_font_data,plus_font_data_size));
    std::vector<uint8_t> pixels(Screen::bytes);
    Screen screen;
    Snapshot state;
    state.reading=std::make_shared<Reading>();
    state.issue=std::make_shared<Issue>();
    Profile profile;
    Library library;
    library.catalog("",{});
    auto draw=[&](View page) {
        state.books=std::make_shared<View>(std::move(page));
        screen.draw(font,pixels.data(),state);
    };
    auto request=[&](int x,int y,Op expected) {
        assert(screen.touch(x,y,profile)==Action::Book);
        assert(screen.book().op==expected);
        draw(library.act(screen.book()));
    };
    auto start=library.act({Op::Sample});
    auto position=library.progress();
    draw(start);
    enterBooks(screen);
    draw(start);
    auto original=pixels;
    assert(screen.touch(342,16,profile)==Action::Reveal);
    draw(start);
    request(72,902,Op::Inspect);
    assert(state.books->sample && !state.books->sample->ink.empty());
    auto first=state.books->sample;
    snapshot("chapter-page",pixels);
    request(63,ThumbIndex::bottom-29,Op::Minis);
    auto grid=state.books->sample;
    assert(grid->minis.size()==start.pages && !grid->minis[0].ink.empty());
    assert(grid->minis[0].ink!=grid->minis[1].ink && position==library.progress());
    snapshot("chapter-minis",pixels);
    request(384,462,Op::Inspect);
    assert(state.books->sample->page==1 && screen.switcherVisible() && state.books->sheet==start.sheet);
    request(610,ThumbIndex::bottom-1,Op::Inspect);
    assert(state.books->sample && state.books->sample->page+1==start.pages);
    assert(start.sheet==state.books->sheet && library.progress()==position);
    auto last=state.books->sample;
    assert(!last->ink.empty() && first->ink!=last->ink);
    snapshot("chapter-edge",pixels);
    request(130,320,Op::Seek);
    // A black thumbnail pixel must come from ink on the page we landed on.
    size_t printed=0;
    for (int y=0;y<PageSample::height;++y) for (int x=0;x<PageSample::width;++x) {
        if (!(last->ink[y*PageSample::stride+x/8] & (128>>(x%8)))) continue;
        auto i=y*2*Sheet::stride+x/4;
        auto& sheet=state.books->sheet->ink;
        assert((sheet[i]|sheet[i+Sheet::stride]) & (0xc0>>(2*(x%4))));
        ++printed;
    }
    assert(printed>100);
    assert(!screen.switcherVisible() && state.books->page+1==start.pages && state.books->canReturn);
    request(32,35,Op::Return);
    assert(pixels==original && position==library.progress());
    request(642,36,Op::Menu);
    request(670,1148,Op::Inspect);
    assert(screen.switcherVisible() && state.books->sample && state.books->sample->ink==last->ink);
    assert(state.books->sheet==start.sheet && position==library.progress());
    request(130,320,Op::Seek);
    assert(state.books->page+1==start.pages && state.books->canReturn);
    state.issue.reset();
    state.reading.reset();
    request(642,36,Op::Menu);
    request(7,1148,Op::Inspect);
    assert(screen.switcherVisible() && state.books->sample->page==0);
    auto firstDraw=pixels;
    draw(*state.books);
    assert(pixels==firstDraw);
    auto beforeCancel=library.progress();
    assert(screen.touch(344,1184,profile)==Action::Reveal && !screen.switcherVisible());
    draw(*state.books);
    assert(state.books->page+1==start.pages && beforeCancel==library.progress());
    request(642,36,Op::Menu);
    request(7,1148,Op::Inspect);
    request(130,320,Op::Seek);
    assert(state.books->page==0);

    // A long chapter opens directly on the sheet of miniatures.
    library.release();
    library.catalog("",{},Format{4,2,2});
    auto large=library.act({Op::Sample});
    assert(large.pages>3);
    draw(large);
    auto saved=library.progress();
    request(642,36,Op::Menu);
    request(10,1148,Op::Minis);
    assert(screen.switcherVisible() && state.books->sample->minis.size()==std::min<size_t>(6,large.pages));
    snapshot("chapter-grid",pixels);
    request(85,265,Op::Inspect);
    snapshot("chapter-enlarged",pixels);
    request(63,ThumbIndex::bottom-29,Op::Minis);
    request(80,584,Op::Inspect);
    assert(state.books->sample->page==3 && library.progress()==saved);
    request(130,320,Op::Seek);
    assert(state.books->page==3 && state.books->canReturn);
}

static void visualContents() {
    using namespace evener;
    plus_font::Font font;
    assert(font.Open(plus_font_data,plus_font_data_size));
    std::vector<uint8_t> pixels(Screen::bytes);
    Screen screen;
    Snapshot state;
    Profile profile;
    Library library;
    library.catalog("",{});
    auto draw=[&](View view) {
        state.books=std::make_shared<View>(std::move(view));
        screen.draw(font,pixels.data(),state);
    };
    auto tap=[&](int x,int y,Op op) {
        assert(screen.touch(x,y,profile)==Action::Book && screen.book().op==op);
        draw(library.act(screen.book()));
    };
    auto start=library.act({Op::Sample});
    draw(start);
    enterBooks(screen);
    draw(start);
    auto saved=library.progress();
    tap(641,33,Op::Menu);
    tap(92,568,Op::Contents);
    assert(state.books->rows.size()==3 && state.books->sheet==start.sheet && library.progress()==saved);
    snapshot("contents-plus",pixels);
    // The first row is full. The second row is empty.
    assert(screen.touch(520,550,profile)==Action::None);
    // The label and page form a single target. Neither may jump silently.
    tap(342,382,Op::Explore);
    assert(state.books->spread==Spread::Pages && library.progress()==saved);
    tap(594,36,Op::ReadHere);
    assert(state.books->section==1 && state.books->page==0 && state.books->canReturn);
    tap(42,32,Op::Return);
    assert(state.books->section==0 && library.progress()==saved);
}

static void exploreBook(evener::Theme theme) {
    using namespace evener;
    plus_font::Font font;
    assert(font.Open(plus_font_data,plus_font_data_size));
    Screen screen;
    screen.appearance.id=uint8_t(theme);
    Snapshot state;
    Profile profile;
    Library reader;
    reader.catalog("",{});
    state.reading=std::make_shared<Reading>();
    state.issue=std::make_shared<Issue>();
    std::vector<uint8_t> pixels(Screen::bytes);
    auto draw=[&](View page) {
        state.books=std::make_shared<View>(std::move(page));
        screen.draw(font,pixels.data(),state);
    };
    auto tap=[&](int x,int y) {
        assert(screen.touch(x,y,profile)==Action::Book);
        draw(reader.act(screen.book()));
    };
    auto start=reader.act({Op::Sample});
    draw(start);
    enterBooks(screen);
    draw(reader.act({Op::Contents}));
    auto original=reader.progress();
    tap(342,210);
    assert(state.books->mode==Mode::Contents && reader.progress()==original);
    auto back=std::find_if(screen.controls().begin(),screen.controls().end(),
                           [](const auto& b){ return b.book.op==Op::Up; });
    assert(back!=screen.controls().end());
    assert(back->width>=nav::inset+27+nav::measure(ui::title(theme,ui::em),"Chapters")+10);
    tap(110,210);
    assert(state.books->mode==Mode::Contents && reader.progress()==original);
    const auto& proof=state.books->proof->ink;
    assert(std::equal(proof.begin()+80*Sheet::stride,proof.end()-Screen::stride*80,
                      pixels.begin()+80*Sheet::stride));
    tap(524,1152);
    assert(state.books->mode==Mode::Reading && start.sheet==state.books->sheet && reader.progress()==original);
    tap(255,30);
    assert(state.books->section==1 && state.books->page==0);
    tap(603,1156);
    auto next=reader.progress();
    assert(next!=original);
    tap(255,30);
    assert(reader.progress()==original);
    tap(255,30);
    assert(reader.progress()==next);
    draw(reader.act({Op::Contents}));
    tap(403,35);
    assert(state.books->rows.size() && state.books->rows.front().opening);
    // A short gallery leaves room beside the artwork for a selectable caption.
    assert(screen.touch(425,186,profile)==Action::Book);
    assert(screen.book().op==Op::Select && screen.book().index==0);
    tap(110,210);
    assert(reader.progress()==next);
    tap(524,1152);
    assert(reader.progress()==next);
    const auto mainPosition=reader.progress();
    tap(255,30);
    assert(state.books->section==0 && !state.books->sheet->pictures.empty());
    assert(reader.progress()==mainPosition);
    auto reference=state.books->sheet;
    draw(reader.act({Op::Menu}));
    draw(reader.act({Op::Read}));
    assert(state.books->sheet->ink==reference->ink);
    draw(reader.act({Op::Illustration}));
    draw(reader.act({Op::Read}));
    assert(state.books->sheet->ink==reference->ink);
    Library reopened;
    reopened.catalog("",reader.progress());
    auto restored=reopened.act({Op::Select,0});
    assert(restored.section==1 && restored.page==1);
    tap(255,30);
    assert(reader.progress()==next);
    tap(641,33);
    tap(342,30);
    assert(state.books->held.empty());
    assert(screen.touch(342,5,profile)==Action::Reveal && screen.switcherVisible());
}

// An EPUB may link to several different openings in a single spine item.
static void chapterLinks() {
    Library book;
    book.catalog("build-host/chapters",{});
    auto title=book.act({Op::Select,0});
    auto saved=book.progress();
    assert(title.chapter==title.title);
    auto specimen=book.act({Op::Type});
    assert(specimen.sheet && specimen.sheet->ink!=title.sheet->ink && specimen.sheet->pictures.empty());
    assert(book.act({Op::Read}).sheet==title.sheet && saved==book.progress());
    auto group=book.act({Op::Contents});
    assert(group.total==11 && group.rows.size()==9 && group.next && !group.previous);
    assert(group.rows[0].opening && group.rows[1].opening && group.rows[0].opening->ink!=group.rows[1].opening->ink);
    auto first=book.act({Op::Explore,0});
    assert(first.total==1 && first.rows.front().opening->ink==group.rows.front().opening->ink);
    assert(first.rows.front().title=="Dawn");
    book.act({Op::Up});
    auto last=book.act({Op::Next});
    assert(last.offset==9 && last.rows.size()==2 && !last.next && last.previous && saved==book.progress());
    auto empty=book.act({Op::Pictures});
    assert(!empty.total && !empty.next && !empty.previous);
    assert(book.act({Op::Up}).offset==9);
    auto opened=book.act({Op::Select,1});
    assert(opened.section==1 && opened.page>=10 && opened.canReturn);
    assert(opened.chapter=="Landfall");
    assert(title.bookProgress()>0 && title.bookProgress()<1000 && opened.bookProgress()>title.bookProgress());
    MiniPage image;
    image.reduce(*opened.sheet);
    assert(last.rows[1].opening && last.rows[1].opening->ink==image.ink);
    auto here=book.act({Op::Contents});
    assert(here.offset==9 && !here.rows[0].recent && here.rows[1].recent);
    assert(here.rows[1].opening==last.rows[1].opening);
    assert(!book.act({Op::ContentsView}).chapterGrid);
    book.act({Op::Read});
    assert(!book.act({Op::Contents}).chapterGrid);
    auto earlier=book.act({Op::Previous});
    assert(earlier.rows.size()==9 && !earlier.rows[0].opening && earlier.offset==0);
    assert(book.act({Op::ContentsView}).rows[0].opening);
    book.act({Op::Read});
    auto returned=book.act({Op::Return});
    assert(returned.section==title.section && returned.page==title.page && saved==book.progress());
    auto outside=book.act({Op::Contents});
    assert(std::none_of(outside.rows.begin(),outside.rows.end(),[](const Row& row){ return row.recent; }));
    book.act({Op::Read});
    book.act({Op::Size,4});
    book.act({Op::Read});
    auto enlarged=book.act({Op::Contents});
    assert(enlarged.rows[0].opening && enlarged.rows[0].opening->ink!=outside.rows[0].opening->ink);
    book.act({Op::Read});
    book.immersive(true);
    book.act({Op::Contents});
    book.act({Op::Explore,0});
    auto full=book.act({Op::Select,0});
    assert(full.sample && !full.sample->ink.empty());
    auto landing=book.act({Op::ReadHere});
    assert(landing.canReturn && landing.section==1 && landing.sheet->ink==full.proof->ink);
    assert(!landing.sample && !landing.proof);
}

static void miniatureCard() {
    const auto root=fs::path("build-host/mini-card");
    fs::create_directories(root);
    const auto store=root/".distraction"/"minis";
    fs::remove_all(store);
    auto file=root/"signal.epub";
    fs::copy_file("build-host/chapters/harbor.epub",file,fs::copy_options::overwrite_existing);
    unsigned hits=0;
    auto open=[&](Format format={},bool full=false) {
        Library reader;
        reader.catalog(root.string(),"",format,full);
        reader.act({Op::Select,0});
        auto view=reader.act({Op::Contents});
        hits=reader.miniatureHits();
        assert(!view.rows.empty() && view.rows[0].opening);
        return view;
    };
    auto cold=open();
    assert(!hits && fs::is_directory(store));
    auto warm=open();
    assert(hits==9);
    {
        Library idle;
        idle.catalog(root.string(),{});
        idle.act({Op::Select,0});
        auto saved=idle.progress();
        idle.act({Op::Contents});
        idle.prepare();
        auto before=idle.miniatureHits();
        auto last=idle.act({Op::Next});
        assert(last.offset==9 && idle.miniatureHits()>before && idle.progress()==saved);
    }
    assert(cold.rows[0].opening->ink==warm.rows[0].opening->ink);
    Format bigger;
    bigger.size=4;
    assert(open(bigger).rows[0].opening->ink!=cold.rows[0].opening->ink);
    assert(open({},true).rows[0].opening->ink!=cold.rows[0].opening->ink);
    for (auto& entry:fs::directory_iterator(store)) fs::resize_file(entry,7);
    assert(open().rows[0].opening->ink==cold.rows[0].opening->ink);
    fs::copy_file("main/generated/railway.epub",file,fs::copy_options::overwrite_existing);
    assert(open().rows[0].opening->ink!=cold.rows[0].opening->ink);
    fs::remove_all(store);
    std::ofstream(store)<<"Cannot create a cache here";
    assert(open().rows.size()==3);
}

static void finalGroup() {
    evener::ThumbIndex stack;
    stack.previewPage(4,13);
    stack.count=13;
    assert(stack.turn(1) && stack.at==6);
    assert(stack.turn(1) && stack.at==12 && !stack.turn(1));
    assert(stack.turn(-1) && stack.at==6);
    assert(stack.turn(1));
    // The last group is a single centered leaf. Empty space must not jump.
    stack.touch(225,stack.gridTop+5);
    assert(stack.minis && stack.at==12);
    stack.touch(225,stack.gridTop+stack.gridStep);
    assert(!stack.minis && stack.at==12);
    assert(stack.turn(-1) && stack.at==11);
}

static void overlappingBookmarks() {
    Library reader;
    reader.catalog("",{},Format{4,2,2});
    reader.act({Op::Sample});
    reader.act({Op::ToggleMark});
    reader.act({Op::Next});
    reader.act({Op::ToggleMark});
    reader.act({Op::Preset,0});
    reader.act({Op::Size,3});
    auto first=reader.act({Op::Seek,0});
    assert(first.marked);
    auto saved=reader.progress();
    auto choose=reader.act({Op::ToggleMark});
    assert(choose.mode==Mode::Marks && choose.rows.size()==2 && reader.progress()==saved);
    assert(choose.rows[0].detail!=choose.rows[1].detail);
    auto second=choose.rows[1].detail;
    reader.act({Op::Read});
    assert(reader.progress()==saved);
    reader.act({Op::ToggleMark});
    auto kept=reader.act({Op::Select,0});
    assert(kept.mode==Mode::Reading && kept.marked);
    auto list=reader.act({Op::Marks});
    assert(list.rows.size()==1 && list.rows[0].detail==second);
    reader.act({Op::Read});
    assert(!reader.act({Op::ToggleMark}).marked);
}

static void savedMargins() {
    for (size_t side=0; side<3; ++side) for (size_t vertical=0; vertical<3; ++vertical) {
        auto f = adjusted({},{Op::Margin,side},false);
        f = adjusted(f,{Op::VerticalMargin,vertical},false);
        assert(f.margin==int(side) && f.verticalMargin==int(vertical));
        assert(adjusted({},{Op::Margins,3*vertical+side},false)==f);
        assert(adjusted(f,{Op::Margins,9},false)==f);
        auto larger=adjusted(f,{Op::Size,4},false);
        assert(adjusted(larger,{Op::Leading,2},false).size==4);
        assert(larger.leading==f.leading);
        assert(adjusted(f,{Op::VerticalMargin,3},false)==f);
        Format restored;
        assert(ReadingSettings(f).restore(restored) && restored==f);
        Library reader, resumed;
        reader.catalog("","",f,true);
        assert(resumed.catalog("",reader.progress()).format==f);
    }
    Format ink;
    ink.heavier=true;
    ink.smooth=true;
    auto preset=adjusted(ink,{Op::Preset,2},false);
    assert(preset.heavier && preset.smooth);
    Format invalid, restored;
    invalid.verticalMargin = 3;
    assert(!ReadingSettings(invalid).restore(restored));
    Library reader, resumed;
    reader.catalog("","",invalid);
    assert(!resumed.catalog("",reader.progress()).error.empty());
}

static void touchLibrary(Library& reader,View shelf) {
    using namespace evener;
    Screen screen;
    Profile request;
    Snapshot state;
    plus_font::Font font;
    assert(font.Open(plus_font_data,plus_font_data_size));
    std::vector<uint8_t> pixels(Screen::bytes);
    auto draw=[&] {
        state.books=std::make_shared<View>(shelf);
        screen.draw(font,pixels.data(),state);
    };
    auto tap=[&](int x,int y) {
        assert(screen.touch(x,y,request)==Action::Book);
        shelf=reader.act(screen.book());
        draw();
    };
    draw();
    enterBooks(screen);
    draw();
    tap(602,44);
    assert(shelf.index.active && shelf.index.scanning);
    tap(50,40);
    assert(!shelf.index.active && shelf.rows.front().folder);
    tap(603,44);
    while (shelf.index.scanning) shelf=reader.act({Op::ScanMore});
    draw();
    tap(504,1150);
    assert(!shelf.next && shelf.previous);
    tap(458,209);
    assert(shelf.index.alphabet);
    tap(518,776);
    assert(shelf.total==1 && shelf.rows.front().title=="The Tidal Railway");
    tap(50,40);
    tap(174,209);
    assert(shelf.index.typing);
    tap(245,907);
    assert(shelf.index.query=="R");
    tap(99,1170);
    assert(shelf.index.query.empty() && shelf.total==402);
    tap(560,1180);
    assert(!shelf.index.typing);
    tap(595,209);
    assert(!shelf.icons);
    tap(50,40);
    assert(!shelf.index.active && !shelf.icons && shelf.rows.front().folder);
}

static void collection() {
    auto root=fs::path("build-host")/("collection-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(root));
    fs::create_directories(root/"Books");
    for (int n=0;n<400;++n) {
        auto folder=root/"Books"/("Writer "+std::to_string(n/10));
        fs::create_directories(folder);
        std::ofstream(folder/("Volume "+std::to_string(1000+n)+".epub"));
    }
    auto dir=root/"Books"/"María Ortiz"/"The Ámbar (433)";
    fs::create_directories(dir);
    std::ofstream(dir/"stub.epub");
    fs::copy_file("main/generated/railway.epub",root/"Books"/"untitled.epub",fs::copy_options::overwrite_existing);
    fs::create_directories(root/"Fonts");
    std::ofstream(root/"Fonts"/"ignored.epub");
    std::ofstream(root/"Books"/".hidden.epub");
    Library reader;
    Library touch;
    touchLibrary(touch,touch.catalog(root.string(),{}));
    reader.catalog(root.string(),{});
    auto warm=reader.act({Op::Collection});
    assert(!warm.index.scanning && warm.total==402);
    assert(reader.act({Op::Refresh}).index.scanning);
    reader.act({Op::ScanMore});
    auto cancelled=reader.act({Op::Parent});
    assert(!cancelled.index.active && cancelled.rows.front().folder);
    auto v=reader.act({Op::Collection});
    assert(!v.index.scanning);
    assert(!v.index.scanning && v.total==402 && v.rows.size()==6 && v.next);
    assert(v.index.counts[0]==1 && v.index.counts['V'-'A']==400);
    assert(v.index.counts['T'-'A']==1 && v.rows.front().title=="The Tidal Railway");
    assert(v.icons && !v.rows.front().unavailable);
    v=reader.act({Op::Initial,'V'-'A'});
    assert(v.total==400 && v.rows.front().title=="Volume 1000");
    v=reader.act({Op::Next});
    assert(v.offset==6 && v.rows.front().title=="Volume 1006");
    v=reader.act({Op::ShelfPosition,399});
    assert(v.offset==396 && v.rows.back().title=="Volume 1399");
    v=reader.act({Op::Alphabet});
    assert(v.index.alphabet && v.rows.empty() && !v.previous && !v.next);
    v=reader.act({Op::Parent});
    assert(v.offset==396 && v.index.initial=='V'-'A');
    v=reader.act({Op::Group,size_t(Group::Authors)});
    assert(v.total==42);
    v=reader.act({Op::Next});
    auto author=v.rows[1].title;
    v=reader.act({Op::Select,1});
    assert(v.total==10 && v.index.author==author);
    v=reader.act({Op::Parent});
    assert(v.offset==6 && v.rows[1].title==author);
    reader.act({Op::Group,size_t(Group::Titles)});
    reader.act({Op::Find});
    auto type=[&](std::string keys) {
        for (unsigned char c:keys) v=reader.act({Op::Letter,c});
    };
    type("ORTIZ AMBAR");
    assert(v.total==1 && v.rows.front().title=="The Ámbar" && v.rows.front().unavailable);
    auto saved=reader.progress();
    v=reader.act({Op::Select,0});
    assert(v.mode==Mode::Shelf && !v.error.empty() && reader.progress()==saved);
    reader.act({Op::Letter,0});
    type("RAILX");
    assert(v.total==0);
    v=reader.act({Op::Letter,8});
    assert(v.total==1 && v.rows.front().title=="The Tidal Railway");
    v=reader.act({Op::Select,0});
    assert(v.mode==Mode::Reading && v.sheet);
    reader.act({Op::ToggleMark});
    v=reader.act({Op::Shelf});
    assert(v.index.query=="RAIL" && !v.index.typing && v.total==1 && v.rows.front().recent);
    assert(reader.act({Op::Group,size_t(Group::Marked)}).total==1);
    assert(reader.act({Op::Group,size_t(Group::Recent)}).total==1);
    assert(!reader.act({Op::Parent}).index.active);
    assert(!reader.act({Op::Collection}).index.scanning);
    reader.act({Op::Group,size_t(Group::Titles)});
    reader.act({Op::Find});
    type("ORTIZ");
    v=reader.act({Op::FindCard});
    assert(v.index.scanning);
    assert(!reader.act({Op::Parent}).index.active);
    reader.act({Op::Collection});
    do { v=reader.act({Op::ScanMore}); } while (v.index.scanning);
    reader.act({Op::Find});
    type("ORTIZ");
    v=reader.act({Op::FindCard});
    while (v.index.scanning) v=reader.act({Op::ScanMore});
    assert(v.total==1 && v.index.cardQuery=="ORTIZ" && !v.index.partial);
    reader.act({Op::Find});
    type("X");
    v=reader.act({Op::Parent});
    assert(!v.index.typing && v.index.query=="ORTIZ" && v.total==1);
    assert(!reader.act({Op::Parent}).index.active);
    fs::remove_all(root);
}

static void jacketCache() {
    auto root=fs::path("build-host")/("jackets-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root/"Poetry");
    auto path=root/"Poetry"/"one.epub";
    fs::copy_file("build-host/poems.epub",path);
    Library reader;
    reader.catalog(root.string(),{});
    auto v=reader.act({Op::Collection});
    while (v.index.scanning) v=reader.act({Op::ScanMore});
    assert(v.rows.size()==1 && v.rows.front().cover);
    auto jacket=v.rows.front().cover;
    reader.release();
    // A warm cover should not require opening the archive again.
    fs::rename(path,root/"aside");
    reader.catalog(root.string(),{});
    v=reader.act({Op::Collection});
    assert(!v.index.scanning && v.rows[0].cover && v.rows[0].cover->ink==jacket->ink);
    assert(!reader.act({Op::Select,0}).error.empty());
    fs::copy_file("main/generated/railway.epub",path);
    v=reader.act({Op::Refresh});
    while (v.index.scanning) v=reader.act({Op::ScanMore});
    assert(v.total==1 && v.rows[0].title=="The Tidal Railway" && !v.rows[0].cover);
    reader.act({Op::Parent});
    fs::copy_file(root/"aside",root/"arrival.epub");
    reader.received("arrival.epub");
    v=reader.act({Op::Collection});
    while (v.index.scanning) v=reader.act({Op::ScanMore});
    assert(v.total==2);
    reader.release();
    reader.catalog(root.string(),{});
    v=reader.act({Op::Collection});
    assert(!v.index.scanning && v.total==2);
    fs::remove_all(root);
}

static void shelfJackets() {
    auto root=fs::path("build-host")/("covers-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    auto folder=root/"Art";
    fs::create_directories(folder);
    fs::copy("build-host/jackets",folder,fs::copy_options::recursive);
    Library reader;
    reader.catalog(root.string(),{});
    auto v=reader.act({Op::Collection});
    while (v.index.scanning) v=reader.act({Op::ScanMore});
    assert(v.total==13 && v.rows.front().cover);
    reader.act({Op::Parent});
    v=reader.act({Op::Select,0});
    assert(v.folder=="Art/" && v.total==13);
    v=reader.act({Op::Next});
    assert(v.offset==6 && v.rows.front().cover);
    reader.release();
    // Folders and All books must share the actual decoded artwork.
    fs::rename(folder,root/"away");
    reader.catalog(root.string(),{});
    reader.act({Op::Collection});
    v=reader.act({Op::Next});
    for (const auto& row:v.rows)
        assert(row.cover && row.cover->ink[0]==255 && row.cover->ink[1]==0);
    fs::rename(root/"away",folder);
    auto progress=reader.progress();
    assert(!reader.warmCover([] { return true; }));
    assert(!reader.warmCover());
    assert(reader.progress()==progress);
    fs::rename(folder,root/"away");
    v=reader.act({Op::Next});
    assert(v.offset==12 && v.rows.size()==1 && v.rows[0].cover);
    assert(!reader.warmCover());
    fs::remove_all(root);
}

static void largeCollection() {
    auto root=fs::path("build-host")/("shelves-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root);
    for (int i=0;i<100;++i) {
        auto folder=root/("Writer "+std::to_string(100+i));
        fs::create_directory(folder);
        for (int j=0;j<100;++j) std::ofstream(folder/("Volume "+std::to_string(10000+100*i+j)+".epub"));
    }
    auto index=[&](Library& reader,bool warm) {
        reader.catalog(root.string(),{});
        auto v=reader.act({Op::Collection});
        assert(v.index.scanning!=warm);
        while (v.index.scanning) v=reader.act({Op::ScanMore});
        assert(!v.index.partial && v.total==10000);
        assert(reader.act({Op::ShelfPosition,9999}).rows.back().title=="Volume 19999");
        reader.act({Op::Find});
        for (unsigned char c:std::string("19999")) v=reader.act({Op::Letter,c});
        assert(v.total==1 && v.index.counts['V'-'A']==1);
        assert(reader.act({Op::Letter,'X'}).total==0);
        assert(reader.act({Op::Letter,8}).total==1);
        v=reader.act({Op::Letter,8});
        assert(v.total==11 && v.index.counts['V'-'A']==11);
        reader.act({Op::Find});
        assert(reader.act({Op::Group,size_t(Group::Recent)}).total==0);
        assert(reader.act({Op::Group,size_t(Group::Titles)}).total==10000);
        assert(reader.act({Op::Group,size_t(Group::Authors)}).total==100);
        reader.act({Op::Find});
        for (unsigned char c:std::string("19999")) v=reader.act({Op::Letter,c});
        assert(v.total==1 && v.rows.front().title=="Writer 199");
        v=reader.act({Op::Select,0});
        assert(v.total==1 && v.rows.front().title=="Volume 19999");
    };
    Library reader;
    index(reader,false);
    reader.release();
    index(reader,true);
    fs::remove(root/"Writer 199"/"Volume 19999.epub");
    reader.act({Op::Refresh});
    reader.act({Op::ScanMore});
    reader.act({Op::Parent});
    reader.release();
    index(reader,true);
    auto changed=reader.act({Op::Refresh});
    while (changed.index.scanning) changed=reader.act({Op::ScanMore});
    assert(changed.total==9999);
    reader.release();
    reader.catalog(root.string(),{});
    auto reload=reader.act({Op::Collection});
    assert(!reload.index.scanning && reload.total==9999);
    reader.release();
    for (auto& entry:fs::directory_iterator(root/".distraction"))
        if (entry.is_regular_file()) fs::resize_file(entry.path(),7);
    std::ofstream(root/"Writer 199"/"Volume 19999.epub");
    index(reader,false);
    fs::remove_all(root);
}

static void illustratedTurns() {
    const fs::path root="build-host/illustrations/plus";
    fs::remove_all(root);
    fs::create_directories(root);
    fs::copy_file(root.parent_path()/"plates0.epub",root/"art.epub");
    Library reader;
    reader.catalog(root,{},Format{},true);
    auto first=reader.act({Op::Select,0});
    assert(first.sheet && first.pages==1 && first.section==0);
    auto saved=reader.progress();
    static int checks;
    assert(!reader.prepareAhead(1,[]{return ++checks==60;}));
    assert(!reader.prediction().sheet && reader.progress()==saved);
    for (size_t distance=1;distance<=Library::lookahead;++distance)
        assert(reader.prepareAhead(distance,[]{return false;}));
    auto next=reader.prediction();
    assert(next.sheet && next.section==2 && reader.progress()==saved);
    assert(reader.flushPicture());
    while (reader.flushPicture()) {}
    assert(fs::exists(root/".distraction/pictures"));
    for (size_t section:{2,3,4}) {
        auto page=reader.act({Op::Next});
        assert(page.section==section && reader.cached() && page.sheet && page.panel);
        if (section==2) assert(page.sheet==next.sheet);
    }
    assert(reader.act({Op::Previous}).section==3 && reader.cached());
    reader.act({Op::Type});
    reader.act({Op::Size,2});
    reader.act({Op::Read});
    assert(!reader.prediction().sheet);
}

static void antialiasedTurns() {
    using namespace evener;
    plus_font::Font font;
    assert(font.Open(plus_font_data,plus_font_data_size));
    Screen screen;
    Snapshot state;
    std::vector<uint8_t> pixels(Screen::bytes), native(Screen::nativeBytes), edges, packed(Screen::nativeBytes*4);
    Library book;
    book.catalog("",{});
    book.act({Op::Sample});
    auto original=book.act({Op::Next});
    state.books=std::make_shared<View>(original);
    screen.draw(font,pixels.data(),state);
    enterBooks(screen);
    for (auto name:readingFaces) {
        book.act({Op::Type});
        book.act({Op::Face,faceIndex(name)});
        book.act({Op::Weight,0});
        book.act({Op::Smooth,0});
        auto mono=book.act({Op::Read});
        assert(mono.sheet && mono.sheet->gray.empty());
        book.act({Op::Type});
        book.act({Op::Smooth,1});
        auto smooth=book.act({Op::Read});
        assert(smooth.sheet->ink==mono.sheet->ink && smooth.page==mono.page && smooth.pages==mono.pages);
        assert(smooth.sheet->gray.size()==Screen::bytes);
        for (bool night:{false,true}) {
            screen.display.night=night;
            state.books=std::make_shared<View>(smooth);
            screen.draw(font,pixels.data(),state);
            screen.rotateFrame(pixels.data(),native.data(),state);
            screen.rotateEdges(edges);
            assert(edges.size()==native.size());
            expandPanel(native.data(),packed.data(),native.size(),edges.data(),night);
            size_t gray=0;
            for (int y=0;y<Screen::height;++y) for (int x=0;x<Screen::width;++x) {
                int i=(Screen::width-1-x)*Screen::height+y;
                int shade=(packed[i/2]>>(4*(i%2)))&15;
                int offset=y*Screen::stride+x/8, bit=128>>(x%8);
                bool edge=screen.grayEdges()[offset]&bit;
                if (edge) ++gray;
                assert(shade==(edge ? (night ? 7 : 8) : pixels[offset]&bit ? 0 : 15));
            }
            assert(gray>1000);
            if (!*name && !night) {
                std::ofstream out("build-host/plus-gray.pgm",std::ios::binary);
                out << "P5\n684 1216\n255\n";
                for(int y=0;y<Screen::height;++y) for(int x=0;x<Screen::width;++x) {
                    int i=(Screen::width-1-x)*Screen::height+y;
                    out.put(char(17*((packed[i/2]>>(4*(i%2)))&15)));
                }
            }
        }
        book.act({Op::Type});
        book.act({Op::Weight,1});
        auto dark=book.act({Op::Read});
        assert(dark.sheet->ink==smooth.sheet->ink && dark.pages==smooth.pages);
        assert(dark.sheet->gray!=smooth.sheet->gray);
        for (size_t i=0;i<Screen::bytes;++i)
            assert(!((smooth.sheet->gray[i]^dark.sheet->gray[i])&~smooth.sheet->ink[i]));
        state.books=std::make_shared<View>(mono);
        screen.draw(font,pixels.data(),state);
        assert(screen.rotateEdges(edges) && edges.empty());
    }
}

int main() {
    illustratedTurns();
    antialiasedTurns();
    collection();
    largeCollection();
    jacketCache();
    shelfJackets();
    overlappingBookmarks();
    chapterPreview();
    finalGroup();
    visualContents();
    exploreBook(evener::Theme::SnowCrash);
    exploreBook(evener::Theme::DiamondAge);
    chapterLinks();
    miniatureCard();
    savedMargins();
    const auto root = fs::path("build-host/card");
    fs::create_directories(root/"Fiction");
    fs::copy_file("main/generated/railway.epub",root/"Fiction"/"Railway.EPUB", fs::copy_options::overwrite_existing);
    std::ofstream(root/"bad.epub") << "Not a book";
    std::ofstream(root/".hidden.epub") << "Hidden";
    fs::create_directories(root/"Fonts");
    fs::copy_file("fonts/Grotesk.ttf",root/"Fonts"/"My Type.ttf",fs::copy_options::overwrite_existing);
    Library reader;
    auto shelf = reader.catalog(root.string(), "");
    assert(shelf.rows.size() == 3 && shelf.rows[0].folder);
    receiveControls(shelf);
    auto icons=reader.act({Op::ShelfView,1});
    assert(icons.icons && icons.rows[0].folder && icons.total==shelf.total);
    auto folder = reader.act({Op::Select,0});
    assert(folder.icons && !folder.folder.empty());
    assert(!reader.act({Op::ShelfView,0}).icons);
    assert(folder.rows.size() == 1 && folder.rows[0].title == "The Tidal Railway");
    auto start = reader.act({Op::Select,0});
    assert(start.sheet && start.sheet->pictures.size() && !start.previous && start.next);
    const auto original = reader.progress();
    assert(start.pages>1);
    reader.act({Op::Menu});
    auto jumped=reader.act({Op::Seek,start.pages-1});
    assert(jumped.mode==Mode::Reading && jumped.page==start.pages-1 && jumped.canReturn);
    auto prior=reader.act({Op::Return});
    assert(prior.page==start.page && !prior.canReturn && reader.progress()==original);
    assert(!reader.act({Op::Seek,start.page}).canReturn);
    assert(!reader.act({Op::Seek,start.pages}).canReturn);
    auto detail = reader.act({Op::Illustration,0});
    assert(detail.mode == Mode::Illustration && detail.sheet && detail.sheet->pictures.size() == 1);
    auto width = [](const View& v) {
        auto& image = v.sheet->pictures.front();
        return image.right-image.left;
    };
    assert(width(detail) > width(start));
    assert(!detail.previous && !detail.next && reader.progress() == original);
    assert(reader.act({Op::Read}).sheet == start.sheet && reader.progress() == original);
    reader.act({Op::Illustration,0});
    assert(reader.act({Op::Next}).page==1);
    assert(reader.act({Op::Previous}).sheet==start.sheet);
    auto fromArt=reader.act({Op::Type});
    assert(fromArt.sheet==start.sheet && fromArt.previewTop>=start.sheet->pictures.front().bottom);
    assert(reader.act({Op::Read}).sheet==start.sheet && reader.progress()==original);
    reader.prepare();
    auto now = std::chrono::steady_clock::now();
    auto page = reader.act({Op::Next});
    auto turn = std::chrono::steady_clock::now()-now;
    assert(page.previous && reader.cached());
    auto previous = reader.act({Op::Previous});
    assert(previous.sheet == start.sheet && !start.panel);
    reader.act({Op::Next});
    auto marked = reader.act({Op::ToggleMark});
    panelTurns(previous,page,marked);
    const auto saved = reader.progress();
    assert(!saved.empty() && saved.size()<2048);
    Library reopened;
    auto last = reopened.catalog(root.string(), saved);
    assert(last.rows.at(0).recent);
    assert(last.shortcuts==1 && last.total-last.shortcuts==shelf.total);
    assert(last.rows.back().bundled);
    auto nested=reopened.act({Op::Select,1});
    assert(!nested.shortcuts && nested.rows.size()==1 && nested.rows[0].recent);
    reopened.act({Op::Parent});
    auto resumed = reopened.act({Op::Select,0});
    reopened.immersive(true);
    auto full = reopened.act({Op::Read});
    assert(full.sheet && full.sheet->ink!=resumed.sheet->ink);
    reopened.immersive(false);
    resumed = reopened.act({Op::Read});
    assert(resumed.marked && resumed.page == page.page && resumed.sheet->ink == page.sheet->ink);
    reopened.prepare();
    auto earlier = reopened.act({Op::Previous});
    assert(earlier.panel && earlier.sheet->ink == start.sheet->ink);
    resumed = reopened.act({Op::Next});
    assert(resumed.panel && resumed.marked && resumed.page == page.page);
    while (resumed.sheet->links.empty() && resumed.next) resumed = reopened.act({Op::Next});
    assert(!resumed.sheet->links.empty());
    auto note = reopened.act({Op::Follow,0});
    assert(note.section == 2 && note.canReturn);
    auto back = reopened.act({Op::Return});
    assert(back.page == resumed.page && back.section == 0);
    auto index = reopened.act({Op::Contents});
    assert(index.rows.size() == 3);
    assert(reopened.act({Op::Select,1}).section == 1);
    auto marks=reopened.act({Op::Marks});
    assert(marks.rows.size()==1 && marks.rows.front().title==page.chapter);
    auto jump=reopened.act({Op::Select,0});
    assert(jump.marked && jump.canReturn);
    auto home=reopened.act({Op::Return});
    assert(home.section==1 && home.page==0);
    reopened.act({Op::Marks});
    assert(reopened.act({Op::Select,0}).marked);
    auto bigger = reopened.act({Op::Size,2});
    assert(bigger.format.size == 2 && bigger.pages >= page.pages);
    auto same = reopened.act({Op::Size,1});
    assert(same.page == page.page);
    auto preview = reopened.act({Op::Type});
    assert(preview.mode == Mode::Type && preview.sheet == same.sheet);
    auto open = reopened.act({Op::Preset,2});
    assert(open.format.size == 2 && open.format.leading == 2);
    reopened.act({Op::Size,4});
    reopened.act({Op::Paragraph,2});
    reopened.act({Op::Indent,0});
    reopened.act({Op::VerticalMargin,2});
    reopened.act({Op::Weight,1});
    reopened.act({Op::Smooth,1});
    auto styled = reopened.act({Op::Hyphens,0});
    assert(styled.format.size == 4 && styled.format.paragraph == 2 && styled.format.indent == 0);
    assert(styled.format.heavier && styled.format.smooth && !styled.format.hyphens && styled.marked);
    assert(styled.format.verticalMargin==2);
    assert(reopened.act({Op::Size,5}).format == styled.format);
    assert(reopened.act({Op::Margin,3}).format == styled.format);
    Library truncated;
    assert(!truncated.catalog(root.string(),reopened.progress().substr(0,5)).error.empty());
    for (size_t i : {2,3,1,0}) {
        auto selected = reopened.act({Op::Face,i});
        assert(selected.mode == Mode::Type && selected.fontReady && selected.marked);
        assert(selected.format.font == readingFaces[i] && selected.sheet);
    }
    auto fonts = reopened.act({Op::Fonts});
    assert(fonts.mode == Mode::Fonts && fonts.rows.size()==6 && fonts.rows.front().recent);
    for (size_t i : {2,3}) {
        auto selected = reopened.act({Op::Select,i});
        assert(selected.fontReady && selected.format.font == (i==2 ? "Literata" : "Atkinson"));
        Library restored;
        restored.catalog(root.string(),reopened.progress());
        auto again = restored.act({Op::Select,0});
        assert(again.fontReady && again.format == selected.format && again.marked);
        reopened.act({Op::Fonts});
    }
    assert(reopened.act({Op::Select,5}).format.font == "My Type.ttf");
    auto custom = reopened.act({Op::Read});
    assert(custom.marked && custom.sheet->ink != page.sheet->ink);
    Library resumedFont;
    resumedFont.catalog(root.string(),reopened.progress());
    auto persisted = resumedFont.act({Op::Select,0});
    assert(persisted.format == custom.format && persisted.sheet->ink == custom.sheet->ink);
    assert(persisted.format.smooth && persisted.sheet->gray==custom.sheet->gray);
    assert(std::any_of(persisted.sheet->gray.begin(),persisted.sheet->gray.end(),[](uint8_t b){return b!=0;}));
    auto books = reopened.act({Op::Shelf});
    assert(books.rows.front().recent);
    Library bad;
    assert(bad.catalog(root.string(), saved.substr(0, saved.size()-1)).rows.size() == 3);
    assert(!bad.act({Op::Select,1}).error.empty());
    Library builtin;
    assert(builtin.catalog("", "").rows.size()==1);
    assert(builtin.act({Op::Select,0}).sheet);
    for (auto card : {root.string(), std::string()}) {
        evener::Screen display;
        evener::Snapshot snapshot;
        evener::ReadingCheck check;
        auto issue = std::make_shared<evener::Issue>();
        issue->paired = true;
        if (!card.empty()) snapshot.issue = issue;
        snapshot.tailnet.stage = evener::Stage::Offline;
        snapshot.books = std::make_shared<View>();
        plus_font::Font font;
        assert(font.Open(plus_font_data,plus_font_data_size));
        std::vector<uint8_t> pixels(evener::Screen::bytes);
        Library trial;
        int reversals = 0;
        bool note = false, second = false, back = false;
        bool received = false;
        for (int rev=1; rev<80; ++rev) {
            display.draw(font, pixels.data(), snapshot);
            if (snapshot.books->mode == Mode::Type || snapshot.books->mode == Mode::Fonts) {
                std::string name = snapshot.books->mode == Mode::Fonts ? "faces" :
                                   snapshot.books->format.font.empty() ? "serif" : "sans";
                std::ofstream preview("build-host/book-"+name+".pbm",std::ios::binary);
                preview << "P4\n684 1216\n";
                preview.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
            }
            int x, y;
            // The radio can come online without redrawing the Books shelf.
            if (second && snapshot.books->mode == Mode::Shelf && !received)
                assert(!check.tap(display,snapshot,evener::Stage::Offline,rev,x,y));
            if (!check.tap(display,snapshot,evener::Stage::Online,rev,x,y)) break;
            evener::Profile profile;
            auto key = display.touch(x,y,profile);
            if (key == evener::Action::Home) break;
            assert(key == evener::Action::Books || key == evener::Action::Book);
            if (display.book().op == Op::Previous) ++reversals;
            View leaf;
            if (key == evener::Action::Books) leaf = trial.catalog(card,{});
            else if (display.book().op == Op::Receive) {
                assert(!received && snapshot.books->canReceive);
                received = true;
                leaf.mode = Mode::Receive;
                leaf.card = true;
                snapshot.incoming = std::make_shared<Transfer>();
            } else leaf = trial.act(display.book());
            leaf.canReceive = leaf.card;
            assert(leaf.error.empty());
            snapshot.books = std::make_shared<View>(leaf);
            note |= leaf.section == 2;
            back |= note && leaf.section == 0;
            second |= back && leaf.section == 1;
            if (leaf.sheet && leaf.mode == Mode::Reading && leaf.section == 0 && leaf.page == 0) {
                display.draw(font,pixels.data(),snapshot);
                evener::Profile profile;
                assert(display.touch(342,1182,profile) == evener::Action::CleanScreen);
                assert(display.booksVisible());
                std::ofstream file("build-host/book.pbm",std::ios::binary);
                file << "P4\n684 1216\n";
                file.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
            }
            trial.prepare();
        }
        assert(display.homeVisible() && note && back && second && reversals == 20);
        assert(received == !card.empty());
    }
    auto arrival = root/"Zen.epub";
    fs::copy_file("main/generated/railway.epub", arrival, fs::copy_options::overwrite_existing);
    auto position = reader.progress();
    reader.received("Zen.epub");
    reader.received("Grotesk.ttf");
    assert(reader.progress() == position);
    auto delivered = reader.act({Op::Shelf});
    fs::remove(arrival);
    assert(!delivered.rows.front().recent && delivered.rows.front().title == "The Tidal Railway");
    assert(delivered.rows.at(1).recent && reader.progress() == position);
    std::cout << "Page cache hit in " << std::chrono::duration_cast<std::chrono::microseconds>(turn).count()
              << " us. Library, chapters, book links, return, reflow, bookmarks and resume passed.\n";
}
