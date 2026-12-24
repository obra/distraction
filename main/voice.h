#pragma once
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace evener {
enum class SpeechFailure { Busy, Pairing, Unavailable, Rejected, Unknown };
inline SpeechFailure speechFailure(int status) {
    switch (status) {
        case 429: return SpeechFailure::Busy;
        case 401: case 403: return SpeechFailure::Pairing;
        case 503: return SpeechFailure::Unavailable;
        case 400: case 413: case 415: return SpeechFailure::Rejected;
        default: return SpeechFailure::Unknown;
    }
}

// Require a release before arming, then two consecutive down samples on
// the conversation page. A held key must never start another take.
class TalkKey {
public:
    bool press(bool down, bool enabled) {
        if (!down || !enabled) {
            armed = !down;
            pending = false;
        } else if (armed) {
            if (pending) {
                armed = false;
                return true;
            }
            pending = true;
        }
        return false;
    }
private:
    bool armed = false, pending = false;
};

inline int16_t microphoneSample(int32_t slot) {
    return std::clamp<int>(slot >> 12, INT16_MIN, INT16_MAX);
}

inline void voiceSamples(const int32_t* slots, int16_t* samples, size_t frames) {
    for (size_t i = 0; i < frames; ++i) samples[i] = microphoneSample(slots[2*i]);
}

// The DMA callback owns the write position. Publish only complete stereo
// blocks, already converted to the mono PCM consumed by the Hub.
class VoiceTake {
public:
    VoiceTake(int16_t* pcm, size_t limit) : pcm(pcm), limit(limit) {}
    void receive(const int32_t* slots, size_t bytes) {
        const size_t at = written.load(std::memory_order_relaxed);
        if (at == limit || failed()) return;
        constexpr size_t stereo = 2*sizeof(int32_t);
        if (!slots || !bytes || bytes % stereo || bytes/stereo > limit-at) {
            invalid = true;
            return;
        }
        voiceSamples(slots, pcm+at, bytes/stereo);
        written.store(at+bytes/stereo, std::memory_order_release);
    }
    size_t count() const { return written.load(std::memory_order_acquire); }
    bool failed() const { return invalid.load(std::memory_order_relaxed); }
private:
    int16_t* pcm;
    const size_t limit;
    std::atomic<size_t> written{0};
    std::atomic<bool> invalid{false};
};
}
