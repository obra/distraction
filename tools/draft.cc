#include "draft.h"
#include <algorithm>
#include <fstream>
#include <sodium.h>
#include <unistd.h>

namespace evener {
namespace {
constexpr size_t limit = 8000;
bool accepted(const cJSON* receipt, const Draft& draft) {
    auto disposition = field(receipt, "disposition");
    auto instance = field(receipt, "instanceId");
    return field(receipt, "clientMutationId") == draft.mutation &&
           (instance.empty() || instance == draft.instance) &&
           (disposition == "applied" || disposition == "replayed");
}
}

#ifndef ESP_PLATFORM
std::string Draft::path() const {
    // The simulator has one Hub per private workspace. Session refs are opaque.
    std::string key = ref + '\0' + instance;
    unsigned char id[16];
    crypto_generichash(id, sizeof(id), reinterpret_cast<const unsigned char*>(key.data()), key.size(), nullptr, 0);
    char hex[33];
    return std::string(".draft-") + sodium_bin2hex(hex, sizeof(hex), id, sizeof(id));
}

Draft Draft::load(std::string ref, std::string instance) {
    Draft draft;
    draft.ref = std::move(ref);
    draft.instance = std::move(instance);
    std::ifstream file(draft.path());
    std::string record;
    if (std::getline(file, record)) {
        auto saved = parse(record);
        draft.text = field(saved.get(), "text");
        draft.mutation = field(saved.get(), "mutation");
        draft.method = field(saved.get(), "method");
        draft.cursor = draft.text.size();
    }
    return draft;
}

bool Draft::save() const {
    auto name = path();
    std::string record = R"({"text":)" + quote(text) + R"(,"mutation":)" + quote(mutation) +
                         R"(,"method":)" + quote(method) + "}";
    auto temp = name + "-XXXXXX";
    int fd = mkstemp(temp.data());
    if (fd < 0) return false;
    bool ok = write(fd, record.data(), record.size()) == ssize_t(record.size()) && !fsync(fd);
    if (!close(fd) && ok && !rename(temp.c_str(), name.c_str())) return true;
    unlink(temp.c_str());
    return false;
}
#endif

bool Draft::appendTake(const std::string& value) {
    if (value.empty() || !mutation.empty()) return false;
    cursor = text.size();
    return insert(text.empty() ? value : " " + value);
}

bool Draft::replaceWord(size_t start, const std::string& value) {
    constexpr auto spaces = " \t\r\n";
    if (!mutation.empty() || start >= text.size() || text.find_first_not_of(spaces, start) != start ||
        (start && text.find_last_of(spaces, start-1) != start-1)) return false;
    auto end = std::min(text.find_first_of(spaces, start), text.size());
    // Keep punctuation belonging to the original sentence. A one-word
    // correction may be returned as a standalone sentence by the provider.
    constexpr auto punctuation = ".,!?;:";
    auto last = text.find_last_not_of(punctuation, end-1);
    if (last == text.npos || last < start) return false;
    end = last+1;
    auto first = value.find_first_not_of(spaces);
    auto finish = value.find_last_not_of(" \t\r\n.,!?;:");
    if (first == value.npos || finish == value.npos || finish < first) return false;
    size_t size = finish-first+1;
    if (text.size()-(end-start)+size > limit) return false;
    text.replace(start, end-start, value, first, size);
    cursor = text.size();
    return true;
}

bool DraftShelf::keep(Draft& draft) {
    if (draft.text.empty() || draft.instance.empty() || draft.ref.empty() ||
        kept.size() >= 8 || kept.contains(draft.ref)) return false;
    auto ref = draft.ref;
    kept.emplace(std::move(ref), std::move(draft));
    draft = {};
    return true;
}

bool DraftShelf::resume(Draft& draft, const std::string& ref, const std::string& instance) {
    auto item = kept.find(ref);
    if (!draft.ref.empty() || item == kept.end() || instance != item->second.instance) return false;
    draft = std::move(item->second);
    kept.erase(item);
    return true;
}

std::map<std::string, std::string> DraftShelf::locations() const {
    std::map<std::string, std::string> result;
    for (auto& [ref, saved] : kept) result.emplace(ref, saved.instance);
    return result;
}

void Draft::undoWord() {
    if (!mutation.empty()) return;
    auto end = text.find_last_not_of(" \t\r\n");
    auto space = text.find_last_of(" \t\r\n", end);
    text.resize(space == text.npos || end == text.npos ? 0 : space);
    cursor = text.size();
}

bool Draft::insert(const std::string& value) {
    if (!mutation.empty() || text.size()+value.size() > limit) return false;
    text.insert(cursor, value);
    cursor += value.size();
    return true;
}

void Draft::move(int direction) {
    if ((direction < 0 && !cursor) || (direction > 0 && cursor == text.size())) return;
    do { cursor += direction; }
    while (cursor < text.size() && (static_cast<unsigned char>(text[cursor]) & 0xc0) == 0x80);
}

void Draft::erase() {
    if (!mutation.empty()) return;
    auto end = cursor;
    move(-1);
    text.erase(cursor, end-cursor);
}

bool Draft::prepare(const Wire& wire, const Hub& hub) {
    if (instance.empty() || text.find_first_not_of(" \r\n\t") == std::string::npos || !mutation.empty()) return false;
    if (!target.source.empty()) {
        if (!target.validFor(instance)) return false;
        method = "thread/start";
    } else {
        auto result = wire.call(hub, "thread/read", threadHeader(ref) + R"(,"liveOnly":true})");
        auto thread = get(result.get(), "thread");
        auto session = get(thread, "evener");
        bool active = field(get(thread, "status"), "type") == "active";
        if (instance != field(session, "instanceId") || ref != field(session, "ref") ||
            !cJSON_IsTrue(get(get(session, "capabilities"), active ? "queue" : "send"))) return false;
        method = active ? "turn/queue" : "turn/start";
    }
    unsigned char random[16];
    randombytes_buf(random, sizeof(random));
    char hex[33];
    mutation = sodium_bin2hex(hex, sizeof(hex), random, sizeof(random));
#ifdef ESP_PLATFORM
    // Reader drafts and pending mutation IDs live only for this boot.
    prepared = true;
#else
    prepared = save();
    if (!prepared) mutation.clear();
#endif
    return prepared;
}

Delivery Draft::deliver(const Wire& wire, const Hub& hub) {
    const bool start = method == "thread/start";
    if (mutation.empty() || start != !target.source.empty()) return Delivery::Refused;
    if (start && !target.validFor(instance)) return Delivery::Refused;
    if (!start && method != "turn/start" && method != "turn/queue") return Delivery::Refused;
    auto params = start ? R"({"source":)" + quote(target.source) + R"(,"cwd":)" + quote(target.cwd) :
                          R"({"ref":)" + quote(ref);
    auto settle = [&](Delivery outcome) {
        Draft next = *this;
        next.method.clear();
        next.mutation.clear();
        if (outcome != Delivery::Refused) {
            next.text.clear();
            next.cursor = 0;
        }
#ifndef ESP_PLATFORM
        if (!next.save()) return Delivery::Storage;
#endif
        *this = std::move(next);
        return outcome;
    };
    // A keyed thread/start replays the original creation. A turn receipt,
    // by contrast, belongs to the existing session.
    if (!start && !prepared) {
        auto status = wire.call(hub, "evener/mutation/status", params +
            R"(,"clientMutationIds":[)" + quote(mutation) + "]}");
        if (!status) return Delivery::Unknown;
        cJSON* receipt;
        cJSON_ArrayForEach(receipt, get(status.get(), "receipts"))
            if (accepted(receipt, *this)) return settle(Delivery::Confirmed);
    }
    prepared = false;
    if (start && !target.model.empty())
        params += R"(,"modelProvider":)" + quote(target.provider) + R"(,"model":)" + quote(target.model);
    if (!start) params += R"(,"expectedInstanceId":)" + quote(instance);
    params += R"(,"clientMutationId":)" + quote(mutation) +
              R"(,"input":[{"type":"text","text":)" + quote(text) + "}]}";
    Json error(nullptr, cJSON_Delete);
    auto result = wire.call(hub, method, params, nullptr, &error);
    if (start && accepted(result.get(), *this)) {
        startedRef = field(get(get(result.get(), "thread"), "evener"), "ref");
        if (startedRef.empty()) return Delivery::Unknown;
        return settle(field(result.get(), "disposition") == "replayed" ? Delivery::Confirmed : Delivery::Sent);
    }
    if (!start && accepted(get(result.get(), "receipt"), *this))
        return settle(method == "turn/start" ? Delivery::Sent : Delivery::Queued);
    auto data = get(error.get(), "data");
    if (field(data, "clientMutationId") == mutation && field(data, "mutationOutcome") == "notAccepted")
        return settle(Delivery::Refused);
    return Delivery::Unknown;
}
}
