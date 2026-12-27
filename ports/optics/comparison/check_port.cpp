// Compare the port against the reader's original per-pixel plans, including
// pages replaced before the finishing pass can run.
#define EEGO_A4_PREDICT 1
#include "a4_progressive.h"
#include "A4DirectGray.h"
#include <cassert>
#include <cstdio>
#include <random>

using Plane = std::array<uint8_t,a4::bytes>;
struct Masks {
    Plane white{}, middle{}, erasing{};
};

int main() {
    static freeink::A4DirectGray panel;
    static a4::Pigment pigment;
    static Plane base, edge;
    static Masks original, port;
    a4::Reading reference;
    reference.configure(a4::Waveform::DirectGray,&pigment);
    panel.start();
    original.white.fill(255);
    port.white.fill(255);
    std::minstd_rand random(481);
    unsigned passes=0;
    for (int page=0;page<96;++page) {
        for (unsigned i=0;i<base.size();++i) {
            if (page%5==3 && i%7) continue;
            base[i]=page%9==1 ? 255 : random();
            edge[i]=page%9==1 ? 0 : page%9==2 ? 255 : random() & random();
        }
        a4::History previous{original.white.data(),original.middle.data(),original.erasing.data()};
        freeink::A4DirectGray::History history{port.white.data(),port.middle.data(),port.erasing.data()};
        for (bool finish:{false,true}) {
            if (finish && (page%3==0 || !panel.pending)) continue;
            ++passes;
            reference.refining=finish;
            uint32_t remaining=0;
            for (unsigned at=0;at<base.size();at+=4) {
                auto expected=reference.plan({base.data(),edge.data()},previous,at);
                auto bits=panel.plan({base.data(),edge.data()},history,at,finish);
                assert(expected.high==bits.high && expected.low==bits.low);
                remaining|=expected.erasing | (~expected.white & ~expected.middle);
                std::memcpy(previous.white+at,&expected.white,4);
                std::memcpy(previous.middle+at,&expected.middle,4);
                std::memcpy(previous.erasing+at,&expected.erasing,4);
            }
            reference.pending=!finish && remaining;
            if (!finish) reference.presented({base.data(),edge.data()},false);
            panel.commit({base.data(),edge.data()},history,finish);
            assert(reference.pending==panel.pending);
            assert(original.white==port.white && original.middle==port.middle && original.erasing==port.erasing);
            for (int i=0;i<4;++i) assert(panel.level[i]==pigment.level[i]);
            for (int i=0;i<2;++i) assert(panel.edgeAge[i]==pigment.edgeAge[i]);
        }
    }
    std::printf("%u passes, %u pixel transitions agree\n",passes,passes*8*a4::bytes);
}
