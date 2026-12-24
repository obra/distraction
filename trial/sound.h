#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <sodium.h>
#include <string>
#include <string_view>

namespace evener {
enum class TrialAction { None, Probe, Pair, Open, Down, Up };

// USB can request one on-screen listen. A probe never submits a Hub claim.
class TrialInput {
public:
    TrialAction feed(char c) {
        if (c != '\n') {
            if (used < sizeof(line)) line[used++] = c;
            return TrialAction::None;
        }
        std::string_view request(line, used);
        used = 0;
        if (request == "probe") return TrialAction::Probe;
        if (request == "pair") return TrialAction::Pair;
        if (request == "open") return TrialAction::Open;
        if (request == "down") return TrialAction::Down;
        if (request == "up") return TrialAction::Up;
        return TrialAction::None;
    }
private:
    char line[6];
    size_t used = 0;
};

struct SoundLevels {
    unsigned frames = 0, clipped = 0;
    int left = 0, right = 0;
    void add(const int32_t* slots, size_t count) {
        frames += count;
        for (size_t i = 0; i < count; ++i) {
            int sample = slots[i*2] >> 12;
            int reference = slots[i*2+1] >> 12;
            left = std::max(left, std::abs(sample));
            right = std::max(right, std::abs(reference));
            if (sample < INT16_MIN || sample > INT16_MAX) ++clipped;
        }
    }
};

// The USB operator can compare the full code without logging the code itself.
inline std::string trialDigest(std::string_view value) {
    unsigned char digest[crypto_hash_sha256_BYTES];
    crypto_hash_sha256(digest, reinterpret_cast<const unsigned char*>(value.data()), value.size());
    char text[2*sizeof(digest)+1];
    return sodium_bin2hex(text, sizeof(text), digest, sizeof(digest));
}
}
