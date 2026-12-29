#pragma once
#include "layout.h"
#include "collection.h"
#include "../transfer.h"
#include <span>

namespace books {
enum class Op { None, Sample, Shelf, Select, Previous, Next, Read, Menu, Contents, Marks, ToggleMark,
                Follow, Return, Size, Leading, Margin, VerticalMargin, Justify, Type, Parent, Refresh, Illustration, Fonts, Receive,
                Preset, Weight, Paragraph, Indent, Hyphens, Page, Face, Smooth, Seek, Margins, ShelfView, Inspect, Minis, ContentsView,
                Pictures, Explore, Up, ReadHere, Keep, Swap, Release,
                Collection, ScanMore, Group, Alphabet, Initial, Find, Letter, ShelfPosition, FindCard };
struct Request {
    Op op = Op::None;
    size_t index = 0;
};
inline Format editionDefaults() {
    return {0,1,0,false,{},1,0};
}

inline Format adjusted(Format f, Request request, bool edition) {
    auto [op, n] = request;
    if (op == Op::Preset && n < 3) {
        auto style=f;
        f = edition ? editionDefaults() : Format{};
        f.font=style.font;
        f.heavier=style.heavier;
        f.smooth=style.smooth;
#if FREEINK_DEVICE_EEGO_A4
        f.darkText=style.darkText;
#endif
        if (n == 0) {
            f.size = edition ? 3 : 0;
            f.margin = f.leading = f.paragraph = 0;
        } else if (n == 2) {
            f.size = f.leading = f.paragraph = 2;
            f.margin = 1;
            f.indent = 0;
            f.justified = false;
        }
    }
    if (op == Op::Face && n < readingFaces.size()) f.font = readingFaces[n];
    if (op == Op::Size && n < 5) f.size = n;
    if (op == Op::Leading && n < 3) f.leading = n;
    if (op == Op::Margins && n < 9) {
        f.margin = n%3;
        f.verticalMargin = n/3;
    }
    if (op == Op::Margin && n < 3) f.margin = n;
    if (op == Op::VerticalMargin && n < 3) f.verticalMargin = n;
    if (op == Op::Paragraph && n < 3) f.paragraph = n;
    if (op == Op::Indent && n < 3) f.indent = n;
    if (op == Op::Smooth && n < 2) f.smooth = n;
    if (op == Op::Weight && n < 2) f.heavier = n;
    if (op == Op::Hyphens && n < 2) f.hyphens = n;
    if (op == Op::Justify && n < 2) f.justified = n;
    return f;
}

// Only the built-in faces are available without a mounted book or card.
struct ReadingSettings {
    uint8_t size = 255, spacing = 0, paragraph = 0, flags = 0;
    ReadingSettings() = default;
    explicit ReadingSettings(const Format& f)
        : size(f.size), spacing(f.leading + 4*f.margin + 16*f.verticalMargin), paragraph(f.paragraph + 4*f.indent),
          flags(f.justified + 2*f.heavier + 4*f.hyphens + 8*faceIndex(f.font) + 32*f.smooth) {}

    bool restore(Format& f) const {
        int margin = (spacing>>2)&3, verticalMargin = spacing>>4;
        if (size>4 || spacing%4>2 || margin>2 || verticalMargin>2 ||
            paragraph%4>2 || paragraph/4>2 || flags>=64)
            return false;
        f = {size,spacing%4,margin,bool(flags&1),readingFaces[(flags>>3)&3],
             paragraph%4,paragraph/4,bool(flags&2),bool(flags&4),bool(flags&32),verticalMargin};
        return true;
    }
};
static_assert(sizeof(ReadingSettings)==4);

enum class Mode { Shelf, Reading, Menu, Contents, Marks, Type, Illustration, Fonts, Receive };
struct Row {
    std::string title, detail;
    bool folder = false, recent = false;
    std::shared_ptr<const Cover> cover{};
    std::shared_ptr<const Lettering> lettering{};
    std::shared_ptr<const struct MiniPage> opening{};
    bool bundled=false, unavailable=false;
};
struct PanelPage;
std::shared_ptr<const PanelPage> preparePanel(const std::shared_ptr<const Sheet>& sheet);

struct MiniPage {
    static constexpr int width=Sheet::width/5, height=Sheet::height/5, stride=(width+7)/8;
    std::vector<uint8_t> ink;
    void reduce(const Sheet& sheet);
};
struct PageSample {
    static constexpr int group=6;
    static size_t first(size_t page) { return page/group*group; }
    std::vector<MiniPage> minis;
    static constexpr int width=Sheet::width/2, height=Sheet::height/2, stride=(width+7)/8;
    std::vector<uint8_t> ink;
    void reduce(const Sheet& sheet);
    size_t page;
    std::string text;
    bool illustrated=false, marked=false;
};
enum class Spread { Chapters, Pictures, Pages, Page, Picture };

struct View {
    static constexpr size_t contentsPerPage = 9;
    CollectionView index;
    Spread spread=Spread::Chapters;
    std::shared_ptr<const Sheet> proof;
    std::string subject, held;
    bool enlarged() const { return spread==Spread::Page || spread==Spread::Picture; }
    size_t perPage() const { return mode!=Mode::Contents ? 6 : enlarged() ? 1 : contentsPerPage; }

