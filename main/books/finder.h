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
