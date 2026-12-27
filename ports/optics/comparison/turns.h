#pragma once
#include <cstring>
#include <cstdio>
#include "esp_timer.h"
#include "esp_ota_ops.h"
#include "../../../build-host/comparison/pages.h"

#ifdef CROSSPOINT_COMPARISON
extern "C" bool verifyRollbackLater() { return true; }
#else
#include "hal/usb_serial_jtag_ll.h"
#include "a4_progressive.h"
#endif

namespace comparison {
#ifdef CROSSPOINT_COMPARISON
#ifdef A4_PORT_PROBE
constexpr const char* name = "port";
#else
constexpr const char* name = "crosspoint";
#endif
static int receive() { return logSerial.available() ? logSerial.read() : -1; }
static void idle() { display.controllerIdle(); delay(1); }
#define RESULT logSerial.printf
#else
constexpr const char* name = "distraction";
static int receive() {
    uint8_t b;
    return usb_serial_jtag_ll_read_rxfifo(&b,1) ? b : -1;
}
static void idle() {
    pocketboard::poll();
    vTaskDelay(1);
}
#define RESULT std::printf
#endif

// One byte selects the action and fixture. Only a known pair of test
// applications may drive the panel, and no command accesses the card.
static void run() {
    auto* boot=esp_ota_get_boot_partition();
    if (!boot || boot->address!=0x10000 || boot->subtype!=ESP_PARTITION_SUBTYPE_APP_OTA_0) return;
    auto* pages=static_cast<uint8_t*>(heap_caps_malloc(sizeof(sheets),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if (!pages) return;
    std::memcpy(pages,sheets,sizeof(sheets));
#ifdef CROSSPOINT_COMPARISON
    for (int i:{0,2,4,6,8,10,11,12})
        for (size_t j=0;j<bytes;++j) pages[i*bytes+j]^=255;
    auto* blank=static_cast<uint8_t*>(heap_caps_calloc(1,bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if (!blank || !display.getFrameBuffer()) return;
#else
    if (!pocketboard::setPageTurns({a4::Waveform::DirectGray,false})) return;
#endif
    unsigned count=0;
#ifndef CROSSPOINT_COMPARISON
    int staged=-1;
#endif
    auto last=esp_timer_get_time();
    while (count<400 && esp_timer_get_time()-last<180000000) {
        int c=receive();
        if (c<0) { idle(); continue; }
        if (c=='?') {
            RESULT("PAIR ready %s %u\n",name,count);
            last=esp_timer_get_time();
            continue;
        }
        if (c=='!') break;
        if (c<'A' || c>'X') continue;
        int id=(c-'A')%8;
        bool full=c<'I', load=c>='Q', gray=id<5;
        auto* page=pages+(gray ? 2*id : 10+id-5)*bytes;
        auto* mask=gray ? page+bytes : nullptr;
        auto start=esp_timer_get_time();
        int hit=0;
        int64_t first=0;
#ifdef CROSSPOINT_COMPARISON
#ifdef A4_PORT_PROBE
        if (load) {
            auto* planes = display.nextGrayPage(bytes);
            if (!gray || !planes) break;
            std::memcpy(planes,page,bytes);
            std::memcpy(planes+bytes,blank,bytes);
            std::memcpy(planes+2*bytes,mask,bytes);
            display.controllerIdle();
        } else {
        unsigned before = a4PreloadHits;
#else
        if (load) break;
#endif
        display.setReaderRefresh(true);
        std::memcpy(display.getFrameBuffer(),page,bytes);
        auto mode=full ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH;
        if (gray) {
            display.displayGrayscaleBase(mode);
            display.writeGrayscalePlaneStrip(true,blank,0,552);
            display.writeGrayscalePlaneStrip(false,mask,0,552);
            display.displayGrayBuffer(false,[](void*){},nullptr);
            display.cleanupGrayscaleBuffers(display.getFrameBuffer());
        } else display.displayBuffer(mode,false);
        display.setReaderRefresh(false);
#ifdef A4_PORT_PROBE
        hit = a4PreloadHits == before+1;
        }
#endif
        first=esp_timer_get_time();
#ifdef A4_PORT_PROBE
        display.controllerIdle();
#endif
#else
        using namespace pocketboard;
        clear();
        pagePixels(page,mask,0,0,768);
        if (load) {
            if (!gray || !stageGrayPage()) break;
            staged=id;
        } else {
            hit=staged==id && a4::reading.ready() && !full;
            staged=-1;
            present(full,0,nullptr,nullptr,true);
        }
        first=esp_timer_get_time();
        while (a4::reading.pending && esp_timer_get_time()-first<1200000) {
            refinePage();
            if (a4::reading.pending) idle();
        }
        if (!a4::reading.confirmed || a4::reading.pending) break;
#endif
        last=esp_timer_get_time();
        RESULT("PAIR done %c %u %u %u %d\n",c,++count,unsigned(first-start),unsigned(last-start),hit);
    }
    RESULT("PAIR end\n");
    heap_caps_free(pages);
#ifdef CROSSPOINT_COMPARISON
    heap_caps_free(blank);
#endif
}
#undef RESULT
}
