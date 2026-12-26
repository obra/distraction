#pragma once
#include <cstdint>

namespace pocketboard {
enum class Key { None, Up, Down, Left, Right, Confirm, Back, Power, Tap, Slide, Release };

struct Input {
    Key key = Key::None;
    int x = 0, y = 0;
};

bool begin();
bool card();
Input poll();
void clear();
void pixel(int x, int y, bool black);
#if FREEINK_DEVICE_EEGO_A4
void keepGraySession();
void pagePixels(const uint8_t* base,const uint8_t* mask,int first,int y,int rows);
#endif
void present(bool full,int interval=10,void (*prepare)(void*)=nullptr,void* context=nullptr);
void light(int percent, int warmth=50);
void sleep();
void powerOffDisplay();
}
