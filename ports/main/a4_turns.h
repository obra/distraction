#pragma once

namespace a4 {
enum class Waveform {
    Standard, ShortInk, GrayEdges, WideStart, Steady, SoftStart, DirectGray, DirectBlack,
    DarkText, DeepInk, DarkDeep
};

constexpr bool darkText(Waveform mode) {
    return mode==Waveform::DarkText || mode==Waveform::DarkDeep;
}

constexpr bool deepInk(Waveform mode) {
    return mode==Waveform::DeepInk || mode==Waveform::DarkDeep;
}

struct Turns {
    Waveform waveform=Waveform::DirectGray;
    bool manual=false;

    bool due(int changes,int interval,bool grayReading) const {
        return interval>0 && !(manual && grayReading) && changes>=interval-1;
    }
};
}
