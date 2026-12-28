#include "wire.h"
#include "reader.h"
#include "../tools/draft.h"
#include <atomic>
#include <cassert>
#include <cstdio>
#include <sodium.h>
#include <thread>

static void navigation(uint16_t port) {
    using namespace evener;
    Hub hub{"100.64.1.2", 9180, "fixture"};
    Wire rpc{port, hub.authority()};
    Reader reader(rpc, nullptr, nullptr);
    reader.start(hub);
    auto browse = [&](Request request) {
        reader.submit(request);
        reader.work(true, 0);
        assert(reader.view()->problem.empty());
        return reader.view();
    };
    auto live = browse({Operation::Live});
    assert(live->sessions.size() == 12 && live->more);
    assert(live->sessions.front().ref == "approve" && live->sessions.back().ref == "finished");
    auto attention = browse({Operation::Attention});
    assert(attention->sessions.size() == 2 && attention->sessions.back().ref == "unseen");
    auto working = browse({Operation::Working});
    assert(working->sessions.size() == 12 && working->sessions.front().ref == "busy" && working->more);
    auto more = browse({Operation::Next});
    assert(more->sessions.size() == 2 && more->sessions.front().ref == "11" && !more->more);
    auto prior = browse({Operation::Previous});
    assert(prior->sessions == working->sessions && prior->listAnchor == working->sessions.back().ref);
    auto waiting = browse({Operation::Waiting});
    assert(waiting->sessions.size() == 3 && waiting->sessions.front().ref == "watch");
    auto idle = browse({Operation::Idle});
    assert(idle->sessions.size() == 1 && idle->sessions.front().ref == "finished");
    auto projects = browse({Operation::Projects});
    assert(projects->sessions.empty() && projects->projects.size() == 12 && projects->more);
    assert((projects->projects[0].targets == std::vector<ProjectTarget>{{"local","/one"}}));
    assert((projects->projects[1].targets == std::vector<ProjectTarget>{{"local","/two"},{"box","/two"}}));
    assert(projects->projects[3].targets.empty());
    auto end = browse({Operation::Next});
    assert(end->projects.size() == 1 && !end->more && end->listAnchor.empty());
    assert(browse({Operation::Previous})->listAnchor == projects->projects.back().key);
    auto current = browse({Operation::Project, "git:3"});
    assert((current->project.targets == std::vector<ProjectTarget>{{"box","/git"},{"local","/clone"}}));
    assert(current->sessions.front().ref == "current");
    auto projectDraft = browse({Operation::NewSession})->conversation;
    assert(projectDraft && projectDraft->starting());
    assert(projectDraft->target == current->project.targets.front());
    auto other = browse({Operation::NewSession})->conversation;
    assert(other->target == current->project.targets.back());
    assert(other->instance != projectDraft->instance && other->session.ref != projectDraft->session.ref);
    auto again = browse({Operation::NewSession})->conversation;
    assert(again->instance == projectDraft->instance);
    assert(browse({Operation::Back})->project == current->project);
    assert(browse({Operation::Recent})->sessions.front().ref == "recent");
    assert(browse({Operation::Archived})->sessions.front().ref == "archived");
    auto catalog = browse({Operation::Projects});
    assert(catalog->project.key.empty() && catalog->listAnchor == "git:3");
    assert(browse({Operation::Live})->sessions == live->sessions);
    auto prompt = browse({Operation::NewSession});
    assert(!prompt->canDictate() && !prompt->conversation && prompt->picker);
    assert(prompt->picker->choices.front().target.cwd == "/archive/one");
    auto choose = [&](size_t index) {
        auto menu = reader.view()->picker;
        assert(menu && index < menu->choices.size());
        return browse({Operation::Choose, menu->choices[index].target.key()});
    };
    reader.submit({Operation::Choose, prompt->picker->choices.back().target.key()});
    reader.work(true, 0);
    assert(!reader.view()->problem.empty() && !reader.view()->conversation && reader.view()->picker);
    auto folder = browse({Operation::Folders});
    assert(folder->picker->folder == "/home/test");
    assert(folder->picker->choices.size() == 6 && folder->picker->more);
    auto last = browse({Operation::Next});
    assert(!last->picker->more && last->picker->choices.size() == 1);
    auto path = choose(0);
    assert(path->picker->folder == "/home/test/leaf with spaces" && path->picker->choices.empty());
    auto selected = browse({Operation::UseFolder});
    assert(selected->conversation->target.cwd == "/home/test/leaf with spaces");
    assert(!selected->picker);
    auto projectsForLaunch = browse({Operation::LaunchProjects});
    assert(projectsForLaunch->picker && !projectsForLaunch->canDictate());
    auto extra = browse({Operation::Next});
    assert(extra->picker->choices.at(extra->picker->page).target.cwd == "/six");
    auto nextProjects = browse({Operation::Next});
    assert(nextProjects->picker->choices.front().target.cwd == "/seven");
    auto previous = browse({Operation::Previous});
    assert(previous->picker->choices.at(previous->picker->page).target.cwd == "/six");
    assert(browse({Operation::Previous})->picker->page == 0);
    auto checkout = choose(3)->conversation;
    assert(checkout->target.source == "box" && checkout->target.cwd == "/git");
    auto models = browse({Operation::Models});
    assert(models->picker->choices.front().target.model == "family/name");
    assert(models->picker->choices.front().target.provider == "second");
    assert(models->picker->choices.size() == 2);
    auto providers = browse({Operation::Providers});
    assert(providers->picker->choices.size() == 2);
    assert(providers->picker->choices.front().name == "second");
    auto filtered = choose(0);
    assert(filtered->picker && filtered->picker->choices.size() == 1);
    assert(filtered->picker->choices.front().target.provider == "second");
    assert(browse({Operation::Models})->picker->choices.size() == 2);
    auto explicitModel = choose(0)->conversation;
    assert(explicitModel->target.provider == "second" && explicitModel->target.model == "family/name");
    assert(explicitModel->target.cwd == "/git" && explicitModel->session.ref != checkout->session.ref);
    browse({Operation::LaunchProjects});
    assert(choose(3)->conversation->target == explicitModel->target);
    auto first = Draft::load(explicitModel->session.ref, explicitModel->instance);
    first.target = explicitModel->target;
    assert(first.appendTake("Try this checkout") && first.prepare(rpc, hub));
    assert(first.deliver(rpc, hub) == Delivery::Unknown);
    auto retry = Draft::load(first.ref, first.instance);
    retry.target = checkout->target;
    assert(retry.deliver(rpc, hub) == Delivery::Refused);
    retry.target = explicitModel->target;
    assert(retry.deliver(rpc, hub) == Delivery::Confirmed);
    assert(retry.startedRef == "box:created");
    browse({Operation::Models});
    assert(browse({Operation::Choose})->conversation->instance == checkout->instance);
    assert(browse({Operation::Locations})->picker->choices.front().target.source == "box");
    auto moved = choose(0)->conversation;
    assert(moved->target.cwd == "/box/new" && moved->target.model.empty());
    // A provider can stall during folder-specific discovery. Cancel the
    // lookup without abandoning the prompt or waiting for the provider.
    reader.submit({Operation::Models});
    std::thread load([&] { reader.work(true, 0); });
    for (int i=0; i<100 && !reader.view()->loadingModels; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    assert(reader.view()->loadingModels);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    reader.submit({Operation::CancelModels});
    load.join();
    assert(!reader.view()->busy && !reader.view()->picker && reader.view()->problem.empty());
    assert(reader.view()->conversation == moved);
    assert(!browse({Operation::Back})->conversation);
}

int main(int argc, char** argv) {
    using namespace evener;
    assert(sodium_init() >= 0);
    if (argc == 3 && std::string(argv[1])=="paired-windows") {
        Hub hub{"100.64.1.2",9180,"fixture"};
        Wire wire{uint16_t(std::stoi(argv[2])),hub.authority()};
        for (auto follow : {Follow::Manual,Follow::Conversation}) {
            Reader reader(wire,nullptr,nullptr,follow);
            reader.start(hub);
            reader.work(true,0);
            reader.submit({Operation::Open,"book"});
            reader.work(true,1);
            assert(reader.view()->canDictate() && reader.view()->conversation->instance=="one");
            reader.submit({Operation::Refresh});
            assert(reader.view()->busy && !reader.view()->canDictate());
            reader.work(true,2);
            assert(reader.view()->canDictate() && reader.view()->conversation->instance=="two");
            if (follow==Follow::Conversation) {
                reader.work(true,3);
                assert(reader.view()->updates);
            }
        }
        return 0;
    }
    if (argc == 3 && std::string(argv[1])=="windows") {
        Wire wire{uint16_t(std::stoi(argv[2]))};
        wire.liveHub={"100.64.1.2",9180,"fixture"};
        std::shared_ptr<Subscription> channel;
        auto read=[&](const Hub& hub,const std::atomic<bool>* stop=nullptr) {
            return wire.call(hub,"thread/turns/list","{}",&channel,nullptr,nullptr,stop);
        };
        assert(read(wire.liveHub));
        auto first=channel;
        assert(!read(Hub{"100.64.1.2",9180,"other"}));
        assert(read(wire.liveHub) && channel==first);
        std::atomic<bool> cancel{true};
        assert(!read(wire.liveHub,&cancel));
        assert(!wire.call(wire.liveHub,"thread/start","{}",&channel));
        assert(!read(wire.liveHub));  // server error
        assert(!channel);
        assert(read(wire.liveHub) && channel!=first);
        return 0;
    }
    if (argc == 2) {
        navigation(std::stoi(argv[1]));
        return 0;
    }
    assert(argc == 3);
    Wire wire{uint16_t(std::stoi(argv[1])), "100.64.1.2:9180"};
    Hub hub{"100.64.1.2", 9180, "fixture"};
    Wire rpc{uint16_t(std::stoi(argv[2])), hub.authority()};
    Reader reader(rpc, nullptr, nullptr, Follow::Manual, [](Operation op, const std::string& address) {
        return op == Operation::SwitchHub && address == "100.64.1.3:9180" ?
            Hub{"100.64.1.3", 9180, "other-fixture"} : Hub{};
    });
    reader.start(hub);
    assert(!reader.view()->canTranscribe);
    reader.work(true, 0);
    assert(reader.view()->sessions.size() == 1 && reader.view()->canTranscribe);
    assert(reader.view()->sessions.front().preview == "Which build?");
    reader.submit({Operation::Open, reader.view()->sessions.front().ref});
    reader.work(true, 100);
    assert(reader.view()->conversation && !reader.view()->canTranscribe);
    assert(reader.view()->conversation->messages.size() == 1);
    assert(reader.view()->conversation->messages.front().text == "Ready.");
    for (bool enabled : {true, false, true, false}) {
        reader.submit({Operation::Refresh});
        reader.work(true, 200);
        assert(reader.view()->problem.empty() && reader.view()->canTranscribe == enabled);
    }
    reader.submit({Operation::Refresh});
    reader.work(true, 300);
    assert(reader.view()->canTranscribe);
    auto page = reader.view()->conversation;
    reader.work(false, 400);
    assert(!reader.view()->canTranscribe && reader.view()->conversation == page);
    reader.work(true, 500);
    assert(reader.view()->canTranscribe && reader.view()->conversation == page);
    reader.submit({Operation::Refresh});
    reader.work(true, 600);
    assert(!reader.view()->canTranscribe && !reader.view()->problem.empty());
    assert(reader.view()->conversation == page);
    reader.submit({Operation::SwitchHub, "not-saved"});
    reader.work(true, 700);
    assert(reader.view()->conversation == page && reader.pairedHub().token == "fixture");
    reader.submit({Operation::SwitchHub, "100.64.1.3:9180"});
    reader.work(false, 800);
    assert(reader.view()->sessions.empty() && !reader.view()->conversation && !reader.view()->canTranscribe);
    assert(reader.view()->address == "100.64.1.3:9180" && reader.pairedHub().token == "other-fixture");
    Reader watching(rpc, nullptr, nullptr, Follow::Conversation);
    watching.start(hub);
    watching.work(true, 0);
    watching.submit({Operation::Open, "fixture"});
    watching.work(true, 10);
    auto beforeRepair = watching.view()->conversation;
    assert(beforeRepair && !watching.view()->canTranscribe);
    for (int i = 0; i < 100 && !watching.view()->canTranscribe; ++i) {
        watching.work(true, 20+i);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    assert(watching.view()->canTranscribe && watching.view()->conversation == beforeRepair);
    std::string pcm(960000, '\0');
    for (size_t i = 1; i < pcm.size(); i += 2) pcm[i] = 4;
    int status = -1;
    assert(!wire.transcribe(hub, {}, &status) && status == 0);
    assert(!wire.transcribe(hub, "x"));
    assert(!wire.transcribe(hub, pcm+"xx"));
    assert(field(wire.transcribe(hub, pcm, &status).get(), "text") == "Testing dictation.");
    assert(status == 200);
    auto silence = wire.transcribe(hub, std::string(3200, '\0'));
    assert(silence && cJSON_IsString(get(silence.get(), "text")) && field(silence.get(), "text").empty());
    auto escaped = wire.transcribe(hub, std::string(3200, '\1'));
    assert(field(escaped.get(), "text") == std::string(8000, '&'));
    assert(!wire.transcribe(hub, std::string(3200, '\2'), &status) && status == 200);
    assert(!wire.transcribe(hub, std::string(3200, '\3'), &status) && status == 503);
    assert(!wire.transcribe(hub, std::string(3200, '\4'), &status) && status == 429);
    std::atomic<bool> cancel{true};
    assert(!wire.transcribe(hub, pcm, &status, &cancel) && status == 0);
    for (char stall : {'\5', '\6'}) {
        cancel = false;
        std::thread release([&] {
            // The server signals only after it has received the recording.
            assert(std::getchar() == stall);
            cancel = true;
        });
        assert(!wire.transcribe(hub, std::string(3200, stall), &status, &cancel));
        release.join();
        // A cancel can win the race to read a reply that has just been sent.
        assert(status == 0 || (stall == '\6' && status == 200));
    }
    hub.token = "another";
    assert(!wire.transcribe(hub, std::string(3200, '\0'), &status) && status == 401);
}
