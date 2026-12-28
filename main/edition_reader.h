#pragma once
#include "edition.h"
#include "markdown.h"
#include "navigation.h"
#include "illustration.h"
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

// Reserve the engraving in the first page's text flow. The dateline is
// a single link, leaving taps on the picture available for normal paging.
struct FrontPage {
    static constexpr int engraving=width*art::gazette.height/art::gazette.width;
    static constexpr int dateline=small*5/2;
    int height=0, sections=0;

    FrontPage(Theme theme,const Issue& issue,bool immersive) {
        if (theme!=Theme::DiamondAge || immersive || !issue.front || issue.article || issue.topic ||
            issue.contents!=News::None || !issue.brief() || issue.brief()->kind!="lead") return;
        height=engraving+dateline+6;
        sections=std::count_if(issue.paper->sections.begin(),issue.paper->sections.end(),
                               [](const auto& s){return s.kind=="topic";});
    }

    void draw(auto& panel,const Issue& issue,int y,auto link) const {
        art::draw(panel,art::gazette,0,y,width);
        panel.text(Serif(books::sizes[4],true),0,y+engraving*5/8,"Edition",width,true);
        y+=engraving;
        int baseline=y+dateline/2+small/3;
        int x=width-margin-8*small;
        panel.text(Serif(small,false,true),margin,baseline,issue.paper->date,sections ? x-2*margin : column,!sections);
        if (sections) {
            auto label=std::to_string(sections)+(sections==1 ? " section" : " sections");
            panel.text(Sans(small,true),x,baseline,label,width-x-2*margin,true);
            nav::chevron(panel,width-margin-9,y+dateline/2,true);
            if (!issue.busy) link(x,y,width-x,dateline,NewsRequest{News::Topics});
        }
        panel.fill(margin,y+dateline-2,column,2);
    }

    // Use the space left by a short lead without forcing the lead onto a
    // second page. A section with only a brief is available via the dateline.
    void inside(auto& panel,const Issue& issue,int y,auto link) const {
        if (issue.busy) return;
        int printed=0;
        for (size_t i=1;i<issue.paper->sections.size() && printed<3;++i) {
            const auto& part=issue.paper->sections[i];
            if (part.kind!="topic" || !part.topicID || part.title.empty()) continue;
            if (y+dateline>footer-6) break;
            panel.fill(margin,y,column,1);
            if (!printed) {
                panel.fill(width/2-63,y-9,126,18,false);
                art::draw(panel,art::flourish,width/2-60,y-9,120);
            }
            int baseline=y+dateline/2+small/3+3;
            int w=0;
            if (part.count>0) {
                const auto& face=Serif(small,false,true);
                auto label=std::to_string(part.count)+(part.count==1 ? " story" : " stories");
                w=nav::measure(face,label);
                panel.text(face,width-3*margin-w,baseline,label,w);
            }
            panel.text(Serif(heading,true),margin,baseline,part.title,column-3*margin-w);
            nav::chevron(panel,width-margin-9,y+dateline/2,true);
            link(0,y,width,dateline,NewsRequest{News::Topic,i});
            ++printed;
            y+=dateline;
        }
    }
};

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

using nav::measure;

