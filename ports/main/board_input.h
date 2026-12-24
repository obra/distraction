#pragma once
#include "board.h"
#include <algorithm>
#include <cstdint>

namespace pocketboard {
// The panel scans landscape rows MSB first, with a zero bit for black ink.
inline void ink(uint8_t* frame, int width, int height, int x, int y, bool black) {
    if (x<0 || x>=width || y<0 || y>=height) return;
    auto& cell = frame[(width-1-x)*(height/8)+y/8];
    auto mask = 0x80 >> (y%8);
    if (black) cell &= ~mask;
    else cell |= mask;
}

// The X4 front keys and side keys use separate 12-bit resistor ladders.
// A simultaneous press or ADC error must never become a confirmation.
inline Key ladder(int front, int side) {
    if (front<0 || side<0) return Key::None;
    if (side<=3900) {
        if (front<=3900) return Key::None;
        return side>1120 ? Key::Up : Key::Down;
    }
    if (front>3900) return Key::None;
    if (front>3100) return Key::Back;
    if (front>2090) return Key::Confirm;
    if (front>750) return Key::Left;
    return Key::Right;
}

class Press {
    Key pending = Key::None;
    uint32_t since = 0;
    bool held = false;
public:
    Key update(Key current, uint32_t now) {
        if (current != pending) {
            pending = current;
            since = now;
        }
        if (now-since<20) return Key::None;
        if (current==Key::None) held = false;
        if (held || current==Key::None) return Key::None;
        held = true;
        return current;
    }
};

// The A4 sends a separate capacitive Back key in the touch stream. Rotate
// the GSL coordinates and crop its inactive border using FreeInk calibration.
inline Input glass(int x, int y) {
    x &= 0xfff;
    y &= 0xfff;
    if (x==0x3a0 && y==0x20) return {Key::Back};
    if (x>=920 || (x==0 && y==0)) return {};
    int row = (920-x)*767/920;
    int column = 551-std::min(y,680)*551/680;
    return {Key::Tap,551-std::clamp(column-28,0,525)*551/525,std::max(0,row-12)};
}
}
