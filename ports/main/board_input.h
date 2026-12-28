#pragma once
#include "board.h"
#include "../../main/reading_drawer.h"
#include <algorithm>
#include <cstdint>
#include <cmath>

namespace pocketboard {
// The panel scans landscape rows MSB first, with a zero bit for black ink.
inline void ink(uint8_t* frame, int width, int height, int x, int y, bool black) {
    if (x<0 || x>=width || y<0 || y>=height) return;
    auto& cell = frame[(width-1-x)*(height/8)+y/8];
    auto mask = 0x80 >> (y%8);
    if (black) cell &= ~mask;
    else cell |= mask;
}

// Portrait book pages become landscape controller rows. Both masks have
// the same geometry, but ink clears a bit and the gray overlay sets it.
inline void rotateMask(uint8_t* plane,const uint8_t* mask,int first,int y,int rows,bool black=false) {
    constexpr int width=552,height=768;
    rows=std::min({rows,height-first,height-y});
    for (int i=0;i<rows;++i) {
        auto row=mask+(first+i)*(width/8);
        auto out=plane+(y+i)/8;
        uint8_t dot=128>>((y+i)%8);
        for (int x=0;x<width;x+=8) {
            unsigned bits=row[x/8];
            while (bits) {
                int nativeRow=width-8-x+__builtin_ctz(bits);
                auto& cell=out[nativeRow*(height/8)];
                if (black) cell&=~dot;
                else cell|=dot;
                bits&=bits-1;
            }
        }
    }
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
    void cancel() { if (pending!=Key::None) held=true; }

    Key update(Key current, uint32_t now) {
        if (current != pending) {
            pending = current;
            since = now;
        }
        // Two depressed keys never constitute a release. Suppress either
        // remaining key until the reader has let go of both.
        if (current==Key::Both) held=true;
        if (now-since<20) return Key::None;
        if (current==Key::None) held = false;
        if (held || current==Key::None) return Key::None;
        held = true;
        return current;
    }
};

#if !FREEINK_DEVICE_X4
// Preserve direction changes at page boundaries. One word holds at least
// a second of presses even at the debounce limit. Ignore overflow until drain.
class PageKeys {
    Press press;
    Input pending;
public:
    Key ordinary(Key key,uint32_t now) { return press.update(key,now); }

    void sample(Key key,uint32_t now) {
        auto event=press.update(key,now);
        if (event!=Key::Up && event!=Key::Down) return;
        auto& turns=pending.turns;
        if (turns.count==PageTurns::capacity) return;
        if (!turns.count) pending.key=event;
        if (event==Key::Down) turns.directions|=1u<<turns.count;
        ++turns.count;
    }

    bool queued() const { return pending.turns.count!=0; }

    Input take() {
        auto result=pending;
        pending={};
        return result;
    }

    void cancel() {
        press.cancel();
        pending={};
    }
};
#endif

// Wait for lift before committing a tap. An edge gesture owns the contact
// until release even if the finger strays into a link or reverses direction.
class Contact {
    Input start;
    bool down=false, sliding=false, sideways=false, vertical=false, cancelled=false;
    Key swipe=Key::None;
public:
    bool touching() const { return down || cancelled; }

    Input update(int fingers,Input point) {
        if (!fingers) {
            auto event=sliding ? Input{Key::Release,start.x,start.y} : cancelled ? Input{} :
                       (sideways || vertical) ? Input{swipe,start.x,start.y} : start;
            if (sliding && !cancelled) {
                event.releaseX=start.releaseX;
                event.releaseY=start.releaseY;
            }
            if (!cancelled && swipe!=Key::None && (sideways || vertical)) {
                if (sideways || swipe==Key::Place) event.releaseX=start.releaseX;
                event.releaseY=start.releaseY;
            }
            *this={};
            return event;
        }
        if (fingers!=1 || point.key==Key::None || (down && point.key!=Key::Tap)) cancelled=true;
        if (cancelled) return {};
        if (!down) {
            start=point;
            down=true;
            if (point.key==Key::Back) {
                cancelled=true;
                return point;
            }
        }
        int dy=start.y-point.y, dx=std::abs(start.x-point.x);
        if (!sliding && !sideways && !vertical) {
            if (std::abs(dy)<24 && dx<24) return {};
            bool edge=start.x<44 || start.x>=508;
            sliding=edge && std::abs(dy)>dx;
            sideways=(!edge || start.y>=686) && start.y>=66 && dx>std::abs(dy);
            vertical=!edge && std::abs(dy)>=dx;
            if (!sliding && !sideways && !vertical) {
                cancelled=true;
                return {};
            }
        }
        if (sliding) {
            // The outer letters share the light strips. Retain the stroke
            // for the keyboard, which commits a capital only on lift.
            start.releaseX=point.x;
            start.releaseY=point.y;
            return {Key::Slide,start.x,dy};
        }
        // Decide on lift. A short drag or a swipe pulled back over a link
        // must neither turn the page nor activate the link.
        // Diagonal movement is useful on a two-axis surface only.
        swipe=std::max(dx,std::abs(dy))>=24 ? Key::Place : Key::None;
        start.releaseX=point.x;
        start.releaseY=point.y;
        if (vertical) {
            if (std::abs(dy)>=24 && std::abs(dy)>=2*dx) swipe=Key::Drag;
            auto pull=books::pull(552,768,start.x,start.y,point.x-start.x,-dy);
            if (pull==books::Pull::Up) swipe=Key::SwipeUp;
            if (pull==books::Pull::Down) swipe=Key::SwipeDown;
        } else if (dx>=24 && dx>=2*std::abs(dy)) {
            swipe=dx<80 || start.y>=686 ? Key::Drag :
                  point.x<start.x ? Key::SwipeLeft : Key::SwipeRight;
        }
        return {};
    }
};

struct Light {
    int warm, cool;
};

// The LM3630A banks use an exponential curve. Split light output, then
// convert each share to register codes using the FreeInk transfer function.
inline Light mix(int brightness,int warmth) {
    if (brightness<=0) return {};
    int level=std::min(brightness,100)*255/100;
    auto share=[level](int percent) {
        if (percent<=0) return 0;
        float code=level-5.8f*std::log(percent/100.0f)/std::log(0.85f);
        return code<4 ? 0 : int(code+0.5f);
    };
    Light result{share(warmth),share(100-warmth)};
    if (!result.warm || !result.cool) {
        result={};
        (warmth>=50 ? result.warm : result.cool)=std::max(4,level);
    }
    return result;
}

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
