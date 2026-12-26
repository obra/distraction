#include "desk.h"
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
    auto wait=[](int ms) {
        int64_t end=esp_timer_get_time()+ms*1000;
        while (esp_timer_get_time()<end) {
            if (poll().key!=Key::None) return false;
            vTaskDelay(pdMS_TO_TICKS(8));
        }
        return true;
    };
    const auto savedType=bookType;
    // Hold an ordinary partial turn before comparing it with a clear.
    constexpr unsigned count=59;
    const int savedInterval=interval;
    interval=10;
    unsigned turns=0;
    for (bool gray:{false,true}) {
        book={};
        bookView={};
        books::Format type;
        type.smooth=gray;
        book.catalog("",{},type);
        bookView=book.act({books::Op::Sample});
        if (!bookView.sheet) {
            ESP_LOGE("Panel","sample failed");
            break;
        }
        view=View::Books;
        draw();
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
    if (turns==2*count && wait(30000)) {
        refresh(true);
        ESP_LOGI("Panel","reference=%u",turns);
        wait(30000);
    }
    interval=savedInterval;
    bookType=savedType;
    saveAt=0;
    view=View::Home;
    bookView={};
    book={};
    ESP_LOGI("Panel","done=%u",turns);
}
}
