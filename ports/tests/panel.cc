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
#if defined(EEGO_A4_CHAPTER_CHECK) || defined(EEGO_A4_INK_CHECK)
    // Every pass reads a chapter and draws a new sheet without the page
    // cache. Alternate which layout goes first to balance warm flash reads.
    {
        books::Publication sample;
        if (!sample.open(":railway")) return;
        for (bool gray:{false,true}) {
            books::Format format{.font="Grotesk",.smooth=gray};
            books::Layout reader;
            for (unsigned i=0;i<11;++i) {
                if (poll().key!=Key::None) return;
                books::Layout cold;
                unsigned section=1+i%2;
                std::shared_ptr<books::Sheet> reference;
                int64_t times[2]{};
                for (unsigned step=0;step<2;++step) {
                    bool reuse=step!=(i/2)%2;
                    auto& layout=reuse ? reader : cold;
                    auto start=esp_timer_get_time();
                    auto chapter=sample.chapter(section);
                    layout.compose(chapter,format,section,&sample);
                    auto page=layout.render(sample,chapter,0);
                    times[reuse]=esp_timer_get_time()-start;
                    if (!page || layout.pages.empty() || !layout.fontReady() || !chapter.error.empty()) return;
                    if (!step) reference=page;
                    else if (reference->ink!=page->ink || reference->gray!=page->gray) return;
                }
                ESP_LOGI("Panel","capture chapter=%u gray=%d cold=%lld reused=%lld",
                         section,int(gray),times[0],times[1]);
            }
        }
        ESP_LOGI("Panel","done=22");
#ifdef EEGO_A4_CHAPTER_CHECK
        return;
#endif
    }
#endif
#ifndef EEGO_A4_INK_CHECK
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
#endif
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
#ifdef EEGO_A4_GRAY_CHECK
    {
        books::Library sample;
        books::Format type;
        type.smooth=true;
        sample.catalog("",{},type);
        sample.act({books::Op::Sample});
        auto page=sample.act({books::Op::Next});
        if (!page.sheet || page.sheet->gray.empty()) return;
        auto bands=[&](int step) {
            clear();
            for (int i=1;i<=6;++i) {
                int y=128*(i-1);
                screen.text(evener::Sans(21,true),12,y+22,std::to_string(i),50);
                bool writing=i==a4::grayBand && step!=19;
                screen.sheet(*page.sheet,writing ? 150+step%4*82 : 66,y+24,writing ? 102 : 44);
            }
            present(a4::grayBand==0,step%10==0 ? 1 : 64,nullptr,nullptr,true);
        };
        bands(19);
        bool complete=true;
        for (int i=2;i<=6 && complete;++i) {
            a4::grayBand=i;
            for (int step=0;step<20;++step) {
                if (!wait(40)) { complete=false; break; }
                bands(step);
            }
            ESP_LOGI("Panel","capture strip=%d",i);
        }
        a4::grayBand=0;
        if (complete) {
            ESP_LOGI("Panel","capture chart=6");
            wait(180000);
        }
        clear();
        present(true);
        return;
    }
