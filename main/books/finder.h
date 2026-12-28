#pragma once
#include "navigator.h"
#include "../theme.h"

namespace books {
// List and icon views use the same six entries. Switching never scans the
// card or reorders the metadata that a Select request addresses.
struct Finder {
    static constexpr bool compact=ReadingPage::compact;
    static constexpr int width=Sheet::width, inset=evener::nav::inset;
    static constexpr int first=compact ? 118 : 221, end=compact ? 658 : 1013;

    static void icon(auto& panel,const Row& row,int center,int y,int h,int limit=Cover::maxWidth) {
        if (row.folder) {
            int w=std::min(h*5/4,Cover::maxWidth-8), x=center-w/2;
            int height=w*4/5;
            y+=(h-height)/2;
            h=height;
            ui::plate(panel,x,y,w/2,h/3,6);
            ui::plate(panel,x,y+h/8,w,7*h/8,6);
            panel.fill(x+3,y+h/8+3,w-6,7*h/8-7,false);
            for (int j=4;j<h/4;j+=5) panel.fill(x+9,y+h/8+j,w-18,2);
            ui::plate(panel,x-4,y+h/3,w+8,h*2/3,6);
            ui::plate(panel,x-1,y+h/3+3,w+2,h*2/3-8,4,false);
            return;
        }
        if (row.cover) {
            const auto& cover=*row.cover;
            int w=std::clamp(h*cover.width/cover.rows,1,std::min(h*4/5,limit));
            int height=std::clamp(w*cover.rows/cover.width,1,h);
            y+=(h-height)/2;
            h=height;
            int x=center-w/2;
            panel.fill(x-2,y-2,w+4,h+4);
            panel.fill(x,y,w,h,false);
            for (int j=0;j<h;++j) {
                auto scan=cover.ink.data()+(j*cover.rows/h)*((cover.width+7)/8);
                int start=0;
                for (int i=0;i<=w;++i) {
                    int col=i*cover.width/w;
                    if (i<w && (scan[col/8] & (128>>(col%8)))) continue;
                    if (i>start) panel.fill(x+start,y+j,i-start,1);
                    start=i+1;
                }
            }
            if (row.recent) ui::lozenge(panel,x+w,y+4,8);
            return;
        }
        int w=std::min(h*3/4,limit-4), x=center-w/2;
        panel.fill(x+4,y+4,w,h);
        panel.fill(x,y,w,h);
        panel.fill(x+3,y+3,w-6,h-6,false);
        panel.fill(x+9,y+3,3,h-6);
        panel.fill(x+4,y+h-8,w-5,2);
        // Give books without a usable image a stable bookplate.
        if (h>72) {
            constexpr const art::Print* marks[]={&art::moon,&art::rosette,&art::sun,&art::warmth};
            unsigned stamp=0;
            for (auto c:row.title) stamp=stamp*31+uint8_t(c);
            int size=std::min(56,w-30), mid=x+w/2+5;
            art::draw(panel,*marks[stamp%4],mid-size/2,y+(h-size)/2-4,size);
            if (h>=120) {
                panel.fill(x+18,y+h/6+10,1,h*2/3-26);
                panel.fill(x+w-9,y+h/6+10,1,h*2/3-26);
                for (int d:{-1,1}) {
                    ui::lozenge(panel,mid,y+h/2-4+d*h/4,5);
                    for (int side:{-1,1}) ui::lozenge(panel,mid+side*10,y+h/2-4+d*h/4,2);
                }
            }
            for (int edge : {y+h/6,y+h-h/6-6}) {
                panel.fill(x+18,edge,w-26,2);
                panel.fill(x+24,edge+4,w-38,1);
            }
        } else art::draw(panel,art::rosette,x+15,y+h/2-(w-22)/2,w-22);
        if (row.recent) {
            panel.fill(x+w-9,y-4,15,h/3);
            for (int j=0;j<7;++j) panel.fill(x+w-9+j,y+h/3-4-j,15-2*j,1,false);
        }
    }

