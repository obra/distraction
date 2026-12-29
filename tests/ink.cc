#include "paper.h"
#include "panel_pixels.h"
#include "../trial/turn_check.h"
#include "volume_key.h"
#include "touch_edges.h"
#include "plus_touch.h"
#include "waveforms/my_waveform_du.h"
#include <cassert>
#include <cstdio>

using namespace evener;

static void frontDots() {
    plus_hal_detail::TouchEdges<> queue;
    auto press=[&](int x,int y,bool blocked=false) {
        auto p=plusContact(x,y,313,1215);
        return queue.Sample(true,p.valid,p.x,p.y,false,blocked,10).accepted;
    };
    auto release=[&] { queue.Sample(false,false,0,0,true,false,20); };
    plus_hal_detail::TouchEdge event;
    release();
    for (int x:{100,200,300}) {
        assert(press(x,1600));
        assert(!press(x,1600) && !press(300,1600));
        assert(queue.Pop(&event,30) && event.x==x && event.y==1600);
        assert(!queue.Pop(&event,30));
        release();
    }
    assert(!press(150,1600) && !press(200,1600));
    release();
    assert(!press(300,1569));
    release();
    assert(!press(100,1600,true) && !press(100,1600));
    release();
    assert(press(300,1600));
    queue.Invalidate();
    assert(!queue.Pop(&event,30) && !press(300,1600));
    release();
    assert(press(313,1215) && !press(300,1600));
    assert(queue.Pop(&event,30) && event.x==313 && event.y==1215);
    assert(!queue.Pop(&event,30));
}

static void directGray() {
    for (int bits=0; bits<256; ++bits) {
        uint8_t ink=bits, mono[4];
        expandPanel(&ink,mono,1);
        for (int mask=0; mask<256; ++mask) {
            uint8_t edge=mask, day[4], night[4];
            expandPanel(&ink,day,1,&edge,false);
            expandPanel(&ink,night,1,&edge,true);
            for (int x=0; x<8; ++x) {
                int bit=128>>x, shift=(x%2)*4;
                int solid=(bits&bit) ? 0 : 15;
                assert(((mono[x/2]>>shift)&15)==solid);
                assert(((day[x/2]>>shift)&15)==((mask&bit) ? 8 : solid));
                assert(((night[x/2]>>shift)&15)==((mask&bit) ? 7 : solid));
            }
        }
    }
    // A partial gray edge must not schedule the monochrome white pass.
    uint8_t gray=0x78, white=0xff;
    assert(erasedPaper(&gray,&white,1)==0);
    assert(erasedPaper(&white,&gray,1)==0);
    PanelRefresh paper;
    paper.presented(1000,100,false,false);
    assert(!paper.settle(300000));
    assert(paper.clean(100,2));
}

