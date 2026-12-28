#pragma once
#include "books/layout.h"
#include "reader.h"
#include "session_activity.h"
#include "session_deck.h"
#include "typefaces.h"
#include "navigation.h"
#include <algorithm>

namespace evener {

// Show the checkout's parent rather than repeating the project name. A
// repository may also have checkouts on several other machines.
inline std::string projectLocation(const Project& project, const std::string& host = {}) {
    if (project.targets.empty()) return {};
    auto target = std::find_if(project.targets.begin(), project.targets.end(),
                               [&](const ProjectTarget& t){ return host.empty() || host == t.source; });
    if (target == project.targets.end()) return host;
    const auto& path = target->cwd;
    auto slash = path.rfind('/');
    auto parent = path;
    if (slash != path.npos && slash > 0) {
        parent = path.substr(path.rfind('/', slash-1)+1);
        if (path.substr(slash+1) == project.name) parent.resize(parent.rfind('/'));
    }
    auto location = target->source;
    if (!parent.empty()) location += "  /  " + parent;
    if (host.empty() && project.targets.size() > 1) location += "  +" + std::to_string(project.targets.size()-1);
    return location;
}

// Keep the selected row visible while the remote host supplies the transcript.
// Only the Cancel target in the waiting header is live.
inline void sessionPreview(auto& surface, const Session& session) {
    constexpr int margin = nav::inset*2, width = nav::width-2*margin;
    constexpr int label = books::sizes[3], title = books::sizes[0];
    int y = nav::bar+2*title;
    auto& face = ui::title(surface.theme,title);
    for (const auto& line : nav::headline(session.title,face,width)) {
        surface.text(face,margin,y,line,width);
        y += title+6;
    }
    if (session.preview.empty()) return;
    y += label;
    surface.text(Sans(label,true),margin,y,"Session preview",width);
    auto& body = Serif(title);
    int lines = (books::Sheet::height-margin-y)/(title+8);
    for (const auto& line : nav::wrap(session.preview,body,width,lines)) {
        y += title+8;
        surface.text(body,margin,y,line,width);
    }
}

struct SessionList {
    const Reading& state;
    bool readOnly, home;
    int top;
    std::string notice, opening{};
    const std::map<std::string, std::string>* drafts = nullptr;

    static constexpr int label = books::sizes[3], title = books::sizes[0];
    static constexpr int line = label+(nav::compact ? 6 : 4), titleLine = title+3;
    static constexpr int padding = label*2/5;

    struct Row {
        std::string detail, status, preview;
        std::vector<std::string> name;
        bool highlight;
        std::vector<std::string> context{};
        bool progress=false;

        int height() const {
            return 2*padding + (detail.empty() && status.empty() ? 0 : line) +
                   int(name.size())*titleLine + (int(context.size())+progress+!preview.empty())*line;
        }
    };

    Row row(size_t i, int span, const plus_font::Font& face) const {
        if (state.section == Operation::Projects) {
            const auto& item = state.projects[i];
            std::string summary;
            if (item.attention) summary = std::to_string(item.attention)+(item.attention==1 ? " needs you" : " need you")+"  /  ";
            if (item.working) summary += std::to_string(item.working)+" working  /  ";
            summary+=std::to_string(item.count);
            auto units=item.count==1 ? " session" : " sessions";
            if (nav::measure(Sans(label,item.attention>0),summary+units)>span) units=" total";
            summary+=units;
            auto name=item.name, location=projectLocation(item);
            bool repeated=std::any_of(state.projects.begin(),state.projects.end(),[&](const Project& other) {
                return other.key!=item.key && other.name==item.name;
            });
            if (repeated && !item.targets.empty()) {
                auto& target=item.targets.front();
                auto parent=target.cwd.substr(0,target.cwd.rfind('/'));
                auto folder=parent.substr(parent.rfind('/')+1);
                if (!folder.empty() && folder!=name) {
                    name=folder+" / "+name;
                    if (item.targets.size()==1 && location==target.source+"  /  "+folder)
                        location=target.source;
                }
            }
            return {std::move(location), "", std::move(summary), nav::headline(name,face,span), item.attention>0};
        }
        const auto& item = state.sessions[i];
        bool draft = drafts && drafts->contains(item.ref);
        bool attention = !item.offline && (item.group == Operation::Attention || !item.reason.empty());
        std::string status = !item.reason.empty() ? item.reason : attention ? "Needs you" :
                             item.group == Operation::Working ? "Working" : item.group == Operation::Waiting ? "Waiting" : "Idle";
        if (draft) status = (attention || item.offline) ? "Draft / "+status : "Draft";
        auto detail = projectLocation(state.project, item.host);
        if (detail.empty()) {
            detail = item.project;
            if (!item.host.empty() && item.host != "local") {
                if (!detail.empty()) detail += "  /  ";
                detail += item.host;
            }
        }
        return {std::move(detail), std::move(status), item.preview, nav::headline(item.title,face,span), draft || attention};
    }