    static void caption(auto& panel,const Row& row,int x,int y,int w,bool grid) {
        if (!row.lettering) {
            if (!grid) return panel.text(evener::Sans(sizes[0],true),x,y,row.title,w);
            const auto& face=evener::Sans(ui::em,true);
            auto lines=evener::nav::wrap(row.title,face,w,2);
            for (size_t j=0;j<lines.size();++j)
                panel.text(face,x,y+j*(ui::em+3),lines[j],w,true);
            return;
        }
        auto at=row.lettering->begin(), end=row.lettering->end();
        for (int line=0;line<(grid ? 2 : 1) && at!=end;++line) {
            auto last=at;
            int span=0;
            while (last!=end && span+last->advance<=w) span+=(last++)->advance;
            int pen=x+(grid ? (w-span)/2 : 0);
            for (;at!=last;++at) {
                for (int j=0;j<at->height;++j)
                    for (int i=0;i<at->width;++i) {
                        int bit=j*at->width+i;
                        if (at->mask[bit/8] & (128>>(bit%8)))
                            panel.fill(pen+at->left+i,y-at->top+j,1,1);
                    }
                pen+=at->advance;
            }
            y+=ui::em+3;
        }
    }

    static void entrance(auto& panel,auto area) {
        constexpr int w=evener::nav::parentWidth;
        ui::key(panel,width-w,0,w,evener::nav::bar,"All books");
        area(Op::Collection,width-w,0,w,evener::nav::bar,0);
    }

