#pragma once
#include "a4_progressive.h"
#include "../../../build-host/comparison/book.h"
#include <sys/stat.h>
#include <unistd.h>

namespace folio {
bool Desk::timeSample(const char* label) {
    using namespace pocketboard;
    bookType=books::Format{.smooth=true};
    immersive=false;
    interval=0;
    if (!setPageTurns({a4::Waveform::DirectGray,false})) return false;
    book.catalog(label,{},bookType);
    bookView=book.act({books::Op::Select,0});
    if (!bookView.sheet || bookView.pages<14 || bookView.page) return false;
    view=View::Books;
    draw();
    refresh(true);
    for (unsigned i=1;i<=12;++i) {
        auto since=esp_timer_get_time();
        bool prepared=false,staged=false;
        while (esp_timer_get_time()-since<1600000) {
            poll();
            refinePage();
            if (!prepared && esp_timer_get_time()-since>=550000 && idleForBooks()) {
                prepareTurn();
                if (canStage() && drawPrediction()) staged=stageGrayPage();
                prepared=true;
            }
            vTaskDelay(1);
        }
        auto start=esp_timer_get_time();
        if (!input({Key::Down}) || !bookView.sheet || bookView.page!=i) return false;
        draw();
        refresh(false);
        auto elapsed=esp_timer_get_time()-start;
        if (!a4::reading.confirmed) return false;
        std::printf("BOOK turn %u %lld %d %u\n",i,elapsed,int(staged),unsigned(uxTaskGetStackHighWaterMark(nullptr)));
    }
    refinePage();
    return true;
}
}

static void timeBook() {
    constexpr const char* directory="/sdcard/.a4-turns-ds-0526";
    constexpr const char* file="/sdcard/.a4-turns-ds-0526/clock.epub";
    std::printf("BOOK begin distraction\n");
    if (!pocketboard::card() || mkdir(directory,0700)) {
        std::printf("BOOK unavailable\n");
        return;
    }
    auto f=std::fopen(file,"wb");
    bool ok=f && std::fwrite(timetable,1,sizeof(timetable),f)==sizeof(timetable);
    if (f && std::fclose(f)) ok=false;
    if (ok) {
        folio::Desk desk({552,768},directory);
        pocketboard::light(58,50);
        ok=desk.timeSample(directory);
    }
    bool removed=!unlink(file) && !rmdir(directory);
    std::printf("BOOK end %d %d\n",int(ok),int(removed));
    for (;;) {
        pocketboard::poll();
        vTaskDelay(1);
    }
}
