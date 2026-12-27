// Offline A4 display measurements. The desktop executable renders the same
// targets and exercises the command protocol without opening a serial port.
#include "a4_progressive.h"
#include "board.h"
#include "board_input.h"
#include <vector>
#include <memory>
#include "layout.h"
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <string_view>
#ifdef ESP_PLATFORM
#include "esp_app_desc.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hal/usb_serial_jtag_ll.h"
#endif

namespace {
using books::Sheet;
using namespace pocketboard;
constexpr int width=Sheet::width,height=Sheet::height;
static_assert(width==552 && height==768);
using Pages=std::array<std::shared_ptr<Sheet>,5>;

void mark(Sheet& sheet,int x,int y,int level) {
    int at=y*Sheet::stride+x/8, bit=128>>(x%8);
    auto& ink=sheet.ink[at];
    ink=level ? ink|bit : ink&~bit;
    if (!sheet.gray.empty()) {
        auto& gray=sheet.gray[at];
        gray=level==1 ? gray|bit : gray&~bit;
    }
}

bool prepare(Pages& pages,bool gray,bool night=false,bool dark=false) {
    books::Publication sample;
    if (!sample.open(":railway")) return false;
    books::Layout layout;
    unsigned count=0;
    for (size_t section=0;section<sample.spine.size() && count<3;++section) {
        auto chapter=sample.chapter(section);
        layout.compose(chapter,books::Format{.smooth=gray,.darkText=dark},section,&sample);
        for (unsigned i=0;i<layout.pages.size() && count<3;++i) {
            auto page=layout.render(sample,chapter,i);
            if (!page) return false;
            pages[count++]=page;
        }
    }
    if (count!=3) return false;
    for (unsigned i=0;i<pages.size();++i) {
        if (i>=3) pages[i]=std::make_shared<Sheet>();
        auto& page=*pages[i];
        if (gray) page.gray.resize(a4::bytes);
        if (night && i<3) {
            for (auto& b:page.ink) b=~b;
        }
        // Each pair of adjacent bands contains fresh and retained black
        // and white. Keep the registration marks outside the test field.
        if (night && i>=3) {
            for (int y=84;y<636;++y)
                for (int x=36;x<516;++x) {
                    int cell=(x-36)/60+2*((y-84)/69);
                    mark(page,x,y,(cell+(i==4))%4<2 ? 2 : 0);
                }
        } else if (i>=3) {
            for (int y=72;y<height-72;++y)
                for (int x=24;x<width-24;++x) {
                    int stripe=i==3 ? x/32 : y/36;
                    mark(page,x,y,gray ? stripe%3 : 2*(stripe%2));
                }
        }
        // ArUco DICT_4X4_50 markers 0..3, clockwise. Include a quiet zone.
        constexpr unsigned code[]={0xb532,0x0f9a,0x332d,0x9946};
        for (int corner=0;corner<4;++corner) {
            // The rounded bezel catches reflections at the outer corners.
            constexpr int inset=64;
            int left=corner==1 || corner==2 ? width-64-inset : inset;
            // Leave room for a camera that crops the lower bezel.
            int top=corner>=2 ? height-64-56 : 0;
            for (int y=0;y<64;++y)
                for (int x=0;x<64;++x) {
                    int row=y/8,col=x/8;
                    bool paper=!row || row==7 || !col || col==7;
                    if (row>=2 && row<=5 && col>=2 && col<=5)
                        paper=code[corner] & (1u<<(15-(row-2)*4-(col-2)));
                    mark(page,left+x,top+y,paper ? 0 : 2);
                }
        }
    }
    return true;
}

#ifdef ESP_PLATFORM
uint64_t now() { return esp_timer_get_time()/1000; }
const char* version() { return esp_app_get_description()->version; }
int receive() {
    uint8_t c;
    return usb_serial_jtag_ll_read_rxfifo(&c,1) ? c : -1;
}
#else
uint64_t ticks=0;
uint64_t now() { return ticks; }
const char* version() { return "simulator"; }
int receive() { return std::getchar(); }
#endif

struct Trial {
    Pages pages{};
    unsigned serial=0,displayed=0,sinceClear=0;
    int current=-1;
    int staged=-1;
    bool hit=false,woke=false;
    bool gray=false,stopped=false;
    bool continuous=false,day=false;
    std::unique_ptr<a4::BlackHistory> night;
    unsigned references=0,patterns=0,controls=0;
    std::vector<uint8_t> delayedPaper;