    static void catalog(auto& panel,const View& shelf,auto area) {
        using namespace evener;
        const auto& f=shelf.index;
        constexpr int em=ui::em, height=Sheet::height, side=nav::parentWidth;
        constexpr int tabs=compact ? 56 : 80, bar=nav::bar+tabs, firstRow=bar+(compact ? 68 : 94);
        constexpr int footer=height-(compact ? 72 : 108), span=width-2*inset;
        bool nested=f.typing || f.alphabet || f.initial>=0 || !f.query.empty() || !f.author.empty();
        auto parent=f.scanning ? "Cancel" : nested ? "Back" : "Folders";
        auto unit=f.writers() ? (shelf.total==1 ? " author" : " authors") : (shelf.total==1 ? " book" : " books");
        bool editSearch=f.typing && !f.cardQuery.empty() && f.cardQuery!=f.query;
        nav::heading(panel,parent,f.scanning ? "Library" : editSearch ? "New search" :
                     f.partial ? "Partial index" : std::to_string(shelf.total)+unit);
        area(Op::Parent,0,0,side,nav::bar,0);
        auto key=[&](Op op,int x,int y,int w,int h,const std::string& label,bool on=false,size_t arg=0) {
            ui::key(panel,x,y,w,h,label,on);
            area(op,x,y,w,h,arg);
        };
        if (f.scanning) {
            int y=height/2;
            for (int i=-3;i<=3;++i) {
                int h=(3+(i+4)%3)*em, x=width/2+i*em*3/2-em/2;
                ui::plate(panel,x,y-h,em,h,4);
                panel.fill(x+3,y-h+em/2,em-6,3,false);
                panel.fill(x+3,y-em/2,em-6,2,false);
            }
            panel.fill(width/2-6*em,y,12*em,4);
            panel.text(ui::title(panel.theme,sizes[1]),inset,y+2*em,f.cardQuery.empty() ? "Finding books" : "Searching card",span,true);
            panel.text(Sans(em),inset,y+4*em,std::to_string(shelf.total)+" files checked",span,true);
            return;
        }
        if (f.typing) key(Op::Letter,width-side,0,side,nav::bar,"Clear",false,0);
        else if (!f.alphabet) key(Op::Refresh,width-side,0,side,nav::bar,"Rescan");
        constexpr const char* groups[]={"Titles","Authors","Recent","Marked"};
        if (!f.cardQuery.empty()) {
            panel.text(ui::title(panel.theme,em),inset,nav::bar+tabs/2+em/3,"Across all folders",span,true);
        } else if (f.author.empty()) {
            for (int i=0;i<4;++i) {
                int x=inset+i*span/4,w=span/4;
                bool on=int(f.group)==i;
                if (on) ui::plate(panel,x,nav::bar+5,w,tabs-10,9);
                panel.text(ui::title(panel.theme,em),x,nav::bar+tabs/2+em/3,groups[i],w,true,on);
                area(Op::Group,x,nav::bar,w,tabs,i);
            }
        } else {
            panel.text(ui::title(panel.theme,sizes[0]),inset,nav::bar+tabs/2+sizes[0]/3,f.author,span,true);
        }
        ui::separator(panel,inset,bar,span);
        auto letter=[](int n){return n==26 ? std::string("#") : std::string(1,'A'+n);};
        if (f.alphabet) {
            panel.text(ui::title(panel.theme,sizes[0]),inset,bar+(firstRow-bar)/2+em/3,
                       f.writers() ? "Authors by initial" : "Titles by initial",span,true);
            int w=span/7,h=(footer-firstRow)/4;
            unsigned peak=*std::max_element(f.counts.begin(),f.counts.end());
            for (int i=0;i<28;++i) {
                int x=inset+i%7*w,y=firstRow+i/7*h;
                bool all=i==27, on=all ? f.initial<0 : f.initial==i;
                bool enabled=all || f.counts[i];
                if (on) ui::plate(panel,x+2,y+4,w-4,h-8,9);
                else if (enabled) {
                    ui::plate(panel,x+2,y+4,w-4,h-8,9);
                    ui::plate(panel,x+4,y+6,w-8,h-12,8,false);
                }
                if (!enabled) {
                    panel.text(Sans(em),x,y+h/2+em/3,letter(i),w,true);
                    continue;
                }
                auto& font=ui::title(panel.theme,all ? em : sizes[1]);
                panel.text(font,x,y+(all ? h/2 : h/3)+em/3,all ? "All" : letter(i),w,true,on);
                if (!all) {
                    panel.text(Sans(em),x,y+h*2/3+em/4,std::to_string(f.counts[i]),w,true,on);
                    panel.fill(x+10,y+h-17,3+(w-23)*f.counts[i]/peak,4,!on);
                }
                area(Op::Initial,x,y,w,h,i);
            }
            return;
        }
        bool sorted=f.cardQuery.empty() && (f.group==Group::Titles || f.group==Group::Authors);
        int modeWidth=f.typing || f.writers() ? 0 : (compact ? 113 : 145);
        int indexWidth=sorted && !f.typing ? (compact ? 94 : 120) : 0;
        int field=span-modeWidth-indexWidth, h=firstRow-bar;
        ui::bezel(panel,inset,bar+8,field-4,h-16);
        int mid=bar+h/2;
        auto query=f.query.empty() ? "Find title or author" : f.query;
        if (f.typing) query=f.query.empty() ? "Find title or author" : f.query+"|";
        while (query.size()>1 && nav::measure(Sans(em),query)>field-2*em) query.erase(0,1);
        panel.text(Sans(em),inset+em,mid+em/3,query,field-2*em);
        area(Op::Find,inset,bar,field,h,0);
        if (indexWidth) key(Op::Alphabet,inset+field,bar,indexWidth,h,f.initial<0 ? "A-Z" : letter(f.initial),f.initial>=0);
        if (modeWidth) key(Op::ShelfView,width-inset-modeWidth,bar,modeWidth,h,shelf.icons ? "List" : "Covers",false,!shelf.icons);
        constexpr int pitch=compact ? 57 : 86;
        int bottom=f.typing ? height-5*pitch : footer;
        bool grid=shelf.icons && !f.writers() && !f.typing;
        bool feature=grid && shelf.total<=3;
        int cols=grid ? std::clamp(int(shelf.total),1,3) : 1, w=span/cols;
        int rowHeight=(bottom-firstRow)/(feature ? 1 : f.typing ? 3 : 6/cols);
        panel.fill(inset,firstRow,span,2);
        for (int i=0;!editSearch && i<int(shelf.rows.size());++i) {
            const auto& row=shelf.rows[i];
            int x=inset+i%cols*w,y=firstRow+i/cols*rowHeight, center=y+rowHeight/2;
            if (grid) {
                int size=shelf.total==1 ? Cover::soloHeight :
                    feature ? std::min(rowHeight-8*em,(w-16)*3/2) : rowHeight-3*em-12;
                int top=y+(feature ? (rowHeight-size-7*em)/3 : 9);
                icon(panel,row,x+w/2,top,size,w-18);
                caption(panel,row,x+5,top+size+em+4,w-10,true);
                if (feature) {
                    auto lines=nav::wrap(row.detail,Sans(em),w-12,shelf.total==1 ? 1 : 2);
                    for (size_t j=0;j<lines.size();++j)
                        panel.text(Sans(em),x+6,top+size+4*em+j*(em+3),lines[j],w-12,true);
                    if (shelf.total==1 && !row.unavailable)
                        ui::key(panel,x,top+size+5*em,w,3*em,row.recent ? "Continue" : "Read");
                }
                if (row.unavailable) {
                    ui::plate(panel,x+6,top+size-em-15,w-12,em+10,6);
                    panel.text(Sans(em),x+6,top+size-10,"Unavailable",w-12,true,true);
                }
            } else {
                if (i) ui::separator(panel,x,y,w);
                if (f.writers()) {
                    int mark=2*em;
                    ui::plate(panel,x,center-mark/2,mark,mark,8);
                    auto initial=row.title.substr(0,1);
                    if (initial.empty() || uint8_t(initial[0])>=128) initial="#";
                    panel.text(ui::title(panel.theme,sizes[0]),x,center+em/3,initial,mark,true,true);
                    caption(panel,row,x+mark+14,center+em/3,w-mark-8*em,false);
                    panel.text(Sans(em),x+w-6*em,center+em/3,row.detail,5*em,true);
                    nav::chevron(panel,x+w-12,center,true);
                } else {
                    int size=rowHeight-18, tx=x;
                    if (!f.typing) {
                        icon(panel,row,x+size/2,y+9,size);
                        tx+=size+14;
                    }
                    caption(panel,row,tx,center-3,x+w-tx,false);
                    std::string prefix=row.unavailable ? "Unavailable · " : row.recent ? "Continue · " : "";
                    panel.text(Sans(em),tx,center+em+5,prefix+row.detail,x+w-tx);
                }
            }
            area(Op::Select,x,y,w,rowHeight,i);
        }
        if (editSearch || !shelf.total) {
            auto message=editSearch ? "Enter a title or author" :
                f.partial && f.typing ? "No matches in the index" : !f.query.empty() || f.initial>=0 ? "No matches" : f.group==Group::Recent ?
                "Open a book to see it here" : f.group==Group::Marked ? "Bookmark a page to see its book here" : "No EPUBs found";
            panel.text(ui::title(panel.theme,em),inset,(firstRow+bottom)/2,message,span,true);
        }
        if (f.typing) {
            constexpr std::string_view keys[]={"1234567890","QWERTYUIOP","ASDFGHJKL","ZXCVBNM"};
            for (int i=0;i<4;++i) {
                int y=bottom+i*pitch, keyWidth=(width-12)/10;
                int start=(width-int(keys[i].size())*keyWidth)/2;
                for (auto c:keys[i]) {
                    ui::bezel(panel,start+2,y+3,keyWidth-4,pitch-10,ui::depth);
                    panel.text(Sans(sizes[0],true),start,y+pitch/2+em/3,std::string(1,c),keyWidth,true);
                    area(Op::Letter,start,y,keyWidth,pitch,c);
                    start+=keyWidth;
                }
            }
            key(Op::Letter,0,height-pitch,width/3,pitch,"Delete",false,8);
            key(Op::Letter,width/3,height-pitch,width/3,pitch,"Space",false,' ');
            if ((f.partial || editSearch) && !f.query.empty())
                key(Op::FindCard,width*2/3,height-pitch,width/3,pitch,"Search card",true);
            else key(Op::Find,width*2/3,height-pitch,width/3,pitch,"Results",true);
            return;
        }
        ui::rule(panel,inset,footer,span);
        if (shelf.previous) key(Op::Previous,0,footer,side,height-footer,"Previous");
        if (shelf.next) key(Op::Next,width-side,footer,side,height-footer,"Next");
        if (shelf.total>6) {
            constexpr int length=width-2*side, y=height-em;
            panel.fill(side,y,length,2);
            size_t pages=(shelf.total+5)/6;
            int stops=std::min(11,int(pages));
            for (int i=0;i<stops;++i) {
                int x=side+i*length/stops, right=side+(i+1)*length/stops;
                panel.fill((x+right)/2,y-4,2,10);
                size_t page=(i*(pages-1)+(stops-1)/2)/(stops-1);
                area(Op::ShelfPosition,x,footer,right-x,height-footer,page*6);
            }
            ui::lozenge(panel,side+length/(2*stops)+(length-length/stops)*(shelf.offset/6)/(pages-1),y,9);
        }
        std::string range=shelf.total>6 ? std::to_string(shelf.offset+1)+" - "+std::to_string(shelf.offset+shelf.rows.size()) : "";
        if (!shelf.error.empty()) range="Unavailable";
        else if (f.partial) range=std::to_string(shelf.total)+unit;
        panel.text(Sans(em),side,footer+(height-footer)/2-em/6,range,width-2*side,true);
    }

