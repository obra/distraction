#pragma once
#define CROSSPOINT_COMPARISON 1
#include "bench_sheets.h"
#include <esp_timer.h>
#include <esp_heap_caps.h>

extern unsigned benchHits, benchFinishes, benchCleanups;
extern bool selective;
namespace ink {
using comparison::bytes;
using comparison::sheets;
static_assert(bytes == 96*552);
static uint8_t* blank;

static void draw(unsigned page,bool image,bool light,bool clear) {
  auto* fb=display.getFrameBuffer();
  for (unsigned j=0;j<bytes;++j) fb[j]=~sheets[page*2][j];
  const auto* gray=sheets[2*page+1];
  display.setOverlayFullTone(image);
  display.displayGrayscaleBase(clear ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  display.writeGrayscalePlaneStrip(true, page==3 ? comparison::dark : (image && !light ? gray : blank), 0, 552);
  display.writeGrayscalePlaneStrip(false,gray,0,552);
  display.displayGrayBuffer(false,[](void*){},nullptr);
  display.cleanupGrayscaleBuffers(fb);
  display.setOverlayFullTone(false);
}

static bool trial(bool settle,bool patches) {
  const unsigned shift=patches ? 3 : 0;
  const auto cleanups=benchCleanups;
  display.setReaderRefresh(true);
  draw(1+shift,false,false,false);
  display.controllerIdle();
  auto* next=display.nextGrayPage(bytes);
  if (!next) {display.setReaderRefresh(false);return false;}
  for (unsigned j=0;j<bytes;++j) next[j]=~sheets[4+2*shift][j];
  memcpy(next+bytes,blank,bytes);
  memcpy(next+2*bytes,sheets[5+2*shift],bytes);
  display.controllerIdle();
  const auto idleStart=millis();
  while (millis()-idleStart<900) {display.controllerIdle();delay(5);}
  const auto hits=benchHits, finishes=benchFinishes;
  const auto start=esp_timer_get_time();
  draw(2+shift,false,false,false);
  const auto first=esp_timer_get_time();
  if (settle) display.controllerIdle();
  const auto image=esp_timer_get_time();
  draw(shift,true,true,false);
  const auto done=esp_timer_get_time();
  display.setReaderRefresh(false);
  display.controllerIdle();
  logSerial.printf("A4INK result settled=%d light=%d hit=%u finish=%u text_us=%lld gap_us=%lld image_us=%lld\n",
                   int(settle),int(patches),benchHits-hits,benchFinishes-finishes,first-start,image-first,done-image);
  return cleanups==benchCleanups && benchHits-hits==1 && benchFinishes-finishes==unsigned(settle);
}
static void run() {
  if (!display.getFrameBuffer()) return;
  blank=static_cast<uint8_t*>(heap_caps_calloc(1,bytes,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!blank) return;
  unsigned runs=0;
  auto last=millis();
  while (runs<24 && millis()-last<180000) {
    display.controllerIdle();
    delay(5);
    if (!logSerial.available()) continue;
    const int key=logSerial.read();
    if (key=='!') break;
    if (key=='?') {logSerial.printf("A4INK ready runs=%u\n",runs);last=millis();continue;}
    if (!strchr("SIsiABab",key) || key==' ') continue;
    selective=key>='a';
    const int mode=toupper(key);
    bool ok=trial(mode=='S'||mode=='A',mode=='A'||mode=='B');
    logSerial.printf("A4INK done key=%c ok=%d\n",key,int(ok));
    if (!ok) break;
    ++runs;
    last=millis();
    while (millis()-last<1200) {display.controllerIdle();delay(5);}
  }
  heap_caps_free(blank);
}
}
