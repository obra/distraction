#pragma once
#include "edition.h"
#include "markdown.h"
#include "navigation.h"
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

struct Heading {
    std::string parent, title;
    News action;
};

inline Heading headingFor(const Issue& issue) {
    if (issue.article) {
        auto parent=issue.contents==News::Topic ? "Story list" :
                    issue.contents==News::Sources || issue.grouped() || issue.scope=="sources" ? "Sources" :
                    issue.front ? "Story" : issue.scope=="feed" ? "Feed" :
                    issue.scope=="saved" ? "Saved" : "Inbox";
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

struct Pager {
    NewsRequest previous, next;
    std::string range;
    bool needsConnection=false;
};

struct InboxRow {
    static constexpr int padding=small/2;
    static constexpr int titleLine=heading+(nav::compact ? 3 : 4);
    std::vector<std::string> title;

    explicit InboxRow(const Story& article) : title(wrap(article.title,Serif(heading,true),3)) {
        if (title.empty()) title.emplace_back("Untitled article");
        // Keep a short last word with its neighbor when both fit.
        if (title.size()<2 || title.back().find(' ')!=std::string::npos) return;
        auto& prior=title[title.size()-2];
        auto split=prior.rfind(' ');
        if (split==prior.npos || split==prior.find(' ')) return;
        auto together=prior.substr(split+1)+" "+title.back();
        if (measure(Serif(heading,true),together)<=column) {
            prior.resize(split);
            title.back()=std::move(together);
        }
    }
    int height() const { return 2*padding+line+titleLine*int(title.size()); }

    void draw(auto& panel,const Story& article,int y,bool all) const {
        auto detail=article.saved ? "Saved" : article.date;
        int span=std::min(column/3,measure(Sans(small),detail));
        int baseline=y+padding+line/2+small/3;
        int x=margin;
        if (!article.read && all) {
            panel.fill(x,baseline-small/2,small/2,small/2);
            x+=small;
        }
        panel.text(Sans(small),x,baseline,article.source,width-margin-x-span-12);
        if (span) panel.text(Sans(small),width-margin-span,baseline,detail,span);
        for (const auto& text:title) {
            baseline+=titleLine;
            panel.text(Serif(heading,true),margin,baseline,text,column);
        }
    }
};

// Stream navigation has one parent and one menu. Both filters stay above
// the articles, including when the selected feed has no unread items.
inline Pager inbox(auto& panel,const Issue& issue,bool loading,auto hit) {
    constexpr int bar=nav::compact ? 70 : 86;
    const bool filter=!issue.directory && !issue.grouped() && issue.scope!="sources";
    int first=top;
    if (filter) {
        if (!loading) {
            auto choice=[&](News action,int x,const char* text,bool selected) {
                nav::choice(panel,x,top,column/2,bar,text,selected);
                hit(x,top,column/2,bar,action,0);
            };
            choice(News::Unread,margin,"Unread",!issue.all);
            choice(News::All,width/2,"All",issue.all);
        }
        first+=bar;
    } else if (issue.grouped()) {
        panel.text(Serif(heading,true),margin,top+line+heading/3,issue.stories[issue.group].title,column);
        first+=bar;
    }
    const size_t count=issue.directory ? issue.feeds.size() : issue.rows().size();
    Pager pager;
    int space=footer-first-(issue.error.empty() ? 0 : line+8);
    if (issue.directory) {
        int height=space/int(Issue::feedRows);
        for (size_t i=issue.offset;i<count && i<issue.offset+Issue::feedRows;++i) {
            int y=first+int(i-issue.offset)*height;
            if (y!=top) panel.fill(margin,y,column,1);
            const auto& feed=issue.feeds[i];
            auto unread=std::to_string(feed.unread)+" unread";
            int span=std::min(column/2,measure(Sans(small),unread));
            int baseline=y+height/2+small/3;
            panel.text(Serif(heading,true),margin,nav::compact ? baseline : y+line,feed.name,column-span-16);
            panel.text(Sans(small),width-margin-span,baseline,unread,span);
            if (!nav::compact && !feed.category.empty())
                panel.text(Sans(small),margin,y+2*line,feed.category,column-span-16);
            if (!loading) hit(0,y,width,height,News::Open,i);
        }
        if (issue.earlier()) pager.previous={News::Previous};
        if (issue.later()) pager.next={News::Next};
        if (issue.earlier() || issue.later())
            pager.range=std::to_string(issue.offset/Issue::feedRows+1)+" / "+
                        std::to_string((count+Issue::feedRows-1)/Issue::feedRows);
    } else if (count) {
        // Back can name any article, including one reached via Read & next.
        // Locate its page using the same lines that supply the hit rectangles.
        size_t start=0,previous=0;
        std::vector<InboxRow> rows;
        int remaining=space;
        for (const auto& article:issue.rows()) {
            InboxRow row(article);
            if (row.height()>remaining && !rows.empty()) {
                if (start+rows.size()>issue.offset) break;
                previous=start;
                start+=rows.size();
                rows.clear();
                remaining=space;
            }
            remaining-=row.height();
            rows.push_back(std::move(row));
        }
        // Share spare space between rows only after fitting every whole
        // headline. Keep a short final page aligned with the top.
        int extra=start+rows.size()<count ? std::min(small/3,remaining/(2*int(rows.size()))) : 0;
        int y=first;
        size_t end=start;
        for (const auto& row:rows) {
            int height=row.height()+2*extra;
            if (y!=top) panel.fill(margin,y,column,1);
            row.draw(panel,issue.rows()[end],y+extra,issue.all);
            if (!loading) hit(0,y,width,height,News::Open,end);
            y+=height;
            ++end;
        }
        if (start) pager.previous={News::Previous,previous};
        else if (!issue.grouped() && !issue.pages.empty()) pager.previous={News::Previous,NewsRequest::adjacentBatch};
        if (end<count) pager.next={News::Next,end};
        else if (!issue.grouped() && !issue.next.empty()) pager.next={News::Next,NewsRequest::adjacentBatch};
        if (pager.previous.action!=News::None || pager.next.action!=News::None) {
            size_t base=issue.grouped() ? 0 : issue.pages.size()*Issue::streamBatch;
            pager.range=std::to_string(base+start+1)+"-"+std::to_string(base+end);
            if (issue.grouped() || issue.next.empty()) pager.range+=" of "+std::to_string(base+count);
        }
    } else if (!issue.pages.empty()) pager.previous={News::Previous,NewsRequest::adjacentBatch};
    if (loading) return {};
    if (!count && issue.error.empty()) {
        auto empty=issue.directory ? "No feeds" : !issue.all ? "All caught up" :
                   issue.scope=="saved" ? "No saved articles" :
                   issue.scope=="sources" ? "Sources not synced yet" : "No articles";
        int middle=(first+footer)/2;
        panel.text(Serif(heading,true),margin,middle-line,empty,column,true);
        if (issue.nextFeed!=std::string::npos) {
            panel.text(Sans(small,true),margin,middle+bar/2+small/3,"Next unread feed",column,true);
            hit(0,middle,width,bar,News::NextFeed,0);
        }
    }
    if (!issue.error.empty()) panel.text(Sans(small),margin,footer-10,issue.error,column,true);
    return pager;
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

struct StoryRow {
    static constexpr int lead=width==552 ? 28 : 35;
    static constexpr int bodyLine=line-4;
    static constexpr int padding=small/2;
    size_t index;
    std::string topic, byline;
    std::vector<std::string> title, excerpt;
    int titleLine, height;

    StoryRow(const Section& story,size_t index,bool first,bool showTopic)
        : index(index), topic(showTopic ? story.topic : ""),
          byline(outlets(story,Sans(small))),
          title(wrap(story.title,Serif(first ? lead : heading,true),2)),
          excerpt(wrap(summary(story),Serif(small),3)), titleLine(first ? line+5 : line) {
        height=2*padding+int(title.size())*titleLine+int(excerpt.size())*bodyLine;
        if (!topic.empty()) height+=line;
        if (!byline.empty()) height+=line;
        height=std::max(height,2*line);
    }

    void extendLead(const Section& story,int space) {
        if (excerpt.size()!=3 || space<bodyLine || !excerpt.back().ends_with("...")) return;
        auto longer=wrap(summary(story),Serif(small),3+std::min(3,space/bodyLine));
        height+=(int(longer.size())-int(excerpt.size()))*bodyLine;
        excerpt=std::move(longer);
    }

    void draw(auto view,int y,bool first) const {
        if (!first) view.rule(y);
        int baseline=y+padding;
        if (!topic.empty()) {
            baseline+=line;
            view.text(Sans(small,true),margin,baseline-padding,topic,column);
        }
        for (const auto& text:title) {
            baseline+=titleLine;
            view.text(Serif(first ? lead : heading,true),margin,baseline-padding,text,column);
        }
        for (const auto& text:excerpt) {
            baseline+=bodyLine;
            view.text(Serif(small),margin,baseline-padding+3,text,column);
        }
        if (!byline.empty()) view.text(Sans(small),margin,baseline+line-padding+3,byline,column);
    }
};

// Retain only the current page's text. Page boundaries are cheap to keep
// and let Back, the side keys and Full view use exactly the same geometry.
struct StoryPages {
    std::weak_ptr<const Paper> paper;
    std::vector<size_t> indices, starts;
    std::vector<StoryRow> rows;
    size_t first=0, previous=0;

    size_t end() const { return first+rows.size(); }
    size_t resume(const Issue& issue) const {
        return issue.section>=first && issue.section<end() ? issue.section : first;
    }

    void locate(const Issue& issue) {
        const auto& publication=issue.topic ? issue.topic : issue.paper;
        if (paper.lock()!=publication) {
            paper=publication;
            first=previous=0;
            rows.clear();
            starts={0};
            indices.clear();
            for (size_t i=0;i<publication->sections.size();++i)
                if (issue.topic || publication->sections[i].kind=="story") indices.push_back(i);
        }
        if (indices.empty()) return;
        size_t anchor=std::min(issue.offset,indices.size()-1);
        if (first<=anchor && anchor<end()) return;
        size_t page=std::upper_bound(starts.begin(),starts.end(),anchor)-starts.begin()-1;
        const auto& items=publication->sections;
        do {
            first=starts[page];
            previous=page ? starts[page-1] : 0;
            rows.clear();
            int remaining=footer-top;
            for (size_t i=first;i<indices.size();++i) {
                const auto& story=items[indices[i]];
                bool group=!issue.topic && (i==first || items[indices[i-1]].topic!=story.topic);
                StoryRow row(story,indices[i],i==first,group);
                if (row.height>remaining && !rows.empty()) break;
                remaining-=row.height;
                rows.push_back(std::move(row));
            }
            // Give the lead spare lines only after the last whole item fits.
            if (anchor<end()) rows.front().extendLead(items[indices[first]],remaining);
            if (++page==starts.size() && end()<indices.size()) starts.push_back(end());
        } while (anchor>=end());
    }
};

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

inline Pager list(auto view,const Issue& issue,bool online,StoryPages& stories) {
    const bool sources=issue.contents==News::Sources;
    const bool scoped=bool(issue.topic);
    size_t first=issue.offset, total, end, previous;
    if (sources) {
        const auto& credits=issue.brief()->credits;
        total=credits.size();
        end=std::min(total,first+sourceRows);
        previous=first-std::min(first,sourceRows);
        for (size_t i=first;i<end;++i) {
            int row=int(i-first);
            int y=top+(footer-top)*row/int(sourceRows);
            int bottom=top+(footer-top)*(row+1)/int(sourceRows);
            if (y!=top) view.rule(y);
            view.text(Sans(small,true),margin,y+line,credits[i].outlet,column);
            view.text(Serif(heading,true),margin,y+2*line+heading/3,credits[i].title,column);
            view.row(y,bottom-y,{News::Citation,i});
        }
    } else {
        stories.locate(issue);
        first=stories.first;
        total=stories.indices.size();
        end=stories.end();
        previous=stories.previous;
        int y=top;
        for (const auto& row:stories.rows) {
            if (scoped && row.index==stories.resume(issue)) view.selection(y,row.height);
            row.draw(view,y,y==top);
            bool article=issue.publication()->sections[row.index].kind=="article";
            view.row(y,row.height,{article ? News::Single : News::Section,row.index});
            y+=row.height;
        }
    }
    Pager pager;
    bool more=!sources && scoped && !issue.topic->next.empty();
    if (total) pager.range=std::to_string(first+1)+"-"+std::to_string(end)+" of "+
                           std::to_string(total)+(more ? "+" : "");
    if (first) pager.previous={News::Previous,previous};
    else if (!sources && scoped && !issue.pages.empty() && (online || issue.pages.size()==1))
        pager.previous={News::TopicPrevious};
    if (end<total) pager.next={News::Next,end};
    else if (more && online) pager.next={News::TopicNext};
    else if (more) pager.needsConnection=true;
    return pager;
}
}
