#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace evener {
// The controller reports a nine-bit code in 10 mV units. Use FreeInk's
// measured range for this board and fall back to the vendor default outside it.
constexpr unsigned panelMillivolts(uint8_t low, uint8_t high) {
    const unsigned mv = (low | ((high & 1u) << 8)) * 10;
    return mv >= 500 && mv <= 3500 ? mv : 0;
}

// The Plus needs white conditioning even where paper stayed white.
// Drive white at the start, then hold for three phases as in the vendor
// cleanup cycle. Ending the scan on a white pulse can gray the whole panel.
// EPDiy indexes a phase by destination row and two bits per source level.
alignas(4) inline constexpr auto whitePass = [] {
    std::array<uint8_t, 5 * 64> phases{};
    for (int frame = 0; frame < 2; ++frame) {
        phases[frame*64 + 15*4] = 2 << 6;     // Black to white
        phases[frame*64 + 15*4 + 3] = 2;      // White to white
    }
    return phases;
}();

// Estimate the erased fraction in thousandths. Sample both pixels in one
// packed byte per 37, so the sample walks across the 608-byte scanlines.
// Only the scheduling decision is sampled. The waveform uses every pixel.
inline unsigned erasedPaper(const uint8_t* before, const uint8_t* after, size_t bytes) {
    unsigned erased = 0, sampled = 0;
    for (size_t i = 0; i < bytes; i += 37) {
        const auto white = after[i] & ~before[i];
        erased += (white & 15) == 15;
        erased += (white >> 4) == 15;
        sampled += 2;
    }
    return sampled ? erased * 1000 / sampled : 0;
}

// Owned by the display worker. A superseding frame replaces both deadlines.
// A full clean is part of a substantial frame change, never an idle event.
class PanelRefresh {
    static constexpr unsigned substantial = 10;
    // The Plus also grays under repeated small changes. Bound the number
    // of scans as well as the estimated area of ink erased.
    static constexpr unsigned cleanAfter = 450;
    unsigned erased = 0, scans = 0;
    int64_t settleAt = 0, releaseAt = 0;
public:
    bool clean(unsigned amount, uint8_t interval = 0) const {
        if (interval) return scans+1 >= interval;
        return amount >= substantial && (erased + amount >= cleanAfter || scans >= 7);
    }

    void presented(int64_t now, unsigned amount, bool full) {
        if (full) {
            erased = scans = 0;
        } else {
            if (erased < cleanAfter) erased += amount;
            if (scans < UINT8_MAX) ++scans;
        }
        settleAt = !full && amount >= substantial ? now + 250000 : 0;
        releaseAt = now + 650000;
    }

    int64_t deadline() const { return settleAt ? settleAt : releaseAt; }

    bool settle(int64_t now) {
        if (!settleAt || now < settleAt) return false;
        settleAt = 0;
        return now < releaseAt;
    }

    bool expired(int64_t now) const { return now >= releaseAt; }
};
}