    std::shared_ptr<const PageSample> sample;
    Mode mode = Mode::Shelf;
    std::shared_ptr<const Sheet> sheet;
    std::shared_ptr<const PanelPage> panel;
    std::string title, author, chapter, folder, error;
    std::vector<Row> rows;
    Format format;
    size_t section = 0, sections = 0, page = 0, pages = 0, offset = 0, total = 0;
    size_t shortcuts=0;
    int previewTop=0;
    uint32_t sectionStart=0, sectionEnd=0, bookLength=0;
    unsigned bookProgress() const {
        if (!pages || !bookLength) return 0;
        uint64_t through=uint64_t(sectionStart)*pages+uint64_t(sectionEnd-sectionStart)*(page+1);
        return through*10000/(uint64_t(bookLength)*pages);
    }
    bool canReceive = false, icons = false;
    bool fontReady = true;
    bool opening = false;
    bool chapterGrid = true, pictureGrid = true;
    bool grid() const { return spread==Spread::Pictures ? pictureGrid : chapterGrid; }
    bool removingMark = false;
    bool previous = false, next = false, marked = false, canReturn = false, card = false;
};
struct Arrivals {
    std::vector<std::string> files;
    bool changed=false;
    bool add(const std::string& file);
    bool receive(const Transfer& state);
};
class Library {
public:
    View catalog(std::string root, const std::string& saved, Format format = {}, bool fullPage = false);
    View act(Request request, std::span<const bool> turns = {});
    void prepare(bool textOnly = false);
    bool warmOpening(bool (*stop)() = nullptr);
    bool warmCover(bool (*stop)() = nullptr);
#if FREEINK_DEVICE_EEGO_A4
    View prediction() const;
    bool prepareAhead(size_t distance,bool (*stop)() = nullptr);
    static constexpr size_t lookahead=3;
    bool flushPicture() { return book && book->pictures.flushOne(); }
#endif
    void received(const std::string& file) { arrivals.add(file); }
    void release();
    void immersive(bool enabled);
    bool cached() const { return hit; }
    unsigned miniatureHits() const { return hits; }
    std::string progress() const;
private:
    struct Entry {
        std::string path;
        bool folder, recent;
    };
    struct Record {
        std::string path;
        Location at;
        std::vector<Location> marks;
    };
    std::string root, folder;
    std::vector<Entry> entries;
    std::vector<std::string> typefaces;
    std::vector<Record> recent;
    Arrivals arrivals;
    std::vector<Location> history;
    struct CachedPage {
        std::shared_ptr<const Sheet> sheet;
        std::shared_ptr<const PanelPage> panel;
    };
    std::map<size_t, CachedPage> cache;
#if FREEINK_DEVICE_EEGO_A4
    struct SectionPages {
        Layout layout;
        Chapter chapter;
        std::map<size_t,CachedPage> cache;
    };
    std::map<size_t,SectionPages> nearby;
    void trimWindow(size_t page);
    // Keep one expensive illustrated page across chapter boundaries.
    struct {
        size_t section=0, page=0;
        std::shared_ptr<const Sheet> sheet;
    } illustrated;
#endif
    std::unique_ptr<Publication> book;
    View view;
    Layout layout;
    Chapter chapter;
    bool hit = false;
    unsigned hits=0;
    struct {
        size_t offset=std::string::npos;
        std::array<std::shared_ptr<const MiniPage>,View::contentsPerPage> images;
    } openings;
    struct Place {
        Location at;
        std::string label, image;
    };
    Place other, focus;
    std::vector<Place> pictures;
    bool indexed=false;
    struct Explorer {
        struct Leaf { Location at; size_t page; };
        std::vector<Leaf> leaves;
        size_t entry=0, section=std::string::npos;
        Chapter chapter;
        Layout layout;
    } explorer;
    const Layout& examine(size_t section);
    void explore(size_t entry);
    void spread(Spread kind,size_t offset);
    void browse(Request request);
    void swap();
    void resume();
    size_t firstMark=0;
    bool onPage(Location at) const;
    bool restore(const std::string& saved);
    Collection collection;
    size_t nextJacket=0;
    void collect(Request request);
    void results(size_t offset);
    void jacket(Row& row,const std::string& path,uint32_t edition,bool solo,Publication* opened=nullptr,
                bool (*stop)()=nullptr);
    void scan();
    void scanFonts();
    void reflow(Format format);
    void typesetting();
    void list(Mode mode, size_t offset = 0);
    size_t contentsIndex(const Chapter& source,Location place) const;
    const std::string& heading(const Chapter& source,Location place) const;
    size_t warming=0,remaining=0;
    void loadOpenings(size_t offset,std::span<Row> rows,bool (*stop)());
    void chapterOpenings();
    void open(const std::string& path);
    bool loadChapter(size_t section);
    void move(Location at);
    void rememberPassage();
    void follow(const std::string& path);
    bool marked(size_t section,size_t page,const Layout& source) const;
    void position(View& frame,const Chapter& text,Location at) const;
    void display(size_t page);
    CachedPage& pageImage(size_t page);
    size_t adjacent(size_t section,bool forward) const;
    size_t adjacent(bool forward) const { return adjacent(view.section,forward); }
    std::string filename(const std::string& path) const;
};
}
