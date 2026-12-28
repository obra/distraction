#pragma once
#include "home.h"

namespace evener {
inline books::View sampleShelf() {
    books::View shelf;
    shelf.card=true;
    shelf.rows={{"The Tidal Railway","Continue   /   Metalio Library",false,true},
                {"Fiction","Folder",true}, {"Moby-Dick","Herman Melville"}, {"The Waste Land","T. S. Eliot"},
                {"The Time Machine","H. G. Wells"}, {"Essays","Folder",true}};
    shelf.total=shelf.rows.size();
    return shelf;
}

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
        paper->sections.front().text="At first light on Sunday the mail boat put out from the old quay, "
            "her rails lined with passengers. Across the bay, the lamps in the station were still burning.\n\n"
            "For the first time in seven winters the evening train will meet the ferry at the foot of the pier. "
            "A single ticket now covers the crossing and the journey north.";
        const char* names[]={"","On the waterfront","Science & discovery","Letters and arts"};
        for (size_t i=1;i<paper->sections.size();++i) {
            auto& part=paper->sections[i];
            part.kind="topic";
            part.title=names[i];
            part.topicID=i;
            part.count=part.unread=7*i;
            if (i==3) part.text="The ticket hall has become a gallery. Above the old brass grille, "
                "the harbor in winter stretches across twelve sheets of handmade paper.\n\n"
                "Each sheet records a day when the ferry did not sail. The white shapes at the center "
                "of the bay are the crossings that never happened.";
        }
        issue.paper=paper;
        hub.paired=true;
        auto& session=hub.sessions.emplace_back();
        session.ref="charts";
        session.title="Review the winter sailing charts";
        session.preview="Use the east pier until repairs finish?";
        session.activity.question=true;
        session.activity.done=5;
        session.activity.total=9;
        session.activity.agents=3;
        session.activity.jobs=1;
        session.project="Harbor";
        session.group=Operation::Attention;
        session.reason="Question";
    }
};
}
