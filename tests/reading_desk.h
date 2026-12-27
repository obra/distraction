#pragma once
#include "home.h"

namespace evener {
struct ReadingDesk {
    books::View book;
    Reading hub;
    Issue issue;

    ReadingDesk() {
        book.mode=books::Mode::Reading;
        book.sheet=std::make_shared<books::Sheet>();
        book.title="The Tidal Railway";
        book.chapter="The crossing";
        book.page=3;
        book.pages=12;
        issue.paired=issue.front=true;
        auto paper=std::make_shared<Paper>();
        paper->date="Sunday";
        paper->sections.resize(4);
        paper->sections.front().kind="lead";
        paper->sections.front().title="The first ferry returns to the islands";
        for (size_t i=1;i<paper->sections.size();++i) paper->sections[i].kind="topic";
        issue.paper=paper;
        hub.paired=true;
        auto& session=hub.sessions.emplace_back();
        session.title="Review the winter sailing charts";
        session.project="Harbor";
        session.group=Operation::Attention;
        session.reason="Question";
    }
};
}
