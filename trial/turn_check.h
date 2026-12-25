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
    bool pending = false;
    std::atomic<unsigned> index{0};
public:
    static constexpr unsigned rested = 56, total = rested + 321;
    unsigned number() const { return index; }
    uint32_t pressTime() const { return started.load(); }
    bool baseline() const {
        return index && index <= rested && (index%4 == 1 || index%4 == 0);
    }
    void stop() {
        interrupted.store(true);
        pending = false;
    }
    void request(int64_t idle) {
        if (interrupted.load() || pending || index == total ||
            idle < (index < rested ? 1200000 : 80000)) return;
        ++index;
        pending = true;
        requested.store(index%2 ? -1 : 1);
    }
    void sample(bool& up, bool& down, bool blocked, uint32_t now) {
        if (up || down) interrupted.store(true);
        if (interrupted.load() || blocked) {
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
        return pending && !interrupted.load() && step == (index%2 ? -1 : 1);
    }
    void displayed() { pending = false; }
};
inline TurnCheck turns;
}
