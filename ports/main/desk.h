#pragma once
#include "folio.h"
#include "volume.h"
#include "link.h"
#include "reader.h"
#include "edition.h"
#include "draft.h"
#include <functional>

namespace folio {
std::string load(const char* name);
bool save(const char* name, const std::string& bytes);
void receive(bool enable);
std::string transfer();
#ifdef EEGO_A4_TRIAL
bool restartReader();
#endif

class Desk {
public:
    Desk(Canvas screen, std::string cardRoot, evener::Wire transport = {});
    bool input(pocketboard::Input input);
    bool tick(int64_t now);
    void draw();
    bool reading();
    void sleep();

private:
    enum class View { Home, Library, Books, Edition, Evener, Network, Type, Review, Files, Restart };
    enum class Entry { None, Ssid, Password, Message };
    struct Item {
        std::string title, detail;
        std::function<void()> run;
    };
    Canvas screen;
    std::string root, title, note, ssid, typed, name, passage;
    View view = View::Home, origin = View::Home;
    Entry entry = Entry::None;
    std::vector<Item> items;
    Keyboard keyboard;
    size_t focus = 0;
    bool menu = false;
    std::string code, url;
    pocketbooks::Volume book;
    std::vector<size_t> earlier;
    size_t offset = 0, next = 0, total = 0;
    books::Format bookType, newsType;
    evener::Wire wire;
    evener::Reader reader;
    std::unique_ptr<evener::Edition> edition;
    evener::Draft draft;
    evener::Status network{};
    int64_t now = 0, lastWork = -1000;
    void show(View target);
    void back();
    void add(std::string label, std::function<void()> action, std::string detail = {});
    void list();
    void library();
    void openBook(std::string path);
    void bookmark();
    void type();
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
