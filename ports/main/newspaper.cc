#include "desk.h"
#include "edition_reader.h"
#include "navigation.h"
#include <algorithm>

namespace folio {
using namespace evener;
namespace {
constexpr int top=66, footer=686, left=18, width=516;
struct EditionPanel {
    Canvas screen;
    Newspaper& newspaper;
    auto& canvas() { return screen; }
    void selection(int y,int height) { screen.fill(5,y+10,5,height-20); }
    void chevron(int y) { nav::chevron(screen,nav::width-nav::inset-18,y,true); }
    void bookmark(int y,bool marked) { nav::bookmark(screen,nav::width-nav::inset-14,y,marked); }
    void rule(int y) { ui::separator(screen,left,y,width); }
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
    screen.text(ui::title(screen.theme,titleSize),152,44,"Edition",248,true);
    ui::key(screen,400,0,152,top,"Close");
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

void Newspaper::feeds(Canvas screen,const Issue& issue) {
    links.clear();
    auto header=edition_ui::headingFor(issue);
    back={header.action};
    if (!loading) nav::heading(screen,header.parent,header.title);
    auto pager=edition_ui::inbox(screen,issue,loading,[&](int x,int y,int w,int h,News action,size_t row) {
        links.push_back({{x,y,w,h,{}},{action,row}});
    });
    previous=pager.previous;
    forward=pager.next;
    if (loading) return;
    screen.fill(left,footer,width,1);
    if (previous.action!=News::None) screen.button({0,footer,176,82,"Previous"},false);
    screen.text(Sans(labelSize),176,footer+50,pager.range,200,true);
    if (forward.action!=News::None) screen.button({376,footer,176,82,"Next"},false);
}

void Newspaper::briefs(Canvas screen,const Issue& issue) {
    if (issue.contents==News::Index) {
        auto pager=edition_ui::sectionIndex(EditionPanel{screen,*this},issue,sections);
        previous=pager.previous;
        forward=pager.next;
        if (!loading) screen.text(Sans(labelSize),160,footer+50,pager.range,232,true);
        return;
    }
    previous=issue.offset ? NewsRequest{News::Previous,issue.offset-1} : NewsRequest{News::Lead};
    if (issue.offset+1<sections.size()) forward={News::Next,issue.offset+1};
    if (issue.offset>=sections.size()) {
        screen.text(Serif(textSize),left,350,"No sections",width,true);
        return;
    }
    edition_ui::briefs(EditionPanel{screen,*this},issue,sections[issue.offset]);
    if (!loading) screen.text(Sans(labelSize),160,footer+50,number(issue.offset,sections.size()),232,true);
}

void Newspaper::stories(Canvas screen,const Issue& issue,bool online) {
    auto pager=edition_ui::list(EditionPanel{screen,*this},issue,online,storyPages);
    previous=pager.previous;
    forward=pager.next;
    if (loading) return;
    if (pager.range.empty()) screen.text(Serif(textSize),left,350,"No stories",width,true);
    else screen.text(Sans(labelSize),160,footer+50,pager.range,232,true);
    if (pager.needsConnection) screen.text(Sans(labelSize),392,footer+50,"More online",160,true);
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
    edition_ui::FrontPage front(screen.theme,issue,layout.fullPage);
    int photoWidth=layout.fullPage ? screen.width-2*type.sideInset() : width;
    int height=photo ? std::min<int>({photo->height,228,photoWidth*photo->height/photo->width}) : 0;
    bool same=!parts.empty() && current==publication.lock() && section==issue.section && article==id;
    if (!same) {
        bool citation=current==publication.lock() && section==issue.section && issue.front;
        if (item && citation && article.empty()) returnTo=anchor;
        anchor={};
        if (!item && citation && !article.empty()) anchor=returnTo;
        publication=current;
        article=id;
        section=issue.section;
        parts=item ? divide(item->text) : std::vector<size_t>{0,0};
        if (issue.enterAtEnd && (!item || issue.contents==News::Topic)) anchor={parts.size()-2,SIZE_MAX,0};
    }
    if (!same || layout.pages.empty() || layout.pages.front().start.section!=anchor.section || imageHeight!=height+front.height) {
        imageHeight=height+front.height;
        layout.pages.clear();
        size_t part=anchor.section;
        compose(chapter,issue,parts[part],parts[part+1]);
    }
    auto content=sheet(type);
    if (!content) return;
    nav::VisibleRows area{bars.first(),bars.end()};
    if (layout.fullPage && !bars.hidden()) area.trim(*content);
    screen.sheet(*content,area.first,area.first,area.end-area.first);
    for (auto& target:content->links) {
        int y=std::max(target.top,area.first);
        int end=std::min(target.bottom,area.end);
        if (end<=y) continue;
        Hit hit{target.left,y,target.right-target.left,end-y,{}};
        links.push_back({hit,{News::Citation,std::strtoul(target.target.c_str(),nullptr,10)}});
    }
    if (front.height && !page) {
        auto storyLink=[&](int x,int y,int w,int h,NewsRequest request) {
            links.push_back({{x,y,w,h,{}},request});
        };
        front.draw(screen,issue,books::Layout::contentTop(false),storyLink);
        if (layout.pages.size()==1 && !layout.pages.front().lines.empty())
            front.inside(screen,issue,layout.pages.front().lines.back().y+34,storyLink);
    }
    if (photo && !page && !anchor.section && height) {
        int w=std::min<int>(photoWidth,photo->width*height/photo->height);
        for (int y=0;y<height;++y) {
            int rowY=books::Layout::contentTop(layout.fullPage,type.verticalMargin)+front.height+y;
            if (bars.covers(rowY)) continue;
            auto row=photo->bits.data()+(y*photo->height/height)*((photo->width+7)/8);
            for (int x=0;x<w;++x) {
                int bit=x*photo->width/w;
                bool dark=row[bit/8] & (128>>(bit%8));
#ifdef EEGO_A4_TURN_SETTINGS
                if (screen.night) dark=!dark;
#endif
                if (dark) pocketboard::pixel((screen.width-w)/2+x,rowY,true);
            }
        }
    }
    navigation(screen,issue,online,bars,layout.pages.size());
}

void Newspaper::navigation(Canvas screen,const Issue& issue,bool online,Bars bars,size_t count) {
    auto item=issue.article.get();
    auto progress=parts.size()==2 ? number(page,count) :
        std::to_string(100*(anchor.section*count+page+1)/(count*(parts.size()-1)))+"%";
    if (bars.footer) screen.text(Sans(labelSize),160,footer+50,progress,232,true);
    if (page || anchor.section) {
        if (bars.footer) screen.button({0,footer,176,82,"Previous"},false);
    } else {
        previous=edition_ui::beforeStory(issue,online);
        if (bars.footer && !item && issue.brief()->kind=="lead" && count>1) {
            screen.button({0,footer,176,82,"Sections"},false);
            links.push_back({{0,footer,176,82,{}},{News::Topics}});
        }
    }
    if (page+1<count || anchor.section+2<parts.size()) {
        if (bars.footer) screen.button({376,footer,176,82,"Next"},false);
    } else {
        if (bars.footer && item && issue.contents!=News::Topic) {
            Hit backTo{376,footer,176,82,issue.contents==News::Sources ? "Sources" :
                       issue.front ? "Back to story" : "Back to list"};
            screen.button(backTo,false);
            links.push_back({backTo,{News::Back}});
        }
        forward=edition_ui::afterStory(issue,online);
        if (bars.footer && issue.topic && !issue.topic->next.empty() && forward.action==News::None &&
            (!item || issue.contents==News::Topic)) screen.text(Sans(labelSize),376,footer+50,"More online",176,true);
    }
}

bool Newspaper::predict(Canvas screen,const Issue& issue,bool online) const {
    if (loading || page+1>=layout.pages.size() || !visible(issue)) return false;
    const auto& cached=recent[(page+1)%recent.size()];
    Newspaper next;
    next.page=page+1;
    if (preparedPage==next.page && prepared) next.prepared=prepared;
    else if (cached.index==next.page) next.prepared=cached.sheet;
    if (!next.prepared) return false;
    // Draw the normal chrome with separate links and navigation targets.
    next.anchor=layout.pages[next.page].start;
    next.parts=parts;
    pocketboard::clear();
    next.draw(screen,issue,format,online,layout.fullPage,{},layout.pages.size());
    return true;
}

void Newspaper::draw(Canvas screen,const Issue& issue,const books::Format& type,bool online,bool immersive,Bars revealed,size_t forecastPages) {
    links.clear();
    previous=forward=back={};
    bool listing=!issue.article && issue.contents!=News::None;
    auto header=edition_ui::headingFor(issue);
    back={header.action};
    Bars bars=immersive && !listing ? revealed : Bars{true,true};
    if (loading) bars={true,false};
    if (forecastPages) {
        screen.sheet(*prepared,bars.first(),bars.first(),bars.end()-bars.first());
        navigation(screen,issue,online,bars,forecastPages);
    } else if (!listing) {
        if (layout.fullPage!=immersive) layout.pages.clear();
        layout.fullPage=immersive;
        read(screen,issue,type,online,bars);
        if (!page && edition_ui::FrontPage(screen.theme,issue,immersive).height) header.title="Front page";
    }
    if (listing && (issue.contents==News::Topics || issue.contents==News::Index) && paper.lock()!=issue.paper) {
        paper=issue.paper;
        sections=edition_ui::paginate(*issue.paper);
    }
    if (loading) {
        if (listing) {
            if (issue.contents==News::Topics || issue.contents==News::Index) briefs(screen,issue);
            else stories(screen,issue,online);
        }
        links.clear();
        nav::waiting(screen,edition_ui::loadingText(opening));
        return;
    }
    if (bars.header) {
        nav::parent(screen,header.parent);
        int right=listing ? 476 : 398;
        if (!listing) ui::key(screen,398,0,78,top,"Aa");
        else if (issue.contents==News::Topics && !sections.empty()) {
            right=336;
            ui::key(screen,right,0,140,top,"Index");
            links.push_back({{right,0,140,top,{}},{News::Index,edition_ui::indexStart(sections,issue.offset)}});
        } else if (issue.contents==News::Topic && issue.topic && !issue.topic->sections.empty()) {
            right=336;
            Hit hit{right,0,140,top,"Full view"};
            ui::key(screen,hit.x,hit.y,hit.w,hit.h,hit.label);
            storyPages.locate(issue);
            links.push_back({hit,{News::Full,storyPages.resume(issue)}});
        }
        screen.text(Sans(labelSize),152,42,issue.error.empty() ? header.title : issue.error,right-152,true);
        nav::menu(screen);
    }
    if (bars.header) ui::rule(screen,left,top-4,width);
    if (!bars.footer) return;
    if (listing) {
        if (issue.contents==News::Topics || issue.contents==News::Index) briefs(screen,issue);
        else stories(screen,issue,online);
    }
    screen.fill(left,footer,width,1);
    if (previous.action!=News::None)
        screen.button({0,footer,176,82,previous.action==News::Lead ? "Lead" : listing ? "Previous" : "Prev story"},false);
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
        if (reading() && !bars().covers(input.y)) {
            key=nav::middleThird(input.x) ? Key::Confirm : input.x<screen.width/3 ? Key::Left : Key::Right;
        } else if (input.y<top) {
            if (input.x<152) key=Key::Back;
            else if (input.x>=398 && input.x<476 && reading()) {
                origin=view;
                show(View::Type);
                return true;
            } else if (input.x>=nav::menuLeft) key=Key::Confirm;
            else return false;
        } else if (input.y>=footer) {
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
