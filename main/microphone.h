#pragma once
#include "driver/i2s_std.h"
#include <atomic>

namespace evener {
class VoiceTake;
class Microphone {
public:
    static constexpr size_t frames = 160;
    using Block = int32_t[frames * 2];
    ~Microphone();
    static bool prepare(const std::atomic<bool>& cancelled);
    bool open(const std::atomic<bool>& cancelled, VoiceTake* take = nullptr);
    bool pause();
    bool start();
    bool read(Block& slots);

private:
    i2s_chan_handle_t channel = nullptr;
    bool enabled = false;
    std::atomic<bool> overflow{false};
};
}