inline std::vector<std::string> wrap(const std::string& text,const plus_font::Font& face,size_t limit=0) {
    return nav::wrap(text,face,column,limit);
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
    auto label=std::to_string(story.unread)+(story.unread==1 ? " unread story" : " unread stories");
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
        bool press=view.canvas().theme==Theme::DiamondAge;
        view.canvas().text(Serif(heading,true),margin,y,story.title,column,press);
        for (const auto& text:part.lines) {
            y+=line;
            view.text(Serif(small),margin,y,text,column);
        }
        y+=Brief::actionHeight;
        bool sources=issue.local && !story.sources.empty();
        bool opens=story.topicID || sources;
        auto label=story.topicID ? briefLink(story) : sources ? "Brief sources" : "Brief only";
        if (story.topicID && !issue.error.empty() && issue.topicIndex==part.row) label="Retry stories";
        int baseline=y-small*2/3;
        int available=column;
        if (part.parts>1) {
            auto count="Part "+std::to_string(part.part)+" of "+std::to_string(part.parts);
            int length=measure(Sans(small),count);
            available-=length+margin;
            view.text(Sans(small),width-margin-length,baseline,count,length);
        }
        const auto& face=Sans(small,opens);
        if (opens) {
            int w=std::min(measure(face,label)+small*2+6,available);
            ui::key(view.canvas(),margin-3,y-Brief::actionHeight,w,Brief::actionHeight,label);
            view.row(start,y-start,{story.topicID ? News::Topic : News::Sources,part.row});
        } else view.text(face,margin,baseline,label,available);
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
    if (issue.contents==News::Index) return {"Sections","Section index",News::Topics};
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

constexpr size_t sectionsPerPage=nav::compact ? 8 : 11;

inline size_t indexStart(const BriefPages& pages,size_t current) {
    size_t count=0;
    for (size_t page=0;page<pages.size() && page<=current;++page) {
        for (const auto& part:pages[page]) if (part.part==1) ++count;
    }
    return count ? (count-1)/sectionsPerPage*sectionsPerPage : 0;
}

// Map each section to the page containing its first line. Continuations
// share that target, so the full text remains in the normal reading flow.
inline Pager sectionIndex(auto view,const Issue& issue,const BriefPages& pages) {
    constexpr size_t perPage=sectionsPerPage;
    constexpr int height=(footer-top)/perPage;
    Pager pager;
    size_t first=issue.offset, total=0;
    for (size_t p=0;p<pages.size();++p) {
        for (const auto& part:pages[p]) {
            if (part.part!=1) continue;
            size_t row=total++;
            if (row<first || row>=first+perPage) continue;
            int y=top+int(row-first)*height, center=y+height/2;
            if (row!=first) view.rule(y);
            auto& section=issue.paper->sections[part.row];
            bool current=p<=issue.briefPage && issue.briefPage<p+part.parts;
            auto& panel=view.canvas();
            bool press=panel.theme==Theme::DiamondAge;
            int left=margin, span=column-40;
            if (press) {
                int tab=4*small+12;
                left+=small+6;
                span=width-tab-left-margin;
                if (current) ui::ribbon(panel,margin,y+2);
                ui::indexTab(panel,width-tab,y+8,tab,height-16,"p. "+std::to_string(p+1));
            } else {
                if (current) view.selection(y,height);
                view.chevron(center);
            }
            auto lines=nav::wrap(section.title,Serif(heading,true),span,2);
            int baseline=center+heading/3-(lines.size()==2 ? line/2 : 0);
            for (auto& label:lines) {
                view.text(Serif(heading,true),left,baseline,label,span);
                baseline+=line;
            }
            view.row(y,height,{News::JumpBrief,p});
        }
    }
    if (first) pager.previous={News::Previous,first-std::min(first,perPage)};
    if (first+perPage<total) pager.next={News::Next,first+perPage};
    if (total) pager.range=std::to_string(first+1)+"–"+std::to_string(std::min(total,first+perPage))+
                           " of "+std::to_string(total);
    return pager;
}

struct InboxRow {
    static constexpr int padding=small/2;
    static constexpr int titleLine=heading+(nav::compact ? 3 : 4);
    std::vector<std::string> title;

    explicit InboxRow(const Story& article) : title(nav::headline(article.title,Serif(heading,true),column)) {
        if (title.empty()) title.emplace_back("Untitled article");
    }
    int height() const { return 2*padding+line+titleLine*int(title.size()); }

    void draw(auto& panel,const Story& article,int y,bool all,bool savedList) const {
        auto detail=article.saved && !savedList ? "Saved" : article.date;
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
            ui::rail(panel,margin,top,column,bar,2);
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
        nav::ListPage<InboxRow> page(count,issue.offset,space,
                                    [&](size_t i){ return InboxRow(issue.rows()[i]); });
        size_t start=page.start;
        int extra=page.padding(count,small/3);
        int y=first;
        size_t end=start;
        for (const auto& row:page.rows) {
            int height=row.height()+2*extra;
            if (y!=top) panel.fill(margin,y,column,1);
            row.draw(panel,issue.rows()[end],y+extra,issue.all,issue.scope=="saved");
            if (!loading) hit(0,y,width,height,News::Open,end);
            y+=height;
            ++end;
        }
        if (start) pager.previous={News::Previous,page.previous};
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
inline NewsRequest beforeStory(const Issue& issue,bool online) {
    if (issue.article && issue.contents!=News::Topic) return {};
    if (issue.topic) {
        if (issue.section) return {News::Full,issue.section-1};
        if (!issue.pages.empty() && (online || issue.pages.size()==1))
            return {News::Full,NewsRequest::adjacentBatch};
    } else if (issue.paper && issue.section && issue.brief() && issue.brief()->kind=="story" &&
               issue.paper->sections[issue.section-1].kind=="story") {
        return {News::Section,issue.section-1};
    }
    return {};
}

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
        bool press=view.canvas().theme==Theme::DiamondAge;
        if (!first) {
            view.rule(y);
            if (press) {
                view.canvas().fill(width/2-42,y-4,84,9,false);
                art::draw(view.canvas(),art::flourish,width/2-36,y-6,72);
            }
        }
        int baseline=y+padding;
        if (!topic.empty()) {
            baseline+=line;
            view.text(Sans(small,true),margin,baseline-padding,topic,column);
        }
        for (const auto& text:title) {
            baseline+=titleLine;
            view.canvas().text(Serif(first ? lead : heading,true),margin,baseline-padding,text,column,press && first);
        }
        for (const auto& text:excerpt) {
            baseline+=bodyLine;
            view.text(Serif(small),margin,baseline-padding+3,text,column);
        }
        if (!byline.empty()) view.text(press ? Serif(small,false,true) : Sans(small),margin,baseline+line-padding+3,byline,column);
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
    News here=issue.directory ? News::Feeds : issue.scope=="saved" ? News::Saved :
              issue.scope=="feed" ? News::Feeds : News::Inbox;
    if (issue.front) {
        if (issue.topic || issue.contents==News::Topics) here=News::Topics;
        else if (issue.contents==News::Stories || (issue.brief() && issue.brief()->kind=="story")) here=News::Stories;
        else here=News::Paper;
    }
    auto item=[&](News action,const art::Print& icon,const std::string& label,const std::string& detail="") {
        auto& canvas=view.canvas();
        constexpr int size=small+10, start=margin+size+margin, right=width-margin-40;
        int center=y+menuRow/2;
        if (action==News::Inbox || action==News::Storage || y==top)
            ui::rule(canvas,margin,y,column);
        else ui::separator(canvas,start,y,right-start);
        ui::symbol(canvas,icon,margin,center,size);
        int span=std::min(column/2,measure(Sans(small),detail));
        view.text(ui::title(canvas.theme,heading),start,center+heading/3,label,right-start-span-8);
        if (span) view.text(Sans(small),right-span,center+small/3,detail,span);
        if (action==here) view.selection(y,menuRow);
        if (action==News::Save) view.bookmark(center,issue.article->saved);
        else if (action!=News::ReadNext || !issue.front) view.chevron(center);
        view.row(y,menuRow,{action});
        y+=menuRow;
    };
    auto count=[&](const char* kind) {
        if (!issue.paper) return std::string{};
        auto n=std::count_if(issue.paper->sections.begin(),issue.paper->sections.end(),
                             [&](const Section& s){return s.kind==kind;});
        return n ? std::to_string(n) : std::string{};
    };
    item(News::Paper,art::paper,"Paper",issue.paper ? issue.paper->date : "");
    item(News::Topics,art::contents,"Sections",count("topic"));
    item(News::Stories,art::layers,"Featured stories",count("story"));
    item(News::Inbox,art::inbox,"Inbox");
    item(News::Feeds,art::feed,"Feeds");
    item(News::Saved,art::bookmark,"Saved");
    item(News::Storage,art::sync,"Sync",issue.offline.syncing ? "Syncing" : "");
    if (issue.article && !readOnly) {
        const auto& article=*issue.article;
        if (!issue.front) item(News::ReadNext,art::check,article.read ? "Next article" : "Read & next");
        else if (!article.read) item(News::ReadNext,art::check,"Mark read");
        if (online) item(News::Save,art::bookmark,article.saved ? "Unsave" : "Save");
    } else if (!issue.article && issue.front && issue.contents==News::None && issue.brief()) {
        const auto& brief=*issue.brief();
        auto count=brief.credits.size();
        if (!count && issue.local) count=brief.sources.size();
        if (count) item(News::Sources,art::hubs,"Sources ("+std::to_string(count)+")");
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
            auto outlet=std::to_string(i+1)+"   "+credits[i].outlet;
            view.text(Sans(small,true),margin,y+small+5,outlet,column);
            int baseline=y+small+heading+11;
            for (auto& title:wrap(credits[i].title,Serif(heading,true),2)) {
                view.text(Serif(heading,true),margin,baseline,title,column);
                baseline+=heading+4;
            }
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
            if (row.index==(scoped ? stories.resume(issue) : issue.section)) view.selection(y,row.height);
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
    if (more) pager.range=std::to_string(first+1)+"–"+std::to_string(end)+" · "+std::to_string(total)+" loaded";
    if (end<total) pager.next={News::Next,end};
    else if (more && online) pager.next={News::TopicNext};
    else if (more) pager.needsConnection=true;
    return pager;
}
}
