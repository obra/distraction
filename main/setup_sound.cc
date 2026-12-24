#include "setup_sound.h"
#include "voice.h"
#include <algorithm>
#include <sodium.h>
#ifdef ESP_PLATFORM
#include "esp_rom_crc.h"
#else
#include <zlib.h>
#endif

extern "C" uint32_t pairing_crc(const uint8_t* bytes, size_t length) {
#ifdef ESP_PLATFORM
    return esp_rom_crc32_le(0, bytes, length);
#else
    return crc32(0, bytes, length);
#endif
}

namespace evener {
// Responses from the Plus audio chip can span several UART reads.
bool ModeReply::feed(std::string_view bytes) {
    bool ready = false;
    for (char c : bytes) {
        if (c != '\r' && c != '\n') {
            if (used < sizeof(line)) line[used++] = c;
            continue;
        }
        std::string_view reply(line, used);
        used = 0;
        if (reply.size() == sizeof(line)) continue;
        if (reply.find("ERROR") != reply.npos || reply.find("FAIL") != reply.npos) error = true;
        constexpr std::string_view mode = "SET MODE 1";
        auto at = reply.find(mode);
        if (at != reply.npos && (at + mode.size() == reply.size() || reply[at + mode.size()] == ' '))
            ready = true;
    }
    return ready && !error;
}

std::string takeInvitation(ChirpDecoder& decoder) {
    if (!chirp_complete(&decoder)) return {};
    std::string text(2*decoder.length+1, 0);
    sodium_bin2hex(text.data(), text.size(), decoder.bytes, decoder.length);
    text.pop_back();
    chirp_reset(&decoder);
    return "EVENER-INVITE1:" + text;
}

std::string SetupSound::feed(const int32_t* slots, size_t frames) {
    // The left slot carries the mic. The right slot is the speaker reference.
    // Interpolate 160 input samples to 441 decoder samples, retaining fractional
    // timing between DMA reads so the decoder's symbol boundaries stay aligned.
    int16_t samples[128];
    size_t count = 0;
    for (size_t i = 0; i < frames; ++i) {
        int current = microphoneSample(slots[2*i]);
        while (phase < 441) {
            samples[count++] = previous + (current - previous) * phase / 441;
            if (count == std::size(samples)) {
                chirp_feed(&decoder, samples, count);
                count = 0;
            }
            phase += 160;
        }
        previous = current;
        phase -= 441;
    }
    chirp_feed(&decoder, samples, count);
    return takeInvitation(decoder);
}
}
