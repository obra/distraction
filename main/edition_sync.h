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
    enum Phase { Idle, Identity, Reads, Topics, Subscriptions, Unread, Stars, Recent, EndPage, Review, Details, Images, Plan, Bodies };
    Phase phase = Idle, resume = Idle, afterDetails = Idle, afterReads = Idle;
    uint64_t reviewed = 0;
    Phase stream = Idle;
    bool full = false;
    std::string cursor;
    std::set<std::string> seen;
    std::deque<std::string> queue;
    std::vector<Post> candidates;
    Archive::Evictions victims;
    struct Topic {
        size_t slot;
        uint64_t id;
        std::string version;
        bool checked = false;
    };
    std::vector<Topic> sections;
    size_t sectionBytes = Wire::sectionReplyBytes;
    size_t position = 0, topics = 0;
    std::set<std::string> topicSources;
#if !FREEINK_DEVICE_X4
    std::set<std::string> imageVersions;
    using ImageRef = std::pair<std::string,uint64_t>;
    std::multimap<size_t,ImageRef> images;
    std::deque<ImageRef> extraImages;
    unsigned downloaded = 0, hits = 0;
    bool imageTurn = false;
    void selectImage(const Archive& cache, const Section& item, size_t rank);
    void reportImages() const;
#endif
    bool changed = false;
    void include(const std::string& id);
    void includePage(const Archive& cache, const Paper& page);
    bool makeRoom(Archive& cache, const Post& post, const std::string& held);
    void finishBatch();
    void fail(const char* message);
};
}
