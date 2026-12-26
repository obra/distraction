#pragma once
#include "edition.h"
#include "markdown.h"
#include "typefaces.h"
#include <algorithm>

namespace evener::edition_ui {
#if FREEINK_DEVICE_EEGO_A4
inline constexpr int width=552, top=66, footer=686, margin=18;
inline constexpr int heading=24, small=21, line=32, menuRow=76;
inline constexpr size_t sourceRows=6;
#else
inline constexpr int width=684, top=88, footer=1136, margin=20;
inline constexpr int heading=30, small=26, line=40, menuRow=120;
inline constexpr size_t sourceRows=9;
#endif
inline constexpr int column=width-2*margin;

inline const char* loadingText(News action) {
    switch (action) {
    case News::None: case News::Paper: return "Opening paper…";
    case News::Feeds: return "Opening feeds…";
    case News::Topic: case News::TopicNext: case News::TopicPrevious: return "Opening section…";
    case News::Saved: return "Opening saved articles…";
    case News::Inbox: return "Opening inbox…";
    case News::Citation: return "Opening source…";
    case News::Single: case News::Full: return "Opening story…";
    default: return "Loading Edition…";
    }
}

inline std::string summary(const Section& story,char separator=' ') {
    std::vector<Line> blocks;
    if (!parseMarkdown(story.text,blocks)) return story.text;
    std::string result;
    for (const auto& block:blocks) {
        if (block.text.empty()) continue;
        if (!result.empty()) result+=separator;
        result+=block.text;
    }
    return result;
}

inline int measure(const plus_font::Font& face,std::string_view text) {
    return plus_font::MeasureText(face,text.data(),text.size()).width;
}

inline std::vector<std::string> wrap(const std::string& text,const plus_font::Font& face,size_t limit=0) {
    std::vector<std::string> lines;
    size_t start=text.find_first_not_of(" \n");
    while (start<text.size()) {
        size_t end=start, space=start;
        int used=0;
        const bool last=limit && lines.size()+1==limit;
        while (end<text.size() && text[end]!='\n') {
            size_t next=end+1;
            while (next<text.size() && (text[next]&0xc0)==0x80) ++next;
            if (text[end]==' ') space=end;
            used+=plus_font::MeasureText(face,text.data()+end,next-end).width;
            if (end>start && used>column) {
                if (space>start) end=space;
                break;
            }
            end=next;
        }
        lines.push_back(text.substr(start,end-start));
        start=text.find_first_not_of(" \n",end);
        if (last) {
            if (start<text.size()) {
                auto& tail=lines.back();
                while (measure(face,tail)+measure(face,"...")>column) {
                    auto at=tail.rfind(' ');
                    if (at==tail.npos) {
                        at=tail.size()-1;
                        while (at && (tail[at]&0xc0)==0x80) --at;
                    }
                    tail.resize(at);
                }
                tail+="...";
            }
            break;
        }
    }
    return lines;
}

inline std::string outlets(const Section& story,const plus_font::Font& face) {
    std::vector<std::string_view> names;
    for (const auto& credit:story.credits)
        if (!credit.outlet.empty() && std::find(names.begin(),names.end(),credit.outlet)==names.end())
            names.push_back(credit.outlet);
    std::string shown;
    for (size_t i=0;i<names.size();++i) {
        auto candidate=shown;
        if (i) candidate+="  /  ";
        candidate+=names[i];
        auto remaining=names.size()-i-1;
        auto suffix=remaining ? "  +"+std::to_string(remaining) : "";
        if (measure(face,candidate+suffix)>column) {
            if (!i) return std::to_string(names.size())+(names.size()==1 ? " outlet" : " outlets");
            return shown+"  +"+std::to_string(remaining+1);
        }
        shown=std::move(candidate);
    }
    return shown;
}

inline std::string briefLink(const Section& story) {
    auto label=std::to_string(story.unread)+(story.unread==1 ? " story" : " stories");
    if (story.dimmed) label+="  ·  Muted";
    return label;
}

struct Brief {
    static constexpr int actionHeight = width==552 ? 55 : 74;
    size_t row;
    std::vector<std::string> lines;
    size_t part=1, parts=1;
    int height() const { return int(lines.size()+1)*line+actionHeight; }
};

using BriefPages = std::vector<std::vector<Brief>>;

inline BriefPages paginate(const Paper& paper) {
    BriefPages pages;
    int remaining=0;
    for (size_t i=0;i<paper.sections.size();++i) {
        const auto& story=paper.sections[i];
        if (story.kind!="topic") continue;
        auto lines=wrap(summary(story,'\n'),Serif(small));
        size_t start=0, part=0;
        do {
            // Leave room for a heading and a real paragraph. A continuation
            // always begins on a fresh page and never strands a single line.
            auto fits=[&] { return (remaining-Brief::actionHeight)/line-1; };
            size_t left=lines.size()-start;
            if (fits()<int(std::min<size_t>(left,4))) {
                pages.emplace_back();
                remaining=footer-top;
            }
            size_t n=std::min(left,size_t(fits()));
            if (left==n+1) --n;
            auto first=lines.begin()+start;
            Brief brief{i,{first,first+n},++part};
            remaining-=brief.height();
            pages.back().push_back(std::move(brief));
            start+=n;
        } while (start<lines.size());
        for (size_t p=pages.size()-part;p<pages.size();++p) pages[p].back().parts=part;
    }
    return pages;
}

inline void briefs(auto view,const Issue& issue,const std::vector<Brief>& parts) {
    int y=top;
    for (const auto& part:parts) {
        const auto& story=issue.paper->sections[part.row];
        int start=y;
        if (y!=top) view.rule(y);
        y+=line;
        view.text(Serif(heading,true),margin,y,story.title,column);
        for (const auto& text:part.lines) {
            y+=line;
            view.text(Serif(small),margin,y,text,column);
        }
        y+=Brief::actionHeight;
        bool sources=issue.local && !story.sources.empty();
        bool opens=story.topicID || sources;
        auto label=story.topicID ? briefLink(story) : sources ? "Brief sources" : "Brief only";
        int baseline=y-small*2/3;
        int available=column;
        if (part.parts>1) {
            auto count="Part "+std::to_string(part.part)+" of "+std::to_string(part.parts);
            int length=measure(Sans(small),count);
            available-=length+margin;
            view.text(Sans(small),width-margin-length,baseline,count,length);
        }
        const auto& face=Sans(small,opens);
        view.text(face,margin,baseline,label,available-32);
        if (opens) {
            view.disclosure(margin+std::min(measure(face,label),available-32)+12,baseline-small/3);
            view.row(start,y-start,{story.topicID ? News::Topic : News::Sources,part.row});
        }
    }
}

// Both filters keep the reader in the current stream. Give each a fixed
// target so the same tap never alternates between two different commands.
inline void filters(const Issue& issue,auto choice) {
    choice(News::Unread,"Unread",!issue.all);
    choice(News::All,"All",issue.all);
}

struct Heading {
    std::string parent, title;
    News action;
};

inline Heading headingFor(const Issue& issue) {
    if (issue.article) {
        auto parent=issue.contents==News::Topic ? "Story list" :
                    issue.contents==News::Sources || issue.grouped() || issue.scope=="sources" ? "Sources" :
                    issue.front ? "Story" : "Back";
        return {parent,issue.article->source,News::Back};
    }
    if (!issue.front) {
        if (issue.grouped() || issue.scope=="sources") return {"Back","Sources",News::Back};
        if (issue.scope=="feed") return {"Feeds",issue.name,News::Feeds};
        return {"Home",issue.directory ? "Feeds" : issue.scope=="all" ? "Inbox" : issue.name,News::None};
    }
    if (issue.contents==News::Sources) return {"Story","Sources",News::Back};
    if (issue.contents!=News::None) {
        if (!issue.topic) return {"Paper",issue.contents==News::Topics ? "Sections" : "Stories",News::Paper};
        auto title=issue.paper && issue.topicIndex<issue.paper->sections.size() ?
                   issue.paper->sections[issue.topicIndex].title : "Stories";
        return {"Sections",title,News::Topics};
    }
    auto section=issue.brief();
    if (!section || section->kind=="lead")
        return {"Home",issue.paper ? "Edition / "+issue.paper->date : "Edition",News::None};
    return {issue.topic ? "Story list" : "Stories",section->topic.empty() ? "More stories" : section->topic,
            issue.topic ? News::TopicBack : News::Stories};
}

// The side keys and the visible footer advance through the same sequence.
// Preserve the distinction between a single article and a cluster.
inline NewsRequest afterStory(const Issue& issue,bool online) {
    auto next=issue.section+1;
    if (issue.topic && (!issue.article || issue.contents==News::Topic)) {
        if (next<issue.topic->sections.size() || (online && !issue.topic->next.empty()))
            return {News::Full,next};
        if (!issue.topic->next.empty()) return {};
        return {issue.article ? News::Back : News::TopicBack};
    }
    const auto& paper=issue.publication();
    if (issue.article || !paper || next>=paper->sections.size()) return {};
    const auto& kind=paper->sections[next].kind;
    if (kind=="topic") return {News::Topics};
    return {kind=="article" ? News::Single : News::Section,next};
}

inline size_t resume(const Issue& issue) {
    return issue.section>=issue.offset && issue.section<issue.offset+Issue::sectionRows ?
           issue.section : issue.offset;
}

// Both panels use the same coordinates for text and full-width row targets.
// The adapters only paint a line, draw a rule and register a tap.
inline void menu(auto view,const Issue& issue,bool online,bool readOnly) {
    int y=top;
    auto item=[&](News action,const std::string& label) {
        view.rule(y);
        int baseline=y+menuRow/2+heading/3;
        view.text(Serif(heading,true),margin,baseline,label,column-40);
        if (action==News::Save) view.bookmark(y+menuRow/2,issue.article->saved);
        else if (action!=News::ReadNext || !issue.front) view.chevron(y+menuRow/2);
        view.row(y,menuRow,{action});
        y+=menuRow;
    };
    item(News::Paper,"Paper");
    item(News::Topics,"Sections");
    item(News::Stories,"Stories");
    item(News::Inbox,"Inbox");
    item(News::Feeds,"Feeds");
    item(News::Saved,"Saved");
    item(News::Storage,"Sync");
    if (issue.article && !readOnly) {
        const auto& article=*issue.article;
        if (!issue.front) item(News::ReadNext,article.read ? "Next article" : "Read & next");
        else if (!article.read) item(News::ReadNext,"Mark read");
        if (online) item(News::Save,article.saved ? "Unsave" : "Save");
    } else if (!issue.article && issue.front && issue.contents==News::None && issue.brief()) {
        const auto& brief=*issue.brief();
        auto count=brief.credits.size();
        if (!count && issue.local) count=brief.sources.size();
        if (count) item(News::Sources,"Sources ("+std::to_string(count)+")");
    }
}

struct Pager {
    NewsRequest previous, next;
    std::string range;
    bool needsConnection=false;
};

inline Pager list(auto view,const Issue& issue,bool online) {
    const bool sources=issue.contents==News::Sources;
    const bool scoped=bool(issue.topic);
    const auto& sections=issue.publication()->sections;
    std::vector<size_t> rows;
    if (!sources) {
        for (size_t i=0;i<sections.size();++i)
            if (scoped || sections[i].kind=="story") rows.push_back(i);
    }
    size_t total=sources ? issue.brief()->credits.size() : rows.size();
    size_t count=sources ? sourceRows : scoped ? Issue::sectionRows : Issue::storyRows;
    size_t end=std::min(total,issue.offset+count);
    for (size_t i=issue.offset;i<end;++i) {
        int row=int(i-issue.offset);
        int y=top+(footer-top)*row/int(count);
        int bottom=top+(footer-top)*(row+1)/int(count);
        if (y!=top) view.rule(y);
        if (sources) {
            const auto& credit=issue.brief()->credits[i];
            view.text(Sans(small,true),margin,y+line,credit.outlet,column);
            view.text(Serif(heading,true),margin,y+2*line+heading/3,credit.title,column);
            view.row(y,bottom-y,{News::Citation,i});
            continue;
        }
        if (scoped && rows[i]==resume(issue)) view.selection(y,bottom-y);
        const auto& story=sections[rows[i]];
        auto title=wrap(story.title,Serif(heading,true),2);
        auto body=wrap(summary(story),Serif(small),title.size()==2 ? 2 : 3);
        int baseline=y+line+heading/4;
        for (const auto& lineText:title) {
            view.text(Serif(heading,true),margin,baseline,lineText,column);
            baseline+=line;
        }
        baseline+=heading/5;
        for (const auto& lineText:body) {
            view.text(Serif(small),margin,baseline,lineText,column);
            baseline+=line;
        }
        const auto& face=Sans(small,true);
        auto names=outlets(story,face);
        if (!scoped && !story.topic.empty()) {
            auto label=story.topic+"  /  "+names;
            if (names.empty()) names=story.topic;
            else if (measure(face,label)<=column) names=label;
        }
        view.text(face,margin,std::min(bottom-small,baseline+small/3),names,column);
        view.row(y,bottom-y,{story.kind=="article" ? News::Single : News::Section,rows[i]});
    }
    Pager pager;
    bool more=!sources && scoped && !issue.topic->next.empty();
    if (total) pager.range=std::to_string(issue.offset+1)+"-"+std::to_string(end)+" of "+
                           std::to_string(total)+(more ? "+" : "");
    if (issue.offset) pager.previous={News::Previous,issue.offset-std::min(issue.offset,count)};
    else if (!sources && scoped && !issue.pages.empty() && (online || issue.pages.size()==1))
        pager.previous={News::TopicPrevious};
    if (end<total) pager.next={News::Next,end};
    else if (more && online) pager.next={News::TopicNext};
    else if (more) pager.needsConnection=true;
    return pager;
}
}
