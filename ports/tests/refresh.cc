#include "a4_refresh.h"
#include <cassert>
#include <vector>

int main() {
    // Expand one bank to a drive history for each pixel transition.
    for (bool gray:{false,true}) {
        for (unsigned reg=0;reg<5;++reg) {
            auto row=a4::transition(gray,reg);
            assert(row[0]==1 && row[5]==1 && row[6]==1);
            std::vector<unsigned> phases;
            for (unsigned n=1;n<=4;++n)
                phases.insert(phases.end(),row[n]&63,row[n]>>6);
            for (unsigned n=7;n<row.size();++n) assert(row[n]==0);
            assert(phases.size()==(gray ? 22 : a4::monoFrames));
            for (size_t n=0;n<phases.size();++n) {
                unsigned drive=0;
                if (!gray) {
                    if (reg==2) drive=2;
                    if (reg==3 || reg==4) drive=1;
                } else {
                    if (reg==4) drive=2;
                    if (reg==2 || reg==3) {
                        if (n<12) drive=1;
                        else if (reg==3 && n<17) drive=2;
                    }
                }
                assert(phases[n]==drive);
            }
        }
    }
    // A scheduled clean must actually erase retained ink, even for a
    // pixel with the same starting and ending shade. Verify each phase
    // of the single pass, including a separate final darkening of text.
    for (unsigned reg=0;reg<5;++reg) {
        auto row=a4::cleanGray(reg);
        std::vector<unsigned> levels;
        for (unsigned n=1;n<=4;++n)
            levels.insert(levels.end(),row[n]&63,row[n]>>6);
        assert(levels.size()==45);
        for (size_t n=0;n<levels.size();++n) {
            unsigned level=0;
            if (reg==4) level=n<12 ? 1 : n>=14 && n<28 ? 2 : 0;
            if (reg==2 || reg==3) {
                if (n<12) level=2;
                if (n>=28) level=reg==3 && n>=40 ? 2 : 1;
            }
            assert(levels[n]==level);
        }
    }
    // All combinations of previous, target, and edge pixels. Codes
    // 00, 01, 10 and 11 select hold, gray, black and white respectively.
    for (int previous=0;previous<3;++previous) {
        for (int next=0;next<3;++next) {
            for (int bit=0;bit<32;++bit) {
                uint32_t mask=1u<<bit;
                auto code=a4::grayTransition(next==2 ? ~mask : ~0u,next==1 ? mask : 0u,
                                            previous==0 ? ~0u : ~mask,previous==1 ? mask : 0u);
                unsigned expected=next==2 ? 2 : next==previous ? 0 : next==1 ? 1 : 3;
                assert(code.high==(expected&2 ? mask : 0u));
                assert(code.low==(expected&1 ? mask : 0u));
                assert(code.white==(next==0 ? ~0u : ~mask));
            }
        }
    }
    struct Wire {
        std::vector<uint8_t> sent;
        int packets=0;
        void writeBytes(const uint8_t* bytes,size_t n) {
            assert(n && n<=4092);
            ++packets;
            sent.insert(sent.end(),bytes,bytes+n);
        }
    } wire;
    a4::Rows rows;
    std::vector<uint8_t> expected;
    for (int y=551;y>=-48;--y) {
        uint8_t line[96];
        for (int x=0;x<96;++x) line[x]=y<0 ? 255 : uint8_t(13*y+x);
        rows.write(wire,line,96);
        expected.insert(expected.end(),line,line+96);
    }
    rows.finish(wire);
    assert(wire.packets==15 && wire.sent==expected);
}
