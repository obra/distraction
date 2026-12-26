#pragma once
#include <array>
#include <cstdint>
#include <cstring>

namespace a4 {
// The shortest clean monochrome sample on the test A4. Gray edges
// require a longer two-polarity pulse, so their timing stays independent.
constexpr uint8_t monoFrames=12;
#ifdef EEGO_A4_PANEL_CHECK
inline bool compareGrayBase=false;
#endif
#ifdef EEGO_A4_COMPARE_DURATIONS
// Each band is exposed separately. Hold the other four rows steady
// during this comparison, including their unchanged black dots.
inline uint8_t bandFrames=0;
#endif

// UC8279C register 0x20 is VCOM. The next four select the transition
// identified by the two data planes. The high bits select drive polarity.
// Keep the SDK's 18 black frames and five white frames for new gray
// edges. The longest active pulse clears white for 24 frames.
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

// Use the A4 half-duration clear on ink turning white. An edge
// keeps its normal black and white phases on a selective turn.
// The full-page comparison also conditions the background and ink.
#ifdef EEGO_A4_INK_CHECK
inline bool wholePage=false;
#else
inline constexpr bool wholePage=false;
#endif
constexpr std::array<uint8_t,49> grayTurn(unsigned index,bool whole) {
    constexpr uint8_t black=0x40, white=0x80;
    if (index==4) return {1,black|12,2,white|12,uint8_t(whole ? 5 : 0),1,1};
    if (index==2 || index==3) {
        if (whole) return {1,white|12,2,black|12,uint8_t(index==3 ? white|5 : 5),1,1};
        if (index==3) return {1,black|18,white|5,3,0,1,1};
        return {1,black|18,8,0,0,1,1};
    }
    return {1,uint8_t(whole ? 31 : 26),0,0,0,1,1};
}

#ifdef EEGO_A4_GRAY_CHECK
constexpr uint8_t grayBlack=12, grayLift=5, grayFrames=grayBlack+grayLift;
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
    if (grayBand==2 || grayBand==4) return transition(true,index);
    uint8_t tail=grayBand==6 ? 5 : 0;
    uint8_t frames=grayFrames+tail;
    if (index==4) return {1,uint8_t(0x80|frames),0,0,0,1,1};
    if (index==2 || index==3) {
        uint8_t lift=index==2 ? grayLift : 0x80|grayLift;
        return {1,0x40|grayBlack,lift,tail,0,1,1};
    }
    return {1,frames,0,0,0,1,1};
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
constexpr GrayCode grayTransition(uint32_t base,uint32_t edge,uint32_t wasWhite,uint32_t wasGray,bool whole=wholePage) {
    uint32_t white=base & ~edge;
    if (whole) return {~edge,white | edge,white};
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
        auto record=gray ? grayTurn(i,wholePage) : transition(false,i);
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