    std::unique_ptr<a4::Pigment> pigment;
    std::array<std::vector<uint8_t>,5> targets;

    a4::Target target(unsigned id) {
        auto& data=targets[id];
        if (data.empty()) {
            data.resize(2*a4::bytes);
            std::fill_n(data.data(),a4::bytes,255);
            rotateMask(data.data(),pages[id]->ink.data(),0,0,height,true);
            rotateMask(data.data()+a4::bytes,pages[id]->gray.data(),0,0,height);
        }
        return {data.data(),data.data()+a4::bytes};
    }

    bool depth(unsigned id,unsigned ink,unsigned paper,bool track,unsigned spread,unsigned lift,unsigned onset) {
        auto& state=a4::reading;
        bool ordinary=!ink && !paper;
        bool standard=ink==18 && paper==24;
        if (!gray || current<0 || staged>=0 || id>=pages.size() || state.redrawGray!=2 ||
            state.previewFrames!=18 || state.releaseFrames || state.early || !state.confirmed ||
            (!ordinary && (ink<6 || ink>18 || (paper!=24 && paper!=21 && (paper<8 || paper>18))))) return false;
        if (track && (state.paperLift!=3 || state.delayedPaper || (paper!=24 && !ordinary) ||
                      spread>4 || lift>8 || (spread && ink<8) || (ordinary && lift))) return false;
        using Onset=a4::Reading::Onset;
        if (onset>unsigned(Onset::Ease)) return false;
        auto opening=Onset(onset);
        bool shortInk=opening==Onset::Short || opening==Onset::Ease;
        if (onset && (!track || (shortInk ?
                       (spread || ink<8 || ink>=18) : (!standard || !spread)))) return false;
        if (state.pending && (spread!=state.spread || lift!=state.extraLift || opening!=state.onset)) return false;
        if (track && !pigment) {
            pigment=std::make_unique<a4::Pigment>();
            for (unsigned i=0;i<pages.size();++i) target(i);
            pigment->record(target(current),true);
        }
        state.pigment=track ? pigment.get() : nullptr;
        state.onset=opening;
        state.spread=spread;
        state.extraLift=lift;
        unsigned erase=paper>=21 ? 0 : paper;
        if (state.pending && (ordinary || state.eraseFrames!=erase || state.splitPaper!=(paper==21) ||
                              state.solidFrames!=(ink==18 ? 0 : ink))) return false;
        if (paper==21) {
            if (state.paperLift!=3) return false;
            delayedPaper.resize(a4::bytes);
            state.delayedPaper=delayedPaper.data();
        }
        state.splitPaper=paper==21;
        continuous=true;
        state.enabled=!ordinary;
        state.solidFrames=ink==18 ? 0 : ink;
        state.eraseFrames=erase;
        state.trim=ink==18 && !spread ? 2 : 0;
        state.balance=ordinary || (ink==18 && !spread) ? a4::Reading::Balance{} : a4::Reading::Balance{4,4,3,0};
        state.forecast={};
        if (!onset && !ordinary && !standard) state.forecast=target(id);
        return true;
    }

    // Continuous trials end at the diagnostic drive limit. Forced resets
    // on a lost panel confirmation still terminate the test.
    unsigned interval() const { return continuous ? 401 : 10; }
    uint64_t start=now(),last=start;

