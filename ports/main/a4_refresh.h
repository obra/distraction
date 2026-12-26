#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace a4 {
// The shortest clean monochrome sample on the test A4. Gray edges
// require a longer two-polarity pulse, so their timing stays independent.
constexpr uint8_t monoFrames=12;
constexpr uint8_t grayBlack=12, grayLift=5, grayFrames=grayBlack+grayLift;
#ifdef EEGO_A4_COMPARE_DURATIONS
// Each band is exposed separately. Hold the other four rows steady
// during this comparison, including their unchanged black dots.
inline uint8_t bandFrames=0;
#endif

// UC8279C register 0x20 is VCOM. The next four select the transition
// identified by the two data planes. The high bits select drive polarity.
// Drive black for the duration measured on this panel, then lift the
// edges with the same five white frames. White clearing can run through
// both phases. Keep the grayscale timing independent of mono experiments.
constexpr std::array<uint8_t,49> transition(bool gray,unsigned index,uint8_t frames=monoFrames) {
    constexpr uint8_t black=0x40, white=0x80;
    uint8_t first=grayFrames,second=0;
    if (gray) {
        if (index==4) first=white|grayFrames;
        if (index==2 || index==3) {
            first=black|grayBlack;
            second=index==2 ? grayLift : white|grayLift;
        }
    } else {
        // Re-drive held black so retained and fresh dots match in pictures.
        first=frames;
        if (index==2) first=white|frames;
        if (index==3 || index==4) first=black|frames;
    }
    return {1,first,second,0,0,1,1};
}

#ifdef EEGO_A4_GRAY_CHECK
// Recondition the entire page in one drive. Charge each pixel in the
// opposite direction, allow two frames to settle and finish the paper
// white before drawing the text. The last phase only lifts gray edges.
constexpr std::array<uint8_t,49> cleanGray(unsigned index) {
    constexpr uint8_t black=0x40, white=0x80;
    if (index==4) return {1,black|12,2,white|14,grayFrames,1,1};
    if (index==2) return {1,white|12,16,grayFrames|black,0,1,1};
    if (index==3) return {1,white|12,16,grayBlack|black,grayLift|white,1,1};
    return {1,28+grayFrames,0,0,0,1,1};
}

// Row 1 is never overwritten. Rows 2/3 use standard cleanup and rows
// 4/5 use the single-pass cleanup. Even rows 2 and 4 are the 24-frame
// reference, odd rows 3 and 5 use 17 frames, and row 6 uses 22.
inline int grayBand=0;
inline void holdOtherBands(uint8_t* high,uint8_t* low) {
    if (!grayBand) return;
    for (int i=0;i<96;++i)
        if (i/16+1!=grayBand) high[i]=low[i]=0;
}
inline std::array<uint8_t,49> graySample(unsigned index) {
    if (grayBand==2 || grayBand==4) {
        if (index==4) return {1,0x80|24,0,0,0,1,1};
        if (index==3) return {1,0x40|18,0x80|5,1,0,1,1};
        if (index==2) return {1,0x40|18,6,0,0,1,1};
        return {1,24,0,0,0,1,1};
    }
    auto record=transition(true,index);
    if (grayBand==6) {
        // Add five erase frames without altering the gray edge pulse.
        if (index==2 || index==3) record[3]=5;
        else record[1]=uint8_t((record[1]&0xc0)|22);
    }
    return record;
}
#endif

// Only the comparison strips use a single-pass gray clear. Full-page
// reading uses the SDK inversion, redraw and ink reinforcement.
inline bool readingDrive(bool gray,bool full) {
#ifdef EEGO_A4_GRAY_CHECK
    if (grayBand>=4) return true;
#endif
    return !gray || !full;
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

inline void loadTransitions(auto& bus,bool gray,[[maybe_unused]] bool clean=false) {
    for (unsigned i=0;i<5;++i) {
        auto record=transition(gray,i);
#ifdef EEGO_A4_GRAY_CHECK
        if (gray && grayBand) record=clean ? cleanGray(i) : graySample(i);
#endif
#ifdef EEGO_A4_COMPARE_DURATIONS
        if (!gray && bandFrames) record=transition(false,i==4 ? 1 : i,bandFrames);
#endif
        bus.cmdData(0x20+i,record.data(),record.size());
    }
}
}
