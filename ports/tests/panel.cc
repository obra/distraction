#include "desk.h"
#include "a4_refresh.h"
#include "board_input.h"
#include "packed_font.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace folio {
using namespace pocketboard;

// Exercise the actual page keys and display path with a private sample
// catalog. Do not tick autosave or persist a position in the reader's shelf.
void Desk::panelCheck() {
#ifdef EEGO_A4_INSTALL_FONTS
    auto start=esp_timer_get_time();
    bool installed=card() && evener::assets::installFonts();
    ESP_LOGI("Panel","fonts=%d us=%lld",int(installed),esp_timer_get_time()-start);
    if (!installed) return;
#endif
    // Time an Edition return without including the glass or the wire.
    // Rendering the same page directly is the uncached reference.
    {
        Newspaper paper;
        auto type=books::editionDefaults();
        for (unsigned i=0;i<20;++i)
            paper.chapter.blocks.emplace_back().text="The harbor is quiet as the first ferry comes into view. "
                "All the morning papers are aboard, and a bicycle stands by the rail.";
        auto first=paper.sheet(type);
        if (!first || !paper.turn(true) || !paper.sheet(type) || !paper.turn(false)) return;
        books::Publication book;
        for (int i=0;i<5;++i) {
            auto before=esp_timer_get_time();
            auto direct=paper.layout.render(book,paper.chapter,0);
            auto middle=esp_timer_get_time();
            auto cached=paper.sheet(type);
            auto after=esp_timer_get_time();
            if (cached!=first || !direct || direct->ink!=cached->ink) return;
            ESP_LOGI("Panel","reuse render_us=%lld cached_us=%lld",middle-before,after-middle);
        }
    }
    auto wait=[](int ms) {
        int64_t end=esp_timer_get_time()+ms*1000;
        while (esp_timer_get_time()<end) {
            if (poll().key!=Key::None) return false;
            vTaskDelay(pdMS_TO_TICKS(8));
        }
        return true;
    };
#ifdef EEGO_A4_COMPARE_DURATIONS
    // Start each band with the same full-clear text. Repeatedly switch
    // one row at a time between dark marks and a fresh reading sample.
    // The empty right margin reveals any footprint of the previous box.
    auto band=[&](int i,bool sample) {
        int y=16+i*148;
        screen.text(evener::Sans(24,true),16,y+40,std::to_string(8+i*4),60);
        if (sample) {
            screen.text(evener::Serif(28),83,y+43,"The tide is turning.",430);
            screen.text(evener::Serif(24),83,y+87,"Morning light on the water.",430);
        } else {
            screen.text(evener::Serif(34,true),90,y+68,"Evening edition",405);
            screen.fill(468,y+20,50,82);
        }
        screen.fill(16,y+131,520,1);
    };
    clear();
    for (int i=0;i<5;++i) band(i,false);
    present(true,64,nullptr,nullptr,true);
    bool comparing=true;
    for (int i=0;i<5 && comparing;++i) {
        a4::bandFrames=8+i*4;
        for (int pass=0;pass<7;++pass) {
            if (!wait(45)) { comparing=false; break; }
            clear();
            for (int row=0;row<5;++row) band(row,row<i || (row==i && pass%2==0));
            present(false,64,nullptr,nullptr,true);
        }
        ESP_LOGI("Panel","capture band=%u",unsigned(a4::bandFrames));
    }
    a4::bandFrames=0;
    if (!comparing || !wait(60000)) return;
#endif
    const auto savedType=bookType;
    // Hold an ordinary partial turn before comparing it with a clear.
    constexpr unsigned count=59;
    const int savedInterval=interval;
    interval=10;
    capturePages(true);
    unsigned turns=0;
    for (bool gray:{false,true}) {
        book={};
        bookView={};
        books::Format type;
        type.smooth=gray;
        bookType=type;
        book.catalog("",{},type);
        bookView=book.act({books::Op::Sample});
        if (!bookView.sheet) {
            ESP_LOGE("Panel","sample failed");
            break;
        }
        view=View::Books;
        draw();
        refresh(true);
        // Establish the SDK timing with the same SPI batches and pin
        // instrumentation. A full refresh starts each measured sequence.
        bool ready=true;
        for (int ref=0;ref<4;++ref) {
            if (!wait(ref<2 ? 1200 : 40) || !input({ref%2 ? Key::Up : Key::Down})) {
                ready=false;
                break;
            }
            draw();
            present(false,interval);
        }
        if (!ready || bookView.page!=0) break;
        refresh(true);
        bool forward=true;
        ESP_LOGI("Panel","sample gray=%d pages=%u",int(gray),unsigned(bookView.pages));
        unsigned completed=0;
        for (unsigned i=1;i<=count;++i) {
            bool rested=i<=20;
            if (rested) {
                if (!wait(550)) break;
                prepareTurn();
                if (!wait(650)) break;
            } else if (!wait(40)) break;
            if (forward ? !bookView.next : !bookView.previous) forward=!forward;
            auto start=esp_timer_get_time();
            if (!input({forward ? Key::Down : Key::Up}) || !bookView.sheet || view!=View::Books) break;
            draw();
            auto drawn=esp_timer_get_time();
            refresh(false);
            ESP_LOGI("Panel","turn=%u rest=%d draw=%lld total=%lld stack=%u gray=%d hit=%d page=%u",
                     i,int(rested),drawn-start,esp_timer_get_time()-start,unsigned(uxTaskGetStackHighWaterMark(nullptr)),
                     int(gray),int(book.cached()),unsigned(bookView.page));
            completed=i;
            ++turns;
        }
        if (completed!=count) break;
    }
    ESP_LOGI("Panel","hold=%u",turns);
    bool complete=turns==2*count && wait(30000);
    if (complete) {
        refresh(true);
        ESP_LOGI("Panel","reference=%u",turns);
        complete=wait(30000);
    }
    // Repeat the same trip through two chapters. Compare eight individual
    // drives with eight page keys already waiting at the end of a refresh.
    // Timing begins at dispatch, excluding the simulated input interval.
    if (complete) {
        for (bool batch:{false,true}) {
            book={};
            bookView={};
            bookType={};
            bookType.size=4;
            bookType.leading=bookType.margin=2;
            book.catalog("",{},bookType);
            bookView=book.act({books::Op::Sample});
            if (!bookView.sheet) break;
            draw();
            refresh(true);
            PageKeys keys;
            for (unsigned t=0;t<480;t+=5) keys.sample(t%60<30 ? Key::Down : Key::None,t);
            auto burst=keys.take();
            if (burst.turns.count!=8) break;
            auto started=esp_timer_get_time();
            unsigned keysHandled=0;
            while (keysHandled<8 && input(batch ? burst : Input{Key::Down}) && bookView.sheet) {
                draw();
                refresh(false);
                keysHandled+=batch ? burst.turns.count : 1;
            }
            ESP_LOGI("Panel","burst=%d keys=%u section=%u page=%u total=%lld",int(batch),keysHandled,
                     unsigned(bookView.section),unsigned(bookView.page),esp_timer_get_time()-started);
            if (poll().key!=Key::None) break;
        }
    }
    capturePages(false);
    interval=savedInterval;
    bookType=savedType;
    saveAt=0;
    view=View::Home;
    bookView={};
    book={};
    ESP_LOGI("Panel","done=%u",turns);
}
}
