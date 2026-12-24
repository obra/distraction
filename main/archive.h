#pragma once
#include "edition.h"
#include <functional>
#include <map>
#include <set>

namespace evener {
struct Post {
    std::string id, feed, title, date, cluster, headline, version, digest;
    int64_t revision = 0;
    size_t bytes = 0;
    bool read = false, saved = false, rootBody = false;
    bool operator==(const Post&) const = default;
};

// The Edition worker owns the card. The panel only sees an Issue copied from it.
class Archive {
public:
    using Reads = std::map<std::string,int64_t>;
    static constexpr size_t maxText = 384*1024;
    std::shared_ptr<const Paper> savedPaper(const std::string& root, const Hub& account);
    bool isRead(const std::string& id) const;
    size_t locationCount() const { return locations.size(); }
    bool mount(const std::string& root, const Hub& account, unsigned mib,
               const std::function<void()>& serve = {});
    bool identify(const std::string& library, const std::string& generation);
    bool commit();
    bool updatePaper(const std::string& data);
    static constexpr size_t topicSlots = 16;
    std::shared_ptr<Paper> topic(size_t slot, uint64_t id, const std::string& data = {});
    std::shared_ptr<Paper> decodePaper(const std::string& data, uint64_t topicID) const;
#if !FREEINK_DEVICE_X4
    static constexpr size_t paperImages = 16, topicImages = 3;
    static constexpr size_t maxImages = paperImages + topicImages*topicSlots;
    std::shared_ptr<const InkImage> image(const Section& section) const;
    bool saveImage(const std::string& version, const std::string& data);
    void keepImages(const std::set<std::string>& versions);
    bool imageRoom(const std::string& version) const;
#endif
    std::shared_ptr<const Paper> paper;
    void report(const char* stage) const;
    bool mark(const std::string& id, int64_t revision);
    bool acknowledge(const std::vector<std::string>& ids);
    std::shared_ptr<Post> find(const std::string& id) const;
    bool contains(const std::string& id) const {
        auto key = keyOf(id);
        return posts.count(key) || locate(key);
    }
    bool update(const Post& post);
    static uint64_t timestamp(const std::string& date);
    static uint64_t keyOf(const std::string& id);
    size_t offset(const Post& post) const;
    using Evictions = std::vector<uint64_t>;
    bool select(const Post& post, const std::string& held, const std::set<std::string>& newspaper,
                Evictions& victims) const;
    size_t required(const Post& post) const;
    bool append(const Post& post, size_t at, const std::string& chunk, const Evictions& victims = {});
    std::string text(const std::string& id) const;
    size_t used() const;
    size_t cost(size_t bytes) const;
    size_t space(unsigned mib) const;
    bool resize(unsigned mib, const std::string& held);
    bool discard(const std::string& id);

    std::string library, generation;
    unsigned limit = 0;
    int64_t completed = 0;
    std::vector<Feed> feeds;
    // The summary is sufficient to sort and filter a screen without card
    // I/O per row. Variable-length metadata lives on the card.
    struct Summary {
        uint64_t feed, cluster, date;
        uint32_t bytes, page;
        bool read, saved;
        bool checked = false;
    };
    std::map<uint64_t,Summary> posts;
    Reads pending;
private:
    void selectFolder(const std::string& root, const Hub& account);
    std::string folder, flatBodies, key;
    size_t topicBytes = 0;
    size_t paperBytes = 0, cluster = 4096, catalogBytes = 0, readsBytes = 0;
    unsigned paperNumber = 0, catalogNumber = 0, readsNumber = 0;
    std::set<std::string> obsolete;
#if !FREEINK_DEVICE_X4
    std::map<std::string,size_t> images;
    size_t imageBytes = 0;
#endif
    struct Block {
        unsigned serial = 0;
        size_t used = 0, count = 0, bytes = 0;
    };
    using Rows = std::map<uint64_t,Post>;
    std::vector<Block> blocks;
    // The signed root can locate a story before the full summaries exist.
    struct Location {
        uint64_t id;
        unsigned page;
        bool read;
    };
    std::vector<Location> locations;
    const Location* locate(uint64_t id) const;
    bool loadReads();
    std::set<unsigned> dirty;
    Rows edits;
    mutable Rows loaded;
    mutable unsigned loadedPage = UINT32_MAX;
    size_t bodiesSize = 0, pagesSize = 0;
    size_t bodyBudget(unsigned mib) const;
    static std::string pageName(unsigned page);
    bool readPage(unsigned page) const;
    void catalog(const Post& post, unsigned page);
    size_t bodyBytes() const { return bodiesSize; }
    std::string body(const Post& post) const;
    bool saveReads(const Reads& reads);
    bool load(const std::string& name, unsigned& sequence, std::string& data, size_t& size) const;
    bool store(const std::string& name, unsigned& sequence, const std::string& data, size_t& size) const;
};
}
