#pragma once
#include <atomic>
#include <functional>
#ifdef ESP_PLATFORM
#include <pthread.h>
#else
#include <future>
#endif

namespace evener {
// The owner collects a completed read before launching another. Allocate
// a network-sized stack on the ESP and report allocation failure to the UI.
template<class T> class ReadJob {
#ifdef ESP_PLATFORM
    pthread_t thread{};
    bool started = false;
    std::atomic<bool> done{false};
    std::function<T()> run;
    T result{};
public:
    ~ReadJob() { if (started) pthread_join(thread,nullptr); }
    bool valid() const { return started; }
    bool ready() const { return started && done; }
    bool start(std::function<T()> work) {
        if (started) return false;
        pthread_attr_t attr;
        if (pthread_attr_init(&attr)!=0) return false;
        run = std::move(work);
        done = false;
        auto execute=[](void* context)->void* {
            auto& job=*static_cast<ReadJob*>(context);
            job.result = job.run();
            job.done = true;
            return nullptr;
        };
        started = pthread_attr_setstacksize(&attr,16384)==0 && pthread_create(&thread,&attr,execute,this)==0;
        pthread_attr_destroy(&attr);
        if (!started) run = {};
        return started;
    }
    T get() {
        pthread_join(thread,nullptr);
        started = false;
        run = {};
        return std::move(result);
    }
#else
    std::future<T> job;
public:
    bool valid() const { return job.valid(); }
    bool ready() const { return valid() && job.wait_for(std::chrono::seconds(0))==std::future_status::ready; }
    void wait_for(std::chrono::milliseconds duration) const { job.wait_for(duration); }
    bool start(std::function<T()> work) {
        if (valid()) return false;
        job=std::async(std::launch::async,std::move(work));
        return true;
    }
    T get() { return job.get(); }
#endif
};
}
