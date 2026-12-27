#pragma once
#include "hub.h"
#include "ink_image.h"
#include <algorithm>
#include <memory>
#include <atomic>
#include <mutex>

namespace evener {
struct Wire;
class Archive;
class EditionSync;
enum class News { None, Pair, Cancel, Inbox, Feeds, Saved, Unread, All, Open, Back, Previous, Next, Refresh, Save, ReadNext, NextFeed,
                  Storage, Budget, Sync, Paper, Topics, Stories, Section, Sources, Citation,
                  Topic, TopicBack, TopicNext, TopicPrevious, Single, Lead, Full, Index, JumpBrief };
struct NewsRequest {
    // A measured list turn names the first row to show. Only a turn
    // beyond the loaded rows needs the service cursor.
    static constexpr size_t adjacentBatch = std::string::npos;
    News action = News::None;
    size_t row = 0;
};
struct Feed {
    std::string id, name, category;
    int unread;
};
struct Story {
    std::string id, title, source, date, text;
    bool read = false, saved = false;
    std::vector<Story> sources;
    std::string feed;
    int64_t revision = -1;
};
struct DownloadStatus {
    bool card = false, syncing = false;
    unsigned budget = 0;
    size_t available = 0, waiting = 0, bytes = 0;
    int64_t completed = 0;
    std::string message;
};
struct Credit {
    std::string outlet, title;
};
struct Section {
    std::string kind, title, text, topic;
    std::vector<Credit> credits;
    int count = 0;
    std::vector<std::string> sources;
    uint64_t topicID = 0;
    int unread = 0;
    bool dimmed = false;
#if !FREEINK_DEVICE_X4
    uint64_t imageArticle = 0;
    std::string imageVersion;
#endif
};
struct Paper {
    std::string date;
    std::vector<Section> sections;
    std::string next, library, generation, version;
};
struct Issue {
    std::shared_ptr<const Paper> paper, topic;
    size_t topicIndex = 0, briefPage = 0;
    const Paper* publication() const { return topic ? topic.get() : paper.get(); }
    bool front = false, enterAtEnd = false;
    bool reversingTo(size_t index) const {
        return front && (contents==News::None || (article && contents==News::Topic)) &&
               section && index==section-1;
    }
    News contents = News::None;
    size_t section = 0;
    const Section* brief() const {
        auto issue = publication();
        return issue && section < issue->sections.size() ? &issue->sections[section] : nullptr;
    }
    static constexpr size_t pageSize = 5, feedRows = 9;
#if FREEINK_DEVICE_X4
    static constexpr size_t streamBatch = pageSize;
#else
    // Two Plus screens or three A4 screens of single-line headlines.
    static constexpr size_t streamBatch = 18;
#endif
    std::string url, code, error;
    DownloadStatus offline;
    bool local = false, storage = false;
    bool paired = false, busy = false, all = false, directory = false;
    std::string scope = "all", name = "All feeds", feed, next;
    std::vector<std::string> pages;
    std::vector<Feed> feeds;
    std::vector<Story> stories;
    std::shared_ptr<const std::vector<Story>> previousBatch;
    std::shared_ptr<const Story> article;
    std::shared_ptr<const InkImage> image;
    size_t nextFeed = std::string::npos;
    size_t group = std::string::npos, offset = 0, selected = 0;
    bool grouped() const { return group < stories.size(); }
    const std::vector<Story>& rows() const { return grouped() ? stories[group].sources : stories; }
    // The touch layouts locate the page containing this article. The X4
    // menu starts at a fixed row boundary.
    void showRow(size_t row) {
        offset = rows().empty() ? 0 : std::min(row,rows().size()-1);
#if FREEINK_DEVICE_X4
        offset -= offset % pageSize;
#endif
    }
    bool earlier() const { return directory || grouped() ? offset > 0 : !pages.empty(); }
    bool later() const {
        if (directory) return offset + feedRows < feeds.size();
        return grouped() ? offset + pageSize < rows().size() : !next.empty();
    }
};

// One network worker owns the token, polling timer and all server requests.
// Only immutable reading data and the short approval code cross to the panel.
class Edition {
public:
    Edition(const Wire& wire, Hub server, std::string site, bool (*save)(const Hub&));
#if FREEINK_DEVICE_EEGO_A4
    ~Edition();
    bool canCancelLoad() const;
    bool working() const { return bool(job); }
    bool navigating();
    void openPaper();
    bool openingPaper() const;
    void service(bool online, int64_t now);
    void finishWork();
    void cancelLoad();
#endif
    void submit(NewsRequest request);
    void configure(std::string root, unsigned mib, bool (*write)(unsigned));
    bool restorePaper();
    void readAhead();
    void openCatalog();
    void readPending();
    void interrupt() { interrupted = true; }
    void work(bool online, int64_t now, bool foreground = true);
    std::shared_ptr<const Issue> view();
    const std::string& host() const { return server.host; }

private:
    const Wire& wire;
    Hub server;
    std::string site;
    bool (*save)(const Hub&);
    std::mutex mutex;
    std::shared_ptr<const Issue> current;
    std::shared_ptr<const Paper> latest;
    std::unique_ptr<Issue> ahead;
    NewsRequest pending;
#if FREEINK_DEVICE_EEGO_A4
    void startJob(bool online, int64_t now, bool restore);
    struct Job;
    std::unique_ptr<Job> job;
    struct SectionLoad;
    std::unique_ptr<SectionLoad> sectionLoad;
#endif
    std::string deviceCode, cardRoot, cardError;
    unsigned budget = 0;
    bool (*writeBudget)(unsigned) = nullptr;
    std::shared_ptr<Archive> cache;
    std::shared_ptr<EditionSync> sync;
    std::atomic<bool> interrupted = false;
    bool mountNeeded = false, connected = false;
    int64_t syncAt = 0;
    bool mount(unsigned mib);
    void describe(Issue& issue);
    void storage(Issue& issue, NewsRequest request, bool online);
    void background(bool online, int64_t now, bool foreground);
    bool downloaded(Issue& issue);
    void cachedFeeds();
    std::vector<Feed> directory;
    size_t feedOffset = 0;
    int64_t pollAt = 0, expires = 0, interval = 0;
    bool polling(Issue& issue, int64_t now);
    void navigate(Issue& issue, NewsRequest request, int64_t now);
    void fetchPaper(Issue& issue);
    bool readPaper(Issue& issue, NewsRequest request, bool online);
    void openTopic(Issue& issue, NewsRequest request, bool online);
    void readStory(Issue& issue, NewsRequest request, bool online);
    bool stream(Issue& issue);
    void open(Issue& issue, size_t row);
    void change(Issue& issue, bool saveArticle);
    void process(NewsRequest request, bool online, int64_t now, bool foreground);
    std::shared_ptr<const Issue> snapshot();
    void publish(const Issue& issue);
};
}
