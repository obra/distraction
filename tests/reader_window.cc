#include "reader.h"
#include "transcript.h"
#include "recent_windows.h"
#include "wire.h"
#include <cassert>
#include <cstdlib>
#include <functional>
#include <future>

namespace evener {
static std::function<void(const std::atomic<bool>*)> interrupt;
static bool toolOnly=false;
static bool unavailable=false;
static bool loseReply=false;
static bool refused=false;
static std::string identity="instance";
static bool staleRow=false;

static Json missingSession(Json* error) {
    if (error && unavailable) *error = parse(R"({"code":-32014,"data":{"evenerErrorInfo":"sessionUnavailable"}})");
    return {nullptr, cJSON_Delete};
}
struct Subscription {
    const std::atomic<bool>* cancel;
};

std::string Wire::claim(const Pairing&) const { std::abort(); }
std::shared_ptr<Subscription> Wire::initialize(const Hub&, bool*, const std::atomic<bool>*) const { std::abort(); }
Change receive(Subscription&, const std::string&) { std::abort(); }
std::string threadHeader(const std::string& ref) { return R"({"ref":)" + quote(ref); }

Json latestTurns(Subscription& subscription, const std::string& ref, const std::string& params, Json* error) {
    if (unavailable) return missingSession(error);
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
                std::shared_ptr<Subscription>* watch, Json* error, bool*, const std::atomic<bool>* cancel) const {
    if (method == "evener/navigation/read" && interrupt) interrupt(cancel);
    if (method == "evener/navigation/read" && field(parse(params).get(), "resource") == "catalog")
        return parse(R"({"data":{"metadata":{"offset":0,"remaining":0},
            "containers":[{"owner":{"kind":"resource_root"},"children":["project"]}],
            "entities":[{"key":"project","value":{"key":"sailing","name":"Sailing","session_count":11,
                         "rollup_live":3,"rollup_attn":2}}]}})");
    if (method == "evener/navigation/read") return parse(R"({"data":{
        "metadata":{"offset":0,"remaining":0},
        "containers":[{"owner":{"kind":"resource_root"},"children":["session","local"]}],
        "entities":[{"key":"session","value":{"ref":"test","host_id":"studio","last_message":"From the list","offline":)" + std::string(staleRow ? "true" : "false") + R"(}},
                    {"key":"local","value":{"ref":"desk","host_id":"local",
                    "running_job_count":2,"tasks":{"done":2,"total":5,"current":"Set sails"},
                    "subagents":{"running":3,"done":2,"failed":1},"armed_watch_count":1}}]}})");
    if (refused && method=="thread/turns/list") {
        if (error) *error = parse(R"({"code":-32600})");
        return {nullptr,cJSON_Delete};
    }
    if (loseReply || (unavailable && method != "thread/read")) return missingSession(error);
    if (method == "thread/read") {
        assert(!readOnly());
        *watch = std::make_shared<Subscription>(Subscription{cancel});
        if (cancel && cancel->load()) return {nullptr, cJSON_Delete};
        auto ref = field(parse(params).get(), "ref");
        return parse(R"({"thread":{"evener":{"ref":)" + quote(ref) + R"(,"instanceId":)" + quote(identity) + "}}}");
    }
    assert(method == "thread/turns/list");
    auto request = parse(params);
    if (get(get(request.get(), "turnWindow"), "latest")) {
        assert(readOnly());
        Subscription subscription{cancel};
        return latestTurns(subscription, field(request.get(), "ref"), params, error);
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
    RecentWindows windows;
    auto when=std::chrono::steady_clock::now();
    Session row{"one","One","Project","idle"};
    auto save=[&](Session session,size_t size=100) {
        auto chat=std::make_shared<Conversation>();
        chat->session=session;
        chat->messages.push_back({false,std::string(size,'x')});
        windows.save(chat,when);
    };
    save(row);
    auto other=row;
    other.host="different";
    assert(!windows.find(other,when));
    assert(windows.find(row,when) && !windows.find(row,when+RecentWindows::lifetime));
    save(row);
    for (int i=0;i<7;++i) {
        other.ref=std::to_string(i);
        save(other);
    }
    assert(windows.find(row,when));
    other.ref="overflow";
    save(other);
    other.ref="0";
    assert(!windows.find(other,when) && windows.find(row,when));
    save(row,RecentWindows::budget*2/3);
    save(other,RecentWindows::budget*2/3);
    assert(!windows.find(row,when) && windows.find(other,when));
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
    reader.submit({Operation::Locate,projects.front().key});
    reader.work(false,1);
    assert(reader.view()->listAnchor==projects.front().key && reader.view()->problem.empty());
    reader.submit({Operation::Live});
    reader.work(true,2);
    auto activity=reader.view()->session("desk")->activity;
    assert(activity.task=="Set sails" && activity.done==2 && activity.total==5);
    assert(activity.jobs==2 && activity.watches==1 && activity.agents==3 && activity.failed==1);
    reader.submit({Operation::Locate,"test"});
    reader.work(false,2);
    assert(reader.view()->listAnchor=="test" && reader.view()->problem.empty());
    reader.submit({Operation::Locate,"gone"});
    reader.work(false,2);
    assert(reader.view()->listAnchor=="test" && !reader.view()->conversation);
    reader.submit({Operation::ByProject,"desk"});
    reader.work(false,2);
    assert(reader.view()->byProject && reader.view()->listAnchor=="desk" && reader.view()->problem.empty());
    reader.submit({Operation::ByStatus,"test"});
    reader.work(false,2);
    assert(!reader.view()->byProject && reader.view()->listAnchor=="test");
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
        if (op==Operation::Open || op==Operation::Refresh) assert(chat->latestReadMs>=0);
        if (op==Operation::Older) assert(chat->latestReadMs<0);
        assert(chat->messages.size() == (older.empty() ? 1 : 2));
        assert(chat->messages.front().text == prompt);
        if (!older.empty()) assert(chat->messages.back().text == prompt+" reply");
    };
    auto cancelled = [&](Operation op) {
        auto original = reader.view();
        reader.submit({op,"test"});
        if (original->conversation) {
            assert(reader.view()->busy && reader.view()->conversation==original->conversation);
        }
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
    TranscriptPages pages;
    pages.open(5,Operation::Open,*reader.view());
    assert(pages.page==4 && !pages.moveWithin(-1) && pages.moveWithin(2));
    pages.open(7,Operation::Open,*reader.view(),true);
    assert(pages.page==2 && pages.moveWithin(2));
    assert(!pages.moveWithin(1) && pages.turn(1)==Operation::Older);
    pages.open(2,Operation::Open,*reader.view());
    pages.open(5,Operation::Open,*reader.view(),true);
    assert(pages.page==4);
    auto latest=reader.view()->conversation;
    reader.submit({Operation::Back});
    reader.work(true,2);
    auto list=reader.view();
    reader.submit({Operation::Open,"desk"});
    assert(!reader.view()->conversation);
    assert(reader.cancelRead());
    reader.work(true,3);
    reader.submit({Operation::Open,"test"});
    assert(reader.view()->busy && reader.view()->conversation==latest);
    assert(loadingTranscript(Operation::Open,*reader.view()));
    assert(reader.cancelRead());
    reader.work(true,4);
    assert(*reader.view()==*list);
    reader.submit({Operation::Open,"test"});
    reader.work(false,5);
    assert(!reader.view()->busy && !reader.view()->problem.empty() && !reader.view()->conversation);
    reader.submit({Operation::Open,"test"});
    assert(reader.view()->conversation==latest);
    refused=true;
    reader.work(true,6);
    assert(!reader.view()->conversation && !reader.view()->problem.empty());
    refused=false;
    reader.submit({Operation::Open,"test"});
    assert(!reader.view()->conversation);
    reader.work(true,7);
    latest=reader.view()->conversation;
    reader.submit({Operation::Back});
    reader.work(true,8);
    toolOnly=true;
    reader.submit({Operation::Open,"test"});
    assert(reader.view()->conversation==latest);
    reader.work(true,5);
    assert(!reader.view()->busy && reader.view()->conversation->messages.front().text=="second");
    toolOnly=false;
    turn(Operation::Refresh,"third","C");
    cancelled(Operation::Older);
    turn(Operation::Older,"second","B");
    turn(Operation::Older,"first","");
    cancelled(Operation::Refresh);
    cancelled(Operation::Newer);
    turn(Operation::Newer,"second","B");
    turn(Operation::Newer,"third","C");
    assert(!reader.view()->history);
    auto loaded = reader.view()->conversation;
    unavailable=true;
    reader.submit({Operation::Older});
    reader.work(true,3);
    assert(!reader.view()->problem.empty() && reader.view()->conversation==loaded && !reader.view()->history);
    unavailable=false;
    toolOnly=true;
    turn(Operation::Refresh,"second","B");
    turn(Operation::Older,"first","");
    turn(Operation::Newer,"second","B");
    toolOnly=false;
    reader.submit({Operation::Back});
    reader.work(true,3);
    // A host can drop out after the list was drawn. The list excerpt must
    // remain clearly separate from the messages and have no writable identity.
    for (bool dropped : {false,true}) {
        unavailable=!dropped;
        loseReply=dropped;
        reader.submit({Operation::Open,"test"});
        reader.work(true,4);
        auto fallback=reader.view();
        assert(fallback->conversation && !fallback->problem.empty() && fallback->listAnchor=="test");
        assert(fallback->conversation->messages.empty() && fallback->conversation->instance.empty());
        assert(fallback->conversation->latestReadMs<0);
        assert(fallback->conversation->emptyText(false,false).find("From the list")!=std::string::npos);
        assert(!fallback->canDictate() && !fallback->history);
        unavailable=loseReply=false;
        cancelled(Operation::Refresh);
        turn(Operation::Refresh,"third","C");
        reader.submit({Operation::Back});
        reader.work(true,5);
    }
    staleRow=true;
    reader.submit({Operation::Live});
    reader.work(true,6);
    assert(reader.view()->session("test")->offline);
    turn(Operation::Open,"third","C");
    assert(!reader.view()->conversation->session.offline);
    reader.submit({Operation::Back});
    reader.work(true,7);
    staleRow=false;
    reader.submit({Operation::Open,"desk"});
    reader.work(true,4);
    auto local = reader.view()->conversation;
    assert(local && local->messages.size() == 4 && local->older.empty());
    assert(local->instance.empty() && !reader.view()->canDictate());

    {
        Reader focus(wire,nullptr,nullptr);
        focus.start(wire.liveHub);
        focus.work(true,1);
        assert(!focus.prefetch(500));
        focus.submit({Operation::Locate,"desk"});
        focus.work(true,501);
        assert(!focus.prefetch(550));
        focus.submit({Operation::Locate,"test"});
        focus.work(true,551);
        std::promise<void> fetching, resume;
        int reads=0;
        interrupt=[&](const std::atomic<bool>*) {
            ++reads;
            fetching.set_value();
            resume.get_future().wait();
        };
        assert(focus.prefetch(900));
        assert(fetching.get_future().wait_for(std::chrono::seconds(2))==std::future_status::ready);
        assert(!focus.prefetch(950) && !focus.view()->conversation);
        focus.submit({Operation::Open,"test"});
        resume.set_value();
        focus.work(true,1000);
        assert(reads==1 && focus.view()->conversation->session.ref=="test");
        interrupt={};
        focus.submit({Operation::Back});
        focus.work(true,1001);
        focus.submit({Operation::Locate,"test"});
        focus.work(true,1002);
        assert(!focus.prefetch(1500));
        focus.submit({Operation::Locate,"desk"});
        focus.work(true,1501);
        std::promise<void> stopped;
        interrupt=[&](const std::atomic<bool>* stop) {
            while (!stop->load()) std::this_thread::yield();
            stopped.set_value();
        };
        assert(focus.prefetch(1900));
        focus.submit({Operation::Locate,"test"});
        assert(stopped.get_future().wait_for(std::chrono::seconds(2))==std::future_status::ready);
        focus.work(true,2000);
        focus.start(wire.liveHub);
        focus.submit({Operation::Live});
        interrupt={};
        focus.work(true,2050);
        focus.submit({Operation::Open,"desk"});
        assert(!focus.view()->conversation);
        focus.work(true,2100);
        assert(focus.view()->conversation->session.ref=="desk");
    }

    Wire paired;
    Reader device(paired,nullptr,nullptr);
    device.start(wire.liveHub);
    device.work(true,0);
    unavailable=true;
    device.submit({Operation::Open,"test"});
    device.work(true,1);
    auto preview=device.view()->conversation;
    assert(preview && preview->previewOnly && preview->instance.empty() && !device.view()->canDictate());
    unavailable=false;
    device.submit({Operation::Refresh});
    device.work(true,2);
    auto chat=device.view()->conversation;
    assert(chat && chat->instance=="instance" && chat->messages.size()==2);
    for (auto follow : {Follow::Manual, Follow::Conversation}) {
        Reader firmware(paired,nullptr,nullptr,follow);
        firmware.start(wire.liveHub);
        firmware.work(true,0);
        identity="first";
        firmware.submit({Operation::Open,"test"});
        firmware.work(true,1);
        assert(firmware.view()->conversation->instance=="first");
        firmware.submit({Operation::Back});
        firmware.work(true,2);
        firmware.submit({Operation::Open,"test"});
        auto cached=firmware.view();
        assert(cached->busy && cached->conversation && cached->conversation->messages.size()==2);
        assert(!cached->canDictate() && cached->conversation->instance.empty());
        identity="replacement";
        firmware.work(true,3);
        assert(firmware.view()->conversation->instance=="replacement");
        auto original=firmware.view();
        firmware.submit({Operation::Older});
        assert(firmware.view()->busy && firmware.view()->conversation==original->conversation);
        assert(firmware.cancelRead());
        firmware.work(true,4);
        assert(*firmware.view()==*original);
        firmware.submit({Operation::Back});
        firmware.work(true,5);
        firmware.submit({Operation::Locate,"desk"});
        firmware.work(true,6);
        assert(firmware.prefetch(310));
        firmware.start(wire.liveHub);
        firmware.submit({Operation::Live});
        firmware.work(true,311);
        firmware.submit({Operation::Open,"test"});
        assert(!firmware.view()->conversation);
        firmware.work(true,312);
    }
}
