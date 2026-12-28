#pragma once
#include "reader.h"
#include <chrono>
#include "read_job.h"

namespace evener {

// One signed-in reader owns these latest windows. History cursors
// and drafts never travel with them. The most recently used entry is last.
class RecentWindows {
    using Clock = std::chrono::steady_clock;
    struct Entry {
        std::shared_ptr<const Conversation> chat;
        Clock::time_point fetched;
        size_t bytes;
    };
    std::vector<Entry> windows;
    static size_t retained(const Conversation& chat) {
        size_t bytes = sizeof(chat) + chat.messages.capacity()*sizeof(Message);
        for (const auto& message : chat.messages) bytes += message.text.capacity();
        const auto& row = chat.session;
        for (const auto* text : {&chat.older, &row.ref, &row.host, &row.title, &row.project, &row.state,
                                 &row.preview, &row.reason, &row.activity.branch, &row.activity.task, &row.activity.intent})
            bytes += text->capacity();
        return bytes;
    }
public:
    struct Result {
        std::shared_ptr<Subscription> channel;
        std::shared_ptr<Conversation> page;
        std::string problem;
        Clock::time_point fetched;
    };
    std::shared_ptr<Subscription> channel;
    ReadJob<Result> fetching;
    Session focus;
    int64_t due = 0;

    void collect(bool stopped) {
        if (!fetching.ready()) return;
        auto result = fetching.get();
        if (stopped) return;
        if (!channel) channel = std::move(result.channel);
        if (result.page) save(result.page,result.fetched);
    }
    static constexpr size_t budget = 512 * 1024;
    static constexpr auto lifetime = std::chrono::minutes(2);

    void forget(const std::string& ref) {
        std::erase_if(windows,[&](const Entry& entry){ return entry.chat->session.ref==ref; });
    }
    void save(const std::shared_ptr<const Conversation>& chat, Clock::time_point fetched = Clock::now()) {
        forget(chat->session.ref);
        size_t bytes = retained(*chat);
        if (chat->previewOnly || chat->starting() || bytes>budget) return;
        size_t total = bytes;
        for (const auto& entry : windows) total += entry.bytes;
        while (windows.size()>=8 || total>budget) {
            total -= windows.front().bytes;
            windows.erase(windows.begin());
        }
        if (chat->instance.empty()) windows.push_back({chat,fetched,bytes});
        else {
            // Only a fresh thread header can authorize dictation or a draft.
            auto preview=std::make_shared<Conversation>(*chat);
            preview->instance={};
            windows.push_back({std::move(preview),fetched,bytes});
        }
    }
    std::shared_ptr<const Conversation> find(const Session& row, Clock::time_point now = Clock::now()) {
        std::erase_if(windows,[&](const Entry& entry){ return now-entry.fetched>=lifetime; });
        if (row.offline) return {};
        for (auto it=windows.begin(); it!=windows.end(); ++it) {
            const auto& session = it->chat->session;
            if (session.ref==row.ref && session.host==row.host && session.project==row.project) {
                std::rotate(it,it+1,windows.end());
                return windows.back().chat;
            }
        }
        return {};
    }
};
}
