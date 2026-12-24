#pragma once
#include "draft.h"
#include "screen.h"
#include "setup_sound.h"
#include <SDL.h>
#include <future>

namespace evener {
class Input {
public:
    Desktop ui;
    Wire speech{};
    std::string started;
    std::vector<int16_t> chirp, phrase;
    void setup(Action action);
    std::string invitation();
    void compose(const Conversation& chat);
    void closeDraft();
    void send(Wire wire, Hub hub);
    void key(const SDL_Event& event);
    void talk();
    void release();
    void cancel();
    void focusLost();
    bool update(const Hub& hub);
    bool replayDone() const { return !phrase.empty() && pcm.size() == phrase.size()*2; }
private:
    Draft draft;
    ChirpDecoder decoder{};
    SDL_AudioDeviceID mic = 0, speaker = 0;
    uint64_t began = 0;
    std::string pcm;
    size_t previewed = 0;
    std::future<Json> caption;
    bool final = false, cancelled = false;
    std::future<std::pair<Draft, Delivery>> receipt;
    bool openMic(int rate);
    void stopAudio();
    void syncText();
    void save();
};
}
