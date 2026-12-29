#include "desk.h"
#ifdef EEGO_A4_USB_TOUCH
#include "usb_touch.h"
#include "hal/usb_serial_jtag_ll.h"
#endif
#include "microlink/taildrop.h"
#include "esp_log.h"
#include "esp_system.h"
#ifdef EEGO_A4_TRIAL
#include "esp_ota_ops.h"
#endif
#include <algorithm>
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"
#include <sodium.h>
#include <atomic>
#include <mutex>

namespace folio {
namespace {
std::mutex lock;
TransferStatus files;
#if FREEINK_DEVICE_EEGO_A4
books::Arrivals delivered;
#endif
bool listening=false;
std::atomic<bool> requested{false}, receiving{false};

void update(const books::Transfer& t) {
    std::lock_guard guard(lock);
    listening=true;
    files.ready=t.error.empty() && !t.active && !t.saved;
    if (!t.error.empty()) files.text=t.error;
    else if (t.active) files.text=std::to_string(t.percent)+"%  "+t.file;
#if FREEINK_DEVICE_EEGO_A4
    else if (delivered.receive(t)) files.text=std::to_string(t.saved)+" saved. Open Books.";
    else if (t.saved && t.file==evener::invitationName) files.text="Invitation saved. Open Evener.";
#endif
    else if (t.saved) files.text=std::to_string(t.saved)+" saved";
    else files.text=t.device.empty() ? t.address : t.device;
}

void server(void*) {
    books::taildrop("/sdcard",update,[]{return !requested.load();});
    {
        std::lock_guard guard(lock);
        listening=false;
        if (requested) files={"Taildrop stopped. Reopen to retry."};
        receiving=false;
    }
    vTaskDelete(nullptr);
}
}

#if FREEINK_DEVICE_EEGO_A4
books::Arrivals takeArrivals() {
    std::lock_guard guard(lock);
    books::Arrivals batch;
    std::swap(batch,delivered);
    return batch;
}
#endif

TransferStatus transfer() {
    std::lock_guard guard(lock);
    return files;
}

bool receive(bool enable) {
    if (!enable) {
        requested=false;
        return true;
    }
    std::lock_guard guard(lock);
    if (!pocketboard::card()) files={"Insert a microSD card"};
    // The old socket may still be draining after a quick reconnect.
    else if (receiving) return false;
    else {
        files={"Opening Taildrop"};
        requested=receiving=true;
        if (xTaskCreate(server,"receive",24576,nullptr,2,nullptr)!=pdPASS) {
            files={"Not enough free memory"};
            requested=receiving=false;
        }
    }
    return true;
}

std::string load(const char* name) {
    nvs_handle_t handle;
    if (nvs_open("distraction",NVS_READONLY,&handle)!=ESP_OK) return {};
    size_t length=0;
    std::string data;
    if (nvs_get_blob(handle,name,nullptr,&length)==ESP_OK && length && length<=4096) {
        data.resize(length);
        if (nvs_get_blob(handle,name,data.data(),&length)!=ESP_OK) data.clear();
    }
    nvs_close(handle);
    return data;
}

bool save(const char* name,const std::string& bytes) {
    nvs_handle_t handle;
    if (nvs_open("distraction",NVS_READWRITE,&handle)!=ESP_OK) return false;
    bool ok=nvs_set_blob(handle,name,bytes.data(),bytes.size())==ESP_OK && nvs_commit(handle)==ESP_OK;
    nvs_close(handle);
    return ok;
}
}

#ifdef EEGO_A4_TRIAL
bool folio::restartReader() {
    const auto* target=esp_ota_get_boot_partition();
    if (receiving || !target || target->subtype!=ESP_PARTITION_SUBTYPE_APP_OTA_0 ||
        target->address!=0x10000 || target->size!=0x640000 || !pocketlink::shutdown()) return false;
    pocketboard::powerOffDisplay();
    ESP_LOGI("Distraction","Restarting into app0");
    esp_restart();
}

// The installed loader may leave NEW images selected across resets. Retire
// only the trial entry while it runs, before initializing the peripherals.
static bool selectFallback() {
    const auto* running=esp_ota_get_running_partition();
    const auto* fallback=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,nullptr);
    esp_ota_img_states_t state;
    if (!running || running->subtype!=ESP_PARTITION_SUBTYPE_APP_OTA_1 ||
        running->address!=0x650000 || running->size!=0x640000 ||
        !fallback || fallback->address!=0x10000 || fallback->size!=0x640000 ||
        esp_ota_get_app_partition_count()!=2 || esp_ota_get_boot_partition()!=running ||
        esp_ota_get_state_partition(running,&state)!=ESP_OK ||
        (state!=ESP_OTA_IMG_NEW && state!=ESP_OTA_IMG_PENDING_VERIFY)) return false;

    // IDF verifies the other image before invalidating this one without rebooting.
    return esp_ota_mark_app_invalid_rollback()==ESP_OK && esp_ota_get_boot_partition()==fallback;
}
#endif

