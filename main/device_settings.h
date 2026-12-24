#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>

namespace evener {
struct Frontlight {
    unsigned cool, warm;
};

constexpr uint8_t sleepOptions[] = {1, 5, 10, 30, 0};

struct DeviceSettings {
    uint8_t brightness = 2, warmth = 0, sleepMinutes = 0, feedback = 1;
    bool operator==(const DeviceSettings&) const = default;

    bool valid() const {
        if (brightness > 100 || warmth > 100 || feedback > 1) return false;
        for (auto choice : sleepOptions) if (sleepMinutes == choice) return true;
        return false;
    }

    constexpr Frontlight light() const {
        // Match the Plus board's 10% PWM ceiling and Frontlight::ApplyOutput
        // blend. The midpoint uses both channels at the requested brightness.
        unsigned duty = 1023 * std::min<int>(brightness, 100) * 10 / 10000;
        int mix = std::min<int>(warmth, 100);
        return {duty * std::min(100, 2*(100-mix)) / 100,
                duty * std::min(100, 2*mix) / 100};
    }
};
static_assert(sizeof(DeviceSettings) == 4);

// Each edit is a complete preference record. The display publishes the latest
// one without waiting for the worker's flash lease or an earlier save.
class SettingsUpdates {
    static constexpr DeviceSettings empty{255};
    std::atomic<DeviceSettings> pending{empty};
    std::atomic<bool> saveFailed{false};
public:
    bool request(DeviceSettings settings) {
        if (!settings.valid()) return false;
        pending.store(settings);
        return true;
    }

    template<class Save>
    void flush(Save save) {
        auto settings = pending.exchange(empty);
        if (settings != empty) saveFailed = !save(settings);
    }

    bool failed() const { return saveFailed.load(); }
};

struct IdleTimer {
    uint64_t lastBusy = 0;
    bool expired(unsigned minutes, uint64_t activity, uint64_t now, bool busy) {
        if (busy) lastBusy = now;
        auto last = std::max(lastBusy, activity);
        return minutes && now >= last && now-last >= minutes*60000000ULL;
    }
};

bool applySettings(DeviceSettings settings);
bool enterStandby(uint64_t activity);
bool loadSettings(DeviceSettings& settings);
bool requestSettingsSave(const DeviceSettings& settings);
}
