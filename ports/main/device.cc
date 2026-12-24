#include "desk.h"
#include "microlink/taildrop.h"
#include "esp_log.h"
#include "esp_system.h"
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
std::string files;
std::atomic<bool> requested{false}, receiving{false};

void update(const books::Transfer& t) {
    std::lock_guard guard(lock);
    if (!t.error.empty()) files=t.error;
    else if (t.active) files=std::to_string(t.percent)+"%  "+t.file;
    else if (t.saved) files=std::to_string(t.saved)+" saved";
    else files=t.device.empty() ? t.address : t.device;
}

void server(void*) {
    books::taildrop("/sdcard",update,[]{return !requested.load();});
    receiving=false;
    vTaskDelete(nullptr);
}
}

std::string transfer() {
    std::lock_guard guard(lock);
    return files;
}

void receive(bool enable) {
    if (!enable) {
        requested=false;
        return;
    }
    std::lock_guard guard(lock);
    if (!pocketboard::card()) files="Insert a microSD card";
    else if (!pocketlink::online()) files="Connect to Tailscale first";
    else if (receiving) files="Finishing transfer";
    else {
        files="Opening Taildrop";
        requested=receiving=true;
        if (xTaskCreate(server,"receive",24576,nullptr,2,nullptr)!=pdPASS) {
            files="Not enough free memory";
            requested=receiving=false;
        }
    }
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

extern "C" void app_main() {
    using namespace pocketboard;
    if (nvs_flash_init()!=ESP_OK || sodium_init()<0 || !begin()) {
        ESP_LOGE("Distraction","Startup failed. Storage left intact.");
        return;
    }
#if FREEINK_DEVICE_X4
    folio::Canvas screen{480,800};
#else
    folio::Canvas screen{552,768};
    light(std::clamp(std::atoi(folio::load("lamp").c_str()),0,100));
#endif
    folio::Desk desk(screen,"/sdcard");
    ml_taildrop_enable(card());
#if FREEINK_DEVICE_EEGO_A4
    pocketlink::begin();
#endif
    bool first=true;
    bool dirty=true;
    while (true) {
        pocketlink::tick();
        auto input=poll();
        if (input.key!=Key::None) dirty |= desk.input(input);
        dirty |= desk.tick(esp_timer_get_time()/1000);
        if (dirty) {
            desk.draw();
            present(first);
            first=false;
            dirty=false;
            ESP_LOGI("Distraction","heap=%u largest=%u stack=%u",
                     unsigned(esp_get_free_heap_size()),unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT)),
                     unsigned(uxTaskGetStackHighWaterMark(nullptr)));
        }
        vTaskDelay(pdMS_TO_TICKS(8));
    }
}
