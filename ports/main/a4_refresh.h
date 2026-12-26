#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace a4 {
// The shortest clean monochrome sample on the test A4. Gray edges
// require a longer two-polarity pulse, so their timing stays independent.
constexpr uint8_t monoFrames=12;
#ifdef EEGO_A4_COMPARE_DURATIONS
// Each band is exposed separately. Hold the other four rows steady
// during this comparison, including their unchanged black dots.
inline uint8_t bandFrames=0;
#endif

// UC8279C register 0x20 is VCOM. The next four select the transition
// identified by the two data planes. The high bits select drive polarity.
// Use one group with a common end time. Gray3 keeps the SDK's 18 black
// frames followed by five white frames for a new gray pixel. White needs
// 24 frames. No pulse extends past it, so omit the remaining holds.
constexpr std::array<uint8_t,49> transition(bool gray,unsigned index,uint8_t frames=monoFrames) {
    constexpr uint8_t black=0x40, white=0x80;
    uint8_t first=24,second=0,last=0;
    if (gray) {
        if (index==4) first=white|24;
        if (index==2 || index==3) {
            first=black|18;
            second=index==2 ? 6 : white|5;
            last=index==2 ? 0 : 1;
        }
    } else {
        // Re-drive held black so retained and fresh dots match in pictures.
        first=frames;
        if (index==2) first=white|frames;
        if (index==3 || index==4) first=black|frames;
    }
    return {1,first,second,last,0,1,1};
}

// Combine 32 Gray3 pixels at a time. History uses independent white
// and edge masks. A black target gets fresh ink even over old black.
struct GrayCode { uint32_t high,low,white; };
constexpr GrayCode grayTransition(uint32_t base,uint32_t edge,uint32_t wasWhite,uint32_t wasGray) {
    uint32_t white=base & ~edge;
    uint32_t clear=white & ~wasWhite;
    return {clear | ~(white | edge),clear | (edge & ~wasGray),white};
}

inline uint32_t word(const uint8_t* data) {
    uint32_t bits;
    std::memcpy(&bits,data,sizeof(bits));
    return bits;
}

// Each SPI transaction uses a 4092-byte DMA buffer. Combine whole scan
// lines without modifying the scan direction, polarity or padding.
class Rows {
    uint8_t chunk[96*40];
    unsigned used=0;
public:
    void finish(auto& bus) {
        if (used) bus.writeBytes(chunk,used);
        used=0;
    }
    void write(auto& bus,const uint8_t* data,unsigned width) {
        if (used+width>sizeof(chunk)) finish(bus);
        std::memcpy(chunk+used,data,width);
        used+=width;
    }
};

inline void loadTransitions(auto& bus,bool gray) {
    for (unsigned i=0;i<5;++i) {
        auto record=transition(gray,i);
#ifdef EEGO_A4_COMPARE_DURATIONS
        if (!gray && bandFrames) record=transition(false,i==4 ? 1 : i,bandFrames);
#endif
        bus.cmdData(0x20+i,record.data(),record.size());
    }
}
}