    bool service() {
#ifdef ESP_PLATFORM
        if (poll().key!=Key::None) return false;
        refinePage();
        vTaskDelay(1);
#else
        if (a4::reading.due(ticks)) a4::reading.pending=false;
        ++ticks;
#endif
        return a4::reading.confirmed && now()-start<1800000 && now()-last<180000;
    }

    bool wait(unsigned ms) {
        auto end=now()+ms;
        do {
            if (!service()) return false;
        } while (now()<end);
        return true;
    }

    void discard() {
        staged=-1;
        woke=false;
        a4::reading.early=0;
        a4::reading.transfer=a4::Reading::Transfer::Normal;
    }

    bool stage(unsigned id,unsigned early=0) {
        if (a4::reading.probe!=a4::Reading::Probe::Off) return false;
        if (!gray || current<0 || id>=pages.size() || int(id)==current || staged>=0 ||
            sinceClear>=interval()-1 || a4::reading.pending || !a4::reading.confirmed) return false;
        if (early && (continuous || displayed>=399 || a4::reading.previewFrames!=18 || a4::reading.solidFrames)) return false;
        a4::reading.early=early;
        if (early) ++displayed;
#ifdef ESP_PLATFORM
        auto& page=*pages[id];
        clear();
        pagePixels(page.ink.data(),page.gray.data(),0,0,height);
        if (!stageGrayPage()) return false;
#endif
        staged=id;
        return true;
    }

    bool show(unsigned id,bool reference) {
        if (id>=pages.size() || !pages[id] || displayed>=400 ||
            (!reference && (current<0 || int(id)==current))) return false;
        auto& state=a4::reading;
        if (!service()) return false;
        hit=!reference && int(id)==staged;
        // A charge probe is a real partial drive. A different target
        // requires a full reference before any further differential turn.
        if (state.early && !hit && !reference) return false;
        if (!hit) discard();
        if (reference) state.shortened=false;
        if (night) {
            state.powerOffAfterMs=0;
            if (reference) {
                if (++references>6) return false;
                state.configure(a4::Waveform::DirectBlack,nullptr,night.get());
            } else if (state.probe!=a4::Reading::Probe::Off) {
                if (current<3 || id<3 || ++patterns>20) return false;
                if (state.probe==a4::Reading::Probe::Reference && ++controls>2) return false;
            }
        }
#ifdef ESP_PLATFORM
        auto& page=*pages[id];
        if (reference) {
            clear();
            present(true);
            if (!state.confirmed || !service()) return false;
        }
        if (!hit) {
            clear();
            pagePixels(page.ink.data(),gray ? page.gray.data() : nullptr,0,0,height);
        }
        present(reference,interval(),nullptr,nullptr,true);
        if (hit && state.transfer!=a4::Reading::Transfer::Normal) return false;
#else
        ++ticks;
        state.pending=!reference && state.enabled && sinceClear<interval()-1 &&
                      state.probe==a4::Reading::Probe::Off;
        state.since=ticks;
#endif
        discard();
        sinceClear=reference || sinceClear>=interval()-1 ? 0 : sinceClear+1;
        if (pigment && state.confirmed) {
            if (reference) {
                for (auto& plane:pigment->level) plane.fill(0);
                for (auto& plane:pigment->edgeAge) plane.fill(0);
            }
            pigment->record(target(id),true);
        }
        current=id;
        ++displayed;
        return state.confirmed;
    }