#endif
    const auto savedType=bookType;
    // Hold an ordinary partial turn before comparing it with a clear.
    constexpr unsigned count=59,stressCount=120;
    const int savedInterval=interval;
    interval=10;
    capturePages(true);
    unsigned turns=0;
    auto sequence=[&](bool gray,bool stress) {
        book={};
        bookView={};
        books::Format type;
        type.smooth=gray;
        bookType=type;
        book.catalog("",{},type);
        bookView=book.act({books::Op::Sample});
        if (!bookView.sheet) {
            ESP_LOGE("Panel","sample failed");
            return false;
        }
        view=View::Books;
        if (!stress) {
            draw();
            refresh(true);
            // Establish the SDK timing with the same SPI batches and pin
            // instrumentation. A full refresh starts each measured sequence.
            for (int ref=0;ref<4;++ref) {
                if (!wait(ref<2 ? 1200 : 40) || !input({ref%2 ? Key::Up : Key::Down})) return false;
                draw();
                present(false,interval);
            }
            if (bookView.page!=0) return false;
            refresh(true);
            ESP_LOGI("Panel","sample gray=%d pages=%u",int(gray),unsigned(bookView.pages));
        }
        bool forward=true;
        const unsigned limit=stress ? stressCount : count;
        for (unsigned i=1;i<=limit;++i) {
            bool rested=!stress && i<=20;
            if (rested) {
                if (!wait(550)) return false;
                prepareTurn();
                if (!wait(650)) return false;
            } else if (!wait(40)) return false;
            if (forward ? !bookView.next : !bookView.previous) forward=!forward;
            auto start=esp_timer_get_time();
            if (!input({forward ? Key::Down : Key::Up}) || !bookView.sheet || view!=View::Books) return false;
            draw();
            auto drawn=esp_timer_get_time();
            // Start each endurance run on a clear. At interval ten, turn
            // 120 is nine ordinary drives past the last scheduled clear.
            refresh(stress && i==1);
            if (stress) {
                ESP_LOGI("Panel","capture stress=%u gray=%d draw=%lld total=%lld section=%u page=%u",
                         i,int(gray),drawn-start,esp_timer_get_time()-start,unsigned(bookView.section),unsigned(bookView.page));
                continue;
            }
            ESP_LOGI("Panel","turn=%u rest=%d draw=%lld total=%lld stack=%u gray=%d hit=%d page=%u",
                     i,int(rested),drawn-start,esp_timer_get_time()-start,unsigned(uxTaskGetStackHighWaterMark(nullptr)),
                     int(gray),int(book.cached()),unsigned(bookView.page));
            ++turns;
        }
        return true;
    };
    auto compare=[&]() {
#ifdef EEGO_A4_INK_CHECK
        for (bool whole:{false,true}) {
            a4::wholePage=whole;
            if (!sequence(true,true)) return false;
            ESP_LOGI("Panel","capture ink_hold=%u whole=%u",stressCount,unsigned(whole));
            if (!wait(75000)) return false;
            clear();
            present(true);
            draw();
            refresh(true);
            ESP_LOGI("Panel","capture reference=%u whole=%u",stressCount,unsigned(whole));
            if (!wait(30000)) return false;
        }
        return true;
#else
        bool measured=sequence(false,false) && sequence(true,false);
        ESP_LOGI("Panel","hold=%u",turns);
        if (!measured || !wait(30000)) return false;
        refresh(true);
        ESP_LOGI("Panel","reference=%u",turns);
        if (!wait(30000)) return false;
        // Repeat the same trip through two chapters. Compare eight individual
        // drives with eight page keys already waiting at the end of a refresh.
        // Timing begins at dispatch, excluding the simulated input interval.
        for (bool batch:{false,true}) {
            book={};
            bookView={};
            bookType={};
            bookType.size=4;
            bookType.leading=bookType.margin=2;
            book.catalog("",{},bookType);
            bookView=book.act({books::Op::Sample});
            if (!bookView.sheet) return false;
            draw();
            refresh(true);
            PageKeys keys;
            for (unsigned t=0;t<480;t+=5) keys.sample(t%60<30 ? Key::Down : Key::None,t);
            auto burst=keys.take();
            if (burst.turns.count!=8) return false;
            auto started=esp_timer_get_time();
            unsigned keysHandled=0;
            while (keysHandled<8 && input(batch ? burst : Input{Key::Down}) && bookView.sheet) {
                draw();
                refresh(false);
                keysHandled+=batch ? burst.turns.count : 1;
            }
            ESP_LOGI("Panel","burst=%d keys=%u section=%u page=%u total=%lld",int(batch),keysHandled,
                     unsigned(bookView.section),unsigned(bookView.page),esp_timer_get_time()-started);
            if (keysHandled!=8 || poll().key!=Key::None) return false;
        }
        // Render the illustrated opening page outside the cache. Exclude
        // publication open, page cache, input polling and display time.
        {
            books::Publication sample;
            books::Layout layout;
            if (!sample.open(":railway")) return false;
            auto chapter=sample.chapter(0);
            layout.compose(chapter,{},0,&sample);
            if (layout.pages.empty()) return false;
            for (int i=0;i<5;++i) {
                auto start=esp_timer_get_time();
                auto image=layout.render(sample,chapter,0);
                auto elapsed=esp_timer_get_time()-start;
                if (!image || image->pictures.empty() || poll().key!=Key::None) return false;
                ESP_LOGI("Panel","capture illustration_us=%lld",elapsed);
            }
        }
        if (!sequence(false,true)) return false;
        ESP_LOGI("Panel","capture mono_hold=%u",stressCount);
        if (!wait(30000)) return false;
        refresh(true);
        ESP_LOGI("Panel","capture mono_reference=%u",stressCount);
        if (!wait(20000) || !sequence(true,true)) return false;
        ESP_LOGI("Panel","capture hold=%u",2*stressCount);
        if (!wait(60000)) return false;
        // Keep the frame fixed across the cleanup, then replay precisely
        // the same chapter crossings and final nine ordinary transitions.
        a4::compareGrayBase=true;
        refresh(true);
        ESP_LOGI("Panel","capture base_hold=%u",stressCount);
        if (!wait(40000) || !sequence(true,true)) return false;
        ESP_LOGI("Panel","capture replay_hold=%u",stressCount);
        if (!wait(60000)) return false;
        a4::compareGrayBase=false;
        // A same-mode cleanup holds unchanged edge pixels. Seed the
        // reference from white so that all edges use the SDK gray drive.
        clear();
        present(true);
        draw();
        refresh(true);
        ESP_LOGI("Panel","capture reference=%u",2*stressCount);
        return wait(45000);
#endif
    };
    bool complete=compare();
#ifdef EEGO_A4_INK_CHECK
    a4::wholePage=false;
#endif
    a4::compareGrayBase=false;
    capturePages(false);
    interval=savedInterval;
    bookType=savedType;
    saveAt=0;
    view=View::Home;
    bookView={};
    book={};
    if (complete) ESP_LOGI("Panel","done=%u",turns);
    else ESP_LOGI("Panel","capture stopped=%u",turns);
}
}
