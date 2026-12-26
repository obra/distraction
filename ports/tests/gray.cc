#include "a4_refresh.h"
#include <algorithm>
#include <cassert>
#include <vector>

int main() {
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
    // The portrait rows are byte columns in the rotated frame.
    // Only the selected strip should receive a non-hold code.
    for (int band=1;band<=6;++band) {
        uint8_t high[96],low[96];
        std::fill_n(high,96,0xaa);
        std::fill_n(low,96,0x55);
        a4::grayBand=band;
        assert(a4::readingDrive(true,true)==(band>=4));
        if (band>1) {
            for (int reg=0;reg<=4;++reg) {
                auto record=a4::graySample(reg);
                int duration=0;
                for (int i=1;i<=4;++i) duration+=record[i]&63;
                assert(duration==(band==6 ? 22 : band%2 ? 17 : 24));
                if (reg==2 || reg==3) assert(record[1]==(0x40|(duration==24 ? 18 : 12)));
                if (reg==3) assert(record[2]==(0x80|5));
                if (reg==4) assert(record[1]==(0x80|duration));
            }
        }
        a4::holdOtherBands(high,low);
        for (int x=0;x<96;++x) {
            assert(high[x]==(x/16+1==band ? 0xaa : 0));
            assert(low[x]==(x/16+1==band ? 0x55 : 0));
        }
    }
}