    bool command(std::string_view line) {
        if (!line.starts_with("lab ")) return false;
        line.remove_prefix(4);
        auto number=[&](unsigned& out) {
            if (line.empty()) return false;
            auto end=line.data()+line.size();
            auto result=std::from_chars(line.data(),end,out);
            if (result.ec!=std::errc{}) return false;
            line.remove_prefix(result.ptr-line.data());
            if (line.empty()) return true;
            if (line.size()<2 || line.front()!=' ') return false;
            line.remove_prefix(1);
            return true;
        };
        unsigned seq;
        if (!number(seq)) return false;
        if (seq==0 && line=="status") {
            std::printf("LAB 0 ready version=%s next=%u\n",version(),serial+1);
            return true;
        }
        if (seq!=serial+1 || seq>1000) return false;
        auto begin=now();
        hit=false;
        unsigned a,b,n,gap;
        using Probe=a4::Reading::Probe;
        if ((night || day) && !(line.starts_with("lamp ") || line.starts_with("bank ") ||
                       (day && line.starts_with("day ")) ||
                       line.starts_with("reference ") || line.starts_with("turn ") ||
                       line.starts_with("stage ") || line.starts_with("burst ") ||
                       line=="idle" || line=="finish")) return false;
        if (line.starts_with("day ")) {
            using a4::Waveform;
            constexpr Waveform modes[]={Waveform::DirectGray,Waveform::DarkText,Waveform::DeepInk,Waveform::DarkDeep};
            line.remove_prefix(4);
            auto& state=a4::reading;
            if ((serial && !day) || !number(a) || !line.empty() || a>=std::size(modes) ||
                staged>=0 || state.pending || !state.confirmed) return false;
            if (!pigment) pigment.reset(new(std::nothrow) a4::Pigment);
            if (!pigment || !prepare(pages,true,false,a4::darkText(modes[a]))) return false;
            // Rotated history and a staged page depend on the selected
            // glyph masks. Start each comparison from a full reference.
            for (auto& data:targets) data.clear();
            discard();
            current=-1;
            day=gray=continuous=true;
            state.configure(modes[a],pigment.get());
        } else if (line=="contrast") {
            if (serial || !prepare(pages,true,true)) return false;
            night.reset(new(std::nothrow) a4::BlackHistory);
            if (!night) return false;
            gray=continuous=true;
            a4::reading.configure(a4::Waveform::DirectBlack,nullptr,night.get());
        } else if (line.starts_with("lamp ")) {
            line.remove_prefix(5);
            if (!night || !number(a) || !number(b) || !line.empty() || a>40 || b>100 ||
                staged>=0 || a4::reading.pending) return false;
#ifdef ESP_PLATFORM
            if (!measureLight(a,b)) return false;
#endif
        } else if (line.starts_with("bank ")) {
            line.remove_prefix(5);
            if (!night || !number(a) || !line.empty() || !a || a>unsigned(Probe::Brief) ||
                current<3 || staged>=0 || a4::reading.pending) return false;
            a4::reading.blackHistory=nullptr;
            a4::reading.probe=Probe(a);
        } else if (line.starts_with("waveform ")) {
            line.remove_prefix(9);
            if (!number(a) || !number(b) || !number(gap) || !line.empty() ||
                a>1 || (gap!=40 && gap!=80 && gap!=160)) return false;
            bool allowed=a ? b==8 || b==10 || b==12 || b==14 || b==17 || b==18 || b==20 || b==24
                           : b==6 || b==8 || b==10;
            if (b && !allowed) return false;
            if ((!pages[0] || gray!=bool(a)) && !prepare(pages,a)) return false;
            gray=a;
            discard();
            current=-1;
            a4::reading.mode=a4::Waveform::Standard;
            a4::reading.pending=false;
            a4::reading.enabled=(b!=0 && b<17) || b==18;
            a4::reading.previewFrames=b;
            a4::reading.delayMs=gap;
            continuous=false;
            a4::reading.forecast={};
            a4::reading.pigment=nullptr;
            a4::reading.onset=a4::Reading::Onset::Normal;
            a4::reading.spread=a4::reading.extraLift=0;
            pigment.reset();
            for (auto& data:targets) data.clear();
            a4::reading.delayedPaper=nullptr;
            a4::reading.splitPaper=false;
            delayedPaper.clear();
            a4::reading.eraseFrames=0;
            a4::reading.solidFrames=0;
            a4::reading.releaseFrames=0;
            a4::reading.balance={};
            a4::reading.shortened=false;
            a4::reading.paperLift=4;
            a4::reading.redrawGray=0;
            a4::reading.trim=0;
            a4::reading.border=0;
            a4::grayFramesOverride=a4::reading.enabled ? 0 : b;
        } else if (line.starts_with("light ")) {
            line.remove_prefix(6);
            if (!number(a) || !line.empty() || a>80 || sinceClear || staged>=0 ||
                current!=0 || a4::reading.pending) return false;
#ifdef ESP_PLATFORM
            // Keep illumination local to the diagnostic. Power-off disables it.
            light(a);
#endif
        } else if (line.starts_with("edges ")) {
            line.remove_prefix(6);
            if (!gray || current!=-1 || a4::reading.previewFrames!=18 || a4::reading.solidFrames ||
                !number(a) || !number(b) || !line.empty() || (a!=3 && a!=4) || b>2) return false;
            a4::reading.paperLift=a;
            a4::reading.redrawGray=b;
            a4::reading.trim=0;
            a4::reading.border=0;
        } else if (line.starts_with("border ")) {
            line.remove_prefix(7);
            if (current!=-1 || a4::reading.redrawGray!=2 ||
                !number(a) || !line.empty() || a>2) return false;
            a4::reading.border=a;
        } else if (line.starts_with("balance ")) {
            line.remove_prefix(8);
            unsigned ink;
            if (current!=-1 || a4::reading.redrawGray!=2 ||
                !number(a) || !number(b) || !number(n) || !number(ink) || !line.empty() ||
                a>4 || b>4 || n>4 || ink>16 ||
                (ink && (!a4::reading.solidFrames || a4::reading.solidFrames==18))) return false;
            a4::reading.balance={a,b,n,ink};
        } else if (line.starts_with("solid ")) {
            line.remove_prefix(6);
            if (current!=-1 || a4::reading.redrawGray!=2 || a4::reading.trim ||
                !number(a) || !number(b) || !line.empty() || a<8 || a>18 || b>1 || a+b>18) return false;
            a4::reading.solidFrames=a;
            a4::reading.releaseFrames=b;
        } else if (line.starts_with("trim ")) {
            line.remove_prefix(5);
            if (current!=-1 || a4::reading.redrawGray!=2 || a4::reading.solidFrames ||
                !number(a) || !line.empty() || a>8) return false;
            a4::reading.trim=a;
        } else if (line.starts_with("reader ")) {
            line.remove_prefix(7);
            if (!number(a) || a>unsigned(a4::Waveform::DirectGray) ||
                !gray || current<0 || staged>=0 || !a4::reading.confirmed || a4::reading.pending) return false;
            if (!pigment) {
                pigment=std::make_unique<a4::Pigment>();
                for (unsigned i=0;i<pages.size();++i) target(i);
                pigment->record(target(current),true);
            }
            continuous=true;
            auto& state=a4::reading;
            state.configure(a4::Waveform(a),pigment.get());
            if (!line.empty()) {
                unsigned middle;
                if (!state.fixedEdges() || !number(b) || !number(n) || !number(gap) ||
                    !number(middle) || !b || b>8 || n>3 || n>=b ||
                    gap>16 || middle>16 || (state.mode==a4::Waveform::DirectGray && n)) return false;
                if (!line.empty()) {
                    unsigned lift;
                    if (!number(lift) || !line.empty() || lift>8) return false;
                    state.extraLift=lift;
                }
                state.edgeInk=b;
                state.edgeLift=n;
                state.balance={gap,middle,0,0};
            }
        } else if (line.starts_with("depth ")) {
            line.remove_prefix(6);
            if (!number(a) || !number(b) || !number(n)) return false;
            bool track=!line.empty();
            unsigned spread=0,lift=0,onset=0;
            if (track && (!number(spread) || !number(lift))) return false;
            if (!line.empty() && (!number(onset) || !line.empty())) return false;
            if (a4::reading.mode!=a4::Waveform::Standard) {
                if (a4::reading.pending || staged>=0) return false;
                a4::reading.configure(a4::Waveform::Standard,nullptr);
            }
            if (!depth(a,b,n,track,spread,lift,onset)) return false;
        } else if (line.starts_with("probe ")) {
            line.remove_prefix(6);
            if (!number(a) || !number(b) || !line.empty() || b>2 || !stage(a,b)) return false;
        } else if (line=="wake") {
            if (staged<0 || woke) return false;
#ifdef ESP_PLATFORM
            if (!wakeGrayPage()) return false;
#endif
            woke=true;
        } else if (line.starts_with("stage ")) {
            line.remove_prefix(6);
            if (!number(a) || !line.empty() || !stage(a)) return false;
        } else if (line.starts_with("reference ") || line.starts_with("turn ")) {
            bool reference=line.front()=='r';
            line.remove_prefix(reference ? 10 : 5);
            if (!number(a) || !line.empty() || !show(a,reference)) return false;
        } else if (line.starts_with("burst ")) {
            line.remove_prefix(6);
            if (!number(a) || !number(b) || !number(n) || !number(gap) || !line.empty() ||
                a>=pages.size() || b>=pages.size() || a==b || n<2 || n>9 ||
                displayed+n>400 || (gap!=40 && gap!=600)) return false;
            // The unattended burst has no physical key queue. Keep the
            // refinement interruptible until the next synthetic key arrives.
            auto delay=a4::reading.delayMs;
            if ((night || day) && gap==40) a4::reading.delayMs=80;
            for (unsigned i=0;i<n;++i) {
                if (i && !wait(gap)) return false;
                if (!show(i%2 ? b : a,false)) return false;
            }
            a4::reading.delayMs=delay;
        } else if (line=="idle") {
            if (!wait(750) || a4::reading.pending) return false;
        } else if (line=="finish") {
            stopped=true;
        } else return false;
        ++serial;
        last=now();
        std::printf("LAB %u ok page=%d drives=%u pending=%d ms=%u hit=%d",serial,current,displayed,
                    int(a4::reading.pending),unsigned(last-begin),int(hit));
        if (night) std::printf(" power_ms=%u",a4::reading.powerOffAfterMs);
        std::putchar('\n');
        return true;
    }
};
}

