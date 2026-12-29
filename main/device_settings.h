#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>

namespace evener {
enum class Theme : uint8_t { SnowCrash=1, DiamondAge };

struct Appearance {
    uint8_t id=uint8_t(Theme::SnowCrash);
    bool valid() const { return id<=uint8_t(Theme::DiamondAge); }
    Theme theme() const { return id==uint8_t(Theme::DiamondAge) ? Theme::DiamondAge : Theme::SnowCrash; }
    bool operator==(const Appearance&) const = default;
};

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

// 255 denotes an empty SettingsUpdates slot, including untouched night levels.
constexpr uint8_t refreshOff = 254;
#if FREEINK_DEVICE_EEGO_A4
constexpr uint8_t refreshOptions[] = {0, 1, 3, 5, 10, 20};
#else
constexpr uint8_t refreshOptions[] = {0, 1, 3, 5, 10, 20, refreshOff};
#endif

// Keep day levels in the device record. Night has its own frontlight
// blend so a late adjustment cannot change the next morning's light.
struct DisplaySettings {
    uint8_t interval = 0, night = 0, brightness = 255, warmth = 85;
    bool operator==(const DisplaySettings&) const = default;

    bool valid() const {
        if (night>1 || warmth>100 || (brightness>100 && (night || brightness!=255))) return false;
        for (auto choice : refreshOptions) if (interval==choice) return true;
        return false;
    }

    void toggle(const DeviceSettings& day) {
        if (brightness==255) {
            brightness = std::min(15,(day.brightness+2)/3);
            warmth = std::max(warmth,day.warmth);
        }
        night = !night;
    }

    DeviceSettings active(DeviceSettings day) const {
        if (night) {
            day.brightness = brightness;
            day.warmth = warmth;
        }
        return day;
    }
};
static_assert(sizeof(DisplaySettings)==4);

// Each edit is a complete preference record. The display publishes the latest
// one without waiting for the worker's flash lease or an earlier save.
template<class Settings>
class SettingsUpdates {
    static constexpr Settings empty{255};
    std::atomic<Settings> pending{empty};
    std::atomic<bool> saveFailed{false};
public:
    bool request(Settings settings) {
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

bool applySettings(DeviceSettings settings, uint8_t interval);
bool enterStandby(uint64_t activity);
bool loadSettings(DeviceSettings& settings, DisplaySettings& display, Appearance& appearance);
bool requestSettingsSave(const Appearance& appearance);
bool requestSettingsSave(const DeviceSettings& settings);
bool requestSettingsSave(const DisplaySettings& display);
}
