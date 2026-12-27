#include "edition.h"
#include "wire.h"
#include "edition_sync.h"
#include <algorithm>
#include <cmath>
#if FREEINK_DEVICE_EEGO_A4
#include <pthread.h>
#endif
#ifdef ESP_PLATFORM
#include "esp_log.h"
#include "esp_timer.h"
#endif

namespace evener {
namespace {
// Newsletter preheaders pad inbox previews with runs of invisible joiners
// and soft hyphens. Keep word breaks and paragraph boundaries intact and
// compact only the display copy, after validating the cached bytes.
void articleText(std::string& text) {
    for (auto i=text.find("\u034f"); i!=text.npos; i=text.find("\u034f",i)) {
        size_t end=i;
        unsigned joiners=0, hyphens=0;
        while (end<text.size()) {
            if (text.compare(end,2,"\u034f")==0) { ++joiners; end+=2; }
            else if (text.compare(end,2,"\u00ad")==0) { ++hyphens; end+=2; }
            else if (text[end]==' ' || text[end]=='\t') ++end;
            else break;
        }
        if (joiners<2 || !hyphens) {
            i=end;
            continue;
        }
        if (i>=2 && text.compare(i-2,2,"\u00ad")==0) i-=2;
        while (i && (text[i-1]==' ' || text[i-1]=='\t')) --i;
        // The padding separates a preview from the body. Preserve that
        // boundary without guessing where prose or advertising ends.
        bool gap=i && end<text.size() && text[i-1]!='\n' && text[end]!='\n';
        text.replace(i,end-i,gap ? "\n\n" : "");
    }
    if (text.empty()) text="No readable text in this feed item.";
}

int number(const cJSON* obj, const char* key) {
    auto value = get(obj, key);
    return cJSON_IsNumber(value) ? value->valueint : 0;
}

std::string identifier(const cJSON* obj, const char* key = "id") {
    auto id = cJSON_GetNumberValue(get(obj, key));
    if (!(id >= 1 && id <= 9007199254740991. && std::trunc(id) == id)) return {};
    return std::to_string(int64_t(id));
}

Story story(const cJSON* item) {
    Story row;
    row.id = identifier(item);
    row.feed = identifier(item, "feed_id");
    row.title = field(item, "headline");
    if (row.title.empty()) row.title = field(item, "title");
    row.source = field(item, "feed_title");
    row.date = field(item, "published_at").substr(0, 10);
    row.read = cJSON_IsTrue(get(item, "is_read"));
    row.saved = cJSON_IsTrue(get(item, "is_saved"));
    if (row.title.empty()) row.title = field(item, "snippet");
    if (row.title.empty()) row.title = "Untitled article";
    return row;
}

void failure(Issue& issue, int status) {
    if (status == 401 || status == 403) {
        issue = {};
        issue.error = "Sign in to Edition again.";
    } else issue.error = status == 200 ? "Incomplete reply. Try refreshing." : "Edition unavailable. Try again.";
}
}

#if FREEINK_DEVICE_EEGO_A4
static bool launch(pthread_t& thread, void* (*run)(void*), void* context, [[maybe_unused]] size_t stack) {
#ifdef ESP_PLATFORM
    pthread_attr_t attr;
    if (pthread_attr_init(&attr)!=0) return false;
    bool started = pthread_attr_setstacksize(&attr,stack)==0 && pthread_create(&thread,&attr,run,context)==0;
    pthread_attr_destroy(&attr);
    return started;
#else
    return pthread_create(&thread,nullptr,run,context)==0;
#endif
}

// A section request can be cancelled independently of card work. Its
// response is applied to the selected row only after the socket closes.
struct Edition::SectionLoad {
    const Wire& wire;
    const Hub& server;
    std::string path;
    std::atomic<bool> cancel = false, ready = false;
    int status = 0;
    Json data{nullptr,cJSON_Delete};
    std::unique_ptr<Issue> storyPage;
    pthread_t thread{};
    bool started = false;

    SectionLoad(const Wire& wire, const Hub& server, std::string path)
        : wire(wire), server(server), path(std::move(path)) {
        auto fetch = [](void* context) -> void* {
            auto& job = *static_cast<SectionLoad*>(context);
            job.data = job.wire.edition(job.server,job.path,{},job.status,&job.cancel);
            job.ready = true;
            return nullptr;
        };
        started = launch(thread,fetch,this,12288);
        if (!started) ready = true;
    }
    ~SectionLoad() {
        cancel = true;
        if (started) pthread_join(thread,nullptr);
    }
};

// The panel keeps its immutable issue until it collects the result. Only
// one step owns the archive and the tunnel, including during catalog mount.
struct Edition::Job {
    Edition& owner;
    std::shared_ptr<const Issue> shown;
    NewsRequest request;
    bool online;
    int64_t now;
    bool restore;
    std::atomic<bool> done = false;
    pthread_t thread{};