#if FREEINK_DEVICE_EEGO_A4
void folio::Desk::refresh(bool full) {
    if (!full && (view==View::Type || (view==View::Books && menu) ||
        (view==View::Edition && newsType.smooth && edition && edition->view()->paired && !reading())))
        pocketboard::keepGraySession();
    // The SDK calls this while the panel is driving, after BUSY
    // asserts. Lookahead changes only the page cache, never the display.
    pocketboard::present(full,refreshEvery(),[](void* ctx) {
#ifdef EEGO_A4_PANEL_CHECK
        auto start=esp_timer_get_time();
#endif
        static_cast<Desk*>(ctx)->prepareTurn(true);
#ifdef EEGO_A4_PANEL_CHECK
        ESP_LOGI("Panel","capture prepare_us=%lld",esp_timer_get_time()-start);
#endif
    },this,paging());
}

void folio::Desk::reportState() {
#ifdef EEGO_A4_DIRECT_BLACK_TRIAL
    if (view==View::Home)
        ESP_LOGI("Distraction","state=home direct_black=%d",int(turnSettings.waveform==a4::Waveform::DirectBlack));
#endif
#ifdef EEGO_A4_USB_TOUCH
    ESP_LOGI("Distraction","state=memory internal=%u largest=%u",
             unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
             unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)));
    if (view==View::Home) ESP_LOGI("Distraction","state=home");
    if (view==View::Library) ESP_LOGI("Distraction","state=library");
#endif
    if (view==View::Evener) {
        auto state=reader.view();
        ESP_LOGI("Distraction","state=evener paired=%d pending=%d rows=%u error=%d",
                 int(state->paired),int(state->pending),unsigned(state->sessions.size()),int(!state->problem.empty()));
    } else if (view==View::Edition && edition) {
        auto state=edition->view();
        ESP_LOGI("Distraction","state=edition paired=%d sections=%u error=%d",int(state->paired),
                 state->paper ? unsigned(state->paper->sections.size()) : 0,int(!state->error.empty()));
    } else if (view==View::Books && reading()) {
        ESP_LOGI("Distraction","state=book cached=%d",int(book.cached()));
    } else if (view==View::Files) {
        std::lock_guard guard(lock);
        ESP_LOGI("Distraction","state=files ready=%d",int(listening && requested));
    }
}
#endif

#ifdef EEGO_A4_OPTICS
void measureDisplay();
#endif

#ifdef DISTRACTION_NATIVE
#include "../optics/comparison/native.h"
#elif defined(DISTRACTION_COMPARISON)
#include "../optics/comparison/turns.h"
#endif

