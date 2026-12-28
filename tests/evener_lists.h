#pragma once
#include "reader.h"

namespace evener {
inline Reading sampleList(Operation section) {
    Reading list;
    list.paired = true;
    list.section = section;
    for (int i=0; i<12; ++i) {
        auto key = std::to_string(i);
        if (section == Operation::Projects) {
            std::string name = i==1 ? "The North Atlantic Coastal Navigation and Weather Archive" :
                               i==3 ? "distraction-reader-integration-test-fixtures" : "Harbor "+key;
            list.projects.push_back({key, name, {{"studio","/Books/"+name}}, 9+i, i%3, i==1});
        } else {
            std::string title = i==1 ? "Decide which charts and sailing directions to include in the winter edition" :
                                i==3 ? "Update arrival times for the ferry at high tide" : "Route "+key;
            Session item{key,title,"Harbor","idle",i==2 ? "" : "Check the tide tables before departure."};
            if (i==1) item.reason = "Question";
            item.group=i==1 ? Operation::Attention : i%3==0 ? Operation::Working :
                       i%3==1 ? Operation::Waiting : Operation::Idle;
            item.host = "studio";
            list.sessions.push_back(item);
        }
    }
    return list;
}

inline Reading sampleMap() {
    auto batch=sampleList(Operation::Live);
    auto& sessions=batch.sessions;
    for (size_t i=0;i<sessions.size();++i)
        sessions[i].project=i==0 || i==3 || i==5 ? "Transit" : i==1 || i==2 ? "Harbor" : "Archive";
    sessions[0].title="Rebuild the island timetable";
    sessions[0].preview="Last sailing is now eight minutes later.";
    sessions[0].activity={"night-ferry","Compare ferry and rail arrivals","",5,9,0,1,2,3};
    sessions[1].title="Choose a departure pier";
    sessions[1].preview="Use the east pier until repairs finish?";
    sessions[3].title="Survey the crossing at high tide";
    sessions[5].title="Recover the missing charts";
    sessions[5].activity.unseen=true;
    return batch;
}
}
