#include "desk.h"
#include <cassert>
#include <fstream>
#include <filesystem>
#include <map>
#include <sodium.h>

using namespace folio;
using namespace pocketboard;
static std::vector<uint8_t> pixels;
static int width;
static std::map<std::string,std::string> records;
void pocketboard::pixel(int x,int y,bool black) {
    assert(x>=0 && y>=0 && x<width && y<(width==480 ? 800 : 768));
    auto& cell = pixels[(width*y+x)/8];
    if (black) cell |= 128>>(x%8);
    else cell &= ~(128>>(x%8));
}
void pocketboard::clear() { std::fill(pixels.begin(),pixels.end(),0); }
void pocketboard::light(int) {}
void pocketboard::sleep() { assert(false); }
bool pocketboard::card() { return true; }
void pocketlink::begin() {}
void pocketlink::prioritizeHub(const std::string&) {}
bool pocketlink::join(const std::string&,const std::string&) { return false; }
bool pocketlink::online() { return false; }
evener::Status pocketlink::status() { return {}; }
std::string folio::load(const char* name) { return records[name]; }
bool folio::save(const char* name,const std::string& data) { records[name]=data; return true; }
void folio::receive(bool) {}
std::string folio::transfer() { return {}; }
int main() {
    assert(sodium_init()>=0);
    std::string root="build-host/desk-card";
    std::filesystem::create_directories(root);
    for (int w : {480,552}) {
        width=w;
        int height = w==480 ? 800 : 768;
        pixels.assign(w*height/8,0);
        records.clear();
        Desk desk({w,height},root);
        desk.draw();
        auto render = [&](const char* name) {
            std::ofstream out("build-host/"+std::to_string(width)+name+".pbm",std::ios::binary);
            out << "P4\n" << width << ' ' << height << "\n";
            out.write(reinterpret_cast<char*>(pixels.data()),pixels.size());
            assert(out);
        };
        auto tap = [&](Input input) {
            assert(desk.input(input));
            desk.draw();
        };
        render("home");
        tap({Key::Confirm});
        tap({Key::Confirm});
        assert(desk.reading());
        render("book");
        auto first = pixels;
        tap({Key::Down});
        assert(pixels!=first);
        auto second = pixels;
        tap({Key::Up});
        assert(first==pixels);
        tap({Key::Down});
        tap({Key::Back});
        Desk next({w,height},root);
        next.draw();
        assert(next.input({Key::Tap,40,125}));
        next.draw();
        assert(next.input({Key::Tap,40,125}));
        next.draw();
        assert(next.reading() && pixels==second);
    }
}
