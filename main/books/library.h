#pragma once
#include "layout.h"
#include "../transfer.h"

namespace books {
enum class Op { None, Sample, Shelf, Select, Previous, Next, Read, Menu, Contents, Marks, ToggleMark,
                Follow, Return, Size, Leading, Margin, Justify, Type, Parent, Refresh, Illustration, Fonts, Receive };
struct Request {
    Op op = Op::None;
    size_t index = 0;
};
enum class Mode { Shelf, Reading, Menu, Contents, Marks, Type, Illustration, Fonts, Receive };
struct Row {
    std::string title, detail;
    bool folder = false, recent = false;
};
struct View {
    Mode mode = Mode::Shelf;
    std::shared_ptr<const Sheet> sheet;
    std::string title, author, chapter, folder, error;
    std::vector<Row> rows;
    Format format;
    size_t section = 0, sections = 0, page = 0, pages = 0, offset = 0, total = 0;
    bool canReceive = false;
    bool fontReady = true;
    bool opening = false;
    bool previous = false, next = false, marked = false, canReturn = false, card = false;
};
class Library {
public:
    View catalog(std::string root, const std::string& saved);
    View act(Request request);
    void prepare();
    void received(const std::string& file);
    bool cached() const { return hit; }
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
    std::vector<std::string> arrivals;
    std::vector<Location> history;
    std::map<size_t, std::shared_ptr<Sheet>> cache;
    std::unique_ptr<Publication> book;
    View view;
    Layout layout;
    Chapter chapter;
    bool hit = false;
    static constexpr size_t perPage = 6;
    bool restore(const std::string& saved);
    void scan();
    void scanFonts();
    void reflow(Format format);
    void typesetting();
    void list(Mode mode, size_t offset = 0);
    void open(const std::string& path);
    void move(Location at, bool end = false);
    void follow(const std::string& path);
    void display(size_t page);
    size_t adjacent(bool forward) const;
    std::string filename(const std::string& path) const;
};
}
