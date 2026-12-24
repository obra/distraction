#include "reader.h"
#include "setup_sound.h"
#include "wire.h"
#include "../tools/draft.h"
#include <algorithm>
#include <cassert>
#include <iostream>
#include <filesystem>
#include <sodium.h>
#include <thread>

using namespace evener;
static std::string invitation;
static Hub saved;
static std::string invite() { return invitation; }
static bool save(const Hub& hub) { saved = hub; return true; }

static std::string receiveSetupSound() {
    ModeReply reply;
    assert(!reply.feed("SET MODE 10\r\n"));
    assert(!reply.feed("OK\r\nSET MO"));
    assert(!reply.feed("DE 1"));
    assert(reply.feed("\r\n"));
    ModeReply failed;
    assert(!failed.feed("ERROR\r\nSET MODE 1\r\n"));
    assert(failed.failed());
    std::vector<int16_t> audio;
    int16_t sample;
    while (std::cin.read(reinterpret_cast<char*>(&sample), sizeof(sample))) audio.push_back(sample);
    // Sample the Hub waveform at the Plus clock with a small echo and a quiet mic.
    std::vector<int32_t> slots;
    for (size_t frame = 0; frame * 441 / 160 < audio.size(); ++frame) {
        size_t at = frame * 441 / 160;
        int echo = at >= 97 ? audio[at-97] / 5 : 0;
        slots.push_back((audio[at] + echo) * 256);
        slots.push_back(0);
    }
    // A 100 ms lead-in and 40 preamble/sync tones precede the frame.
    // Lose one 10 ms tone at each of the six positions in separate bytes.
    constexpr size_t firstByte = 10 + 40;
    constexpr size_t slotsPerTone = 2 * 160;
    assert(slots.size() >= (firstByte+9*6)*slotsPerTone);
    auto gaps = slots;
    for (size_t i = 0; i < 6; ++i) {
        auto tone = firstByte + (i+1)*6 + i;
        std::fill_n(gaps.begin()+tone*slotsPerTone, slotsPerTone, 0);
    }
    auto missingByte = slots;
    std::fill_n(missingByte.begin()+(firstByte+8*6)*slotsPerTone, 6*slotsPerTone, 0);
    SetupSound microphone, reference, partial, dropout, silence;
    std::string decoded, recovered;
    for (size_t start = 0; start < slots.size(); start += 2*137) {
        size_t frames = std::min<size_t>(137, (slots.size()-start)/2);
        decoded += microphone.feed(slots.data()+start, frames);
        if (start < slots.size()/2) assert(partial.feed(slots.data()+start, frames).empty());
        recovered += dropout.feed(gaps.data()+start, frames);
        assert(silence.feed(missingByte.data()+start, frames).empty());
        for (size_t i = start; i < start + frames*2; i += 2) std::swap(slots[i], slots[i+1]);
        assert(reference.feed(slots.data()+start, frames).empty());
    }
    assert(decoded == invitation);
    assert(recovered == invitation);
    return decoded;
}

