#pragma once
#include "reader.h"
#include <algorithm>

namespace evener {

inline void conversationActions(const Reading& state, auto link) {
    link("Latest",Operation::Refresh);
    if (!state.conversation->older.empty()) link("Earlier messages",Operation::Older);
    if (state.history) link("Newer messages",Operation::Newer);
    link("Sessions",Operation::Back);
}

inline const char* loadingTranscript(Operation op,const Reading& state) {
    if (!state.conversation) return nullptr;
    if (op==Operation::Open && state.busy) return "Cached · Updating…";
    if (op==Operation::Older) return "Earlier messages…";
    if (op==Operation::Newer) return "Newer messages…";
    if (op==Operation::Refresh) return "Latest messages…";
    return nullptr;
}

// A Hub window spans several display pages. Step within the window before
// requesting another one, entering an adjacent window at its near edge.
struct TranscriptPages {
    size_t page = 0, count = 1;
    bool older = false, newer = false;

    void open(size_t pages, Operation action, const Reading& state, bool updating=false) {
        bool keep = updating && page+1<count;
        count = std::max<size_t>(1, pages);
        if (keep) page = std::min(page,count-1);
        else page = action == Operation::Newer ? 0 : count-1;
        older = !state.conversation->older.empty();
        newer = state.history;
    }

    bool previous() const { return page || older; }
    bool next() const { return page+1 < count || newer; }

    bool partial() const { return older || newer; }
    const char* backLabel() const { return !page && older ? "Earlier" : "Previous"; }
    const char* forwardLabel() const { return page+1==count && newer ? "Newer" : "Next"; }
    const char* window() const { return newer ? "History" : "Latest"; }
    std::string counter(bool compact) const {
        auto position=std::to_string(page+1)+" / "+std::to_string(count);
        if (!partial()) return position;
        if (count==1) return window();
        return compact ? position : std::string(window())+"   ·   Page "+position;
    }

    // The transport covers only the resident window. Scrubbing to
    // either end never asks for another batch of messages.
    void seek(int x,int width) {
        page=std::min(count-1,size_t(std::max(0,x))*count/width);
    }

    bool moveWithin(int steps) {
        auto start = page;
        turn(steps);
        return page!=start;
    }

    Operation turn(int steps) {
        if (steps > 0) {
            if (!page && older) return Operation::Older;
            page -= std::min(page, size_t(steps));
        } else if (steps < 0) {
            if (page+1 == count && newer) return Operation::Newer;
            page += std::min(count-page-1, size_t(-int64_t(steps)));
        }
        return Operation::None;
    }
};
}