extern "C" void app_main() {
    using namespace pocketboard;
#ifdef EEGO_A4_TRIAL
    if (!selectFallback()) {
        ESP_LOGE("Distraction","A4 trial could not verify fallback");
        return;
    }
    ESP_LOGI("Distraction","A4 trial running in app1, next boot app0");
#endif
    if (nvs_flash_init()!=ESP_OK || sodium_init()<0 || !begin()) {
        ESP_LOGE("Distraction","Startup failed. Storage left intact.");
        return;
    }
    ESP_LOGI("Distraction","card=%d internal=%u psram=%u",int(card()),
             unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
             unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
#ifdef DISTRACTION_NATIVE
    timeBook();
    esp_restart();
#elif defined(DISTRACTION_COMPARISON)
    light(58,50);
    comparison::run();
    powerOffDisplay();
    esp_restart();
#endif
#ifdef EEGO_A4_OPTICS
    // Keep the diagnostic isolated from the user's library and network.
    measureDisplay();
    powerOffDisplay();
    esp_restart();
#else
#if FREEINK_DEVICE_X4
    folio::Canvas screen{480,800};
#else
    folio::Canvas screen{552,768};
#endif
    folio::Desk desk(screen,"/sdcard");
#ifdef EEGO_A4_PICTURE_CHECK
    desk.pictureCheck();
    powerOffDisplay();
    esp_restart();
    return;
#endif
#ifdef EEGO_A4_PANEL_CHECK
    desk.panelCheck();
#endif
    ml_taildrop_enable(card());
#if FREEINK_DEVICE_EEGO_A4
    pocketlink::begin();
#endif
#if FREEINK_DEVICE_EEGO_A4
    int64_t prepareAt=0;
    bool savingPictures=false;
    size_t distance=0;
#endif
#ifdef EEGO_A4_USB_TOUCH
    UsbTouch usb;
    unsigned frame=0;
    bool accepting=true;
#endif
    bool first=true;
    bool dirty=true;
    while (true) {
        desk.pollNetwork();
#if FREEINK_DEVICE_EEGO_A4
        static auto previous=evener::Stage::Offline;
        auto current=pocketlink::status().stage;
        if (previous!=current) {
            previous=current;
            ESP_LOGI("Distraction","link=%u internal=%u psram=%u",unsigned(current),
                     unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
                     unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
        }
#endif
        auto input=poll();
#ifdef EEGO_A4_USB_TOUCH
        // A physical gesture returns control to the person holding the reader.
        if (accepting && input.key!=Key::None) {
            accepting=false;
            ESP_LOGI("Distraction","USB taps stopped");
        }
        if (accepting) {
            // Without a ring-buffer driver the nonblocking console reports
            // zero available bytes. Poll the native USB FIFO like IDF's console.
            uint8_t c;
            for (int i=0;i<64 && usb_serial_jtag_ll_read_rxfifo(&c,1);++i) {
                input=usb.take(c,frame);
                if (input.key==Key::Tap) break;
            }
        }
#endif
#if FREEINK_DEVICE_EEGO_A4
        auto start=esp_timer_get_time();
#endif
        if (input.key!=Key::None) dirty |= desk.input(input);
        dirty |= desk.tick(esp_timer_get_time()/1000);
#ifdef EEGO_A4_USB_TOUCH
        if (accepting && input.key==Key::Tap && !desk.awaitingNews()) dirty=true;
#endif
#if FREEINK_DEVICE_EEGO_A4
        if (dirty || input.key!=Key::None) capturePages(desk.paging());
#endif
#ifdef EEGO_A4_PROGRESSIVE
        if (!dirty && input.key==Key::None) refinePage();
#endif
        if (dirty) {
            desk.draw();
#if FREEINK_DEVICE_EEGO_A4
            auto drawn=esp_timer_get_time();
            desk.refresh(desk.takeClear() || first);
            auto finished=esp_timer_get_time();
            // Wait for the controller's idle power-off before doing speculative
            // image decoding. Rapid turns and fresh input get the first chance.
            prepareAt=finished+550000;
            distance=1;
            savingPictures=false;
            desk.reportState();
#ifdef EEGO_A4_USB_TOUCH
            if (accepting) ESP_LOGI("Distraction","frame=%u",++frame);
#endif
            if (desk.reading() && input.key!=Key::None)
                ESP_LOGI("Distraction","state=turn draw=%lld total=%lld keys=%u",
                         drawn-start,finished-start,input.turns.count);
#else
            present(first);
#endif
            first=false;
            dirty=false;
            ESP_LOGI("Distraction","heap=%u largest=%u stack=%u",
                     unsigned(esp_get_free_heap_size()),unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)),
                     unsigned(uxTaskGetStackHighWaterMark(nullptr)));
        }
#if FREEINK_DEVICE_EEGO_A4
        if (prepareAt && start>=prepareAt && input.key==Key::None && idleForBooks()) {
            prepareAt=0;
            bool prepared=true;
            if (distance==1) {
                desk.prepareTurn();
#ifdef EEGO_A4_PREDICT
                if (canStage() && desk.drawPrediction()) {
                    bool staged=stageGrayPage();
                    ESP_LOGI("Panel","prediction staged=%d",int(staged));
                }
#endif
            } else prepared=desk.prepareAhead(distance,interruptLookahead);
            savingPictures=true;
            // Keep the immediate prediction on the controller. Build one
            // further sheet per idle pass and poll input before the next.
            if (prepared && distance<books::Library::lookahead && desk.paging()) {
                ++distance;
                prepareAt=esp_timer_get_time()+60000;
            }
        } else if (savingPictures && input.key==Key::None && idleForBooks()) {
            // Check input between SD writes. Turning never waits for a batch.
            savingPictures=desk.flushPicture();
        }
#endif
        vTaskDelay(pdMS_TO_TICKS(8));
    }
#endif
}
