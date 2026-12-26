#include "desk.h"
#include "edition_reader.h"
#include "navigation.h"
#include <algorithm>

namespace folio {
using namespace evener;
namespace {
constexpr int top=66, footer=686, left=18, width=516;
constexpr int line=32, actionHeight=55;
constexpr size_t capacity=(footer-top-actionHeight)/line;

struct EditionPanel {
    Canvas screen;
    Newspaper& newspaper;
    void chevron(int y) { nav::chevron(screen,nav::width-nav::inset-18,y,true); }
    void rule(int y) { screen.fill(left,y,width,1); }
    void text(const Face& face,int x,int y,const std::string& label,int w) {
        screen.text(face,x,y,label,w);
    }
    void row(int y,int height,NewsRequest request) {
        newspaper.links.push_back({{0,y,screen.width,height,{}},request});
    }
};

std::string number(size_t page,size_t count) {
    return std::to_string(page+1)+" / "+std::to_string(count);
}
}

bool Newspaper::visible(const Issue& issue) {
    return issue.paired && !issue.storage && (issue.article || (issue.front && issue.paper &&
           (issue.contents!=News::None || issue.brief())));
}

void Newspaper::menu(Canvas screen,const Issue& issue,bool online,bool readOnly) {
    links.clear();
    nav::parent(screen,"Home");
    screen.text(Serif(titleSize,true),152,44,"Edition",248,true);
    screen.button({400,0,152,top,"Close"},false);
    edition_ui::menu(EditionPanel{screen,*this},issue,online,readOnly);
}

void Newspaper::sync(Canvas screen,const Issue& issue,bool readOnly) {
    const auto& info=issue.offline;
    links.clear();
    nav::heading(screen,"Edition","Sync");
    auto posts=std::to_string(info.available)+(info.available==1 ? " post" : " posts");
    screen.text(Serif(titleSize,true),22,162,posts,506);
    auto queued=std::to_string(info.waiting)+(info.waiting==1 ? " read update queued" : " read updates queued");
    screen.text(Sans(labelSize),22,207,queued,508);
    if (info.budget) {
        constexpr uint64_t mib=1024*1024;
        auto used=std::to_string((info.bytes+mib-1)/mib);
        screen.fill(22,247,506,2);
        screen.fill(22,242,std::min<uint64_t>(506,506ULL*info.bytes/(mib*info.budget)),12);
        screen.text(Sans(labelSize),22,295,used+" of "+std::to_string(info.budget)+" MiB used",508);
    } else screen.text(Sans(labelSize),22,295,"Sync off",508);
    screen.fill(20,340,512,1);
    if (info.card && !readOnly) {
        screen.text(Serif(titleSize,true),22,395,"Storage limit",506);
        int i=0;
        for (unsigned n:{16,32,64,128,256,0}) {
            Hit hit{18+i%3*172,425+i/3*84,172,76,n ? std::to_string(n)+" MiB" : "Off"};
            screen.choice(hit,info.budget==n);
            links.push_back({hit,{News::Budget,n}});
            ++i;
        }
    } else screen.text(Serif(textSize),22,445,readOnly ? "Read-only preview" : "Insert a card and restart.",508);
    screen.text(Sans(labelSize),22,636,issue.error.empty() ? info.message : issue.error,508,true);
    screen.fill(20,683,512,1);
    Hit back{0,0,nav::parentWidth,top,"Edition"}, start{332,691,201,68,info.syncing ? "Syncing" : "Sync now"};
    links.push_back({back,{News::Back}});
    if (readOnly) return;
    screen.button(start,!info.syncing);
    if (!info.syncing) links.push_back({start,{info.budget ? News::Sync : News::Refresh}});
}

// A directory or article batch fits on a single screen. The Edition worker
// owns both local offsets and service cursors, including grouped sources.
void Newspaper::feeds(Canvas screen,const Issue& issue) {
    links.clear();
    previous={issue.earlier() ? News::Previous : News::None};
    forward={issue.later() ? News::Next : News::None};
    const auto count=issue.directory ? issue.feeds.size() : issue.rows().size();
    const auto capacity=issue.directory ? Issue::feedRows : Issue::pageSize;
    int y=84, height=issue.directory ? 62 : 94;
    for (size_t i=issue.offset;i<count && i<issue.offset+capacity;++i,y+=height) {
        if (i>issue.offset) screen.fill(left,y,width,1);
        if (issue.directory) {
            const auto& feed=issue.feeds[i];
            screen.text(Serif(textSize,true),left,y+39,feed.name,width-168);
            screen.text(Sans(labelSize),left+width-162,y+39,std::to_string(feed.unread)+" unread",162,true);
        } else {
            const auto& story=issue.rows()[i];
            screen.text(Serif(textSize,true),left,y+38,story.title,width);
            screen.text(Sans(labelSize),left,y+73,story.source,width);
        }
        links.push_back({{0,y,screen.width,height,{}},{News::Open,i}});
    }
    if (!count) {
        auto empty=issue.directory ? "No feeds" : issue.scope=="saved" ? "No saved articles" :
                   issue.all ? "No articles" : "No unread articles";
        screen.text(Serif(textSize),left,304,empty,width,true);
    }
    auto choice=[&](int at,const char* label,News action) {
        Hit hit{left,at,width,76,label};
        screen.fill(left,at,width,1);
        screen.button(hit,false);
        links.push_back({hit,{action}});
    };
    if (issue.nextFeed!=std::string::npos) choice(472,"Next unread feed",News::NextFeed);
    if (!issue.directory && !issue.grouped() && issue.scope!="sources" && issue.scope!="saved")
        choice(554,issue.all ? "Show unread" : "Show all articles",issue.all ? News::Unread : News::All);
    if (!issue.error.empty()) screen.text(Sans(labelSize),left,671,issue.error,width,true);
    screen.fill(left,footer,width,1);
    if (issue.earlier()) screen.button({0,footer,176,82,"Previous"},false);
    auto counter=issue.directory || issue.grouped() ?
        number(issue.offset/capacity,(count+capacity-1)/capacity) :
        "Page "+std::to_string(issue.pages.size()+1);
    if (count || issue.earlier() || issue.later()) screen.button({176,footer,200,82,counter},false);
    if (issue.later()) screen.button({376,footer,176,82,"Next"},false);
}

void Newspaper::briefs(Canvas screen,const Issue& issue) {
    if (paper.lock()!=issue.paper) {
        paper=issue.paper;
        sections.clear();
        int remaining=0;
        for (size_t i=0;i<issue.paper->sections.size();++i) {
            auto& story=issue.paper->sections[i];
            if (story.kind!="topic") continue;
            auto lines=edition_ui::wrap(edition_ui::summary(story),Serif(labelSize));
            size_t start=0;
            do {
                size_t n=std::min(capacity-1,lines.size()-start);
                if (start+n+1==lines.size()) --n;
                int height=int(n+1)*line+actionHeight;
                if (remaining<height) {
                    sections.emplace_back();
                    remaining=footer-top;
                }
                sections.back().push_back({i,{lines.begin()+start,lines.begin()+start+n}});
                start+=n;
                remaining-=height;
            } while (start<lines.size());
        }
    }
    previous=issue.offset ? NewsRequest{News::Previous,issue.offset-1} : NewsRequest{News::Lead};
    if (issue.offset+1<sections.size()) forward={News::Next,issue.offset+1};
    if (issue.offset>=sections.size()) {
        screen.text(Serif(textSize),left,350,"No sections",width,true);
        return;
    }
    int y=top;
    for (const auto& part:sections[issue.offset]) {
        const auto& story=issue.paper->sections[part.row];
        int start=y;
        screen.fill(left,y,width,1);
        y+=line;
        screen.text(Serif(textSize,true),left,y,story.title,width);
        for (auto& text:part.lines) {
            y+=line;
            screen.text(Serif(labelSize),left,y,text,width);
        }
        y+=actionHeight;
        if (story.topicID) {
            screen.text(Sans(labelSize,true),left,y-14,edition_ui::briefLink(story),width);
            links.push_back({{0,start,552,y-start,{}},{News::Topic,part.row}});
        } else {
            bool sources=issue.local && !story.sources.empty();
            screen.text(Sans(labelSize),left,y-14,sources ? "Brief sources" : "Brief only",width);
            if (sources) links.push_back({{0,start,552,y-start,{}},{News::Sources,part.row}});
        }
    }
    screen.button({176,footer,200,82,number(issue.offset,sections.size())},false);
}

void Newspaper::stories(Canvas screen,const Issue& issue,bool online) {
    auto pager=edition_ui::list(EditionPanel{screen,*this},issue,online);
    previous=pager.previous;
    forward=pager.next;
    if (pager.range.empty()) screen.text(Serif(textSize),left,350,"No stories",width,true);
    else screen.button({160,footer,232,82,pager.range},false);
    if (pager.needsConnection) screen.button({392,footer,160,82,"More online"},false);
}

namespace {
// A long feed item can have hundreds of thousands of one-character lines.
// Keep just one group of paragraphs and its page map resident at a time.
std::vector<size_t> divide(const std::string& text) {
    std::vector<size_t> starts{0};
    size_t lines=0;
    for (size_t i=0;i<text.size();++i) {
        if (text[i]=='\n') ++lines;
        if ((lines>=256 || i-starts.back()>=16384) && (text[i]&0xc0)!=0x80) {
            i=text.find_first_not_of(" \n\r\t",i);
            if (i>=text.size()) break;
            starts.push_back(i);
            lines=0;
        }
    }
    starts.push_back(text.size());
    return starts;
}

void compose(books::Chapter& chapter,const Issue& issue,size_t start,size_t end) {
    auto article=issue.article.get();
    auto story=issue.brief();
    chapter={};
    if (!start) {
        auto& heading=chapter.blocks.emplace_back();
        heading.text=article ? article->title : story->title;
        heading.style=books::Style::Subheading;
    }
    if (article) {
        while (start<end) {
            auto stop=std::min(end,article->text.find('\n',start));
            auto paragraph=std::string_view(article->text).substr(start,stop-start);
            if (paragraph.find_first_not_of(" \t\r")!=paragraph.npos)
                chapter.blocks.emplace_back().text=paragraph;
            start=stop+1;
        }
        return;
    }
    auto citation=[&](size_t first,size_t last,size_t row) {
        if (row>=story->credits.size()) return;
        auto& block=chapter.blocks.back();
        block.marks.resize(block.text.size());
        for (size_t i=first;i<last;++i) block.marks[i]|=books::Reference;
        chapter.links.push_back({chapter.blocks.size()-1,first,last,std::to_string(row)});
    };
    std::vector<Line> blocks;
    if (!parseMarkdown(story->text,blocks)) blocks={{story->text}};
    for (auto& source:blocks) {
        auto& block=chapter.blocks.emplace_back();
        block.text=std::move(source.text);
        block.marks=std::move(source.marks);
        for (auto& mark:block.marks)
            mark=(mark&(Strong|Emphasis)) | (mark&InlineCode ? books::Code : 0);
        if (source.style==Style::Heading) block.style=books::Style::Subheading;
        if (source.style==Style::Quote) block.style=books::Style::Quote;
        if (source.style==Style::Bullet) block.style=books::Style::List;
        for (auto& ref:source.citations) {
            auto found=std::find(story->sources.begin(),story->sources.end(),ref.id);
            if (found!=story->sources.end()) citation(ref.begin,ref.end,found-story->sources.begin());
        }
    }
}
}

bool Newspaper::turn(bool next) {
    if (next && page+1<layout.pages.size()) ++page;
    else if (!next && page) --page;
    else if (next && anchor.section+2<parts.size()) {
        anchor={anchor.section+1,0,0};
        return true;
    } else if (!next && anchor.section) {
        anchor={anchor.section-1,SIZE_MAX,0};
        return true;
    } else return false;
    anchor=layout.pages[page].start;
    return true;
}

void Newspaper::prepare() {
    // Only typeset within the current block. Never start a network or
    // card request from the panel's refresh hook.
    auto& next=recent[(page+1)%recent.size()];
    if (page+1>=layout.pages.size() || (prepared && preparedPage==page+1) ||
        (next.sheet && next.index==page+1)) return;
    prepared.reset();
    try {
        books::Publication book;
        preparedPage=page+1;
        prepared=layout.render(book,chapter,preparedPage);
    } catch (const std::bad_alloc&) {
        // Lookahead is optional. The current page remains usable.
    }
}

bool Newspaper::turn(pocketboard::PageTurns turns,const Issue& issue) {
    auto first=anchor;
    for (unsigned i=0;i<turns.count;++i) {
        auto part=anchor.section;
        if (!turn(turns.forward(i)) || part==anchor.section) continue;
        // Resolve the next block's pagination before consuming another key.
        // A burst ends at the story boundary and never selects a menu item.
        layout.pages.clear();
        compose(chapter,issue,parts[anchor.section],parts[anchor.section+1]);
        reflow(format);
        if (layout.pages.empty()) break;
    }
    return first!=anchor;
}

void Newspaper::reflow(const books::Format& type) {
    if (layout.pages.empty() || format!=type) {
        recent={};
        prepared.reset();
        format=type;
        layout.compose(chapter,format,anchor.section,nullptr,{},anchor.section ? 0 : imageHeight);
        if (layout.pages.empty()) return;
        page=layout.pageAt(anchor);
        if (anchor.block==SIZE_MAX) anchor=layout.pages[page].start;
    }
}

std::shared_ptr<books::Sheet> Newspaper::sheet(const books::Format& type) {
    reflow(type);
    if (layout.pages.empty()) return {};
    auto& slot=recent[page%recent.size()];
    if (slot.sheet && slot.index==page) return slot.sheet;
    slot={};
    slot.index=page;
    if (prepared && preparedPage==page) slot.sheet=std::move(prepared);
    else {
        books::Publication book;
        slot.sheet=layout.render(book,chapter,page);
    }
    return slot.sheet;
}

void Newspaper::read(Canvas screen,const Issue& issue,const books::Format& type,bool online,Bars bars) {
    auto item=issue.article.get();
    auto id=item ? item->id : "";
    auto current=issue.topic ? issue.topic : issue.paper;
    auto photo=issue.image.get();
    if (!issue.front || (item && issue.contents!=News::Topic)) photo=nullptr;
    int photoWidth=layout.fullPage ? screen.width-2*type.sideInset() : width;
    int height=photo ? std::min<int>({photo->height,228,photoWidth*photo->height/photo->width}) : 0;
    bool same=!parts.empty() && current==publication.lock() && section==issue.section && article==id;
    if (!same) {
        bool citation=current==publication.lock() && section==issue.section && issue.front;
        if (item && citation && article.empty()) returnTo=anchor;
        anchor={};
        if (!item && citation && !article.empty()) anchor=returnTo;
        else if (!item && issue.endOfLead && issue.brief()->kind=="lead") anchor.block=SIZE_MAX;
        publication=current;
        article=id;
        section=issue.section;
        parts=item ? divide(item->text) : std::vector<size_t>{0,0};
    }
    if (!same || layout.pages.empty() || layout.pages.front().start.section!=anchor.section || imageHeight!=height) {
        imageHeight=height;
        layout.pages.clear();
        size_t part=anchor.section;
        compose(chapter,issue,parts[part],parts[part+1]);
    }
    auto content=sheet(type);
    if (!content) return;
    screen.sheet(*content,bars.first(),bars.first(),bars.end()-bars.first());
    for (auto& target:content->links) {
        int y=std::max(target.top,bars.first());
        int end=std::min(target.bottom,bars.end());
        if (end<=y) continue;
        Hit hit{target.left,y,target.right-target.left,end-y,{}};
        links.push_back({hit,{News::Citation,std::strtoul(target.target.c_str(),nullptr,10)}});
    }
    if (photo && !page && !anchor.section && height) {
        int w=std::min<int>(photoWidth,photo->width*height/photo->height);
        for (int y=0;y<height;++y) {
            int rowY=books::Layout::contentTop(layout.fullPage,type.verticalMargin)+y;
            if (bars.covers(rowY)) continue;
            auto row=photo->bits.data()+(y*photo->height/height)*((photo->width+7)/8);
            for (int x=0;x<w;++x) {
                int bit=x*photo->width/w;
                if (row[bit/8] & (128>>(bit%8))) pocketboard::pixel((screen.width-w)/2+x,rowY,true);
            }
        }
    }
    size_t count=layout.pages.size();
    auto progress=parts.size()==2 ? number(page,count) :
        std::to_string(100*(anchor.section*count+page+1)/(count*(parts.size()-1)))+"%";
    if (bars.footer) screen.button({176,footer,200,82,progress},false);
    if (page || anchor.section) {
        if (bars.footer) screen.button({0,footer,176,82,"Previous"},false);
    }
    if (page+1<count || anchor.section+2<parts.size()) {
        if (bars.footer) screen.button({376,footer,176,82,"Next"},false);
    } else {
        forward=edition_ui::afterStory(issue,online);
        if (bars.footer && issue.topic && !issue.topic->next.empty() && forward.action==News::None &&
            (!item || issue.contents==News::Topic)) screen.button({376,footer,176,82,"More online"},false);
    }
}

void Newspaper::draw(Canvas screen,const Issue& issue,const books::Format& type,bool online,bool immersive,Bars revealed) {
    links.clear();
    previous=forward=back={};
    std::string label="Home", context;
    bool listing=!issue.article && issue.contents!=News::None;
    if (issue.article) {
        label=issue.contents==News::Topic ? "Story list" : "Back";
        back={News::Back};
        context=issue.article->source;
    } else if (issue.contents==News::Sources) {
        label="Story";
        context="Sources";
        back={News::Back};
    } else if (listing) {
        label=issue.topic ? "Sections" : "Paper";
        back={issue.topic ? News::Topics : News::Paper};
        context=issue.topic ? issue.paper->sections[issue.topicIndex].title :
                issue.contents==News::Topics ? "Sections" : "Stories";
    } else if (issue.brief()->kind=="lead") context="Edition / "+issue.paper->date;
    else {
        label=issue.topic ? "Story list" : "Stories";
        back={issue.topic ? News::TopicBack : News::Stories};
        context=issue.brief()->topic;
    }
    Bars bars=immersive && !listing ? revealed : Bars{true,true};
    if (loading) bars.header=true;
    if (!listing) {
        if (layout.fullPage!=immersive) layout.pages.clear();
        layout.fullPage=immersive;
        read(screen,issue,type,online,bars);
    }
    if (loading) {
        screen.text(Sans(labelSize,true),left,42,"Loading...",cancel.x-left);
        screen.button(cancel,false);
    } else if (bars.header) {
        nav::parent(screen,label);
        int right=listing ? 476 : 398;
        if (!listing) screen.button({398,0,78,top,"Aa"},false);
        else if (issue.contents==News::Topic && issue.topic && !issue.topic->sections.empty()) {
            right=336;
            Hit hit{right,0,140,top,"Full view"};
            screen.button(hit,false);
            links.push_back({hit,{News::Full,edition_ui::resume(issue)}});
        }
        screen.text(Sans(labelSize),152,42,issue.error.empty() ? context : issue.error,right-152,true);
        nav::menu(screen);
    }
    if (bars.header) screen.fill(left,top-4,width,2);
    if (!bars.footer) return;
    if (listing) {
        if (issue.contents==News::Topics) briefs(screen,issue);
        else stories(screen,issue,online);
    }
    screen.fill(left,footer,width,1);
    if (previous.action!=News::None)
        screen.button({0,footer,176,82,previous.action==News::Lead ? "Lead" : "Previous"},false);
    if (forward.action!=News::None) {
        auto next=forward.action==News::Topics ? "Sections" : forward.action==News::Next ||
                  forward.action==News::TopicNext ? "Next" : forward.action==back.action ? "Story list" : "Next story";
        screen.button({376,footer,176,82,next},false);
    }
}

bool Desk::paperInput(pocketboard::Input input) {
    using namespace pocketboard;
    auto key=input.key;
    if (menu && (key==Key::Back || key==Key::Confirm)) { back(); return true; }
    if (menu && key!=Key::Tap) return false;
    if (key==Key::Tap) {
        for (auto& [hit,request]:newspaper.links) {
            if (!hit.contains(input)) continue;
            news(request.action,request.row);
            return true;
        }
        if (menu) {
            if (input.y>=top) return false;
            if (input.x<152) show(View::Home);
            else if (input.x>=400) back();
            else return false;
            return true;
        }
        if (input.y<top) {
            if (input.x<152) key=Key::Back;
            else if (input.x>=398 && input.x<476 && reading()) {
                origin=view;
                show(View::Type);
                return true;
            } else key=Key::Confirm;
        } else if (input.y>=footer || reading()) {
            key=input.x<176 ? Key::Left : input.x>=376 ? Key::Right : Key::Confirm;
        }
    }
    if (key==Key::Confirm) {
        menu=true;
        focus=0;
        return true;
    }
    auto request=newspaper.back;
    if (key==Key::Back) {
        if (request.action==News::None) { show(View::Home); return true; }
    } else {
        if (key==Key::Tap) return false;
        bool forward=key==Key::Right || key==Key::Down;
        if (reading() && newspaper.turn(forward)) return true;
        request=forward ? newspaper.forward : newspaper.previous;
        if (request.action==News::None) return false;
    }
    news(request.action,request.row);
    return true;
}
}
