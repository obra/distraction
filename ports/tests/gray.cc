#include "a4_refresh.h"
#include <algorithm>
#include <cassert>

int main() {
    // The portrait rows are byte columns in the rotated frame.
    // Only the selected strip should receive a non-hold code.
    for (int band=1;band<=6;++band) {
        uint8_t high[96],low[96];
        std::fill_n(high,96,0xaa);
        std::fill_n(low,96,0x55);
        a4::grayBand=band;
        if (band>1) {
            for (int reg=0;reg<=4;++reg) {
                auto record=a4::graySample(reg);
                int duration=0;
                for (int i=1;i<=4;++i) duration+=record[i]&63;
                assert(duration==(band==6 ? 22 : band%2 ? 17 : 24));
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
