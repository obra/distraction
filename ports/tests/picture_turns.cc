#include "desk.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <algorithm>

namespace folio {
using namespace pocketboard;
using Times=std::array<int,3>;

static void settle(int ms) {
    auto until=esp_timer_get_time()+ms*1000;
    while (esp_timer_get_time()<until) {
        poll();
        refinePage();
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static int median(Times times) {
    std::sort(times.begin(),times.end());
    return times[1];
}

// Run before networking and autosave. The check image embeds the simulator
// plates as its sample and reboots into the verified fallback after the chart.
void Desk::pictureCheck() {
    using namespace books;
    Times cold{},disk{},drawn{},preview{},direct{};
    Format type{.smooth=true};
    auto exercise=[&]() -> const char* {
        if (!card()) return "Card missing";
        std::array<std::shared_ptr<Sheet>,3> reference;
        unsigned hits=0;
        for (int pass=0;pass<3;++pass) {
            Publication sample;
            if (!sample.open(":railway") || sample.spine.size()!=7) return "Wrong sample";
            if (pass) sample.pictures.root="/sdcard";
            Layout layout;
            layout.fullPage=true;
            for (unsigned i=0;i<3;++i) {
                auto chapter=sample.chapter(i+2);
                layout.compose(chapter,type,i+2,&sample);
                auto start=esp_timer_get_time();
                auto image=layout.render(sample,chapter,0);
                int elapsed=esp_timer_get_time()-start;
                if (!image || image->pictures.size()!=1) return "Missing picture";
                if (!pass) {
                    reference[i]=image;
                    cold[i]=elapsed;
                } else {
                    if (image->ink!=reference[i]->ink || image->gray!=reference[i]->gray) return "SD mismatch";
                    if (pass==2) disk[i]=elapsed;
                    sample.pictures.flushOne();
                }
            }
            if (pass==2) hits=sample.pictures.hits;
        }
        if (hits!=3) return "SD miss";
        bookType=type;
        immersive=true;
        view=View::Books;
        for (bool prepared:{false,true}) {
            bookView={};
            book.release();
            book.catalog("",{},type,true);
            bookView=book.act({Op::Sample});
            if (!bookView.sheet) return "Sample failed";
            draw();
            refresh(true);
            settle(900);
            if (prepared) {
                prepareTurn();
                static unsigned rows;
                if (prepareAhead(2,[] { return ++rows>=80; }) || rows<80) return "Missed interrupt";
                if (!prepareAhead(2,interruptLookahead) || !prepareAhead(3,interruptLookahead)) return "Window miss";
            }
            for (unsigned i=0;i<3;++i) {
                if (prepared && (!canStage() || !drawPrediction() || !stageGrayPage())) return "Stage failed";
                settle(600);
                auto start=esp_timer_get_time();
                if (!input({Key::Down}) || book.cached()!=prepared) return "Unexpected RAM state";
                draw();
                int paint=esp_timer_get_time()-start;
                refresh(false);
                int total=esp_timer_get_time()-start;
                if (bookView.section!=i+2 || bookView.sheet->ink!=reference[i]->ink ||
                    bookView.sheet->gray!=reference[i]->gray) return "Turn mismatch";
                if (prepared) {
                    drawn[i]=paint;
                    preview[i]=total;
                    if (stagedTurns()!=i+1) return "Prediction miss";
                    ESP_LOGI("Pictures","i=%u cold=%d disk=%d draw=%d preview=%d direct=%d",
                             i,cold[i],disk[i],drawn[i],preview[i],direct[i]);
                } else direct[i]=total;
                settle(1100);
            }
        }
        return "PASS";
    };
    auto result=exercise();
    ESP_LOGI("Pictures","result=%s",result);
    clear();
    screen.heading(std::string("A4 pictures   ")+result);
    auto row=[&](int y,const char* label,Times times) {
        screen.text(evener::Sans(28,true),20,y,label,300);
        screen.text(evener::Sans(28),320,y,std::to_string(median(times))+" us",220);
    };
    row(168,"Decode",cold);
    row(260,"Card",disk);
    row(352,"Prepared draw",drawn);
    row(430,"Cold preview",direct);
    row(505,"Through preview",preview);
    screen.text(evener::Sans(28,true),20,592,"Controller hits  "+std::to_string(stagedTurns())+" / 3",510);
    screen.text(evener::Sans(24),20,650,"Median of three illustrated sections",510);
    present(true);
    settle(35000);
}
}