    static void* run(void* context) {
        auto& job = *static_cast<Job*>(context);
        if (job.restore) job.owner.restorePaper();
        else job.owner.process(job.request,job.online,job.now,true);
        job.done = true;
        return nullptr;
    }
};

Edition::~Edition() {
    finishWork();
}

void Edition::finishWork() {
    if (!job) return;
    interrupt();
    pthread_join(job->thread,nullptr);
    job.reset();
}

void Edition::openPaper() {
    if (!job && !sectionLoad && mountNeeded && server.valid() && !current->paper)
        startJob(false,0,true);
}

bool Edition::openingPaper() const {
    return job && job->restore;
}

bool Edition::navigating() {
    if (job && (job->restore || job->request.action!=News::None)) return true;
    std::lock_guard lock(mutex);
    return pending.action!=News::None || (job && current!=job->shown);
}

void Edition::service(bool online, int64_t now) {
    if (job) {
        if (!job->done) {
            // A catalog scan can satisfy a saved story between index reads.
            // Adopt only complete snapshots, never a busy foreground issue.
            if (!job->restore && job->request.action==News::None) {
                std::lock_guard lock(mutex);
                if (!current->busy && pending.action==News::None) job->shown = current;
            }
            return;
        }
        finishWork();
        // Give the panel a chance to draw and poll the route before
        // borrowing the tunnel for another automatic step.
        if (pending.action==News::None) return;
    }
    if (sectionLoad && !sectionLoad->ready) return;
    if (pending.action==News::None && !(mountNeeded && server.valid())) {
        if (!online) { connected = false; return; }
        if (!deviceCode.empty()) {
            if (now<pollAt && now<expires) return;
        } else if (!server.valid()) return;
        else if (cache) {
            if (connected && !sync->running() && now<syncAt) return;
        } else if (!current->front || current->storage || current->paper || !current->error.empty()) return;
    }
    startJob(online,now,false);
}

void Edition::startJob(bool online, int64_t now, bool restore) {
    // Keep an early tap in the slot served between catalog reads, even
    // when that tap itself starts the scan.
    bool opening = restore || (mountNeeded && cache && !cache->limit && server.valid());
    job.reset(new Job{*this,current,opening ? NewsRequest{} : pending,online,now,restore});
    if (!opening) pending = {};
    interrupted = pending.action!=News::None;
    if (!launch(job->thread,Job::run,job.get(),16384)) {
        job.reset();
        pending = {};
        sectionLoad.reset();
        auto page = *current;
        page.error = "Not enough memory for Edition.";
        publish(page);
    }
}

bool Edition::canCancelLoad() const {
    if (!job) return bool(sectionLoad);
    if (job->shown->local) return false;
    // Only abandon a read. A Save or Read & next may already be committed.
    switch (job->request.action) {
    case News::Inbox: case News::Saved: case News::Feeds: case News::NextFeed:
    case News::Open: case News::Unread: case News::All: case News::Refresh:
    case News::Next: case News::Previous: case News::Back: case News::Paper:
        return true;
    default: return false;
    }
}

void Edition::cancelLoad() {
    if (!canCancelLoad()) return;
    if (job) {
        auto shown = job->shown;
        finishWork();
        if (current->paired) current = std::move(shown);
    }
    sectionLoad.reset();
    std::lock_guard lock(mutex);
    pending = {};
}
#endif

Edition::Edition(const Wire& wire, Hub server, std::string site, bool (*save)(const Hub&))
    : wire(wire), server(std::move(server)), site(std::move(site)), save(save) {
    Issue issue;
    issue.front = issue.paired = this->server.valid();
    publish(issue);
}

std::shared_ptr<const Issue> Edition::view() {
#if FREEINK_DEVICE_EEGO_A4
    if (job) return job->shown;
#endif
    return snapshot();
}

std::shared_ptr<const Issue> Edition::snapshot() {
    std::lock_guard lock(mutex);
    return current;
}

void Edition::publish(const Issue& issue) {
    auto page = std::make_shared<Issue>(issue);
    if (cache && !page->paper && page->paired) page->paper = cache->paper;
    std::lock_guard lock(mutex);
    if (!page->paired || !cache) latest.reset();
    current = std::move(page);
}

static bool paperTurn(const Issue& issue, News action) {
    if (issue.front && !issue.article) {
        if (action==News::Sources && issue.contents==News::None && issue.brief() &&
            !issue.brief()->credits.empty()) return true;
        if (action==News::Back && issue.contents==News::Sources) return true;
    }
    return (action == News::TopicBack && issue.topic) || action == News::Lead ||
           action == News::Paper || action == News::Topics || action == News::Stories ||
           action == News::Index || action == News::JumpBrief ||
           action == News::Section || (issue.front && (action == News::Previous || action == News::Next)) ||
           (issue.scope == "sources" && !issue.article && action == News::Back);
}

// Front page navigation is a pure transition on an immutable edition.
// A panel tap can finish immediately while the worker is inside HTTP or FAT.
static void turnPaper(Issue& issue, NewsRequest request) {
    auto action = request.action;
    bool reverse=action==News::Section && issue.reversingTo(request.row);
    if (issue.contents==News::Topics) issue.error.clear();
    if (action==News::Index && issue.contents==News::Topics) {
        issue.briefPage=issue.offset;
        issue.contents=News::Index;
        issue.offset=request.row;
        return;
    }
    if (action==News::JumpBrief && issue.contents==News::Index) {
        issue.contents=News::Topics;
        issue.offset=request.row;
        return;
    }
    if (action==News::Sources || (action==News::Back && issue.contents==News::Sources)) {
        issue.contents = action==News::Sources ? News::Sources : News::None;
        issue.offset = 0;
        issue.error.clear();
        return;
    }
    if (action == News::Previous || action == News::Next) {
        // A story index identifies the passage. Only the display knows
        // how many headlines and excerpts fit together on this page.
        issue.offset = request.row;
        return;
    }
    if (issue.topic && (action == News::TopicBack || action == News::Section)) {
        issue.image.reset();
        if (action == News::TopicBack) {
            issue.contents = News::Topic;
            issue.offset = issue.section;
        } else if (request.row < issue.topic->sections.size()) {
            issue.contents = News::None;
            issue.enterAtEnd = reverse;
            issue.section = request.row;
        }
        issue.error.clear();
        return;
    }
    auto paper = issue.paper;
    size_t offset = 0;
    size_t briefPage = issue.front && issue.contents==News::Topics ? issue.offset : issue.briefPage;
    if (action == News::Back && issue.contents==News::Topics) action = News::Topics;
    if (action == News::Topics) offset = briefPage;
    if (action == News::Stories && issue.front && !issue.topic && issue.brief() && issue.brief()->kind == "story") {
        for (size_t i=0; i<issue.section; ++i)
            if (paper->sections[i].kind == "story") ++offset;
    }
    auto index = action == News::Back || (action==News::Stories && !issue.topic) ? issue.section : request.row;
    auto local = issue.local;
    issue = {};
    issue.paired = issue.front = true;
    issue.local = local;
    issue.paper = std::move(paper);
    issue.offset = offset;
    if (action == News::Section || action == News::Back) issue.briefPage = briefPage;
    issue.enterAtEnd = action == News::Lead || reverse;
    if (action==News::Stories && issue.paper && index<issue.paper->sections.size()) issue.section=index;
    if (action == News::Topics || action == News::Stories) issue.contents = action;
    else if (issue.paper && index < issue.paper->sections.size()) issue.section = index;
}

void Edition::submit(NewsRequest request) {
    if (wire.readOnly() && (request.action==News::Pair || request.action==News::Save ||
                            request.action==News::ReadNext || request.action==News::Budget)) return;
    std::lock_guard lock(mutex);
    if (pending.action == News::None && !current->busy) {
        if (request.action==News::Citation && (current->article || !current->front || !current->brief() ||
            request.row>=current->brief()->credits.size())) return;
        bool cardImage = false;
#if !FREEINK_DEVICE_X4
        if (request.action==News::Section && current->publication()) {
            const auto& items = current->publication()->sections;
            cardImage = request.row<items.size() && !items[request.row].imageVersion.empty();
        }
#endif
        bool streamTurn=false;
#if !FREEINK_DEVICE_X4
        if (!current->front && !current->directory && !current->article &&
            (request.action==News::Next || request.action==News::Previous)) {
            streamTurn=request.row<current->rows().size() ||
                       (request.action==News::Previous && request.row==NewsRequest::adjacentBatch &&
                        current->previousBatch && !current->grouped() && !current->pages.empty());
        }
#endif
        if (!current->storage && (streamTurn || (!cardImage && current->paper && paperTurn(*current,request.action)))) {
            auto next = std::make_shared<Issue>(*current);
            if (streamTurn) {
                if (request.row==NewsRequest::adjacentBatch) {
                    next->stories=*next->previousBatch;
                    next->previousBatch.reset();
                    next->next=next->pages.back();
                    next->pages.pop_back();
                    next->showRow(next->stories.size());
                } else next->offset=request.row;
                next->error.clear();
            } else {
                if (request.action == News::Paper && latest) next->paper = latest;
                turnPaper(*next,request);
            }
            current = std::move(next);
#if FREEINK_DEVICE_EEGO_A4
            if (job) job->shown = current;
#endif
            return;
        }
        pending = request;
        interrupted = true;
    }
}

// Borrow the card between scan steps. Keep pending reserved during I/O so
// another tap cannot replace the page that supplied the row number.
void Edition::readPending() {
    if (!interrupted || !cache || cache->limit) return;
    NewsRequest request;
    std::shared_ptr<const Issue> page;
    {
        std::lock_guard lock(mutex);
        if (pending.action==News::None) return;
        interrupted = false;
        request = pending;
        page = current;
    }
    Issue issue = *page;
    issue.error.clear();
    // A miss can still succeed once the full catalog or network is ready.
    if (!readPaper(issue,request,false) || !issue.error.empty()) return;
    auto next = std::make_shared<Issue>(std::move(issue));
    std::lock_guard lock(mutex);
    pending = {};
    current = std::move(next);
}

bool Edition::readPaper(Issue& issue, NewsRequest request, bool online) {
    if (issue.paired && paperTurn(issue,request.action)) {
        if (!cache && !issue.paper && online) fetchPaper(issue);
        if (issue.paired && issue.error.empty()) turnPaper(issue,request);
    } else if (request.action == News::Topic || request.action == News::TopicNext ||
               request.action == News::TopicPrevious) {
        openTopic(issue,request,online);
        if (request.action==News::Topic && issue.contents==News::Topics && !issue.error.empty()) {
            issue.topicIndex=request.row;
            issue.error=online ? "Load failed" : "Offline";
        }
    } else if (request.action == News::Citation || request.action == News::Single ||
               request.action == News::Full) {
        // Opening a citation keeps its parent and list offset. Back closes
        // the article before leaving Sources or moving the story anchor.
        readStory(issue,request,online);
    } else if (request.action==News::Back && issue.front && issue.article) {
        navigate(issue,request,0);
    } else return false;
#if FREEINK_DEVICE_EEGO_A4
    if (sectionLoad) return true;
#endif
#if !FREEINK_DEVICE_X4
    // Only the worker touches the card. Publish text and art together so a
    // slow or missing image cannot cause a second refresh behind a reader.
    if ((request.action==News::Section || request.action==News::Full || request.action==News::Single) &&
        issue.front && issue.brief() && cache)
        issue.image = ahead && ahead->image && ahead->brief()==issue.brief() ?
                      ahead->image : cache->image(*issue.brief());
#endif
    return true;
}

void Edition::work(bool online, int64_t now, bool foreground) {
#if FREEINK_DEVICE_EEGO_A4
    if (sectionLoad && !sectionLoad->ready) return;
#endif
    NewsRequest request;
    {
        std::lock_guard lock(mutex);
        interrupted = false;
        request = pending;
        pending = {};
    }
    auto previous = wire.readOnly() ? snapshot() : nullptr;
    process(request,online,now,foreground);
    // A read-only window may dismiss a slow download and keep its passage.
    // A writable client cannot discard an acknowledgement this way.
    if (previous && interrupted) {
        std::lock_guard lock(mutex);
        if (current->paired) current = std::move(previous);
    }
}

void Edition::process(NewsRequest request, bool online, int64_t now, bool foreground) {
    openCatalog();
    if (request.action == News::None && deviceCode.empty()) {
#if FREEINK_DEVICE_EEGO_A4
        // A card miss during a scan remains queued until the full index
        // is available. Give it the next step before starting any socket.
        {
            std::lock_guard lock(mutex);
            if (interrupted || pending.action!=News::None) return;
        }
#endif
        if (cache && server.valid()) background(online,now,foreground);
        else if (foreground && online && server.valid()) {
            auto page = snapshot();
            if (page->front && !page->storage && !page->paper && page->error.empty()) {
                Issue issue = *page;
                fetchPaper(issue);
                publish(issue);
            }
        }
        return;
    }
    if (request.action == News::None && (deviceCode.empty() ||
        (now < expires && (!online || now < pollAt)))) return;
    Issue issue = *snapshot();
    issue.error.clear();
    if (issue.paired && (issue.storage || request.action == News::Storage)) {
        storage(issue,request,online);
    } else if (readPaper(issue,request,online)) {
        // Keep the row reserved and the displayed issue intact until the
        // panel can finish this action with the response, or cancel it.
#if FREEINK_DEVICE_EEGO_A4
        if (sectionLoad) {
            std::lock_guard lock(mutex);
            pending = request;
            return;
        }
#endif
    } else if (request.action == News::Sources && cache && issue.brief()) {
        if (issue.contents==News::Topics) {
            if (request.row>=issue.paper->sections.size() || issue.paper->sections[request.row].kind!="topic") return;
            issue.briefPage = issue.offset;
            issue.section = request.row;
        }
        issue.front = false;
        issue.scope = "sources";
        issue.name = "Sources";
        issue.all = true;
        downloaded(issue);
    } else if (request.action == News::Cancel) {
        deviceCode.clear();
        issue = {};
    } else if (request.action == News::None) {
        if (!polling(issue, now)) return;
    } else if (issue.local && request.action != News::Save) {
        navigate(issue,request,now);
    } else if (request.action == News::Feeds && issue.paired && !directory.empty()) {
        issue = {};
        issue.paired = issue.directory = true;
        issue.offset = feedOffset;
        issue.feeds = directory;
    } else if (issue.paired && ((request.action == News::Back &&
        !(issue.article && issue.scope == "saved" && !issue.article->saved)) ||
        ((request.action == News::Previous || request.action == News::Next) && (issue.directory || issue.grouped())))) {
        navigate(issue, request, now);
    } else if (!online) {
        issue.error = "Waiting for Tailscale. Try again.";
    } else {
        issue.busy = true;
        publish(issue);
        navigate(issue, request, now);
        issue.busy = false;
    }
    if (!issue.paired) {
        directory.clear();
        cache.reset();
        sync.reset();
        mountNeeded = budget != 0;
    }
    if (issue.storage) describe(issue);
    if (issue.directory) feedOffset = issue.offset;
    issue.nextFeed = std::string::npos;
    if (issue.scope == "feed" && issue.stories.empty() && !issue.all) {
        auto current = std::find_if(directory.begin(),directory.end(),[&](const Feed& f) {
            return f.id == issue.feed;
        });
        size_t start = size_t(current-directory.begin());
        for (size_t i=1; i<directory.size(); ++i) {
            auto n = (start+i)%directory.size();
            if (directory[n].unread > 0 && directory[n].id != issue.feed) {
                issue.nextFeed = n;
                break;
            }
        }
    }
    publish(issue);
}


void Edition::configure(std::string root, unsigned mib, bool (*write)(unsigned)) {
    cardRoot = std::move(root);
    writeBudget = write;
    budget = mib;
    mountNeeded = budget != 0;
}

bool Edition::restorePaper() {
    if (!mountNeeded || !server.valid()) return false;
    Issue first;
    auto saved = std::make_shared<Archive>();
    first.paper = saved->savedPaper(cardRoot,server);
    if (!first.brief() || first.brief()->kind!="lead" ||
        (first.brief()->title.empty() && first.brief()->text.empty())) return false;
    cache = std::move(saved);
    first.paired = first.local = first.front = true;
    publish(first);
    return true;
}

// Use idle time after the lead reaches the panel to warm the first
// section and its first saved individual article. Only the catalog worker
// sees this copy. It never navigates the display or makes a network request.
void Edition::readAhead() {
    if (interrupted || !mountNeeded || !cache || !cache->paper || ahead) return;
    auto page = std::make_unique<Issue>(*snapshot());
    if (!page->front || page->topic || page->article) return;
    auto& sections = page->paper->sections;
    size_t slot = 1;
    while (slot<sections.size() && (!sections[slot].topicID || sections[slot].dimmed)) ++slot;
    if (slot>=sections.size()) return;
#ifdef ESP_PLATFORM
    auto start = esp_timer_get_time();
#endif
    openTopic(*page,{News::Topic,slot},false);
    if (!page->topic) return;
#ifdef ESP_PLATFORM
    auto sectionAt = esp_timer_get_time();
    ESP_LOGI("Evener","section_ms=%u rows=%u",unsigned((sectionAt-start)/1000),unsigned(page->topic->sections.size()));
#endif
    // A ranked section can consist entirely of clusters. Warm the first
    // available source in reading order, including an inline citation.
    for (size_t i=0; i<page->topic->sections.size() && !interrupted; ++i) {
        auto& item = page->topic->sections[i];
        auto found = std::find_if(item.sources.begin(),item.sources.end(),[&](const auto& id) {
            return cache->contains(id);
        });
        if (found==item.sources.end()) continue;
        readPaper(*page,{News::Full,i},false);
        if (item.kind=="story" && !interrupted)
            readPaper(*page,{News::Citation,size_t(found-item.sources.begin())},false);
        break;
    }
#ifdef ESP_PLATFORM
    ESP_LOGI("Evener","article_ms=%u bytes=%u image=%u citation=%u indexed=%u",
             unsigned((esp_timer_get_time()-sectionAt)/1000),
             page->article ? unsigned(page->article->text.size()) : 0u,unsigned(bool(page->image)),
             unsigned(page->article && page->contents!=News::Topic),unsigned(cache->locationCount()));
#endif
    ahead = std::move(page);
}

void Edition::openCatalog() {
    if (!mountNeeded || !server.valid()) return;
    mountNeeded = false;
    bool mounted = mount(budget);
    ahead.reset();
    // A reader can already be turning pages. Keep that immutable issue and
    // any queued card action in place when the full catalog becomes usable.
    std::lock_guard lock(mutex);
    if (current->paper) {
        if (mounted) latest = cache->paper;
        else {
            cache.reset();
            auto reading = std::make_shared<Issue>(*current);
            reading->local = false;
            current = std::move(reading);
        }
    } else if (mounted) {
        auto first = std::make_shared<Issue>();
        first->paired = first->local = first->front = true;
        first->paper = cache->paper;
        current = std::move(first);
    }
}

bool Edition::mount(unsigned mib) {
    auto library = std::make_shared<Archive>();
#ifdef EVENER_HOME
    auto last = esp_timer_get_time();
    int64_t gap = 0;
#endif
    auto serve = [&] {
        readPending();
#ifdef EVENER_HOME
        auto now = esp_timer_get_time();
        gap = std::max(gap,now-last);
        last = now;
#endif
    };
    serve();
    if (!library->mount(cardRoot,server,mib,serve)) {
        cardError = "Cannot open the card cache.";
        return false;
    }
#ifdef EVENER_HOME
    if (cache && !cache->limit)
        ESP_LOGI("Evener","paper_gap_ms=%u",unsigned(std::max(gap,esp_timer_get_time()-last)/1000));
#endif
    cardError.clear();
    cache = std::move(library);
    cache->report("mounted");
    sync = std::make_shared<EditionSync>();
    syncAt = 0;
    return true;
}

void Edition::describe(Issue& issue) {
    auto& info = issue.offline;
    info = {};
    info.card = !cardRoot.empty();
    info.budget = budget;
    info.message = cardError;
    if (!cache) return;
    info.available = cache->posts.size();
    info.waiting = cache->pending.size();
    info.bytes = cache->used();
    info.completed = cache->completed;
    info.syncing = sync->running();
    if (!sync->error.empty()) info.message = sync->error;
    else if (sync->conflict) info.message = "Kept a newer unread choice.";
}

void Edition::storage(Issue& issue, NewsRequest request, bool online) {
    auto action = request.action;
    if (action == News::Back) {
        issue.storage = false;
        // Sync is a detour while reading. Keep the open passage and its
        // source list together even if a newer paper arrived in the meantime.
        if (issue.article || (issue.front && issue.paper && !issue.paper->sections.empty())) return;
        if (cache && issue.front && cache->paper != issue.paper) {
            issue.paper = cache->paper;
            turnPaper(issue,{News::Paper});
        } else if (cache && !issue.front) {
            issue.local = true;
            if (issue.directory) navigate(issue,{News::Feeds},0);
            else downloaded(issue);
        }
        return;
    }
    issue.storage = true;
    if (action == News::Budget) {
        auto mib = request.row;
        if (mib && mib != 16 && mib != 32 && mib != 64 && mib != 128 && mib != 256) return;
        if (mib && !cache) {
            if (!mount(mib)) return;
            issue = {};
            issue.storage = issue.front = issue.paired = issue.local = true;
        }
        if (sync && sync->running()) *sync = {};
        if (mib && !cache->resize(mib,{})) {
            issue.error = "Check card or sync pending reads.";
            return;
        }
        if (!writeBudget || !writeBudget(mib)) {
            issue.error = "Could not save the limit.";
            return;
        }
        budget = mib;
        if (!mib) {
            cache.reset();
            sync.reset();
            directory.clear();
            issue = {};
            issue.front = issue.paired = issue.storage = true;
        } else {
            syncAt = 0;
            if (online) sync->start();
        }
    } else if (action == News::Sync && cache) {
        if (online) sync->start();
        else issue.error = "Waiting for Tailscale.";
        syncAt = 0;
    } else if (action == News::Refresh && !cache && online) {
        issue.storage = false;
        if (issue.front) fetchPaper(issue);
        else navigate(issue,{News::Refresh},0);
    }
}

void Edition::background(bool online, int64_t now, bool foreground) {
    if (!online) {
        connected = false;
        return;
    }
    if (!connected || (!sync->running() && now >= syncAt)) sync->start();
    connected = true;
    if (!sync->running()) return;
    auto prior = snapshot();
    auto held = prior->article ? prior->article->id : "";
    size_t before = cache->posts.size();
    sync->step(*cache,wire,server,interrupted,held);
    if (cache->paper) {
        std::lock_guard lock(mutex);
        latest = cache->paper;
        prior = current;
    }
    if (cache->paper && !prior->paper) {
        auto updated = *prior;
        updated.paper = cache->paper;
        publish(updated);
        prior = snapshot();
    }
    if (sync->running()) {
        // Refresh only the visible storage view at milestones. Updating
        // every response wastes panel cycles and moves text while reading.
        const auto count = cache->posts.size();
        const auto reported = prior->offline.available;
        const bool progress = prior->storage && (prior->offline.waiting != cache->pending.size() ||
            count/100 != reported/100 || (count < 100 && count/32 != reported/32));
        if (foreground && (progress || (before < Issue::pageSize && count >= Issue::pageSize))) {
            auto updated = *prior;
            if (updated.storage) describe(updated);
            else if (updated.local && !updated.front && !updated.directory && updated.stories.empty()) downloaded(updated);
            else return;
            publish(updated);
        }
        return;
    }
    if (sync->revoked) {
        Issue issue;
        failure(issue,401);
        server.token.clear();
        cache.reset();
        sync.reset();
        directory.clear();
        mountNeeded = budget != 0;
        publish(issue);
        return;
    }
    syncAt = now + (!sync->error.empty() ? 60000 : cache->pending.empty() ? 900000 : 0);
    // Data arriving behind an open article must never replace its screen or
    // reset the hardware-key page position.
    if (foreground && prior->storage) {
        auto updated = *prior;
        describe(updated);
        publish(updated);
    } else if (foreground && prior->local && !prior->front && prior->stories.empty() && !prior->directory &&
               !cache->posts.empty() && sync->error.empty()) {
        auto updated = *prior;
        downloaded(updated);
        if (!updated.stories.empty()) publish(updated);
    }
}

void Edition::cachedFeeds() {
    directory = cache->feeds;
    std::map<std::string,int> unread;
    for (auto& [id,p] : cache->posts) if (!p.read && !cache->pending.count(std::to_string(id))) ++unread[std::to_string(p.feed)];
    for (auto& feed : directory) feed.unread = unread[feed.id];
    std::stable_sort(directory.begin(),directory.end(),[](const Feed& a, const Feed& b) {
        if (bool(a.unread) != bool(b.unread)) return a.unread > b.unread;
        if (a.category != b.category) return a.category < b.category;
        return a.name < b.name;
    });
}

bool Edition::downloaded(Issue& issue) {
    std::map<std::string,std::string> names;
    for (auto& f : cache->feeds) names[f.id] = f.name;
    using Row = std::pair<const uint64_t,Archive::Summary>;
    std::vector<const Row*> rows;
    auto feed = Archive::keyOf(issue.feed);
    for (auto& entry : cache->posts) {
        auto& [id,p] = entry;
        if (issue.scope == "sources") {
            auto brief = issue.brief();
            if (!brief || std::find(brief->sources.begin(),brief->sources.end(),std::to_string(id)) == brief->sources.end()) continue;
        } else if (issue.scope == "saved" ? !p.saved : !names.count(std::to_string(p.feed))) continue;
        if (feed && p.feed != feed) continue;
        if (!issue.all && (p.read || cache->pending.count(std::to_string(id)))) continue;
        rows.push_back(&entry);
    }
    std::sort(rows.begin(),rows.end(),[](auto a, auto b) {
        if (a->second.date != b->second.date) return a->second.date > b->second.date;
        return a->first > b->first;
    });
    auto story = [&](const Post& p) {
        Story row;
        row.id = p.id;
        row.feed = p.feed;
        row.title = p.title;
        row.read = p.read || cache->pending.count(p.id);
        row.saved = p.saved;
        row.revision = p.revision;
        row.date = p.date.substr(0,10);
        row.source = names.count(p.feed) ? names[p.feed] : "Saved";
        return row;
    };
    std::map<uint64_t,std::vector<const Row*>> groups;
    if (issue.scope == "all")
        for (auto p : rows) if (p->second.cluster) groups[p->second.cluster].push_back(p);
    issue.stories.clear();
    issue.article.reset();
    issue.group = std::string::npos;
    issue.next.clear();
    issue.offset = 0;
    size_t skip = issue.pages.size()*Issue::streamBatch;
    for (auto p : rows) {
        auto group = groups.find(p->second.cluster);
        if (group != groups.end() && group->second.front() != p) continue;
        if (skip) { --skip; continue; }
        if (issue.stories.size() == Issue::streamBatch) {
            issue.next = std::to_string(p->first);
            break;
        }
        auto post = cache->find(std::to_string(p->first));
        if (!post) return false;
        auto row = story(*post);
        if (group != groups.end() && group->second.size() > 1) {
            if (!post->headline.empty()) row.title = post->headline;
            row.source = std::to_string(group->second.size())+" sources";
            row.read = true;
            for (auto source : group->second) {
                auto member = cache->find(std::to_string(source->first));
                if (!member) return false;
                row.sources.push_back(story(*member));
                row.read &= row.sources.back().read;
            }
        }
        issue.stories.push_back(std::move(row));
    }
    return true;
}

bool Edition::polling(Issue& issue, int64_t now) {
    int status = 0;
    if (now < expires) {
        auto response = wire.edition(server, "/api/auth/device/token",
            R"({"device_code":)" + quote(deviceCode) + "}", status, &interrupted);
        if (interrupted && !response) return false;
        auto error = field(response.get(), "error");
        if (status == 400 && error == "slow_down") interval += 5000;
        if (!status || status == 429 || (status == 400 &&
            (error == "authorization_pending" || error == "slow_down"))) {
            pollAt = now + interval;
            return false;
        }
        if (status == 200 && field(response.get(), "token_type") == "Bearer") {
            server.token = field(response.get(), "access_token");
            deviceCode.clear();
            issue = {};
            if (!server.valid() || !save(server)) {
                server.token.clear();
                issue.error = "Could not save Edition access.";
            } else {
                issue.front = issue.paired = true;
                if (!mountNeeded) fetchPaper(issue);
            }
            return true;
        }
    }
    deviceCode.clear();
    issue = {};
    issue.error = now >= expires ? "Code expired." : "Sign-in was not approved.";
    return true;
}

// Full view follows the ranked stream, including unclustered posts. A
// citation is a detour into a source, never a move to another story.
void Edition::readStory(Issue& issue, NewsRequest request, bool online) {
    auto finish = [&] {
        open(issue,0);
        issue.busy = false;
        if (!issue.article && issue.paired) {
            issue.local = bool(cache);
            issue.stories.clear();
        }
        if (issue.article && request.action!=News::Citation) issue.contents = News::Topic;
    };
#if FREEINK_DEVICE_EEGO_A4
    // A page turn can fetch the section and then its first article. Resume
    // from the chosen row without reissuing the section request.
    if (sectionLoad && sectionLoad->storyPage) {
        issue = std::move(*sectionLoad->storyPage);
        finish();
        return;
    }
#endif
    if (request.action!=News::Citation) {
        if (issue.article && issue.contents!=News::Topic) return;
        bool previousBatch=request.action==News::Full && request.row==NewsRequest::adjacentBatch;
        bool reverse=previousBatch || issue.reversingTo(request.row);
        if (previousBatch) {
            auto prior=issue.topic;
            openTopic(issue,{News::TopicPrevious},online);
            if (!issue.topic || issue.topic==prior || issue.topic->sections.empty()) return;
            request.row=issue.topic->sections.size()-1;
        } else if (request.action==News::Full && (!issue.topic || request.row==issue.topic->sections.size())) {
            auto prior = issue.topic;
            openTopic(issue,{prior ? News::TopicNext : News::Topic,request.row},online);
            if (!issue.topic || issue.topic==prior) return;
            request.row = 0;
        }
        if (!issue.topic || request.row>=issue.topic->sections.size()) return;
        issue.article.reset();
        issue.image.reset();
        issue.stories.clear();
        issue.local = bool(cache);
        issue.enterAtEnd = reverse;
        issue.section = request.row;
        issue.offset = issue.section;
        issue.contents = News::None;
        if (issue.brief()->kind!="article") return;
        // A missing body still has a headline and snippet to page past.
        request.row = 0;
    }
    if (request.action==News::Citation) issue.enterAtEnd=false;
    if (!issue.brief() || request.row>=issue.brief()->credits.size()) return;
    const auto& section = *issue.brief();
    Story source;
    source.id = section.sources[request.row];
    if (ahead && ahead->article && ahead->brief()==issue.brief() && ahead->article->id==source.id) {
        issue.stories = ahead->stories;
        issue.article = ahead->article;
        issue.selected = 0;
        if (request.action!=News::Citation) issue.contents = News::Topic;
        return;
    }
    source.title = section.credits[request.row].title;
    source.source = section.credits[request.row].outlet;
    auto post = cache ? cache->find(source.id) : nullptr;
    if (post || online) {
        if (post) {
            source.date = post->date.substr(0,10);
            source.saved = post->saved;
            source.feed = post->feed;
        } else {
            // Keep the current layout while fetching. Rendering the snippet
            // here would discard the page saved on a trip to the story list.
#if FREEINK_DEVICE_EEGO_A4
            sectionLoad = std::make_unique<SectionLoad>(wire,server,"/api/articles/"+source.id);
#else
            auto waiting = *snapshot();
            waiting.busy = true;
            publish(waiting);
#endif
        }
        issue.local = post != nullptr;
        issue.stories = {std::move(source)};
#if FREEINK_DEVICE_EEGO_A4
        if (sectionLoad) {
            sectionLoad->storyPage = std::make_unique<Issue>(std::move(issue));
            return;
        }
#endif
        finish();
    } else issue.error = "This source needs a connection.";
}

void Edition::openTopic(Issue& issue, NewsRequest request, bool online) {
    if (!issue.front || !issue.paper || !issue.paired ||
        (issue.article && issue.contents!=News::Topic)) return;
    auto index = request.action == News::Topic ? request.row : issue.topicIndex;
    if (!index || index>=issue.paper->sections.size()) return;
    const auto& brief = issue.paper->sections[index];
    if (!brief.topicID || brief.kind!="topic") return;
    auto history = issue.pages;
    bool previous = request.action == News::TopicPrevious;
    if (request.action == News::Topic) history.clear();
    else if (previous && !history.empty()) history.pop_back();
    else if (!previous && issue.topic && !issue.topic->next.empty()) history.push_back(issue.topic->next);
    else return;

    // A cached first page is immediately usable even during a sync. The web
    // cursor continues beyond it on demand without evicting that first page.
    auto select = [&](std::shared_ptr<const Paper> page) {
        if (issue.contents==News::Topics) issue.briefPage = issue.offset;
        issue.contents = News::Topic;
        issue.article.reset();
        issue.image.reset();
        issue.stories.clear();
        issue.local = bool(cache);
        issue.topicIndex = index;
        issue.topic = std::move(page);
        issue.pages = std::move(history);
        issue.section = issue.offset = 0;
        if (previous && !issue.topic->sections.empty())
            issue.offset = issue.topic->sections.size()-1;
    };
    if (ahead && history.empty() && ahead->topicIndex==index && ahead->paper==issue.paper)
        return select(ahead->topic);
    bool stored = cache && history.empty() && index<=Archive::topicSlots;
#if FREEINK_DEVICE_EEGO_A4
    auto reply = std::move(sectionLoad);
    auto page = stored && !reply ? cache->topic(index,brief.topicID) : nullptr;
#else
    auto page = stored ? cache->topic(index,brief.topicID) : nullptr;
#endif
    if (!page) {
        auto path = "/api/offline/topics/"+std::to_string(brief.topicID);
        if (!history.empty()) path += "?cursor="+history.back();
#if FREEINK_DEVICE_EEGO_A4
        if (!reply) {
            if (online) sectionLoad = std::make_unique<SectionLoad>(wire,server,std::move(path));
            else issue.error = "Connect to load this topic.";
            return;
        }
        if (!reply->started) { issue.error = "Not enough memory for Edition."; return; }
        int status = reply->status;
        auto data = std::move(reply->data);
#else
        if (!online) {
            issue.error = "Connect to load this topic.";
            return;
        }
        issue.busy = true;
        publish(issue);
        issue.busy = false;
        int status = 0;
        auto data = wire.edition(server,path,{},status,&interrupted);
#endif
        if (status!=200 || !data) return failure(issue,status);
        auto encoded = cJSON_PrintUnformatted(data.get());
        Archive memory;
        memory.identify(issue.paper->library,issue.paper->generation);
        if (encoded) page = stored ? cache->topic(index,brief.topicID,encoded) :
                                     memory.decodePaper(encoded,brief.topicID);
        cJSON_free(encoded);
        if (!page) return failure(issue,200);
    }
    // An offline read can finish a cluster in several topics. Hide the item
    // only when every source is known to be read, never for a missing body.
    if (cache) std::erase_if(page->sections,[&](const Section& item) {
        return std::all_of(item.sources.begin(),item.sources.end(),[&](const auto& id) {
            return cache->isRead(id);
        });
    });
    for (auto& item : page->sections) item.topic = brief.title;
    select(std::move(page));
}

void Edition::fetchPaper(Issue& issue) {
    int status = 0;
    auto result = wire.edition(server,"/api/offline/paper",{},status,&interrupted);
    if (interrupted && !result) return;
    Archive memory;
    auto encoded = result ? cJSON_PrintUnformatted(result.get()) : nullptr;
    if (status == 200 && encoded && memory.identify(field(result.get(),"library_id"),field(result.get(),"generation")) &&
        memory.updatePaper(encoded)) {
        issue.paper = memory.paper;
        turnPaper(issue,{News::Paper});
    } else failure(issue,status);
    cJSON_free(encoded);
}

bool Edition::stream(Issue& issue) {
    if (issue.local) return downloaded(issue);
    auto path = "/api/stream?sort=chrono&limit=" + std::to_string(Issue::streamBatch) +
                "&scope=" + issue.scope + "&filter=" + (issue.all ? "all" : "unread");
    if (!issue.feed.empty()) path += "&id=" + issue.feed;
    if (!issue.pages.empty()) path += "&cursor=" + issue.pages.back();
    int status;
    auto data = wire.edition(server, path, {}, status, &interrupted);
    auto items = get(data.get(), "items");
    auto cursor = field(data.get(), "next_cursor");
    if (status != 200 || !cJSON_IsArray(items) || cJSON_GetArraySize(items) > int(Issue::streamBatch) ||
        cursor.size() > 128 || cursor.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_")
        != std::string::npos || (cursor.empty() && cJSON_IsTrue(get(data.get(), "has_more")))) {
        failure(issue, status);
        return false;
    }
    std::vector<Story> stories;
    cJSON* item;
    cJSON_ArrayForEach(item, items) {
        Story row = story(item);
        auto kind = field(item, "kind");
        if (kind == "cluster") {
            cJSON* source;
            cJSON_ArrayForEach(source, get(item, "articles")) {
                auto member = story(source);
                if (!member.id.empty()) row.sources.push_back(std::move(member));
            }
            row.source = std::to_string(row.sources.size()) + " sources";
        }
        if (row.id.empty() || (kind != "article" && row.sources.empty())) {
            failure(issue, status);
            return false;
        }
        stories.push_back(std::move(row));
    }
    issue.stories = std::move(stories);
    issue.next = cursor;
    issue.offset = 0;
    issue.group = std::string::npos;
    issue.article.reset();
    return true;
}

void Edition::open(Issue& issue, size_t row) {
    if (row >= issue.rows().size()) return;
    auto& storyRow = issue.rows()[row];
    if (!storyRow.sources.empty()) {
        issue.group = row;
        issue.offset = 0;
        issue.article.reset();
        return;
    }
    if (issue.local) {
        auto p = cache->find(storyRow.id);
        if (!p) {
            issue.error = "Post removed. Refresh the list.";
            return;
        }
        auto article = std::make_shared<Story>(storyRow);
        article->text = cache->text(p->id);
        if (article->text.empty() && p->bytes) {
            issue.error = "Unable to read the card.";
            return;
        }
        articleText(article->text);
        article->read = p->read || cache->pending.count(p->id);
        article->revision = p->revision;
        issue.article = article;
        issue.selected = row;
        return;
    }
    int status;
    auto fetch = [&] {
#if FREEINK_DEVICE_EEGO_A4
        if (sectionLoad && sectionLoad->storyPage) {
            auto reply = std::move(sectionLoad);
            status = reply->status;
            if (!reply->started) issue.error = "Not enough memory for Edition.";
            return std::move(reply->data);
        }
#endif
        return wire.edition(server, "/api/articles/" + storyRow.id, {}, status, &interrupted);
    };
    auto data = fetch();
    if (!issue.error.empty()) return;
    if (status != 200 || identifier(data.get()) != storyRow.id) return failure(issue, status);
    auto article = story(data.get());
    article.text = field(data.get(), "extracted_text");
    if (article.text.empty()) article.text = field(data.get(), "content_text");
    articleText(article.text);
    issue.article = std::make_shared<const Story>(std::move(article));
    issue.selected = row;
}

// A chronological cursor is a position in a changing feed. Keep exactly
// one previous set of headlines so reversing the turn restores those rows.
static void advanceStream(Issue& issue) {
#if !FREEINK_DEVICE_X4
    issue.previousBatch=std::make_shared<const std::vector<Story>>(std::move(issue.stories));
#endif
    issue.pages.push_back(issue.next);
}

void Edition::change(Issue& issue, bool saveArticle) {
    if (!issue.article) return;
    const bool desired = !saveArticle || !issue.article->saved;
    const char* key = saveArticle ? "is_saved" : "is_read";
    if (saveArticle || !issue.article->read) {
        if (issue.local && !saveArticle) {
            if (!cache->mark(issue.article->id,issue.article->revision)) {
                issue.error = "Read not saved. Check the card.";
                return;
            }
            syncAt = 0;
        } else {
            int status;
            auto data = wire.edition(server, "/api/articles/" + issue.article->id + (saveArticle ? "/save" : "/read"),
                "{" + quote(key) + (desired ? ":true}" : ":false}"), status);
            auto flag = get(data.get(), key);
            if (status != 200 || identifier(data.get(), "article_id") != issue.article->id ||
                !cJSON_IsBool(flag) || bool(cJSON_IsTrue(flag)) != desired) return failure(issue, status);
            if (cache) syncAt = 0;
        }
        auto updated = std::make_shared<Story>(*issue.article);
        auto& rows = issue.grouped() ? issue.stories[issue.group].sources : issue.stories;
        auto& row = rows[issue.selected];
        if (saveArticle) {
            updated->saved = row.saved = desired;
            if (auto post = cache ? cache->find(updated->id) : nullptr) {
                post->saved = desired;
                if (!cache->update(*post) || !cache->commit()) issue.error = "Saved online. Check the card.";
            }
        }
        else {
            updated->read = row.read = true;
            auto feed = !updated->feed.empty() ? updated->feed : !row.feed.empty() ? row.feed : issue.feed;
            for (auto& f : directory) if (f.id == feed && f.unread > 0) --f.unread;
        }
        issue.article = updated;
    }
    if (saveArticle) return;
    if (issue.front) return navigate(issue,{News::Back},0);
    if (issue.grouped()) {
        auto& sources = issue.rows();
        for (size_t i = issue.selected + 1; i < sources.size(); ++i) {
            if (!issue.all && sources[i].read) continue;
            issue.showRow(i);
            return open(issue, i);
        }
    }
    size_t row = issue.grouped() ? issue.group : issue.selected;
    bool finished = !issue.grouped() || std::all_of(issue.rows().begin(), issue.rows().end(),
        [](const Story& story) { return story.read; });
    if (finished) issue.stories[row].read = true;
    issue.group = std::string::npos;
    issue.article.reset();

    // Edition cursors count matching rows. Keep working through this batch
    // and refill its original offset after any unread rows leave the stream.
    if (!issue.all && finished) issue.stories.erase(issue.stories.begin()+row);
    else ++row;
    issue.showRow(row);
    if (row < issue.stories.size()) return open(issue, row);
    if (issue.next.empty()) return;
    if (issue.stories.size() == Issue::streamBatch) {
        auto following = issue;
        advanceStream(following);
        if (!stream(following)) {
            if (!following.paired) issue = std::move(following);
            else issue.error = following.error;
            return;
        }
        issue = std::move(following);
        row = 0;
    } else {
        if (!stream(issue)) return;
        issue.showRow(row);
    }
    if (row < issue.stories.size()) open(issue, row);
}

void Edition::navigate(Issue& issue, NewsRequest request, int64_t now) {
    auto action = request.action;
    int status;
    if (action == News::Pair) {
        auto start = wire.edition(server, "/api/auth/device/start", R"({"client_name":)" + quote(editionClient) + "}", status);
        auto code = field(start.get(), "user_code");
        auto secret = field(start.get(), "device_code");
        int seconds = number(start.get(), "expires_in"), delay = number(start.get(), "interval");
        if (status != 200 || code.size() != 9 || code[4] != '-' ||
            code.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ23456789-") != std::string::npos ||
            secret.empty() || secret.size() > 256 || seconds < 1 || delay < 1 || site.empty())
            return failure(issue, status);
        deviceCode = secret;
        issue.code = code;
        // Only the configured Tailscale Serve origin may receive a browser login.
        issue.url = "https://" + site + "/device?code=" + code;
        interval = int64_t(delay)*1000;
        pollAt = now + interval;
        expires = now + int64_t(seconds)*1000;
        return;
    }
    if (!issue.paired) return;
    if (action == News::Feeds || (action == News::Refresh && issue.directory)) {
        if (issue.local) {
            cachedFeeds();
            issue = {};
            issue.directory = issue.local = issue.paired = true;
            issue.feeds = directory;
            issue.offset = feedOffset < directory.size() ? feedOffset : 0;
            return;
        }
        // The Mac only needs subscriptions and their unread counts. The web
        // sidebar also computes unread clusters across the entire library.
        auto data = wire.edition(server, wire.readOnly() ? "/api/feeds" : "/api/sidebar", {}, status, &interrupted);
        auto feeds = wire.readOnly() ? data.get() : get(data.get(), "feeds");
        if (status != 200 || !cJSON_IsArray(feeds)) return failure(issue, status);
        issue = {};
        issue.directory = issue.paired = true;
        cJSON* item;
        cJSON_ArrayForEach(item, feeds) {
            if (identifier(item).empty() || field(item, "kind") == "manual") continue;
            issue.feeds.push_back({identifier(item), field(item, "title"), field(item, "category_name"),
                                   number(item, "unread_count")});
        }
        std::stable_sort(issue.feeds.begin(), issue.feeds.end(), [](const Feed& a, const Feed& b) {
            if (bool(a.unread) != bool(b.unread)) return a.unread > b.unread;
            if (a.category != b.category) return a.category < b.category;
            return a.name < b.name;
        });
        directory = issue.feeds;
        return;
    }
    if (action == News::Open && !issue.directory) return open(issue, request.row);
    if (action == News::Save || action == News::ReadNext) return change(issue, action == News::Save);
    if (action == News::Back && (issue.article || issue.grouped())) {
        bool source=issue.article && issue.grouped();
        size_t anchor=issue.article ? issue.selected : issue.group;
        issue.article.reset();
        if (issue.front) {
            issue.local = bool(cache);
            issue.stories.clear();
            return;
        }
        if (!source) {
            issue.group=std::string::npos;
            if (issue.local) downloaded(issue);
            else if (issue.scope=="saved" && !issue.stories[anchor].saved) stream(issue);
        }
        issue.showRow(anchor);
        return;
    }
    Issue target = issue;
    if (action == News::Previous || action == News::Next) {
        bool forward = action == News::Next;
        if (forward ? !target.later() : !target.earlier()) return;
        if (issue.directory || issue.grouped()) {
            size_t step = issue.directory ? Issue::feedRows : Issue::pageSize;
            issue.offset = forward ? issue.offset + step : issue.offset - step;
            return;
        }
        if (forward && !target.all && target.stories.size() < Issue::streamBatch) {
            // Newly pulled-in rows would be skipped by the old cursor.
            auto firstUnseen=issue.stories.size();
            if (stream(issue)) issue.showRow(firstUnseen);
            return;
        }
        if (forward) advanceStream(target);
        else target.pages.pop_back();
    } else if (action == News::Open || action == News::NextFeed) {
        size_t index = action == News::Open ? request.row : issue.nextFeed;
        if (index >= directory.size()) return;
        target = {};
        target.scope = "feed";
        target.name = directory[index].name;
        target.feed = directory[index].id;
    } else if (action == News::Inbox || action == News::Saved) {
        target = {};
        if (action == News::Saved) {
            target.scope = "saved";
            target.name = "Saved";
            target.all = true;
        }
    } else if (action == News::All || action == News::Unread) {
        target.pages.clear();
        target.previousBatch.reset();
        target.all = action == News::All;
    }
    target.paired = true;
    target.local = issue.local;
    if (stream(target) || !target.paired) {
        if (action==News::Previous) target.showRow(target.stories.size());
        if (target.paired && action == News::NextFeed)
            feedOffset = issue.nextFeed / Issue::feedRows * Issue::feedRows;
        issue = std::move(target);
    } else issue.error = target.error;
}
}