int main(int argc, char** argv) {
    assert(argc == 2 && sodium_init() >= 0);
    Wire wire{static_cast<uint16_t>(std::stoi(argv[1]))};
    std::getline(std::cin, invitation);
    wire.expectedAuthority = "100.64.1.3:9180";
    Reader reader(wire, invite, save, Follow::Conversation);
    reader.start({});
    reader.submit({Operation::Pair});
    reader.work(true, 50);
    assert(!reader.view()->problem.empty() && reader.view()->comparison.empty());
    assert(!reader.view()->pending && !saved.valid());
    wire.expectedAuthority = "100.100.100.101:9180";
    auto decoded = receiveSetupSound();
    invitation.clear();
    reader.submit({.op = Operation::Pair, .invitation = decoded});
    reader.work(true, 60);
    assert(reader.peerHost() == "100.100.100.101" && !reader.pairedHub().valid());
    assert(!reader.view()->comparison.empty() && !reader.view()->pending);
    reader.submit({Operation::Cancel});
    reader.work(true, 75);
    assert(reader.peerHost().empty());
    assert(reader.view()->comparison.empty() && !saved.valid());
    reader.submit({.op = Operation::Pair, .invitation = std::move(decoded)});
    reader.work(true, 100);
    reader.work(true, 101);
    auto pending = reader.view();
    assert(pending && pending->pending && !pending->comparison.empty() && !saved.valid());
    std::cout << pending->comparison << std::endl;
    std::this_thread::sleep_for(std::chrono::milliseconds(1400));
    reader.work(true, 1500);
    assert(reader.peerHost() == saved.host);
    assert(saved.valid() && reader.view()->paired && reader.view()->comparison.empty());
    auto live = reader.view();
    // Use the credential obtained by sound pairing. Silence exercises the real
    // Hub route without ever sending a recording to a provider.
    assert(live->canTranscribe);
    auto silent = wire.transcribe(saved, std::string(32000, '\0'));
    assert(silent && field(silent.get(), "text").empty());
    assert(live->sessions.size() == 1 && !live->sessions[0].ref.empty());
    auto run = [&](Request command) {
        reader.submit(command);
        reader.work(true, 3000);
        assert(reader.view()->problem.empty());
    };
    run({Operation::Attention});
    assert(reader.view()->section == Operation::Attention);
    run({Operation::Live});
    run({Operation::Open, live->sessions[0].ref});
    auto chat = reader.view()->conversation;
    assert(chat && chat->messages.size() >= 2 && !chat->messages.back().user);
    // Two clients change dictation without replacing the current transcript.
    assert(reader.view()->canTranscribe);
    auto changeSpeech = [&](int revision, bool on) {
        auto result = wire.call(saved, "evener/settings/speech/set",
            R"({"expectedRevision":)" + std::to_string(revision) +
            (on ? R"(,"provider":"fake","model":"whisper-large-v3"})" : R"(,"provider":"","model":""})"));
        assert(result && cJSON_IsTrue(get(result.get(), "available")) == on);
        for (int i=0; i<100 && reader.view()->canTranscribe != on; ++i) {
            reader.work(true, 3001+i);
            std::this_thread::sleep_for(std::chrono::milliseconds(15));
        }
        assert(reader.view()->canTranscribe == on && reader.view()->conversation == chat);
        assert(!reader.view()->updates);
    };
    changeSpeech(1, false);
    changeSpeech(2, true);
    assert(!chat->older.empty());
    assert(chat->messages.front().text == "Read history 2");
    assert(chat->messages[chat->messages.size()-2].text == "Read history 9");
    run({Operation::Older});
    auto older = reader.view()->conversation;
    assert(reader.view()->history && !older->messages.empty());
    assert(older->messages.front().user && older->messages.front().text == "Small screen test");
    assert(older->older.empty() && older->messages[older->messages.size()-2].text == "Read history 1");
    run({Operation::Back});
    run({Operation::Open, live->sessions[0].ref});
    assert(reader.view()->history);
    assert(reader.view()->conversation->messages.front().text == older->messages.front().text);
    run({Operation::Newer});
    assert(!reader.view()->history);
    assert(reader.view()->conversation->messages.front().text == chat->messages.front().text);
    chat = reader.view()->conversation;
    auto draft = Draft::load(chat->session.ref, chat->instance);
    assert(draft.appendTake("Hello there"));
    assert(draft.appendTake("Jesse 📖"));
    auto correction = draft;
    assert(correction.replaceWord(6, "again."));
    assert(correction.text == "Hello again Jesse 📖");
    assert(!correction.replaceWord(1, "partial") && !correction.replaceWord(0, "  "));
    assert(correction.replaceWord(correction.text.find("📖"), "book"));
    assert(correction.text == "Hello again Jesse book");
    assert(!correction.replaceWord(0, std::string(8000, 'a')));
    assert(correction.text == "Hello again Jesse book");
    DraftShelf shelf;
    assert(shelf.keep(correction));
    assert(correction.text.empty());
    assert(!shelf.resume(correction, chat->session.ref, "different"));
    assert(!shelf.resume(correction, "other", chat->instance));
    assert(shelf.resume(correction, chat->session.ref, chat->instance));
    assert(correction.text == "Hello again Jesse book");
    assert(!shelf.resume(correction, chat->session.ref, chat->instance));
    draft.undoWord();
    assert(draft.text == "Hello there Jesse" && draft.cursor == draft.text.size());
    assert(!draft.appendTake(std::string(8000, 'a')));
    assert(draft.text == "Hello there Jesse");
    while (!draft.text.empty()) draft.undoWord();
    assert(draft.insert("Read this 📖"));
    draft.erase();
    assert(draft.insert("test"));
    assert(draft.save());
    auto restored = Draft::load(chat->session.ref, chat->instance);
    assert(restored.text == "Read this test");
    assert(Draft::load("other", chat->instance).text.empty());
    auto stale = Draft::load(chat->session.ref, "stale");
    assert(stale.text.empty());
    assert(restored.prepare(wire, saved));
    auto uncertain = Draft::load(chat->session.ref, chat->instance);
    assert(!uncertain.replaceWord(0, "Changed"));
    uncertain.undoWord();
    assert(uncertain.text == restored.text && !uncertain.appendTake("more"));
    assert(!uncertain.mutation.empty() && !uncertain.insert("changed"));
    assert(restored.deliver(wire, saved) == Delivery::Sent);
    // Restore the exact state on disk if the process had lost the first reply.
    assert(uncertain.save());
    auto recovered = Draft::load(chat->session.ref, chat->instance);
    assert(recovered.deliver(wire, saved) == Delivery::Confirmed);
    assert(Draft::load(chat->session.ref, chat->instance).text.empty());
    auto queue = Draft::load(chat->session.ref, chat->instance);
    assert(queue.insert("Read this next") && queue.prepare(wire, saved));
    assert(queue.deliver(wire, saved) == Delivery::Queued);
    for (int i=0; i<100 && !reader.view()->updates; ++i) {
        reader.work(true, 3100+i*25);
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    assert(reader.view()->updates && reader.view()->conversation == chat);
    run({Operation::Refresh});
    assert(!reader.view()->updates);
    int copies = 0;
    for (const auto& item : reader.view()->conversation->messages)
        if (item.user && item.text == "Read this test") ++copies;
    assert(copies == 1);
    chat = reader.view()->conversation;
    std::cout << "Subscribed, sent, queued and recovered a lost acknowledgement" << std::endl;
    reader.work(false, 6500);
    assert(reader.view()->conversation == chat);
    run({Operation::Back});
    assert(!reader.view()->conversation && reader.view()->sessions[0].ref == live->sessions[0].ref);
    Reader reboot(wire, invite, save);
    reboot.start(saved);
    reboot.work(true, 10000);
    assert(reboot.view()->sessions.size() == 1);
    run({Operation::Projects});
    assert(!reader.view()->projects.empty());
    run({Operation::Project, reader.view()->projects.front().key});
    run({Operation::NewSession});
    auto opening = reader.view()->conversation;
    assert(opening && opening->starting() && reader.view()->canDictate());
    assert(opening->target.source == "local");
    assert(std::filesystem::equivalent(opening->target.cwd, std::filesystem::current_path()));
    auto first = Draft::load(opening->session.ref, opening->instance);
    first.target = opening->target;
    assert(!first.prepare(wire, saved));
    assert(first.appendTake("Start a new project session"));
    assert(first.prepare(wire, saved));
    auto retry = Draft::load(first.ref, first.instance);
    retry.target = first.target;
    assert(!retry.mutation.empty() && !retry.insert("duplicate"));
    assert(first.deliver(wire, saved) == Delivery::Sent);
    assert(!first.startedRef.empty() && first.startedRef != live->sessions.front().ref);
    assert(first.text.empty() && first.mutation.empty());
    assert(retry.deliver(wire, saved) == Delivery::Confirmed);
    assert(retry.startedRef == first.startedRef);
    run({Operation::Started, first.startedRef});
    assert(reader.view()->conversation && !reader.view()->conversation->starting());
    assert(reader.view()->conversation->session.ref == first.startedRef);
    // Acceptance can precede the first committed turn. Follow the same
    // notification as the new-reply control when the history starts empty.
    if (reader.view()->conversation->messages.empty()) {
        for (int i=0; i<200 && !reader.view()->updates; ++i) {
            reader.work(true, 11000+i*25);
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
        assert(reader.view()->updates);
        run({Operation::Refresh});
    }
    assert(!reader.view()->conversation->messages.empty());
    assert(reader.view()->conversation->messages.front().text == "Start a new project session");
    run({Operation::Back});
    run({Operation::Live});
    assert(reader.view()->sessions.size() == 2);
    std::cout << "Started one project session with Hub defaults and recovered its receipt" << std::endl;
    // Start outside the project catalog using an explicit model, then verify
    // the session on the Hub independently of the reader's launch state.
    auto child = std::filesystem::current_path() / "Choice folder";
    std::filesystem::create_directory(child);
    run({Operation::NewSession});
    run({Operation::Folders, std::filesystem::current_path().string()});
    auto folders = reader.view()->picker;
    assert(folders && !folders->choices.empty());
    auto folder = std::find_if(folders->choices.begin(), folders->choices.end(), [&](const auto& row) {
        return std::filesystem::equivalent(row.target.cwd, child);
    });
    assert(folder != folders->choices.end());
    run({Operation::Choose, folder->target.key()});
    run({Operation::UseFolder});
    run({Operation::Models});
    auto models = reader.view()->picker;
    assert(models);
    auto model = std::find_if(models->choices.begin(), models->choices.end(), [](const auto& row) {
        return row.target.provider == "fake" && row.target.model == "fake-test-model";
    });
    assert(model != models->choices.end());
    run({Operation::Choose, model->target.key()});
    opening = reader.view()->conversation;
    assert(opening && opening->target == model->target && reader.view()->canDictate());
    auto chosen = Draft::load(opening->session.ref, opening->instance);
    chosen.target = opening->target;
    assert(chosen.appendTake("Check the selected folder") && chosen.prepare(wire, saved));
    assert(chosen.deliver(wire, saved) == Delivery::Sent);
    auto header = wire.call(saved, "thread/read", threadHeader(chosen.startedRef) + "}");
    auto thread = get(header.get(), "thread");
    assert(std::filesystem::equivalent(field(thread, "cwd"), child));
    assert(field(thread, "modelProvider") == model->target.model);
    assert(field(get(thread, "evener"), "profile") == model->target.provider);
    std::cout << "Verified the selected directory, provider and model on the new session" << std::endl;
    std::cout << "Paired, read both sections, opened user and agent messages, restored saved Hub" << std::endl;
}
