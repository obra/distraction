#pragma once
#include <atomic>
#include <cstdint>

namespace evener {
// UI requests one press at a time. Only the power task samples the key,
// so both paths include the real expander polling and debounce cadence.
class TurnCheck {
    std::atomic<int> requested{0};
    std::atomic<uint32_t> started{0};
    std::atomic<bool> interrupted{false};
    int held = 0;  // Power task only
    int64_t requestedAt = 0;
    std::atomic<unsigned> index{0};
public:
    static constexpr unsigned rested = 56, total = rested + 321;
    unsigned number() const { return index; }
    uint32_t pressTime() const { return started.load(); }
    bool baseline() const {
        const auto n = number();
        return !interrupted.load() && n && n <= rested && (n%4 == 1 || n%4 == 0);
    }
    bool stopped() const { return interrupted.load(); }
    void stop() {
        interrupted.store(true);
        requestedAt = 0;
    }
    void request(int64_t idle) {
        // Never retry a missed press. Its inclusion would skew the timings.
        if (requestedAt && idle-requestedAt >= 2000000) stop();
        if (stopped() || requestedAt || index == total ||
            idle < (index < rested ? 1200000 : 80000)) return;
        ++index;
        requestedAt = idle;
        requested.store(index%2 ? -1 : 1);
    }
    void sample(bool& up, bool& down, bool blocked, uint32_t now) {
        if (up || down || blocked) interrupted.store(true);
        if (stopped()) {
            held = 0;
            return;
        }
        if (int direction = requested.exchange(0)) {
            held = direction;
            started.store(now);
        }
        if (now - started.load() >= 80000) held = 0;
        up = held > 0;
        down = held < 0;
    }
    bool accept(int step) {
        return requestedAt && !stopped() && step == (index%2 ? -1 : 1);
    }
    void displayed() { requestedAt = 0; }
    bool reference(int64_t idle) const {
        return index == total && !requestedAt && !stopped() && idle >= 45000000;
    }
};
inline TurnCheck turns;
}
