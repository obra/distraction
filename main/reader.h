#pragma once
#include "hub.h"
#include <algorithm>
#include <atomic>
#include <memory>
#include <map>
#include <mutex>

namespace evener {
enum class Operation { None, Pair, Cancel, Live, Attention, Working, Waiting, Idle, Projects, Project,
                       Current, Recent, Archived, NewSession, Started, Previous, Next, Refresh, Open, Older, Newer,
                       Back, SwitchHub, ForgetHub, Locations, LaunchProjects, Folders, UseFolder, Models, Providers, CancelModels, Choose, ByProject, ByStatus, Locate, CancelRead };

struct LaunchChoice {
    ProjectTarget target;
    std::string name;
};

struct LaunchMenu {
    static constexpr size_t rows = 6;
    Operation kind;
    std::string source, folder;
    std::vector<LaunchChoice> choices;
    std::shared_ptr<const LaunchMenu> allModels;
    int offset = 0;
    size_t page = 0;
    bool more = false;
    bool earlier() const { return page || offset; }
    bool later() const { return page + rows < choices.size() || more; }
};
struct Project {
    std::string key, name;
    std::vector<ProjectTarget> targets;
    int count = 0, working = 0, attention = 0;
    bool operator==(const Project&) const = default;
};

struct Activity {
    std::string branch, task, intent;
    int done=0, total=0, cancelled=0, jobs=0, watches=0;
    int agents=0, failed=0;
    bool unseen=false, manager=false, question=false;
    bool operator==(const Activity&) const = default;
};

struct Session {
    std::string ref, title, project, state;
    std::string preview{}, reason{};
    Operation group = Operation::Idle;
    std::string host{};
    bool offline = false;
    Activity activity{};
    bool sameProject(const Session& other) const {
        return !project.empty() && !host.empty() && project==other.project && host==other.host;
    }
    bool operator==(const Session&) const = default;
};

struct Message {
    bool user;
    std::string text;
};

struct Conversation {
    Session session;
    std::string older, instance;
    std::vector<Message> messages;
    bool partial = false;
    bool previewOnly = false;
#if defined(A4_SIMULATOR) || defined(PLUS_SIMULATOR)
    int64_t latestReadMs = -1;
    bool reusedConnection = false;
#endif
    ProjectTarget target{};
    bool starting() const { return !target.source.empty(); }
    std::string emptyText(bool history, bool active) const {
        if (previewOnly) {
            std::string retry = "Tap Latest to try again.";
            return session.preview.empty() ? retry : retry + "  Session preview: " + session.preview;
        }
        if (!history && !session.preview.empty()) return "Session preview: " + session.preview;
        if (!older.empty()) return "No messages in this turn. Choose Previous to read earlier messages.";
        return active ? "Waiting for a reply." : "No messages yet.";
    }
};

struct Reading {
    std::string address, comparison, problem;
    bool paired = false, more = false, busy = false, pending = false, loadingModels = false;
    Operation section = Operation::Live;
    Project project;
    std::vector<Project> projects;
    // Hub offsets count source records. A screen can start anywhere in the
    // filtered, sorted batch, and a refresh can move the selected record.
    std::string listAnchor;
    bool byProject=false;
    int offset = 0, nextOffset = 0;
    std::vector<Session> sessions;
    bool canFollowLive() const {
        return paired && !busy && !pending && !picker && !conversation &&
               section==Operation::Live && !offset && project.key.empty();
    }
    std::shared_ptr<const Conversation> conversation;
    bool history = false, updates = false, active = false;
    std::shared_ptr<const LaunchMenu> picker;
    bool restoringList = false;
    bool canTranscribe = false;
    // The Hub reports Live roots. Group only named peers on the same host.
    // Keep the most urgent project first and retain status order within it.
    std::vector<size_t> projectOrder() const {
        std::vector<size_t> order;
        for (size_t i=0;i<sessions.size();++i) {
            if (std::find(order.begin(),order.end(),i)!=order.end()) continue;
            order.push_back(i);
            for (size_t j=i+1;j<sessions.size();++j)
                if (sessions[i].sameProject(sessions[j])) order.push_back(j);
        }
        return order;
    }
    const Session* session(const std::string& ref) const {
        for (const auto& row : sessions) if (row.ref == ref) return &row;
        return nullptr;
    }
    bool canDictate() const {
        return paired && canTranscribe && !picker && !busy && !pending && comparison.empty() &&
               conversation && !conversation->instance.empty();
    }
    bool operator==(const Reading&) const = default;
};

enum class Follow { Manual, Conversation, All };
struct Request {
    Operation op = Operation::None;
    std::string ref{};
    std::string invitation{};
};

struct Wire;
struct Subscription;
class Reader {
public:
    using HubSelection = Hub (*)(Operation, const std::string&);
    Reader(const Wire& wire, std::string (*invite)(), bool (*save)(const Hub&),
           Follow follow = Follow::Manual, HubSelection select = nullptr);
    void start(Hub saved);
    void submit(Request command);
    bool cancelRead();
#if !FREEINK_DEVICE_X4
    ~Reader();
    bool prefetch(int64_t now,bool visible=true);
    bool prefetching();
    void failRead();
#endif
#if defined(A4_SIMULATOR) || defined(PLUS_SIMULATOR)
    bool updateLive(const Reading& batch);
#endif
    std::shared_ptr<const Reading> view();
    void work(bool online, int64_t now);
    // The network worker owns both pairing and authenticated requests.
    const Hub& pairedHub() const { return hub; }
    const std::string& peerHost() const { return pairing ? pairing->destination().host : hub.host; }
private:
#if !FREEINK_DEVICE_X4
    std::shared_ptr<const Reading> provisional;
    std::atomic<bool> stopPrefetch{false};
    std::unique_ptr<class RecentWindows> recent;
    void resetWindows();
#endif
    const Wire& wire;
    std::string (*invite)();
    bool (*save)(const Hub&);
    std::mutex mutex;
    std::shared_ptr<const Reading> current;
    Request request;
    std::atomic<bool> cancelModels{false}, stopRead{false};
    std::shared_ptr<const Reading> beforeRead;
    Hub hub;
    std::unique_ptr<Pairing> pairing;
    int64_t nextPoll = 0, expires = 0;
    bool connected = false;
    Follow follow;
    HubSelection select;
    std::shared_ptr<Subscription> watch;
    int64_t reconnectAt = 0;
    void listen(int64_t now);
    void launchOptions(Reading& next, const Request& command);
    bool finishRead(Reading& next);
    bool browse(Reading& next, const Request& command);
    int catalogOffset = 0;
    std::vector<int> previousOffsets;
    std::vector<std::string> boundaries;
    std::map<std::string, std::vector<std::string>> historyPositions;
    void publish(const Reading& next);
    void poll(Reading& next, int64_t now);
    void load(Reading& next, const Request& command, std::string before = {});
};
}