int main() {
    directGray();
    frontDots();
    assert(panelMillivolts(0, 0) == 0 && panelMillivolts(49, 0) == 0);
    assert(panelMillivolts(50, 0) == 500 && panelMillivolts(120, 0x38) == 1200);
    assert(panelMillivolts(94, 0x39) == 3500 && panelMillivolts(95, 0x39) == 0);
    assert(panelMillivolts(255, 255) == 0);
    // All paper gets the same two white pulses. The three trailing
    // phases hold every pixel, including previously white paper.
    assert(whitePass.size() == 5*64);
    for (int frame = 0; frame < 5; ++frame) {
        for (int to = 0; to < 16; ++to) {
            for (int from = 0; from < 16; ++from) {
                int shift = 6 - 2 * (from % 4);
                int drive = (whitePass[frame*64 + to*4 + from/4] >> shift) & 3;
                if (frame < 2 && (from == 0 || from == 15) && to == 15) {
                    assert(drive == 2);
                    assert(drive == ((my_du_25_0_data[8+frame][to][0] >> 6) & 3));
                } else assert(drive == 0);
            }
        }
    }
    for (unsigned a = 0; a <= 255; ++a) {
        for (unsigned b = 0; b <= 255; ++b) {
            uint8_t before = a, after = b;
            bool left = !(a & 15) && (b & 15) == 15;
            bool right = !(a >> 4) && b >> 4 == 15;
            assert(erasedPaper(&before, &after, 1) == 500u * (left + right));
        }
    }
    // Drive the board's key state machine, including a wrapping trial clock.
    TurnCheck run;
    plus_hal_detail::VolumeKeyState volume;
    unsigned baseline = 0;
    int64_t now = UINT32_MAX - 100000;
    for (unsigned n = 1; n <= TurnCheck::total; ++n) {
        int step = 0;
        for (int i = 0; i < 10; ++i, now += 20000) {
            if (i == 3) {
                run.request(n <= TurnCheck::rested ? 1199999 : 79999);
                assert(run.number() == n-1);
                run.request(1200000);
                assert(run.number() == n);
                baseline += run.baseline();
            }
            bool up = false, down = false;
            run.sample(up, down, false, now);
            const auto delta = volume.Sample(up, down, false, 0, now);
            if (delta) {
                assert(!step && run.accept(delta) && i == 5);
                step = delta;
                assert(uint32_t(now) - run.pressTime() == 40000);
            }
        }
        assert(step == (n%2 ? -1 : 1));
        assert(!run.reference(45000000));
        run.displayed();
        assert(!run.reference(44999999));
        assert(run.reference(45000000) == (n == TurnCheck::total));
    }
    run.request(1200000);
    assert(run.number() == TurnCheck::total && baseline == TurnCheck::rested/2);
    run.stop();
    assert(!run.reference(45000000));
    TurnCheck takeover;
    takeover.request(1200000);
    bool up = true, down = false;
    takeover.sample(up, down, false, 100);
    assert(up && !down && !takeover.accept(-1));

    TurnCheck locked;
    locked.request(1200000);
    up = down = false;
    locked.sample(up,down,true,100);
    locked.sample(up,down,false,200);
    assert(!up && !down && !locked.accept(-1) && !locked.baseline());
    TurnCheck takeoverDuringScan;
    takeoverDuringScan.request(1200000);
    assert(takeoverDuringScan.accept(-1) && takeoverDuringScan.baseline());
    takeoverDuringScan.sample(up,down,true,250);
    assert(takeoverDuringScan.stopped() && !takeoverDuringScan.baseline());
    TurnCheck missed;
    missed.request(1200000);
    missed.sample(up,down,false,100);
    assert(down);
    missed.request(3200000);
    assert(!missed.accept(-1) && !missed.baseline());

    PageKeys keys;
    assert(!keys.pressed(true, false, PageKeys::previous, 0, 0));
    assert(!keys.pressed(false, false, PageKeys::previous, 0, 20000));
    assert(!keys.pressed(false, false, PageKeys::previous, 0, 60000));
    assert(keys.pressed(true, false, PageKeys::previous, 0, 80000));
    assert(!keys.pressed(true, false, PageKeys::previous, 0, 100000));
    // Chords, a direction with no page, a missed poll and a lock invalidate the hint.
    auto press = [&](bool up, bool down, uint8_t mask, uint32_t epoch, int64_t elapsed) {
        PageKeys reader;
        assert(!reader.pressed(false, false, mask, 1, 0));
        assert(!reader.pressed(false, false, mask, 1, 40000));
        return reader.pressed(up, down, mask, epoch, elapsed);
    };
    assert(press(false, true, PageKeys::next, 1, 60000));
    assert(!press(true, true, 3, 1, 60000));
    assert(!press(false, true, PageKeys::previous, 1, 60000));
    assert(!press(false, true, PageKeys::next, 1, 170000));
    assert(!press(false, true, PageKeys::next, 2, 60000));
    assert(!press(false, true, 0, 1, 60000));

    PanelRefresh paper;
    paper.primed(100);
    assert(!paper.expired(40100) && paper.expired(150100));
    assert(!paper.settle(150100));  // A canceled key cannot generate a scan.
    paper.primed(200000);
    paper.presented(240000, 30, false);
    assert(!paper.expired(350000) && paper.settle(490000));
    paper.presented(500000, 0, true);
    paper.presented(0, 100, false);
    assert(!paper.settle(249999));
    paper.presented(200000, 50, false);
    assert(!paper.settle(250000));
    assert(paper.settle(450000));
    assert(!paper.settle(500000));
    assert(paper.deadline() == 850000 && paper.expired(850000));
    paper.presented(1000000, 200, false);
    assert(!paper.settle(1700000));
    paper.presented(2000000, 200, false);
    paper.presented(2100000, 0, true);
    assert(!paper.settle(2300000));
    for (int page = 0; page < 4; ++page) {
        assert(!paper.clean(100));
        paper.presented(3000000 + page*1000000, 100, false);
    }
    assert(paper.clean(100));
    assert(!paper.clean(1));
    paper.presented(23000000, 1, false);
    assert(!paper.settle(23250000));
    paper.presented(24000000, 100, true);
    assert(!paper.clean(100));
    for (int n = 0; n < 7; ++n) {
        assert(!paper.clean(15));
        paper.presented(25000000 + n*1000000, 15, false);
    }
    assert(paper.clean(15));
    assert(!paper.clean(1));
    // Count visible changes, including very small updates. A manual clear
    // starts a fresh cycle, and the adaptive policy remains available.
    for (unsigned interval : {1u, 3u, 8u, 20u, 255u}) {
        paper.presented(0,0,true);
        for (int cycle=0; cycle<2; ++cycle) {
            for (unsigned step=1; step<interval; ++step) {
                auto amount = step%2 ? 500 : 0;
                assert(!paper.clean(amount,interval));
                paper.presented(0,amount,false);
            }
            assert(paper.clean(0,interval));
            paper.presented(0,0,true);
        }
    }
    paper.presented(0,450,false);
    assert(paper.clean(10,0) && !paper.clean(10,10));
    paper.presented(0,0,true);
    assert(!paper.clean(10,0));
    for (bool mono : {true,false}) {
        for (int n=0; n<600; ++n) {
            assert(!paper.clean(750,refreshOff));
            paper.presented(n*1000000LL,750,false,mono);
        }
        assert(paper.clean(750,0) && paper.clean(750,20));
        paper.presented(600000000,0,true);
        assert(!paper.clean(10,0) && !paper.clean(10,20));
    }
    puts("Plus ink checks passed");
}
