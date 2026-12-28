#include "board_input.h"
#include "usb_touch.h"
#include <algorithm>
#include <cassert>
#include <vector>

using namespace pocketboard;

int main() {
    std::vector<uint8_t> marks(552*768/8), plane(marks.size());
    marks[66*69]=0x80;
    marks[67*69+68]=1;
    marks[68*69]=0xff;
    rotateMask(plane.data(),marks.data(),66,55,2);
    assert(plane[551*96+6]==1 && plane[7]==0x80);
    assert(std::count_if(plane.begin(),plane.end(),[](auto b){return b!=0;})==2);
    // Compare the block copy with individual portrait pixels, including
    // clipped and shifted page-preview rows, in both panel polarities.
    for (bool black:{false,true}) {
        for (size_t i=0;i<marks.size();++i) marks[i]=uint8_t(i*11+i/31);
        std::fill(plane.begin(),plane.end(),black ? 255 : 0);
        auto reference=plane;
        for (int i=0;i<687;++i)
            for (int x=0;x<552;++x)
                if (marks[(i+81)*69+x/8] & (128>>(x%8))) ink(reference.data(),552,768,x,i+53,black);
        rotateMask(plane.data(),marks.data(),81,53,700,black);
        assert(plane==reference);
    }
    UsbTouch usb;
    auto feed=[&](std::string_view bytes) {
        Input result;
        for (char c:bytes) result=usb.take(c,27);
        return result;
    };
    assert(feed("tap 27 55").key==Key::None);
    Input corner=feed("1 767\n");
    assert(corner.key==Key::Tap && corner.x==551 && corner.y==767);
    for (auto line:{"tap 26 1 2\n","tap 27 552 1\n","tap 27 1 768\n","tap 27 -1 0\n",
                    "tap 27 3 4x\n","tap 27 0\n","tap 27 9999999999999999999999999999999tap 27 3 4\n"})
        assert(feed(line).key==Key::None);
    assert(feed("tap 27 0 0\n").key==Key::Tap);
    for (auto [w,h] : {std::pair{552,768},std::pair{480,800}}) {
        std::vector<unsigned char> bits(w*h/8,0xff);
        ink(bits.data(),w,h,-1,0,true);
        ink(bits.data(),w,h,0,h,true);
        ink(bits.data(),w,h,w,0,true);
        ink(bits.data(),w,h,0,-1,true);
        assert(std::all_of(bits.begin(),bits.end(),[](int v) { return v == 255; }));
        ink(bits.data(),w,h,w-1,0,true);
        ink(bits.data(),w,h,0,h-1,true);
        assert(bits.front()==0x7f && bits.back()==0xfe);
        ink(bits.data(),w,h,w-1,0,false);
        assert(bits.front()==0xff);
        for (int x=0; x<w; ++x)
            for (int y=0; y<h; ++y) ink(bits.data(),w,h,x,y,true);
        assert(std::all_of(bits.begin(),bits.end(),[](int v) { return v == 0; }));
    }
    assert(ladder(4095,4095)==Key::None);
    assert(ladder(3600,4095)==Key::Back);
    assert(ladder(2900,4095)==Key::Confirm);
    assert(ladder(1800,4095)==Key::Left);
    assert(ladder(40,4095)==Key::Right);
    assert(ladder(4095,3100)==Key::Up);
    assert(ladder(4095,50)==Key::Down);
    assert(ladder(2800,500)==Key::None);
    assert(ladder(-1,4095)==Key::None);
    Press press;
    assert(press.update(Key::None,0)==Key::None);
    assert(press.update(Key::Right,12)==Key::None);
    assert(press.update(Key::Confirm,17)==Key::None);
    assert(press.update(Key::Confirm,47)==Key::Confirm);
    assert(press.update(Key::Confirm,527)==Key::None);
    assert(press.update(Key::None,537)==Key::None);
    assert(press.update(Key::None,567)==Key::None);
    assert(press.update(Key::Confirm,598)==Key::None);
    assert(press.update(Key::Confirm,628)==Key::Confirm);
    PageKeys keys;
    auto sample=[&](Key key,uint32_t start,unsigned ms) {
        for (unsigned i=0;i<ms;i+=5) keys.sample(key,start+i);
    };
    sample(Key::Down,0,15);
    sample(Key::None,15,30);
    assert(!keys.take().turns.count);
    sample(Key::Down,45,25);
    sample(Key::None,70,15);
    sample(Key::Down,85,500);
    auto held=keys.take();
    assert(held.key==Key::Down && held.turns.count==1);
    sample(Key::Down,585,80);
    assert(!keys.take().turns.count);
    sample(Key::Both,665,30);
    sample(Key::Down,695,30);
    assert(!keys.take().turns.count);
    sample(Key::None,725,25);
    for (unsigned i=0;i<8;++i) {
        sample(i%2 ? Key::Down : Key::Up,750+60*i,30);
        sample(Key::None,780+60*i,30);
    }
    assert(keys.queued());
    auto burst=keys.take();
    assert(!keys.queued());
    assert(burst.key==Key::Up && burst.turns.count==8);
    for (unsigned i=0;i<8;++i) assert(burst.turns.forward(i)==bool(i%2));
    assert(!keys.take().turns.count);
    sample(Key::Power,1230,35);
    assert(!keys.take().turns.count);
    sample(Key::None,1265,30);
    sample(Key::Up,1295,10);
    keys.cancel();
    sample(Key::Up,1305,110);
    assert(!keys.take().turns.count);
    sample(Key::None,1415,30);
    for (unsigned i=0;i<40;++i) {
        sample(Key::Down,1445+60*i,30);
        sample(Key::None,1475+60*i,30);
    }
    assert(keys.take().turns.count==32);
    assert(keys.ordinary(Key::Both,3900)==Key::None);
    assert(keys.ordinary(Key::Both,3930)==Key::None);
    assert(keys.ordinary(Key::Up,3940)==Key::None);
    assert(keys.ordinary(Key::Up,3970)==Key::None);
    Contact touch;
    assert(touch.update(1,{Key::Tap,540,480}).key==Key::None);
    assert(touch.update(1,{Key::Tap,538,473}).key==Key::None);
    auto tap=touch.update(0,{});
    assert(tap.key==Key::Tap && tap.x==540 && tap.y==480);
    assert(touch.update(0,{}).key==Key::None);
    touch.update(1,{Key::Tap,5,405});
    auto swipe=touch.update(1,{Key::Tap,22,271});
    assert(swipe.key==Key::Slide && swipe.x==5 && swipe.y==134);
    assert(touch.update(1,{Key::Tap,50,430}).y==-25);
    assert(touch.update(0,{}).key==Key::Release);
    touch.update(1,{Key::Tap,510,250});
    touch.update(2,{});
    touch.update(1,{Key::Tap,510,140});
    assert(touch.touching());
    assert(touch.update(0,{}).key==Key::None);
    assert(!touch.touching());
    touch.update(1,{Key::Tap,220,250});
    touch.update(1,{Key::Tap,220,150});
    auto vertical=touch.update(0,{});
    assert(vertical.key==Key::Drag && vertical.releaseX==-1 && vertical.releaseY==150 && vertical.y==250);
    touch.update(1,{Key::Tap,5,330});
    touch.update(1,{Key::Tap,85,335});
    assert(touch.update(0,{}).key==Key::None);
    auto drag=[&](int x,int y) {
        assert(touch.update(1,{Key::Tap,270,300}).key==Key::None);
        assert(touch.update(1,{Key::Tap,x,y}).key==Key::None);
        assert(touch.touching());
        auto lifted=touch.update(0,{});
        assert(!touch.touching());
        assert(touch.update(0,{}).key==Key::None);
        return lifted.key;
    };
    assert(drag(260,487)==Key::SwipeDown);
    touch.update(1,{Key::Tap,276,710});
    touch.update(1,{Key::Tap,262,470});
    assert(touch.update(0,{}).key==Key::SwipeUp);
    touch.update(1,{Key::Tap,276,710});
    touch.update(1,{Key::Tap,262,470});
    touch.update(1,{Key::Tap,276,710});
    assert(touch.update(0,{}).key==Key::None);
    assert(drag(85,312)==Key::SwipeLeft);
    assert(drag(405,301)==Key::SwipeRight);
    touch.update(1,{Key::Tap,270,300});
    touch.update(1,{Key::Tap,245,286});
    touch.update(1,{Key::Tap,110,285});
    assert(touch.update(0,{}).key==Key::SwipeLeft);
    assert(drag(130,182)==Key::Place);
    assert(drag(301,304)==Key::Drag);
    touch.update(1,{Key::Tap,44,731});
    touch.update(1,{Key::Tap,509,733});
    auto seek=touch.update(0,{});
    assert(seek.key==Key::Drag && seek.x==44 && seek.releaseX==509);
    touch.update(1,{Key::Tap,90,172});
    touch.update(1,{Key::Tap,376,172});
    auto lamp=touch.update(0,{});
    assert(lamp.key==Key::SwipeRight && lamp.releaseX==376);
    for (auto last:{Input{Key::Tap,271,300},Input{Key::Back}}) {
        touch.update(1,{Key::Tap,270,300});
        touch.update(1,{Key::Tap,120,315});
        touch.update(1,last);
        assert(touch.update(0,{}).key==Key::None);
    }
    touch.update(1,{Key::Tap,270,300});
    touch.update(1,{Key::Tap,120,310});
    touch.update(2,{});
    assert(touch.update(0,{}).key==Key::None);
    assert(touch.update(1,{Key::Back}).key==Key::Back);
    assert(touch.update(1,{Key::Back}).key==Key::None);
    assert(touch.update(0,{}).key==Key::None);
    assert(!mix(0,50).warm && !mix(0,50).cool);
    assert(mix(100,0).cool==255 && mix(100,0).warm==0);
    assert(mix(100,100).cool==0 && mix(100,100).warm==255);
    for (int level=1;level<=100;++level) {
        auto light=mix(level,50);
        assert(light.cool>=4 || light.warm>=4);
        if (level>12) assert(light.warm==light.cool);
        assert(mix(level,80).warm>=mix(level,80).cool);
    }
    assert(glass(0,0).key==Key::None);
    assert(glass(0x03a0,0x1020).key==Key::Back);
    auto middle = glass(0x11cc,340);
    assert(middle.key==Key::Tap && middle.x>248 && middle.x<305 && middle.y>340 && middle.y<397);
    auto left = glass(919,0), right = glass(1,680);
    assert(left.key==Key::Tap && left.x>=0 && left.x<4 && left.y==0);
    assert(right.key==Key::Tap && right.x==551 && right.y<768 && right.y>740);
}
