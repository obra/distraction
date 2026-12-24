#pragma once
#include "archive.h"
#include "wire.h"
#include <deque>

namespace evener {
// Each step is one interruptible HTTP operation. Foreground requests take
// priority and retries use the same cursor or conditional read decisions.
class EditionSync {
public:
    void start();
    bool running() const { return phase != Idle; }
    void step(Archive& cache, const Wire& wire, const Hub& server,
              const std::atomic<bool>& stop, const std::string& held);
    std::string error;
    bool revoked = false, conflict = false;
private:
    enum Phase { Idle, Identity, Reads, Subscriptions, Unread, Topics, Stars, Recent, Details, Images, Plan, Bodies };
    Phase phase = Idle, resume = Idle, afterDetails = Idle, afterReads = Subscriptions;
    std::deque<std::string> cached;
    std::string cursor;
    std::set<std::string> seen;
    std::deque<std::string> queue;
    std::vector<Post> candidates;
    size_t position = 0, topicSlot = 1, topics = 0;
    std::set<std::string> topicSources;
#if !FREEINK_DEVICE_X4
    std::set<std::string> imageVersions;
    std::deque<std::pair<std::string,uint64_t>> images, extraImages;
    unsigned downloaded = 0, hits = 0;
    bool imageTurn = false;
    void selectImage(const Archive& cache, const Section& item);
    void includeImages(const Archive& cache, const Paper& page, size_t count);
    void reportImages() const;
#endif
    bool changed = false, citations = false;
    void include(const std::string& id);
    bool plan(Archive& cache, const std::string& held);
    void fail(const char* message);
};
}