    void draw(auto& surface, auto text, auto target) const {
        using Op = Operation;
        constexpr int width = books::Sheet::width, height = books::Sheet::height;
        constexpr int margin = label+2, right = width-margin, span = right-margin;
        constexpr int bar = label*7/2, footer = height-bar;
        const bool catalog = state.section == Op::Projects;
        const bool project = !state.project.key.empty();
        auto location=projectLocation(state.project);
        const int tabs = top+bar+(project && !location.empty() ? line : 0);
        bool mounted=surface.theme==Theme::SnowCrash;
        bool console=mounted && !project && !catalog;
        const int first=catalog ? tabs : tabs+bar+(mounted ? 2*label : 0);
        using nav::measure;
        auto control = [&](int x, int y, int w, const std::string& name, Op op, int align = 0, bool selected = false, std::string ref = {}) {
            const auto& face = Sans(label,true);
            int size = std::min(measure(face, name), w-8);
            int left = align < 0 ? margin : align > 0 ? right-size : x+(w-size)/2;
            if (mounted && y==footer) ui::key(surface,x,y,w,bar,name,selected);
            else if (selected) ui::key(surface,x,y,w,bar,name,true);
            else if (op==Op::NewSession) ui::key(surface,x,y,w,bar,name);
            else text(face, left, y+bar/2+label/3, name, size);
            target(x, y, w, bar, Request{op,std::move(ref)});
        };
        constexpr int third = width/3;
        if (project) {
            nav::parent(surface,"Projects",third,top+bar/2);
            target(0,top,third,bar,Request{Op::Projects});
            int w = width-2*third;
            text(ui::title(surface.theme,title), third, top+bar/2+label/3, state.project.name, w);
            if (!location.empty()) text(Sans(label),margin,tabs-8,location,span);
        } else {
            const int tab = home ? width/4 : third;
            if (home) {
                nav::parent(surface,"Home",tab,top+bar/2);
                target(0,top,tab,bar,Request{Op::None});
            }
            ui::rail(surface,width-3*tab,top,2*tab,bar,2);
            control(width-3*tab, top, tab, "Live", Op::Live, 0, !catalog);
            control(width-2*tab, top, tab, "Projects", Op::Projects, 0, catalog);
        }
        if (readOnly) {
            auto& face = Sans(label);
            int w = measure(face, "Read-only");
            text(face, right-w, top+bar/2+label/3, "Read-only", w);
        } else if (!project || !state.project.targets.empty()) {
            int size = home && !project ? width/4 : third;
            control(width-size, top, size, "+ New", Op::NewSession, 1);
        }
        if (mounted && !catalog) deck::sockets(surface,state,tabs,first-tabs,target);
        else if (!catalog) {
            surface.fill(margin, tabs, span, 1);
            auto filter = [&](int i, const char* name, Op op) {
                // Leave room for the longest filter on either screen.
                constexpr int stops[]={0,14,41,63,84,100};
                int x=project ? width*i/3 : width*stops[i]/100;
                int end=project ? width*(i+1)/3 : width*stops[i+1]/100;
                control(x,tabs,end-x,name,op,0,state.section==op);
            };
            if (project) {
                filter(0, "Current", Op::Current);
                filter(1, "Recent", Op::Recent);
                filter(2, "Archived", Op::Archived);
            } else {
                filter(0, "All", Op::Live);
                filter(1, "Needs you", Op::Attention);
                filter(2, "Working", Op::Working);
                filter(3, "Waiting", Op::Waiting);
                filter(4, "Idle", Op::Idle);
            }
        }

        if (!mounted) ui::rule(surface,margin,first,span);
        const size_t count = catalog ? state.projects.size() : state.sessions.size();
        auto order=console && state.byProject ? state.projectOrder() : std::vector<size_t>{};
        auto indexOf=[&](size_t i){return order.empty() ? i : order[i];};
        auto ref = [&](size_t i) -> const std::string& {
            return catalog ? state.projects[i].key : state.sessions[indexOf(i)].ref;
        };
        size_t anchor = 0;
        for (size_t i=0; i<count; ++i) if (ref(i)==state.listAnchor) anchor=i;
        int space = footer-first-(notice.empty() ? 0 : label*3/2);
        constexpr int unit=deck::unit;
        int gutter=mounted ? unit*17 : 0;
        bool indexed=mounted && count>1;
        int stripEnd=indexed ? deck::rail : width;
        int edge=mounted ? stripEnd-16 : right;
        if (console && count) {
            control(0,footer,width/4,state.byProject ? "By status" : "By project",
                    state.byProject ? Op::ByStatus : Op::ByProject,0,true,ref(anchor));
        }
        int column=edge-margin-gutter-(catalog && !mounted ? 30 : 0);
        auto& headline=ui::title(surface.theme,title);
        nav::ListPage<Row> page(count,anchor,space,[&](size_t i){
            auto result=row(indexOf(i),column,headline);
            if (console) {
                const auto& s=state.sessions[indexOf(i)];
                auto& a=s.activity;
                if (a.question) {
                    result.name=nav::wrap(s.preview,headline,column,nav::compact ? 4 : 5);
                    result.preview=s.title;
                } else if (s.group==Op::Attention && !result.preview.empty()) {
                    result.context=nav::wrap(result.preview,Sans(label),column,nav::compact ? 3 : 4);
                    result.preview.clear();
                } else if (s.reason.empty() && !s.offline) {
                    if (a.unseen && result.status=="Idle") result.status="Idle  /  New";
                    if (s.group!=Op::Idle) {
                        if (!a.task.empty()) result.preview=a.task;
                        else if (!a.intent.empty()) result.preview=a.intent;
                        result.progress=a.total>0 || !activity::signals(a,column).empty();
                    }
                }
            }
            return result;
        });
        // Spend slack on the copy only after the page boundaries are
        // known. Turning the roller must never reflow the other strips.
        if (mounted && !catalog) for (auto& item:page.rows) {
            if (page.remaining<line) break;
            if (item.preview.empty() || !item.context.empty()) continue;
            auto lines=nav::wrap(item.preview,Sans(label),column,std::min(5,1+page.remaining/line));
            if (lines.size()<2) continue;
            page.remaining-=line*(int(lines.size())-1);
            item.context=std::move(lines);
            item.preview.clear();
        }
        int extra = page.padding(count,label/3);
        if (mounted && count) {
            int used=space-page.remaining+2*extra*int(page.rows.size());
            // Leave unused paper white. A single result has no index
            // to travel, so give the full width to the strip.
            ui::plate(surface,3,first,width-6,used,13);
            if (indexed) {
                surface.fill(deck::rail-1,first,width-deck::rail-2,space);
                deck::roller(surface,first,first+space,count,anchor,ref,target);
            }
        }
        int y = first;
        size_t index = page.start;
        for (const auto& item : page.rows) {
            int h = item.height()+2*extra;
            bool inverse=mounted && index==anchor;
            bool joined=console && state.byProject && index>page.start &&
                        state.sessions[indexOf(index)].sameProject(state.sessions[indexOf(index-1)]);
            if (mounted) {
                deck::strip(surface,y,h,stripEnd,inverse,joined);
                int iconTop=y+extra+padding+7;
                if (catalog) deck::folder(surface,margin+unit,iconTop,!inverse);
                else activity::mask(surface,state.sessions[indexOf(index)],margin+unit,iconTop,unit,!inverse);
            } else if (y>first) ui::separator(surface,margin,y,span);
            auto print=[&](const auto& face,int x,int base,const auto& value,int w) {
                surface.text(face,x,base,value,w,false,inverse);
            };
            int baseline = y+extra+padding+label/3;
            if (!item.detail.empty() || !item.status.empty()) {
                const auto& face = Sans(label, item.highlight);
                int w = std::min(column/2, measure(face, item.status));
                int badge = w && item.highlight ? w+label : w;
                const auto& detail=joined ? state.sessions[indexOf(index)].activity.branch : item.detail;
                bool alert=console && state.sessions[indexOf(index)].group==Op::Attention;
                if (alert) {
                    int mid=baseline+line/2-label/3;
                    ui::plate(surface,margin+gutter,mid-line/2,column,line,line/3,!inverse);
                    surface.text(Sans(label),margin+gutter+10,baseline+line/2,detail,column-badge-22,false,!inverse);
                    surface.text(face,edge-badge,baseline+line/2,item.status,badge,true,!inverse);
                } else {
                    print(Sans(label,console && state.byProject && !joined), margin+gutter, baseline+line/2,
                         detail, column-badge-(w ? 16 : 0));
                }
                if (!alert && badge>w) {
                    int center=baseline+line/2-label/3-1;
                    ui::keyFace(surface,edge-badge,center-line/2,badge,line,!inverse);
                    surface.text(face,edge-badge,baseline+line/2,item.status,badge,true,!inverse);
                } else if (!alert && w) print(face, edge-w, baseline+line/2, item.status, w);
                baseline += line;
            }
            for (const auto& name : item.name) {
                print(headline, margin+gutter, baseline+titleLine/2, name, column);
                baseline += titleLine;
            }
            for (const auto& part:item.context) {
                print(Sans(label),margin+gutter,baseline+line/2,part,column);
                baseline+=line;
            }
            if (!item.preview.empty()) {
                print(Sans(label,catalog && item.highlight), margin+gutter, baseline+line/2, item.preview, column);
                baseline+=line;
            }
            if (item.progress) activity::progress(surface,state.sessions[indexOf(index)].activity,
                                                  margin+gutter,baseline+line/2-label/3,column,inverse);
            if (catalog && !mounted) nav::chevron(surface,right-16,y+h/2,true);
            if (state.busy && !catalog && ref(index)==opening) surface.fill(8, y+12, 6, h-24);
            target(0, y, stripEnd, h, Request{catalog ? Op::Project : Op::Open, ref(index)});
            y += h;
            ++index;
        }
        if (!count && notice.empty()) {
            auto empty = catalog ? "No projects" : state.section == Op::Attention ? "Nothing needs you" : "No sessions";
            text(Sans(label), margin, height/2, empty, span);
        }
        if (!notice.empty()) text(Sans(label), margin, footer-9, notice, span);
        surface.fill(margin, footer, span, 3);
        const bool exit = home && project;
        bool earlier = page.start || state.offset;
        const int slot = (exit && earlier) || (console && count) ? width/4 : third;
        if (exit) control(0, footer, slot, "Home", Op::None, -1);
        if (earlier) control(width-3*slot, footer, slot, "Previous", Op::Previous, exit || console ? 0 : -1,
                             false, page.start ? ref(page.previous) : "");
        control(width-2*slot, footer, slot, "Refresh", Op::Refresh);
        if (page.end()<count || state.more)
            control(width-slot, footer, slot, "Next", Op::Next, 1, false, page.end()<count ? ref(page.end()) : "");
    }
};
}
