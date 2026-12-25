#include "desk.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace folio {
using namespace pocketboard;

// Exercise the actual page keys and display path with a private sample
// catalog. Do not tick autosave or persist a position in the reader's shelf.
void Desk::panelCheck() {
    auto wait=[](int ms) {
        int64_t end=esp_timer_get_time()+ms*1000;
        while (esp_timer_get_time()<end) {
            if (poll().key!=Key::None) return false;
            vTaskDelay(pdMS_TO_TICKS(8));
        }
        return true;
    };
    book.catalog("",{});
    bookView=book.act({books::Op::Sample});
    if (!bookView.sheet) {
        ESP_LOGE("Panel","sample failed");
        return;
    }
    view=View::Books;
    draw();
    present(true);
    bool forward=true;
    unsigned turns=0;
    for (unsigned i=1;i<=209;++i) {
        bool rested=i<=20;
        if (!wait(rested ? 1200 : 40)) break;
        if (forward ? !bookView.next : !bookView.previous) forward=!forward;
        auto start=esp_timer_get_time();
        if (!input({forward ? Key::Down : Key::Up}) || !bookView.sheet || view!=View::Books) break;
        draw();
        auto drawn=esp_timer_get_time();
        present(false);
        ESP_LOGI("Panel","turn=%u rest=%d draw=%lld total=%lld stack=%u",i,int(rested),
                 drawn-start,esp_timer_get_time()-start,unsigned(uxTaskGetStackHighWaterMark(nullptr)));
        turns=i;
    }
    ESP_LOGI("Panel","hold=%u",turns);
    if (turns==209 && wait(30000)) {
        present(true);
        ESP_LOGI("Panel","reference=%u",turns);
        wait(30000);
    }
    saveAt=0;
    view=View::Home;
    bookView={};
    book={};
    ESP_LOGI("Panel","done=%u",turns);
}
}
