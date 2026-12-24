#include "desk.h"
#include <cassert>
#include <fstream>
#include <filesystem>
#include <map>
#include <iostream>
#include <thread>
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
void pocketboard::present(bool) {}
void pocketboard::clear() { std::fill(pixels.begin(),pixels.end(),0); }
void pocketboard::light(int) {}
void pocketboard::sleep() { assert(false); }
bool pocketboard::card() { return true; }
void pocketlink::begin() {}
void pocketlink::prioritizeHub(const std::string&) {}
bool pocketlink::join(const std::string&,const std::string&) { return false; }
static bool connected=false;
bool pocketlink::online() { return connected; }
evener::Status pocketlink::status() { return {}; }
std::string folio::load(const char* name) { return records[name]; }
bool folio::save(const char* name,const std::string& data) { records[name]=data; return true; }
void folio::receive(bool) {}
std::string folio::transfer() { return {}; }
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
    assert(pairing.view()->paired && pairing.view()->sessions.size()==1);
    auto ref=pairing.view()->sessions[0].ref;
    Desk desk({480,800},".",wire);
    width=480;
    pixels.assign(480*800/8,0);
    desk.draw();
    auto press=[&](Input input) {
        assert(desk.input(input));
        desk.draw();
    };
    press({Key::Tap,45,310});
    assert(desk.tick(2000));
    desk.draw();
    press({Key::Tap,60,220});
    assert(desk.reading());
    press({Key::Confirm});
    press({Key::Confirm});
    for (int i=0;i<165;++i) press({Key::Confirm});
    press({Key::Tap,437,743});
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
    assert(latest()!=prompt);
    while (desk.reading()) press({Key::Confirm});
    assert(latest()!=prompt);
    press({Key::Down});
    press({Key::Down});
    press({Key::Confirm});
    assert(latest()==prompt);
    std::cout<<"Button draft, full review and explicit send passed"<<std::endl;
}

static void exercisePaper(uint16_t port,const std::string& root) {
    std::string token;
    std::cin>>token;
    records["edition"]=evener::Hub{EDITION_HOST,8080,token}.stored();
    connected=true;
    width=552;
    pixels.assign(width*768/8,0);
    Desk desk({width,768},root,evener::Wire{port});
    auto press=[&](Input key) {assert(desk.input(key));desk.draw();};
    auto tap=[&](int index){ press({Key::Tap,52,122+94*index}); };
    desk.draw();
    tap(1);
    assert(desk.tick(2000));
    desk.draw();
    assert(desk.reading());
    auto lead=pixels;
    press({Key::Down});
    assert(pixels!=lead);
    press({Key::Up});
    assert(pixels==lead);
    press({Key::Confirm});
    tap(3);
    assert(!desk.reading());
    tap(0);
    assert(desk.reading() && pixels!=lead);
    auto story=pixels;
    press({Key::Confirm});
    tap(1);
    assert(desk.reading() && pixels!=story);
    press({Key::Confirm});
    tap(3);
    assert(desk.reading());
}

int main(int argc,char** argv) {
    assert(sodium_init()>=0);
    if (argc==3) { exercisePaper(std::stoi(argv[1]),argv[2]); return 0; }
    if (argc==2) { exerciseHub(std::stoi(argv[1])); return 0; }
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
        assert(next.input({Key::Confirm}));
        next.draw();
        assert(next.input({Key::Confirm}));
        next.draw();
        assert(!next.reading());
        assert(next.input({Key::Back}));
        next.draw();
        assert(next.reading() && pixels==second);
    }
}
