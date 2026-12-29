#pragma once
#include <cstdint>
#if FREEINK_DEVICE_EEGO_A4 && (defined(EEGO_A4_PREDICT) || !defined(ESP_PLATFORM))
#define EEGO_A4_TURN_SETTINGS 1
#include "a4_turns.h"
#endif

namespace pocketboard {
enum class Key { None, Up, Down, Left, Right, Confirm, Back, Power, Tap, Slide, Release, Both, Drag, Place, SwipeLeft, SwipeRight, SwipeUp, SwipeDown };

#if !FREEINK_DEVICE_X4
struct PageTurns {
    static constexpr unsigned capacity=32;
    uint32_t directions=0;
    unsigned count=0;
    bool forward(unsigned i) const { return directions & (1u<<i); }
};
#endif

struct Input {
    Key key = Key::None;
    int x = 0, y = 0;
#if !FREEINK_DEVICE_X4
    PageTurns turns{};
#endif
    int releaseX = -1, releaseY = -1;
};

bool begin();
bool card();
Input poll();
void clear();
void pixel(int x, int y, bool black);
#if FREEINK_DEVICE_EEGO_A4
#ifdef EEGO_A4_TURN_SETTINGS
bool setPageTurns(a4::Turns settings);
void invertReadingPage();
#endif
void capturePages(bool enabled);
bool idleForBooks();
bool interruptLookahead();
#ifdef EEGO_A4_PICTURE_CHECK
unsigned stagedTurns();
#endif
void keepGraySession();
#ifdef EEGO_A4_PROGRESSIVE
void refinePage();
#endif
#if defined(EEGO_A4_OPTICS) || defined(EEGO_A4_PREDICT)
bool stageGrayPage();
#ifdef EEGO_A4_PREDICT
bool canStage();
#endif
bool wakeGrayPage();
#endif
void pagePixels(const uint8_t* base,const uint8_t* mask,int first,int y,int rows);
#endif
void present(bool full,int interval=10,void (*prepare)(void*)=nullptr,void* context=nullptr,bool reading=false);
void light(int percent, int warmth=50);
#ifdef EEGO_A4_OPTICS
bool measureLight(int percent,int warmth);
#endif
void sleep();
void powerOffDisplay();
}
