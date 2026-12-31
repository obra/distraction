#pragma once
#define CROSSPOINT_COMPARISON 1
#include "bench_sheets.h"
#include <esp_timer.h>
#include <esp_heap_caps.h>

extern unsigned benchHits, benchFinishes, benchCleanups, benchRecoveries;
extern bool recoverPaper;

namespace ink {
using comparison::bytes;
using comparison::sheets;
static uint8_t* blank;

static void draw(unsigned page, bool illustration) {
  auto* fb = display.getFrameBuffer();
  for (unsigned i = 0; i < bytes; ++i) fb[i] = ~sheets[2 * page][i];
  display.setOverlayFullTone(illustration);
  display.displayGrayscaleBase(HalDisplay::FAST_REFRESH);
  display.writeGrayscalePlaneStrip(true, page == 5 ? comparison::dark : blank, 0, 552);
  display.writeGrayscalePlaneStrip(false, sheets[2 * page + 1], 0, 552);
  display.displayGrayBuffer(false, [](void*) {}, nullptr);
  display.cleanupGrayscaleBuffers(fb);
  display.setOverlayFullTone(false);
}

static bool trial(bool settle, bool mixed) {
  const auto cleanups = benchCleanups, fixes = benchRecoveries;
  const auto hits = benchHits, finishes = benchFinishes;
  const unsigned text[] = {mixed ? 1u : 3u, mixed ? 2u : 4u, mixed ? 3u : 1u, mixed ? 4u : 2u};
  display.setReaderRefresh(true);
  draw(text[0], false);
  int64_t total = 0, last = 0;
  for (unsigned i = 1; i < 4; ++i) {
    display.controllerIdle();
    auto* next = display.nextGrayPage(bytes);
    if (!next) return false;
    for (unsigned j = 0; j < bytes; ++j) next[j] = ~sheets[2 * text[i]][j];
    memcpy(next + bytes, blank, bytes);
    memcpy(next + 2 * bytes, sheets[2 * text[i] + 1], bytes);
    display.controllerIdle();
    const auto start = esp_timer_get_time();
    draw(text[i], false);
    last = esp_timer_get_time() - start;
    total += last;
  }
  const auto before = esp_timer_get_time();
  if (settle) display.controllerIdle();
  const auto start = esp_timer_get_time();
  draw(mixed ? 5 : 0, true);
  const auto done = esp_timer_get_time();
  display.setReaderRefresh(false);
  display.controllerIdle();
  logSerial.printf("A4INK result hit=%u finish=%u fixes=%u cleanups=%u text_us=%lld last_us=%lld gap_us=%lld image_us=%lld\n",
      benchHits-hits, benchFinishes-finishes, benchRecoveries-fixes, benchCleanups-cleanups,
      total, last, start-before, done-start);
  return benchHits-hits == 3 && benchFinishes-finishes == 2 + unsigned(settle) &&
         benchCleanups == cleanups && benchRecoveries-fixes == unsigned(recoverPaper);
}

static void run() {
  if (!display.getFrameBuffer()) return;
  blank = static_cast<uint8_t*>(heap_caps_calloc(1, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!blank) return;
  unsigned runs = 0;
  auto last = millis();
  while (runs < 24 && millis()-last < 180000) {
    display.controllerIdle();
    delay(5);
    if (!logSerial.available()) continue;
    const int key = logSerial.read();
    if (key == '!') break;
    if (key == '?') {
      logSerial.printf("A4INK ready runs=%u\n", runs);
      last = millis();
      continue;
    }
    if (!strchr("SIsiABab", key) || !key) continue;
    recoverPaper = key >= 'a';
    const int mode = toupper(key);
    bool ok = trial(mode == 'S' || mode == 'A', mode == 'A' || mode == 'B');
    logSerial.printf("A4INK done key=%c ok=%d\n", key, int(ok));
    if (!ok) break;
    ++runs;
    last = millis();
    while (millis()-last < 1200) { display.controllerIdle(); delay(5); }
  }
  heap_caps_free(blank);
}
}
