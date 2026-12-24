#pragma once
#include <string>
#include <string_view>
extern "C" {
#include "chirp.h"
}

namespace evener {
std::string takeInvitation(ChirpDecoder& decoder);

class ModeReply {
public:
    bool feed(std::string_view bytes);
    bool failed() const { return error; }
private:
    char line[96];
    size_t used = 0;
    bool error = false;
};

class SetupSound {
public:
    SetupSound() { chirp_reset(&decoder); }
    std::string feed(const int32_t* slots, size_t frames);
#ifdef EVENER_SOUND_TRIAL
    const ChirpDecoder& progress() const { return decoder; }
#endif
private:
    ChirpDecoder decoder;
    int previous = 0, phase = 0;
};
}
