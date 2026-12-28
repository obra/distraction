#include "reader.h"
#include "wire.h"
#if !FREEINK_DEVICE_X4
#include "recent_windows.h"
#endif
#include <algorithm>
#include <chrono>
#include <sodium.h>
#if defined(EVENER_TRIAL) || defined(EVENER_HOME)
#include "esp_log.h"
#endif

namespace evener {
namespace {
#if FREEINK_DEVICE_X4
constexpr int transcriptRows = 2;
constexpr int messageBytes = 2048;
constexpr int windowBudget = 16 * 1024;
#else
constexpr int transcriptRows = 8;
constexpr int messageBytes = 32768;
constexpr int windowBudget = 65536;
#endif
int count(const cJSON* object, const char* key) {
    auto item = get(object, key);
    return cJSON_IsNumber(item) ? item->valueint : 0;
}

Project projectRow(const cJSON* value) {
    Project project{field(value, "key"), field(value, "name"), {}, count(value, "session_count")};
    project.working = count(value,"rollup_live");
    project.attention = count(value,"rollup_attn");
    if (project.name.empty()) project.name = project.key;
    auto add = [&](std::string source, std::string cwd) {
        if (source.empty() || cwd.empty()) return;
        ProjectTarget target{std::move(source), std::move(cwd)};
        if (std::find(project.targets.begin(), project.targets.end(), target) == project.targets.end())
            project.targets.push_back(std::move(target));
    };
    auto members = get(value, "members");
    cJSON* member;
    if (cJSON_GetArraySize(members)) {
        // Repository rollups can have a different checkout on each host.
        cJSON_ArrayForEach(member, members) add(field(member, "source"), field(member, "working_dir"));
    } else {
        auto sources = get(value, "sources");
        auto cwd = field(value, "working_dir");
        if (!cJSON_GetArraySize(sources)) add("local", cwd);
        cJSON_ArrayForEach(member, sources) if (cJSON_IsString(member)) add(member->valuestring, cwd);
    }
    return project;
}

Operation liveGroup(const cJSON* value, const Session& row) {
    if (row.offline || row.state == "ended" || row.state == "notLoaded")
        return Operation::Idle;
    if (!row.reason.empty() || row.state == "errored" || row.state == "restartRequired")
        return Operation::Attention;
    if (row.state == "active") return Operation::Working;
    bool wake = cJSON_IsTrue(get(value, "wake_pending")) || count(value, "running_job_count") > 0 ||
                count(value, "armed_watch_count") > 0 || count(get(value, "subagents"), "running") > 0;
    if (row.state == "warning") return wake ? Operation::Working : Operation::Attention;
    return wake ? Operation::Waiting : Operation::Idle;
}

bool navigationRows(const cJSON* result, Operation section, size_t pageSize, int& offset, bool& more,
                    std::vector<Session>& rows, std::vector<Project>& projects) {
    auto data = get(result, "data");
    auto entities = get(data, "entities");
    auto metadata = get(data, "metadata");
    cJSON *container, *children = nullptr;
    cJSON_ArrayForEach(container, get(data, "containers")) {
        if (field(get(container, "owner"), "kind") == "resource_root") {
            children = get(container, "children");
            break;
        }
    }
    if (!cJSON_IsArray(children) || !metadata || count(metadata, "offset") != offset) return false;
    more = count(metadata, "remaining") > 0;
    if (more && !children->child) return false;
    cJSON* key;
    cJSON_ArrayForEach(key, children) {
        if (!cJSON_IsString(key)) return false;
        cJSON *entity, *value = nullptr;
        cJSON_ArrayForEach(entity, entities) {
            if (field(entity, "key") == key->valuestring) {
                value = get(entity, "value");
                break;
            }
        }
        if (section == Operation::Projects) {
            auto project = projectRow(value);
            if (project.key.empty() || projects.size() >= pageSize) return false;
            projects.push_back(std::move(project));
            ++offset;
            continue;
        }
        Session row{field(value,"ref"), field(value,"title"), field(value,"project"), field(value,"state")};
        if (row.ref.empty()) return false;
        row.host = field(value,"host_id");
        if (row.title.empty()) row.title = row.ref;
        row.offline = cJSON_IsTrue(get(value, "offline"));
        if (row.offline) row.reason = "Offline";
        else if (cJSON_IsTrue(get(value, "approval_pending"))) {
            row.reason = "Approval";
            row.preview = field(value, "approval_tool");
            auto target = field(value, "approval_target");
            if (!target.empty()) row.preview += (row.preview.empty() ? "" : "  ") + target;
        } else if (cJSON_IsTrue(get(value, "ask_pending")) || cJSON_IsTrue(get(value, "awaiting_answer"))) {
            row.reason = "Question";
            row.preview = field(get(value, "question"), "text");
            row.activity.question = !row.preview.empty();
        } else if (cJSON_IsObject(get(value, "failure"))) {
            row.reason = "Failed";
            row.preview = field(get(value, "failure"), "title");
        }
        row.group = liveGroup(value, row);
#if !FREEINK_DEVICE_X4
        if (!row.offline) {
            auto tasks=get(value,"tasks"), agents=get(value,"subagents");
            auto& a=row.activity;
            a.branch=field(value,"branch");
            a.task=field(tasks,"current");
            a.intent=field(value,"running_job_intent");
            a.total=count(tasks,"total");
            a.done=count(tasks,"done");
            a.cancelled=count(tasks,"cancelled");
            a.jobs=count(value,"running_job_count");
            a.watches=count(value,"armed_watch_count");
            a.agents=count(agents,"running");
            a.failed=count(agents,"failed");
            a.unseen=cJSON_IsTrue(get(value,"unseen"));
            a.manager=cJSON_IsTrue(get(value,"manager"));
        }
#endif
        if (section == Operation::Working || section == Operation::Waiting || section == Operation::Idle) {
            if (section != row.group) {
                ++offset;
                continue;
            }
            if (rows.size() == pageSize) {
                rows.push_back(std::move(row));
                more = true;
                break;
            }
        }
        if (rows.size() >= pageSize) return false;
        ++offset;
        if (row.preview.empty()) row.preview = field(value, "last_message");
        for (char& c : row.preview) if (c == '\n' || c == '\r' || c == '\t') c = ' ';
        rows.push_back(std::move(row));
    }
    return true;
}

std::string folderName(const std::string& path) {
    return path == "/" ? path : path.substr(path.rfind('/') + 1);
}

void selectLaunch(Reading& next, const ProjectTarget& target, const std::string& project) {
    auto chat = std::make_shared<Conversation>();
    chat->target = target;
    // A kept prompt or pending start belongs to this exact checkout and model.
    chat->instance = target.key();
    chat->session = {"new:" + chat->instance, "New session", project, ""};
    next.conversation = std::move(chat);
    next.picker.reset();
    next.history = next.active = next.updates = false;
}

// A remote checkout must use its own directory tree and model catalog.
Json hostRead(const Wire& wire, const Hub& hub, const std::string& source,
              const std::string& method, const std::string& params, const std::atomic<bool>* cancel = nullptr) {
    if (source == "local") return wire.call(hub, method, params, nullptr, nullptr, nullptr, cancel);
    return wire.call(hub, "evener/host/request", R"({"host":)" + quote(source) +
                     R"(,"method":)" + quote(method) + R"(,"params":)" + params + "}",
                     nullptr, nullptr, nullptr, cancel);
}

std::string directory(const Wire& wire, const Hub& hub, const std::string& source, const std::string& path) {
    auto result = hostRead(wire, hub, source, "evener/path/validate",
                           R"({"kind":"dir","path":)" + quote(path) + "}");
    auto resolved = field(result.get(), "path");
    if (!cJSON_IsTrue(get(result.get(), "valid")) || !resolved.starts_with('/') ||
        (path != "~" && resolved != path)) return {};
    return resolved;
}

void listModels(LaunchMenu& menu, const cJSON* result, const ProjectTarget& target) {
    cJSON* item;
    cJSON_ArrayForEach(item, get(result, "data")) {
        auto provider = field(item, "provider"), model = field(item, "model");
        if (provider.empty() || model.empty() || cJSON_IsTrue(get(item, "instanceDisabled"))) continue;
        menu.choices.push_back({{target.source, target.cwd, provider, model}, field(item, "displayName")});
    }
    // Recents may include a model that no longer exists on this host.
    auto first = menu.choices.begin();
    cJSON_ArrayForEach(item, get(result, "recent")) {
        auto provider = field(item, "provider"), model = field(item, "model");
        auto found = std::find_if(first, menu.choices.end(), [&](const LaunchChoice& choice) {
            return choice.target.provider == provider && choice.target.model == model;
        });
        if (found == menu.choices.end()) continue;
        std::rotate(first, found, found+1);
        ++first;
    }
}

bool remote(const Session& session) {
    return !session.host.empty() && session.host != "local";
}

std::shared_ptr<Conversation> transcript(const cJSON* result, const Session& session) {
    auto window = get(result, "window");
    auto turns = get(result, "data");
    if (!window || (!cJSON_IsArray(turns) && count(window, "servedTurns") != 0)) return {};
    auto page = std::make_shared<Conversation>();
    page->session = session;
    if (page->session.offline) {
        page->session.offline = false;
        page->session.reason.clear();
    }
    // The Hub counts logical turns, and one turn can arrive in interleaved
    // fragments. Remove every fragment of the remote lookahead together.
    auto start = cJSON_GetArrayItem(turns, 0);
    auto first = start;
    auto oldest = field(start, "id");
    const bool single = remote(session);
    if (single) {
        auto turn = start;
        while (turn && field(turn, "id") == oldest) turn = turn->next;
        if (turn) first = turn;
    } else if (cJSON_GetArraySize(turns) > transcriptRows) first = start->next;
    // The system prelude has no earlier history. withheldTurns only counts
    // budget cuts within the requested window.
    if (oldest != "turn_system" && (first != start || count(window, "withheldTurns") > 0))
        page->older = field(first, "id");
    auto append = [&](const cJSON* turn) {
        auto elision = get(turn, "elision");
        if (count(elision,"capWithheld") || count(elision,"truncatedBeyondCursorLimit") ||
            count(elision,"elidedBeyondCursorLimit")) page->partial = true;
        cJSON* item;
        cJSON_ArrayForEach(item, get(turn, "items")) {
            auto type = field(item, "type");
            bool user = type == "userMessage" || (type == "steering" && field(item, "source") == "user");
            if (!user && type != "agentMessage") continue;
            auto text = field(item, "text");
            if (cJSON_IsTrue(get(item,"truncated"))) text += "\n[Message shortened by Hub]";
            if (!text.empty()) page->messages.push_back({user, std::move(text)});
        }
    };
    for (auto turn = first; turn; turn = turn->next) {
        if (single && first != start && field(turn, "id") == oldest) continue;
        append(turn);
    }
    // A tool-only turn can displace the last exchange. Use the lookahead
    // we already have and move the exclusive cursor past every fragment.
    if (single && first != start && page->messages.empty() && oldest != "turn_system") {
        for (auto turn = start; turn; turn = turn->next)
            if (field(turn, "id") == oldest) append(turn);
        page->older = oldest;
    }
    return page;
}

std::string turnPage(const std::string& ref, const std::string& window) {
    return R"({"ref":)" + quote(ref) + R"(,"turnWindow":)" + window +
        R"(,"itemTypes":["messages"],"messageBytes":)" + std::to_string(messageBytes) +
        R"(,"windowBudgetBytes":)" + std::to_string(windowBudget) + "}";
}

// A typed session outage can arrive even when the list still shows the
// host online. Access errors and invalid pages must not become previews.
void readFailure(Reading& next, const Json& error) {
    if (!error) next.problem = "No Hub reply";
    else if (count(error.get(), "code") == -32014 &&
             field(get(error.get(), "data"), "evenerErrorInfo") == "sessionUnavailable")
        next.problem = "Session unavailable";
}

// Keep the subscription and its bounded first page on one authenticated socket.
// A daemon restart between the two responses invalidates the session identity.
std::shared_ptr<Conversation> latestPage(const Wire& wire, const Hub& hub, const Session& session,
                                         Reading& next, std::shared_ptr<Subscription>* watch, int limit,
                                         const std::atomic<bool>* cancel = nullptr,
                                         std::shared_ptr<Subscription>* idle = nullptr) {
    auto request = turnPage(session.ref, R"({"latest":)" + std::to_string(limit) + "}");
    Json error(nullptr, cJSON_Delete);
#if defined(A4_SIMULATOR) || defined(PLUS_SIMULATOR)
    // A read-only preview needs no subscription or writable instance identity.
    // Fetching the thread header would add a second trip to the remote host.
    if (wire.readOnly() && cancel) {
        auto start = std::chrono::steady_clock::now();
        auto previous = idle ? *idle : nullptr;
        auto turns = wire.call(hub, "thread/turns/list", request, idle, &error, nullptr, cancel);
        if (!turns) readFailure(next, error);
        next.active = session.state == "active";
        auto page = transcript(turns.get(), session);
        if (page) {
            auto elapsed = std::chrono::steady_clock::now() - start;
            page->reusedConnection = previous && idle && previous==*idle;
            page->latestReadMs = std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
        }
        return page;
    }
#endif
    std::shared_ptr<Subscription> connection;
    if (idle) connection=std::move(*idle);
    auto params = threadHeader(session.ref);
    if (watch) params += R"(,"subscribe":true,"replaceSubscription":true)";
    auto header = wire.call(hub, "thread/read", params + "}", &connection, &error, &next.canTranscribe, cancel);
    if (!header) readFailure(next, error);
    auto thread = get(header.get(), "thread");
    auto meta = get(thread, "evener");
    if (!connection || field(meta, "ref") != session.ref) return {};
    auto turns = latestTurns(*connection, session.ref, request, &error);
    if (!turns) readFailure(next, error);
    for (auto key : {"bootGeneration", "epoch"}) {
        auto start = get(header.get(), key);
        auto end = get(turns.get(), key);
        if (start && end && !cJSON_Compare(start, end, true)) return {};
    }
    auto page = transcript(turns.get(), session);
    if (!page) return {};
    page->instance = field(meta, "instanceId");
    next.active = field(get(thread, "status"), "type") == "active";
    if (watch) *watch = std::move(connection);
    else if (idle) *idle = std::move(connection);
    return page;
}
}

Reader::Reader(const Wire& w, std::string (*i)(), bool (*s)(const Hub&), Follow live, HubSelection selection)
    : wire(w), invite(i), save(s), follow(live), select(selection) {}

#if !FREEINK_DEVICE_X4
Reader::~Reader() {
    stopPrefetch = true;
    recent.reset();
}

void Reader::resetWindows() {
    if (follow==Follow::All) return;
    auto empty=std::make_unique<RecentWindows>();
    // Exchange the cache under the same lock as submit(). Retire a pending
    // read outside the lock so a Hub change cannot stall the display.
    std::lock_guard lock(mutex);
    stopPrefetch = true;
    recent.swap(empty);
}

bool Reader::prefetch(int64_t now,bool visible) {
    std::lock_guard lock(mutex);
    if (!recent || beforeRead || !current || current->busy) return false;
    auto& windows = *recent;
    if (!visible) {
        windows.due = 0;
        stopPrefetch = true;
    }
    windows.collect(stopPrefetch);
    if (!windows.due || now<windows.due || windows.fetching.valid()) return false;
    windows.due = 0;
    auto row = current->session(current->listAnchor);
    if (!row || row->offline || current->conversation || windows.find(*row)) return false;
    windows.focus = *row;
    stopPrefetch = false;
    return windows.fetching.start(
        [this,server=hub,session=*row,channel=std::move(windows.channel)]() mutable {
            Reading state;
            auto page = latestPage(wire,server,session,state,nullptr,remote(session) ? 2 : transcriptRows+1,&stopPrefetch,&channel);
            return RecentWindows::Result{std::move(channel),std::move(page),state.problem,std::chrono::steady_clock::now()};
        });
}

// Thread creation failed before the request could leave the device.
void Reader::failRead() {
    std::lock_guard lock(mutex);
    auto failed=std::make_shared<Reading>(*current);
    failed->problem="Not enough memory to read.";
    current=std::move(failed);
    request={};
    beforeRead.reset();
    provisional.reset();
}

bool Reader::prefetching() {
    std::lock_guard lock(mutex);
    return recent && recent->fetching.valid() && !recent->fetching.ready();
}
#endif

void Reader::start(Hub saved) {
#if !FREEINK_DEVICE_X4
    resetWindows();
#endif
    Reading next;
    if (saved.valid()) {
        hub = std::move(saved);
        next.address = hub.authority();
        next.paired = true;
    }
    publish(next);
}

void Reader::submit(Request command) {
    if (command.op==Operation::CancelRead) {
        cancelRead();
        return;
    }
    std::lock_guard lock(mutex);
    if (command.op == Operation::CancelModels) {
        if (current && current->loadingModels) cancelModels = true;
        return;
    }
    if (beforeRead) return;
    if (command.op == Operation::Cancel || (request.op == Operation::None && current && !current->busy)) {
#if !FREEINK_DEVICE_X4
        if (recent) {
            auto op = command.op;
            auto row = op==Operation::Open ? current->session(command.ref) : nullptr;
            recent->due = 0;
            recent->collect(stopPrefetch);
            if (!row || *row!=recent->focus || follow==Follow::Conversation) stopPrefetch = true;
            bool turning = current->conversation &&
                (op==Operation::Older || op==Operation::Newer || op==Operation::Refresh);
            if (wire.readOnly() || row || turning) {
                beforeRead = current;
                stopRead = false;
                auto chat = row ? recent->find(*row) : turning ? current->conversation : nullptr;
                if (chat) {
                    auto reading = std::make_shared<Reading>(*current);
                    reading->busy = true;
                    reading->problem.clear();
                    reading->conversation = chat;
                    provisional = std::move(reading);
                }
            }
        }
#endif
        request = std::move(command);
    }
}

bool Reader::cancelRead() {
    std::lock_guard lock(mutex);
    if (!beforeRead) return false;
    stopRead = true;
#if !FREEINK_DEVICE_X4
    stopPrefetch = true;
#endif
    return true;
}

// Cancel restores the page from before the request. The busy snapshot
// has already cleared its error, which a cancelled retry must preserve.
bool Reader::finishRead(Reading& next) {
    std::lock_guard lock(mutex);
    auto page = std::move(beforeRead);
    if (!stopRead.exchange(false) || !page) return true;
    next = *page;
    return false;
}

std::shared_ptr<const Reading> Reader::view() {
    std::lock_guard lock(mutex);
#if !FREEINK_DEVICE_X4
    if (provisional) return provisional;
#endif
    return current;
}

#if defined(A4_SIMULATOR) || defined(PLUS_SIMULATOR)
// The foreground loop accepts a complete snapshot at an input boundary.
// Keep its own ordering, selected page and the matching Hub pagination cursor.
bool Reader::updateLive(const Reading& batch) {
    auto prior=view();
    if (!wire.readOnly() || !prior->canFollowLive() || !batch.canFollowLive() ||
        prior->address!=batch.address || !batch.problem.empty()) return false;
    Reading next=batch;
    next.listAnchor=prior->listAnchor;
    next.byProject=prior->byProject;
    if (next==*prior) return false;
    publish(next);
    return true;
}
#endif

void Reader::publish(const Reading& next) {
    auto state = std::make_shared<Reading>(next);
    std::lock_guard lock(mutex);
    if (!state->busy && request.op == Operation::None) {
        beforeRead.reset();
#if !FREEINK_DEVICE_X4
        provisional.reset();
#endif
    }
    // Serialize completion with a final Cancel tap on the loading page.
    if (current && current->loadingModels && cancelModels) {
        state->picker.reset();
        state->problem.clear();
    }
    current = std::move(state);
}

void Reader::poll(Reading& next, int64_t now) {
    auto reply = wire.claim(*pairing);
    {
        std::lock_guard lock(mutex);
        if (request.op == Operation::Cancel) return;
    }
    nextPoll = now + 1200;
    if (reply.empty()) {
        next.problem = "Waiting for Hub. Retrying...";
        return;
    }
    Hub candidate;
    switch (pairing->receive(reply, candidate)) {
        case Claim::Pending: next.pending = true; return;
        case Claim::Expired: next.problem = "Invitation expired."; break;
        case Claim::Rejected: next.problem = "Another device was chosen."; break;
        case Claim::Invalid: next.problem = "Invalid Hub approval."; break;
        case Claim::Approved:
            if (!save(candidate)) {
                next.problem = "Unable to save Hub settings.";
                break;
            }
            watch.reset();
            hub = std::move(candidate);
#if !FREEINK_DEVICE_X4
            resetWindows();
#endif
            next = {};
            next.paired = true;
            boundaries.clear();
            historyPositions.clear();
            load(next, {Operation::Live});
            break;
    }
    pairing.reset();
    next.address = hub.valid() ? hub.authority() : "";
    next.comparison.clear();
    next.pending = false;
}

void Reader::load(Reading& next, const Request& command, std::string before) {
    auto op = command.op;
    const bool subscribe = follow != Follow::Manual;
    if (next.picker || op == Operation::NewSession || op == Operation::Locations ||
        op == Operation::LaunchProjects || op == Operation::Folders || op == Operation::Models) {
        launchOptions(next, command);
        return;
    }
    if (op == Operation::Started) {
        if (!next.conversation || !next.conversation->starting() || command.ref.empty()) return;
        // Creation succeeded even if the immediate read fails. Leave a
        // refreshable session, with no way to launch that prompt again.
        auto chat = std::make_shared<Conversation>();
        chat->session = {command.ref, "New session", next.conversation->session.project, "active"};
        chat->session.host = next.conversation->target.source;
        next.conversation = std::move(chat);
        load(next, {Operation::Refresh});
        if (!next.problem.empty()) next.problem = "Session started. Tap Latest to load.";
        return;
    }
    if (next.conversation && next.conversation->starting() && op != Operation::Back) return;
    if (op == Operation::Back) {
        if (subscribe && next.conversation && !next.conversation->starting()) {
            auto id = next.conversation->instance;
            if (boundaries.empty()) historyPositions.erase(id);
            else {
                if (historyPositions.size() >= 32) historyPositions.erase(historyPositions.begin());
                historyPositions[id] = std::move(boundaries);
            }
        }
        next.conversation.reset();
        next.history = false;
        boundaries.clear();
        watch.reset();
        if (follow == Follow::All || !next.project.key.empty()) load(next, {Operation::Refresh});
        return;
    }
    if (op == Operation::Open || op == Operation::Older || op == Operation::Newer ||
        (op == Operation::Refresh && next.conversation)) {
        Session selected;
        if (op == Operation::Open) {
            auto row = next.session(command.ref);
            if (!row) return;
            selected = *row;
        } else {
            if (!next.conversation) return;
            selected = next.conversation->session;
        }
        if (op == Operation::Older && before.empty()) before = next.conversation->older;
        if (op == Operation::Newer && boundaries.size() > 1) before = boundaries[boundaries.size()-2];
        // Reading a remote turn requires another Hub hop. Fetch one display
        // turn plus the lookahead needed for an exclusive before cursor.
        int limit = remote(selected) ? 2 : transcriptRows + 1;
        auto cancel = beforeRead ? &stopRead : nullptr;
        std::shared_ptr<Conversation> chat;
        std::shared_ptr<Subscription>* channel = nullptr;
#if !FREEINK_DEVICE_X4
        if (recent) channel = &recent->channel;
#endif
        if (before.empty()) {
#if !FREEINK_DEVICE_X4
            // A tap on the focused row joins its one pending read on the
            // worker. A different row never waits for abandoned speculation.
            if (recent && recent->fetching.valid() && !stopPrefetch && selected==recent->focus) {
                auto result = recent->fetching.get();
                recent->channel = std::move(result.channel);
                chat = std::move(result.page);
                next.problem = result.problem;
                next.active = selected.state=="active";
            } else
#endif
            {
                auto idle = subscribe && watch && channel ? &watch : channel;
                chat = latestPage(wire, hub, selected, next, subscribe ? &watch : nullptr, limit, cancel, idle);
            }
            if (chat) next.updates = false;
        } else {
            auto window = R"({"before":{"turnId":)" + quote(before) + R"(,"limit":)" +
                std::to_string(limit) + "}}";
            Json error(nullptr, cJSON_Delete);
            auto result = wire.call(hub, "thread/turns/list", turnPage(selected.ref, window),
                                    channel, &error, &next.canTranscribe, cancel);
            if (!result) readFailure(next, error);
            chat = transcript(result.get(), selected);
            if (chat) chat->instance = next.conversation->instance;
        }
        if (cancel && !finishRead(next)) {
            if (op==Operation::Open) watch.reset();
            return;
        }
#if !FREEINK_DEVICE_X4
        if (recent && before.empty()) {
            if (chat) recent->save(chat);
            else recent->forget(selected.ref);
        }
#endif
        if (!chat || (!before.empty() && chat->older == before)) {
            if (op == Operation::Open && !next.problem.empty()) {
                // Keep the tapped row and its excerpt available. Latest can
                // resolve the same ref again, without binding a draft to it.
                auto preview = std::make_shared<Conversation>();
                preview->session = selected;
                preview->previewOnly = true;
                next.conversation = std::move(preview);
                next.listAnchor = selected.ref;
                next.history = next.active = next.updates = false;
                boundaries.clear();
                watch.reset();
            } else if (next.problem.empty()) next.problem = "Could not read this conversation.";
            return;
        }
        if (op == Operation::Older) boundaries.push_back(before);
        else if (op == Operation::Newer && !boundaries.empty()) boundaries.pop_back();
        else boundaries.clear();
        next.conversation = std::move(chat);
        if (op == Operation::Open) next.listAnchor = command.ref;
        next.history = !boundaries.empty();
        if (op == Operation::Open && subscribe) {
            // Restore only after obtaining a fresh subscription for the same instance.
            auto mark = historyPositions.find(next.conversation->instance);
            if (mark != historyPositions.end()) {
                auto cursor = mark->second.back();
                mark->second.pop_back();
                boundaries = std::move(mark->second);
                historyPositions.erase(mark);
                load(next, {Operation::Older}, cursor);
                if (!next.history) boundaries.clear();
            }
        }
        return;
    }
    if (!browse(next, command)) next.problem = "Could not load list. Refresh.";
#if defined(EVENER_TRIAL) || defined(EVENER_HOME)
    else {
        ESP_LOGI("Evener", "navigation rows=%u more=%u", unsigned(next.sessions.size()), unsigned(next.more));
        ESP_LOGI("Evener", "speech=%s", next.canTranscribe ? "ready" : "unavailable");
    }
#endif
}

void Reader::launchOptions(Reading& next, const Request& command) {
    constexpr int pageSize = LaunchMenu::rows;
    auto op = command.op;
    auto chat = next.conversation;
    auto old = next.picker;
    if (chat && !chat->starting()) return;
    if (op == Operation::Back) {
        next.picker.reset();
        return;
    }
    if (op == Operation::NewSession) {
        boundaries.clear();
        watch.reset();
        const auto& project = next.project;
        if (!project.targets.empty()) {
            auto target = project.targets.begin();
            if (chat) {
                target = std::find_if(target, project.targets.end(), [&](const ProjectTarget& t) {
                    return t.sameFolder(chat->target);
                });
                if (target == project.targets.end() || ++target == project.targets.end()) target = project.targets.begin();
            }
            selectLaunch(next, *target, project.name);
            return;
        }
        op = Operation::Locations;
    }
    auto menu = std::make_shared<LaunchMenu>();
    menu->source = chat ? chat->target.source : "local";
    auto path = command.ref;
    if (old && (op == Operation::Next || op == Operation::Previous)) {
        bool forward = op == Operation::Next;
        if (forward ? !old->later() : !old->earlier()) return;
        if (forward ? old->page + LaunchMenu::rows < old->choices.size() : old->page > 0) {
            *menu = *old;
            menu->page = forward ? old->page + LaunchMenu::rows : old->page - LaunchMenu::rows;
            next.picker = menu;
            return;
        }
        op = old->kind;
        path = old->folder;
        menu->offset = old->offset + (forward ? pageSize : -pageSize);
    }
    if (old && (op == Operation::Providers || op == Operation::Models)) {
        auto catalog = old->allModels ? old->allModels : old;
        if (catalog->kind != Operation::Models) return;
        if (op == Operation::Models) {
            next.picker = catalog;
            return;
        }
        menu->kind = Operation::Providers;
        menu->allModels = catalog;
        for (const auto& model : catalog->choices) {
            const auto& provider = model.target.provider;
            if (std::none_of(menu->choices.begin(), menu->choices.end(),
                    [&](const LaunchChoice& choice){ return choice.name == provider; }))
                menu->choices.push_back({{menu->source, "", provider}, provider});
        }
        next.picker = menu;
        return;
    }
    if (old && op == Operation::UseFolder && old->kind == Operation::Folders) {
        ProjectTarget target{old->source, old->folder};
        if (chat && chat->target.sameFolder(target)) next.picker.reset();
        else selectLaunch(next, target, folderName(old->folder));
        return;
    }
    if (old && op == Operation::Choose) {
        if (old->kind == Operation::Models && chat && path.empty()) {
            selectLaunch(next, {chat->target.source, chat->target.cwd}, chat->session.project);
            return;
        }
        auto row = std::find_if(old->choices.begin(), old->choices.end(),
                                [&](const LaunchChoice& choice){ return choice.target.key() == path; });
        if (row == old->choices.end()) return;
        if (old->kind == Operation::Providers) {
            menu->kind = Operation::Models;
            menu->allModels = old->allModels;
            for (const auto& model : menu->allModels->choices)
                if (model.target.provider == row->name) menu->choices.push_back(model);
            next.picker = menu;
            return;
        }
        if (old->kind == Operation::Folders) {
            op = Operation::Folders;
            path = row->target.cwd;
        } else {
            if (old->kind == Operation::Locations &&
                directory(wire, hub, row->target.source, row->target.cwd).empty()) {
                next.problem = "Folder unavailable. Choose another.";
                return;
            }
            if (old->kind != Operation::Models && chat && row->target.sameFolder(chat->target))
                next.picker.reset();
            else selectLaunch(next, row->target, old->kind == Operation::Models ? chat->session.project : row->name);
            return;
        }
    }
    menu->kind = op;
    if (op == Operation::Models && chat) {
        auto result = hostRead(wire, hub, menu->source, "model/list", R"({"cwd":)" + quote(chat->target.cwd) + "}", &cancelModels);
        if (!cJSON_IsArray(get(result.get(), "data"))) {
            next.problem = "Could not load models. Tap Model to retry.";
            return;
        }
        listModels(*menu, result.get(), chat->target);
    } else if (op == Operation::LaunchProjects) {
        auto result = wire.call(hub, "evener/navigation/read",
            R"({"representationVersion":3,"resource":"catalog","catalog":"projects","offset":)" +
            std::to_string(menu->offset) + R"(,"limit":)" + std::to_string(pageSize) + "}");
        std::vector<Session> rows;
        std::vector<Project> projects;
        int offset = menu->offset;
        if (!navigationRows(result.get(), Operation::Projects, pageSize, offset, menu->more, rows, projects)) {
            next.problem = "Could not load projects.";
            return;
        }
        for (const auto& project : projects)
            for (const auto& target : project.targets) menu->choices.push_back({target, project.name});
        // A catalog page can expand to several screens of checkouts.
        if (command.op == Operation::Previous && !menu->choices.empty())
            menu->page = (menu->choices.size()-1) / LaunchMenu::rows * LaunchMenu::rows;
    } else if (op == Operation::Locations || op == Operation::Folders) {
        bool folders = op == Operation::Folders;
        std::string params = "{";
        if (folders) {
            if (path.empty()) path = chat ? chat->target.cwd : "~";
            menu->folder = directory(wire, hub, menu->source, path);
            if (menu->folder.empty()) {
                next.problem = "Folder unavailable. Choose another.";
                return;
            }
            auto prefix = menu->folder == "/" ? "/" : menu->folder + "/";
            params += R"("prefix":)" + quote(prefix) + R"(,"includeFiles":false,)";
        }
        // Both Hub APIs return a prefix of the listing, without a cursor.
        params += R"("limit":)" + std::to_string(menu->offset + pageSize + 1) + "}";
        auto result = hostRead(wire, hub, menu->source, folders ? "evener/paths/complete" : "evener/projects/recent", params);
        auto data = get(result.get(), "data");
        if (!cJSON_IsArray(data)) {
            next.problem = "Could not load folders.";
            return;
        }
        menu->more = cJSON_GetArraySize(data) > menu->offset + pageSize;
        auto item = cJSON_GetArrayItem(data, menu->offset);
        for (int i = 0; item && i < pageSize; ++i, item = item->next) {
            if (!cJSON_IsString(item) || item->valuestring[0] != '/') continue;
            menu->choices.push_back({{menu->source, item->valuestring}, folderName(item->valuestring)});
        }
    } else return;
    next.picker = std::move(menu);
}

bool Reader::browse(Reading& next, const Request& command) {
#if FREEINK_DEVICE_X4
    constexpr int pageSize = 6;
#else
    constexpr int pageSize = 12;
#endif
    auto op = command.op;
    auto section = next.section;
    auto project = next.project;
    int start = next.offset;
    if (op == Operation::Previous) {
        start = previousOffsets.empty() ? std::max(0, start-pageSize) : previousOffsets.back();
    } else if (op == Operation::Next) {
        if (!next.more) return true;
        start = next.nextOffset;
    } else if (op != Operation::Refresh) {
        start = op == Operation::Projects && !project.key.empty() ? catalogOffset : 0;
        section = op;
        if (op == Operation::Project) {
            auto row = std::find_if(next.projects.begin(), next.projects.end(),
                                    [&](const Project& p){ return p.key == command.ref; });
            if (row == next.projects.end()) return false;
            project = *row;
            section = Operation::Current;
        }
    }
    std::string resource;
    if (section == Operation::Current || section == Operation::Recent || section == Operation::Archived) {
        if (project.key.empty()) return false;
        auto tier = section == Operation::Current ? "current" : section == Operation::Recent ? "recent" : "archived";
        resource = R"("resource":"project_page","catalog":"projects","projectKey":)" + quote(project.key) +
                   R"(,"tier":)" + quote(tier);
    } else {
        project = {};
        resource = section == Operation::Projects ? R"("resource":"catalog","catalog":"projects")" :
                   section == Operation::Attention ? R"("resource":"section","section":"needs_you")" :
                                                     R"("resource":"section","section":"live")";
    }
    // The Hub serves Needs you separately. For the other three groups, scan
    // bounded Live pages to the first further match and keep its source offset.
    bool filter = section == Operation::Working || section == Operation::Waiting || section == Operation::Idle;
    std::vector<Session> rows;
    std::vector<Project> projects;
    int offset = start;
    auto cancel = wire.readOnly() && follow == Follow::Manual ? &stopRead : nullptr;
    bool more;
    do {
        auto params = R"({"representationVersion":3,)" + resource + R"(,"offset":)" + std::to_string(offset) +
                      R"(,"limit":)" + std::to_string(filter ? 2*pageSize : pageSize) + "}";
        auto result = wire.call(hub, "evener/navigation/read", params, follow == Follow::All ? &watch : nullptr,
                                nullptr, &next.canTranscribe, cancel);
        if (!navigationRows(result.get(), section, pageSize, offset, more, rows, projects))
            return cancel && !finishRead(next);
    } while (filter && more && rows.size() <= pageSize && !(cancel && cancel->load()));
    if (cancel && !finishRead(next)) return true;
    if (rows.size() > pageSize) rows.pop_back();
    if (section == Operation::Live)
        std::stable_sort(rows.begin(), rows.end(), [](const Session& a, const Session& b){ return a.group < b.group; });
    if (op == Operation::Next) previousOffsets.push_back(next.offset);
    else if (op == Operation::Previous && !previousOffsets.empty()) previousOffsets.pop_back();
    else if (op != Operation::Refresh) previousOffsets.clear();
    if (section == Operation::Projects) catalogOffset = start;
    if (op == Operation::Previous) {
        // Enter the preceding batch on its last screen, even after filtering.
        if (!projects.empty()) next.listAnchor = projects.back().key;
        else if (!rows.empty()) next.listAnchor = rows.back().ref;
        else next.listAnchor.clear();
    } else if (op == Operation::Projects) next.listAnchor = next.project.key;
    else if (op != Operation::Refresh) next.listAnchor.clear();
    next.nextOffset = offset;
    next.offset = start;
    next.more = more;
    if (section!=next.section || !project.key.empty() || rows.empty()) next.byProject=false;
    next.section = section;
    next.sessions = std::move(rows);
    if (next.byProject && op==Operation::Previous)
        next.listAnchor=next.sessions[next.projectOrder().back()].ref;
    next.projects = std::move(projects);
    next.project = std::move(project);
    return true;
}

// Keep the displayed window immutable until the reader asks for the latest page.
void Reader::listen(int64_t now) {
    auto chat = current->conversation;
    if (chat && (chat->starting() || chat->previewOnly)) return;
    auto ref = chat ? chat->session.ref : "";
    if (!watch) {
        if (now < reconnectAt) return;
        reconnectAt = now + 3000;
        if (!chat) {
            submit({Operation::Refresh});
            return;
        }
        Reading next = *current;
        auto latest = latestPage(wire, hub, chat->session, next, &watch, 1);
        if (!latest) return;
        if (chat->instance != latest->instance) next.updates = true;
        if (!latest->messages.empty() && !next.history) {
            auto& tail = latest->messages.back();
            if (chat->messages.empty() || tail.user != chat->messages.back().user ||
                tail.text != chat->messages.back().text) next.updates = true;
        }
        publish(next);
    }
    auto change = receive(*watch, ref);
    if (change == Change::None) return;
    if (change == Change::Closed) {
        watch.reset();
        if (current->canTranscribe) {
            Reading next = *current;
            next.canTranscribe = false;
            publish(next);
        }
        return;
    }
    if (change == Change::SpeechEnabled || change == Change::SpeechDisabled || change == Change::ProviderChange) {
        Reading next = *current;
        if (change == Change::ProviderChange) wire.initialize(hub, &next.canTranscribe);
        else next.canTranscribe = change == Change::SpeechEnabled;
        if (next.canTranscribe != current->canTranscribe) publish(next);
        return;
    }
    if (change == Change::Sessions) {
        submit({Operation::Refresh});
        return;
    }
    Reading next = *current;
    if (change == Change::Content) next.updates = true;
    else next.active = change == Change::Active;
    if (next.updates != current->updates || next.active != current->active) publish(next);
}

// Only the network worker calls work. User actions and immutable snapshots cross threads.
void Reader::work(bool online, int64_t now) {
    Request command;
    {
        std::lock_guard lock(mutex);
        command = std::move(request);
        request = {};
    }
    const bool reconnect = online && !connected;
    connected = online;
    if (!online) {
        watch.reset();
        if (current->canTranscribe) {
            Reading next = *current;
            next.canTranscribe = false;
            publish(next);
        }
    }
    // Renew speech availability without replacing the current page or its scroll position.
    if (reconnect && command.op == Operation::None && !pairing && current->conversation &&
        (follow == Follow::Manual || current->conversation->starting())) {
        Reading next = *current;
        wire.initialize(hub, &next.canTranscribe);
        if (next.canTranscribe != current->canTranscribe) publish(next);
        return;
    }
    const bool listening = follow == Follow::All || (follow == Follow::Conversation && current->conversation);
    if (current->picker && command.op == Operation::None) return;
    if (listening && command.op == Operation::None && !pairing && online && hub.valid() && !reconnect) {
        listen(now);
        return;
    }
    const bool restore = command.op == Operation::None && !pairing && reconnect && hub.valid() && !current->conversation;
    if (restore) command.op = Operation::Refresh;
    if (command.op == Operation::None && (!pairing || (now < expires && (!online || now < nextPoll)))) return;
    Reading next = *current;
    next.problem.clear();
    if (command.op == Operation::Cancel || (pairing && now >= expires)) {
        if (command.op != Operation::Cancel) next.problem = "Invitation expired.";
        pairing.reset();
        next.address = hub.valid() ? hub.authority() : "";
        next.comparison.clear();
        next.pending = false;
    } else if (!pairing && select &&
               (command.op == Operation::SwitchHub || command.op == Operation::ForgetHub)) {
        auto chosen = select(command.op, command.ref);
        if (!chosen.valid()) next.problem = "Could not update saved Hubs.";
        else if (command.op == Operation::SwitchHub) {
            watch.reset();
            boundaries.clear();
            historyPositions.clear();
            connected = false;
            hub = std::move(chosen);
#if !FREEINK_DEVICE_X4
            resetWindows();
#endif
            next = {};
            next.address = hub.authority();
            next.paired = true;
        }
    } else if (command.op==Operation::Locate) {
        // A roller stop belongs to the loaded batch. The roster can
        // change between painting the stop and receiving its release.
        bool present=next.section==Operation::Projects ?
            std::any_of(next.projects.begin(),next.projects.end(),
                        [&](const Project& p){ return p.key==command.ref; }) :
            next.session(command.ref)!=nullptr;
        if (present && !next.conversation && !next.picker) next.listAnchor=std::move(command.ref);
        next.problem=current->problem;
    } else if (command.op==Operation::ByProject || command.op==Operation::ByStatus) {
        // Changing the order is local, including while offline.
        if (!next.conversation && !next.picker && next.session(command.ref)) {
            next.byProject=command.op==Operation::ByProject;
            next.listAnchor=command.ref;
            next.problem=current->problem;
        }
    } else if ((command.op == Operation::Next || command.op == Operation::Previous) &&
               !command.ref.empty() && !next.picker && !next.conversation) {
        // Only the batch boundary needs the Hub or a loading frame.
        next.listAnchor = std::move(command.ref);
    } else if (!online && command.op != Operation::Back && command.op != Operation::Started) {
        next.problem = "Connect Tailscale to refresh.";
        if (beforeRead) finishRead(next);
    } else if (command.op == Operation::Pair) {
        auto attempt = std::make_unique<Pairing>();
        Pairing::Secret key;
        randombytes_buf(key.data(), key.size());
        const bool sound = !command.invitation.empty();
        if (!sound && invite) command.invitation = invite();
        bool ok = attempt->begin(command.invitation, key);
        sodium_memzero(command.invitation.data(), command.invitation.size());
        sodium_memzero(key.data(), key.size());
#ifndef ESP_PLATFORM
        if (!ok || !wire.accepts(attempt->destination())) {
            next.problem = ok ? "Chirp is for a different Hub." : "Check address and Tailscale mode.";
            publish(next);
            return;
        }
#endif
        if (ok) {
            pairing = std::move(attempt);
            next.address = pairing->destination().authority();
            next.comparison = pairing->code();
            expires = now + 600000;
            // The network worker needs the invitation's peer before the first claim.
            nextPoll = now;
        } else next.problem = sound ? "Check address and Tailscale mode." : "Check evener.invite on microSD.";
    } else if (pairing) {
        poll(next, now);
    } else if (hub.valid()) {
        // Local catalog navigation needs no intermediate e-ink frame.
        bool local = next.picker && (next.picker->kind == Operation::Models || next.picker->kind == Operation::Providers);
        if (!local) {
            cancelModels = false;
            next.restoringList = restore && (!next.sessions.empty() || !next.projects.empty());
            next.loadingModels = command.op == Operation::Models;
            next.busy = true;
            publish(next);
        }
        load(next, command);
        next.busy = next.loadingModels = next.restoringList = false;
    }
#if !FREEINK_DEVICE_X4
    if (recent && online && next.problem.empty() && !next.conversation && !next.picker &&
        (command.op==Operation::Locate || command.op==Operation::Next || command.op==Operation::Previous) &&
        next.session(next.listAnchor)) {
        std::lock_guard lock(mutex);
        if (request.op==Operation::None) recent->due = now+300;
    }
#endif
    publish(next);
}
}
