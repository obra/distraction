#pragma once

namespace a4 {
enum class Waveform { Standard, ShortInk, GrayEdges, WideStart };

struct Turns {
    Waveform waveform=Waveform::Standard;
    bool manual=false;

    bool due(int changes,int interval,bool grayReading) const {
        return !(manual && grayReading) && changes>=interval-1;
    }
};
}
