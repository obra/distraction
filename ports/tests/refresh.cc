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
            assert(phases.size()==(gray ? 24 : a4::monoFrames));
            for (size_t n=0;n<phases.size();++n) {
                unsigned drive=0;
                if (!gray) {
                    if (reg==2) drive=2;
                    if (reg==3 || reg==4) drive=1;
                } else {
                    if (reg==4) drive=2;
                    if (reg==2 || reg==3) {
                        if (n<18) drive=1;
                        else if (reg==3 && n<23) drive=2;
                    }
                }
                assert(phases[n]==drive);
            }
        }
    }
    // On a retiring letter, reproduce the halved black-pause-white
    // sequence. Hold the surrounding white, including frame padding.
    for (bool whole:{false,true}) {
        for (unsigned reg=0;reg<5;++reg) {
            auto row=a4::grayTurn(reg,whole);
            std::vector<unsigned> phases;
            for (unsigned n=1;n<=4;++n)
                phases.insert(phases.end(),row[n]&63,row[n]>>6);
            assert(phases.size()==(whole ? 31 : 26));
            for (unsigned n=0;n<phases.size();++n) {
                unsigned expected=0;
                if (reg==4) expected=n<12 ? 1 : n>=14 && n<26 ? 2 : 0;
                else if (reg==2 || reg==3) {
                    if (whole) expected=n<12 ? 2 : n<14 ? 0 : n<26 ? 1 : reg==3 ? 2 : 0;
                    else expected=n<18 ? 1 : n<23 && reg==3 ? 2 : 0;
                }
                assert(phases[n]==expected);
            }
        }
    }
    // Scheduled gray clears use the SDK sequence even between reading
    // pages. Mono can clear with the shorter two-polarity bank.
    assert(!a4::readingDrive(true,true));
    assert(a4::readingDrive(false,true));
    assert(a4::readingDrive(true,false));
    assert(a4::readingDrive(false,false));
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
#ifdef EEGO_A4_INK_CHECK
    a4::wholePage=true;
    for (auto previous:{0u,0x55555555u,~0u}) {
        auto code=a4::grayTransition(0xccccccccu,0x33333333u,previous,~previous);
        assert(code.high==0xccccccccu && code.low==~0u);
        code=a4::grayTransition(0x44444444u,0x33333333u,previous,~previous);
        assert(code.high==0xccccccccu && code.low==0x77777777u);
    }
    a4::wholePage=false;
#endif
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
