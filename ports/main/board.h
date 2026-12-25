#pragma once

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
void present(bool full,int interval=10);
void light(int percent, int warmth=50);
void sleep();
void powerOffDisplay();
}