    static void draw(auto& panel,const View& shelf,auto area) {
        using namespace evener;
        constexpr int toggle=compact ? 166 : 204, left=width-inset-toggle;
        constexpr int top=compact ? nav::bar : 132, mid=(top+first)/2;
        const auto& label=Sans(ui::em);
        bool snow=panel.theme==Theme::SnowCrash;
        if (!compact) {
            panel.text(ui::title(panel.theme,sizes[0]),inset,119,"Library",width-2*inset,true);
            if (snow) ui::slashes(panel,inset,94,22,6);
            else for (int x:{inset,width-inset-150}) art::draw(panel,art::flourish,x,94,150);
        }
        auto folder=shelf.folder;
        if (folder.ends_with('/')) folder.pop_back();
        auto name=folder.empty() ? "Library" : folder.substr(folder.rfind('/')+1);
        auto items=shelf.total-shelf.shortcuts;
        auto count=std::to_string(items)+(items==1 ? " item" : " items");
        if (shelf.shortcuts) count+=" + "+std::to_string(shelf.shortcuts)+" recent";
        int room=left-inset-8;
        int span=nav::measure(label,count);
        if (compact || !folder.empty()) {
            art::draw(panel,art::folder,inset,mid-ui::em*2/3,ui::em*4/3);
            if (room>span+6*ui::em) panel.text(label,left-span-10,mid+ui::em/3,count,span);
            else span=0;
            panel.text(Sans(ui::em,true),inset+2*ui::em,mid+ui::em/3,name,room-2*ui::em-span-8);
        } else panel.text(label,inset,mid+ui::em/3,count,room);
        for (int i=0;i<2;++i) {
            int x=left+i*toggle/2, w=toggle/2;
            bool on=shelf.icons==bool(i);
            if (on) ui::keyFace(panel,x+1,mid-ui::em,w-2,2*ui::em);
            else ui::bezel(panel,x+1,mid-ui::em,w-2,2*ui::em);
            panel.text(Sans(ui::em,true),x,mid+ui::em/3,i ? "Covers" : "List",w,true,on);
            area(Op::ShelfView,x,top,w,first-top,i);
        }
        panel.fill(inset,first,width-2*inset,2);
        bool solo=shelf.icons && shelf.total==1 && shelf.rows.size()==1 && !shelf.rows.front().folder;
        int cols=shelf.icons && !solo ? 3 : 1, w=width/cols, h=solo ? end-first : (end-first)/(6/cols);
        for (int i=0;i<int(shelf.rows.size());++i) {
            auto& row=shelf.rows[i];
            int y=first+i/cols*h, x=i%cols*w;
            int hitHeight=h;
            auto detail=[&] { return row.recent ? "Continue · "+row.detail : row.detail; };
            if (solo) {
                int size=h-6*ui::em-28;
                icon(panel,row,width/2,y+20,size,width-4*inset);
                caption(panel,row,inset,y+size+2*ui::em+20,width-2*inset,true);
                panel.text(label,inset,end-ui::em,detail(),width-2*inset,true);
            } else if (shelf.icons) {
                int size=Cover::height;
                icon(panel,row,x+w/2,y+10,size);
                caption(panel,row,x+12,y+size+ui::em+19,w-24,true);
                if (shelf.total<=3 && !row.folder) {
                    constexpr int pitch=ui::em+4;
                    for (const auto& line:nav::wrap(row.detail,label,w-16,3)) {
                        hitHeight+=pitch;
                        panel.text(label,x+8,y+hitHeight,line,w-16,true);
                    }
                    hitHeight+=pitch/2;
                    if (row.recent) {
                        ui::key(panel,x,y+hitHeight,w,3*ui::em,"Continue");
                        hitHeight+=3*ui::em;
                    }
                }
            } else {
                if (i) ui::separator(panel,inset,y,width-2*inset);
                int size=compact ? 70 : 104, tx=inset+size+24;
                icon(panel,row,inset+size/2,y+(h-size)/2,size);
                caption(panel,row,tx,y+h/2-3,width-tx-2*inset,false);
                panel.text(label,tx,y+h/2+ui::em+6,detail(),width-tx-2*inset);
                if (row.folder) nav::chevron(panel,width-inset-12,y+h/2,true);
            }
            area(row.bundled && shelf.card ? Op::Sample : Op::Select,x,y,w,hitHeight,i);
        }
    }
};
}
