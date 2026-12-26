#include "reader.h"
#include "wire.h"
#include <cassert>
#include <cstdlib>
#include <functional>

namespace evener {
static std::function<void(const std::atomic<bool>*)> interrupt;
static bool toolOnly=false;
struct Subscription {
    const std::atomic<bool>* cancel;
};

std::string Wire::claim(const Pairing&) const { std::abort(); }
std::shared_ptr<Subscription> Wire::initialize(const Hub&, bool*, const std::atomic<bool>*) const { std::abort(); }
Change receive(Subscription&, const std::string&) { std::abort(); }
std::string threadHeader(const std::string& ref) { return R"({"ref":)" + quote(ref); }

Json latestTurns(Subscription& subscription, const std::string& ref, const std::string& params) {
    if (interrupt) interrupt(subscription.cancel);
    auto request = parse(params);
    auto latest = get(get(request.get(), "turnWindow"), "latest");
    assert(latest && latest->valueint == (ref == "test" ? 2 : 9));
    if (toolOnly) return parse(R"({"window":{"servedTurns":2},"data":[
        {"id":"B","items":[{"type":"userMessage","text":"second"}]},
        {"id":"C","items":[{"type":"toolCall"}]},
        {"id":"B","items":[{"type":"agentMessage","text":"second reply"}]}]})");
    return parse(R"({"window":{"servedTurns":4},"data":[
        {"id":"B","items":[{"type":"userMessage","text":"second"}]},
        {"id":"C","items":[{"type":"userMessage","text":"third"}]},
        {"id":"B","items":[{"type":"agentMessage","text":"second reply"}]},
        {"id":"C","items":[{"type":"agentMessage","text":"third reply"}]}]})");
}

Json Wire::call(const Hub&, const std::string& method, const std::string& params,
                std::shared_ptr<Subscription>* watch, Json*, bool*, const std::atomic<bool>* cancel) const {
    if (method == "evener/navigation/read" && interrupt) interrupt(cancel);
    if (method == "evener/navigation/read" && field(parse(params).get(), "resource") == "catalog")
        return parse(R"({"data":{"metadata":{"offset":0,"remaining":0},
            "containers":[{"owner":{"kind":"resource_root"},"children":["project"]}],
            "entities":[{"key":"project","value":{"key":"sailing","name":"Sailing","session_count":11,
                         "rollup_live":3,"rollup_attn":2}}]}})");
    if (method == "evener/navigation/read") return parse(R"({"data":{
        "metadata":{"offset":0,"remaining":0},
        "containers":[{"owner":{"kind":"resource_root"},"children":["session","local"]}],
        "entities":[{"key":"session","value":{"ref":"test","host_id":"studio"}},
                    {"key":"local","value":{"ref":"desk","host_id":"local"}}]}})");
    if (method == "thread/read") {
        assert(!readOnly());
        *watch = std::make_shared<Subscription>(Subscription{cancel});
        if (cancel && cancel->load()) return {nullptr, cJSON_Delete};
        auto ref = field(parse(params).get(), "ref");
        return parse(R"({"thread":{"evener":{"ref":)" + quote(ref) + R"(,"instanceId":"instance"}}})");
    }
    assert(method == "thread/turns/list");
    auto request = parse(params);
    if (get(get(request.get(), "turnWindow"), "latest")) {
        assert(readOnly());
        Subscription subscription{cancel};
        return latestTurns(subscription, field(request.get(), "ref"), params);
    }
    if (interrupt) interrupt(cancel);
    auto before = get(get(request.get(), "turnWindow"), "before");
    auto limit = get(before, "limit");
    assert(limit && limit->valueint == 2);
    if (field(before, "turnId") == "C") return parse(R"({"window":{"servedTurns":2,"withheldTurns":1},"data":[
        {"id":"B","items":[{"type":"userMessage","text":"second"}]},
        {"id":"B","items":[{"type":"agentMessage","text":"second reply"}]}]})");
    assert(field(before, "turnId") == "B");
    return parse(R"({"window":{"servedTurns":2},"data":[
        {"id":"turn_system","items":[]},{"id":"A","items":[{"type":"userMessage","text":"first"}]}]})");
}
}

int main() {
    using namespace evener;
    Wire wire;
    wire.liveHub = {"100.64.0.8",9180,"fixture"};
    Reader reader(wire,nullptr,nullptr);
    reader.start(wire.liveHub);
    reader.work(true,0);
    reader.submit({Operation::Projects});
    reader.work(true,1);
    auto projects=reader.view()->projects;
    assert(projects.size()==1 && projects.front().count==11);
    assert(projects.front().working==3 && projects.front().attention==2);
    reader.submit({Operation::Live});
    reader.work(true,2);
    reader.submit({Operation::Next,"desk"});
    reader.work(false,3);
    assert(reader.view()->problem.empty() && reader.view()->listAnchor=="desk");
    reader.submit({Operation::Refresh});
    reader.work(true,4);
    assert(reader.view()->listAnchor=="desk");
    reader.submit({Operation::Previous,"test"});
    reader.work(false,5);
    assert(reader.view()->problem.empty() && reader.view()->listAnchor=="test");
    auto turn = [&](Operation op, const std::string& prompt, const std::string& older) {
        reader.submit({op,"test"});
        reader.work(true,1);
        auto state = reader.view();
        auto chat = state->conversation;
        assert(state->problem.empty() && chat && chat->older == older);
        assert(chat->messages.size() == (older.empty() ? 1 : 2));
        assert(chat->messages.front().text == prompt);
        if (!older.empty()) assert(chat->messages.back().text == prompt+" reply");
    };
    auto cancelled = [&](Operation op) {
        auto original = reader.view();
        reader.submit({op,"test"});
        interrupt = [&](const std::atomic<bool>* stop) {
            assert(reader.cancelRead());
            assert(stop && stop->load());
        };
        reader.work(true,2);
        interrupt = {};
        assert(*reader.view() == *original && !reader.cancelRead());
    };
    assert(!reader.cancelRead());
    reader.submit({Operation::Open,"test"});
    assert(reader.cancelRead());
    reader.work(true,1);
    assert(!reader.view()->conversation && reader.view()->problem.empty());
    cancelled(Operation::Projects);
    cancelled(Operation::Refresh);
    cancelled(Operation::Open);
    turn(Operation::Open,"third","C");
    cancelled(Operation::Older);
    turn(Operation::Older,"second","B");
    turn(Operation::Older,"first","");
    cancelled(Operation::Refresh);
    cancelled(Operation::Newer);
    turn(Operation::Newer,"second","B");
    turn(Operation::Newer,"third","C");
    assert(!reader.view()->history);
    toolOnly=true;
    turn(Operation::Refresh,"second","B");
    turn(Operation::Older,"first","");
    turn(Operation::Newer,"second","B");
    toolOnly=false;
    reader.submit({Operation::Back});
    reader.work(true,3);
    reader.submit({Operation::Open,"desk"});
    reader.work(true,4);
    auto local = reader.view()->conversation;
    assert(local && local->messages.size() == 4 && local->older.empty());
    assert(local->instance.empty() && !reader.view()->canDictate());

    Wire paired;
    Reader device(paired,nullptr,nullptr);
    device.start(wire.liveHub);
    device.work(true,0);
    device.submit({Operation::Open,"test"});
    device.work(true,1);
    auto chat=device.view()->conversation;
    assert(chat && chat->instance=="instance" && chat->messages.size()==2);
}