void measureDisplay() {
    Trial trial;
    char line[64];
    unsigned used=0;
    while (!trial.stopped) {
        int c=receive();
        if (c<0) {
#ifndef ESP_PLATFORM
            return;
#else
            if (!trial.service()) break;
            continue;
#endif
        }
        if (c=='\n') {
            if (!trial.service() || !trial.command({line,used})) break;
            std::fflush(stdout);
            used=0;
        } else if (used<sizeof(line)) line[used++]=char(c);
        else break;
    }
    std::puts(trial.stopped ? "LAB finished" : "LAB aborted");
    std::fflush(stdout);
#ifdef ESP_PLATFORM
    vTaskDelay(pdMS_TO_TICKS(150));
#endif
}

#ifndef ESP_PLATFORM
int main(int argc,char** argv) {
    if (argc==1) { measureDisplay(); return 0; }
    if (argc!=2) return 1;
    for (std::string name:{"mono","gray","night","dark"}) {
        Pages pages;
        bool gray=name!="mono";
        if (!prepare(pages,gray,name=="night",name=="dark")) return 1;
        for (size_t i=0;i<pages.size();++i) {
            auto& page=*pages[i];
            auto file=std::string(argv[1])+"/"+name+std::to_string(i)+".pgm";
            auto out=std::fopen(file.c_str(),"wb");
            if (!out) return 1;
            std::fprintf(out,"P5\n%d %d\n255\n",width,height);
            for (unsigned bit=0;bit<width*height;++bit) {
                int mask=128>>(bit%8);
                bool middle=gray && (page.gray[bit/8]&mask);
                std::fputc(middle ? 128 : page.ink[bit/8]&mask ? 0 : 255,out);
            }
            if (std::fclose(out)) return 1;
        }
    }
}
#endif
