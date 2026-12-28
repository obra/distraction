#pragma once
#include "reader.h"
#include "wire.h"
#include <chrono>
#include <future>
#include <thread>

// In the read-only simulators the command panel can follow Hub notifications
// without tying up the foreground reader or changing its cancellation policy.
class LivePanel {
    std::atomic<bool> open{false};
    std::future<void> worker;
    std::unique_ptr<evener::Reader> feed;
    std::shared_ptr<const evener::Reading> seen;
public:
    ~LivePanel() {
        open=false;
        if (worker.valid()) worker.wait();
    }

    bool update(const evener::Wire& wire,evener::Reader& reader,bool visible) {
        using namespace std::chrono;
        using namespace evener;
        if (!visible || !wire.readOnly() || !reader.view()->canFollowLive()) {
            open=false;
            if (worker.valid() && worker.wait_for(0ms)==std::future_status::ready) {
                worker.get();
                feed.reset();
            }
            return false;
        }
        if (!open) {
            if (worker.valid()) {
                if (worker.wait_for(0ms)!=std::future_status::ready) return false;
                worker.get();
            }
            feed=std::make_unique<Reader>(wire,nullptr,nullptr,Follow::All);
            feed->start(wire.liveHub);
            seen=feed->view();
            open=true;
            worker=std::async(std::launch::async,[this] {
                while (open) {
                    auto now=steady_clock::now().time_since_epoch();
                    feed->work(true,duration_cast<milliseconds>(now).count());
                    std::this_thread::sleep_for(100ms);
                }
            });
        }
        auto batch=feed->view();
        if (batch==seen || batch->busy || !batch->problem.empty()) return false;
        seen=batch;
        return reader.updateLive(*batch);
    }
};
