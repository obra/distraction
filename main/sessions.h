#pragma once
#include "books/layout.h"
#include "reader.h"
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

struct SessionList {
    const Reading& state;
    bool readOnly, home;
    int top;
    std::string notice, opening{};
    const std::map<std::string, std::string>* drafts = nullptr;

    void draw(auto& surface, auto text, auto target) const {
        using Op = Operation;
        constexpr int width = books::Sheet::width, height = books::Sheet::height;
        constexpr int label = books::sizes[3], title = books::sizes[0];
        constexpr int margin = label+2, right = width-margin, span = right-margin;
        constexpr int bar = label*7/2, footer = height-bar;
        const int tabs = top+bar, first = tabs+bar;
        const bool catalog = state.section == Op::Projects;
        const bool project = !state.project.key.empty();
        auto measure = [](const auto& face, const std::string& value) -> int {
            return plus_font::MeasureText(face, value.data(), value.size()).width;
        };
        auto control = [&](int x, int y, int w, const std::string& name, Op op, int align = 0, bool selected = false) {
            const auto& face = Sans(label, selected || op == Op::Live || op == Op::Projects ||
                                   op == Op::Next || op == Op::Previous || op == Op::None);
            int size = std::min(measure(face, name), w-8);
            int left = align < 0 ? margin : align > 0 ? right-size : x+(w-size)/2;
            text(face, left, y+bar/2+label/3, name, size);
            if (selected) surface.fill(left, y+bar-12, size, 4);
            target(x, y, w, bar, Request{op});
        };
        constexpr int third = width/3;
        if (project) {
            nav::parent(surface,"Projects",third,top+bar/2);
            target(0,top,third,bar,Request{Op::Projects});
            int w = width-2*third;
            text(Serif(title,true), third, top+bar/2+label/3, state.project.name, w);
        } else {
            const int tab = home ? width/4 : third;
            if (home) {
                nav::parent(surface,"Home",tab,top+bar/2);
                target(0,top,tab,bar,Request{Op::None});
            }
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
        surface.fill(margin, tabs, span, 1);
        if (catalog) {
            text(Sans(label), margin, tabs+bar/2+label/3, "Choose a project", span);
        } else {
            auto filter = [&](int i, const char* name, Op op) {
                int count = project ? 3 : 4;
                int x = width*i/count;
                control(x, tabs, width*(i+1)/count-x, name, op, 0, state.section == op);
            };
            if (project) {
                filter(0, "Current", Op::Current);
                filter(1, "Recent", Op::Recent);
                filter(2, "Archived", Op::Archived);
            } else {
                filter(0, "Needs you", Op::Attention);
                filter(1, "Working", Op::Working);
                filter(2, "Waiting", Op::Waiting);
                filter(3, "Idle", Op::Idle);
            }
        }

        surface.fill(margin, first, span, 3);
        int end = footer - (notice.empty() ? 0 : label*3/2);
        int index = 0;
        auto row = [&](const std::string& detail, const std::string& status, const std::string& name,
                       const std::string& preview, bool highlight, Request request) {
            int y = first+(end-first)*index/Reading::rows;
            ++index;
            int h = first+(end-first)*index/Reading::rows-y;
            if (index > 1) surface.fill(margin, y, span, 1);
            const auto& face = Sans(label, highlight);
            int w = std::min(span/2, measure(face, status));
            int baseline = y+h/4;
            text(Sans(label), margin, baseline, detail, span-w-16);
            if (catalog) nav::chevron(surface,right-16,y+h/2-title/3,true);
            else text(face, right-w, baseline, status, w);
            text(Serif(title,true), margin, y+h/2, name, span-(catalog ? 30 : 0));
            text(Sans(label,catalog && highlight), margin, y+3*h/4, preview, span);
            if (state.busy && request.op == Op::Open && request.ref == opening)
                surface.fill(8, y+12, 6, h-24);
            target(0, y, width, h, std::move(request));
        };
        for (const auto& item : state.projects) {
            std::string summary;
            if (item.attention) summary = std::to_string(item.attention)+(item.attention==1 ? " needs you" : " need you")+"  /  ";
            if (item.working) summary += std::to_string(item.working)+" working  /  ";
            summary += std::to_string(item.count)+(item.count==1 ? " session" : " sessions");
            row(projectLocation(item), "", item.name, summary, item.attention>0, {Op::Project, item.key});
        }
        for (const auto& item : state.sessions) {
            bool draft = drafts && drafts->contains(item.ref);
            bool attention = !item.offline && (item.group == Op::Attention || !item.reason.empty());
            std::string status = !item.reason.empty() ? item.reason : attention ? "Needs you" :
                                 item.group == Op::Working ? "Working" : item.group == Op::Waiting ? "Waiting" : "Idle";
            if (draft) status = (attention || item.offline) ? "Draft / "+status : "Draft";
            auto detail = projectLocation(state.project, item.host);
            if (detail.empty()) {
                detail = item.project;
                if (!item.host.empty() && item.host != "local") detail += "  /  "+item.host;
            }
            row(detail, status, item.title, item.preview, draft || attention, {Op::Open, item.ref});
        }
        if (!index && notice.empty()) {
            auto empty = catalog ? "No projects" : state.section == Op::Attention ? "Nothing needs you" : "No sessions";
            text(Sans(label), margin, height/2, empty, span);
        }
        if (!notice.empty()) text(Sans(label), margin, footer-9, notice, span);
        surface.fill(margin, footer, span, 3);
        const bool exit = home && project;
        const int slot = exit && state.offset ? width/4 : third;
        if (exit) control(0, footer, slot, "Home", Op::None, -1);
        if (state.offset) control(width-3*slot, footer, slot, "Previous", Op::Previous, exit ? 0 : -1);
        control(width-2*slot, footer, slot, "Refresh", Op::Refresh);
        if (state.more) control(width-slot, footer, slot, "Next", Op::Next, 1);
    }
};
}
