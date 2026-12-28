#pragma once
#include "reader.h"
#include "theme.h"
#include "thumb_index.h"

namespace evener {
// A solid lead identifies the saved route. Moving the striped lead
// changes the preview only. All commands name an exact saved authority.
struct Patchbay {
    static constexpr bool small=nav::compact;
    static constexpr int w=nav::width,h=books::Sheet::height,left=nav::inset,span=w-2*left;
    static constexpr int jack=small ? 272 : 426, base=small ? 375 : 560;
    static constexpr int actions=small ? 663 : 1092;
    std::vector<std::string> ports;
    std::string removing;
    int slot=0;
    bool locked=false;
    // Each position is bound to the same snapshot as its caption. A
    // roster refresh can reorder the pins without redirecting an Open.
    std::vector<std::string> lines;
    std::string tuned;
    static constexpr int cx=small ? 145 : 180,cy=small ? 519 : 826,radius=small ? 98 : 127;
    static constexpr int dialWidth=cx*2;
    static constexpr int dx[]={0,71,100,71,0,-71,-100,-71};
    static constexpr int dy[]={-100,-71,0,71,100,71,0,-71};
    int bank=0;
    bool rotary=false;
    static constexpr int perPage=small ? 3 : 4;
    int first=0;

    bool browse(int direction) {
        if (lines.empty()) return false;
        if (!direction) {
            rotary=!rotary;
            auto at=std::find(lines.begin(),lines.end(),tuned);
            if (rotary) tuned=lines[first];
            else first=at==lines.end() ? 0 : int(at-lines.begin())/perPage*perPage;
            return true;
        }
        int page=first+direction*perPage;
        if (rotary || page<0 || page>=int(lines.size())) return false;
        first=page;
        return true;
    }

    template<class Item>
    void directory(auto& panel,const Reading& hub,auto target) {
        constexpr int em=ui::em, header=small ? 61 : 84;
        constexpr int pitch=(actions-base-header)/perPage;
        int count=int(lines.size());
        first=std::min(first,(count-1)/perPage*perPage);
        int end=std::min(count,first+perPage);
        auto& bold=ui::title(panel.theme,em);
        panel.text(bold,0,base+header/2+em/3,"Live   "+std::to_string(first+1)+" - "+
                   std::to_string(end)+" of "+std::to_string(count),w,true);
        for (int step:{-1,1}) {
            if (step<0 ? !first : end==count) continue;
            int x=step<0 ? 0 : w-nav::parentWidth;
            ui::key(panel,x,base,nav::parentWidth,header,step<0 ? "Prev" : "Next");
            target(Item::Directory,x,base,nav::parentWidth,header,step);
        }
        for (int i=first;i<end;++i) {
            auto& line=*hub.session(lines[i]);
            int y=base+header+(i-first)*pitch;
            int middle=y+pitch/2;
            ui::rule(panel,left,y,span);
            int tag=small ? 158 : 204;
            ui::plate(panel,left,middle-em,tag,2*em,8);
            panel.text(bold,left,middle+em/3,ThumbIndex::status(line),tag,true,true);
            int x=left+tag+14, width=w-x-left-26;
            panel.text(bold,x,middle-5,line.project.empty() ? line.host : line.project,width);
            panel.text(Sans(em),x,middle+em+3,line.title,width);
            nav::chevron(panel,w-left-13,middle,true);
            target(Item::Line,0,y,w,pitch,i);
        }
    }

    bool spin(int x,int y,bool tap) {
        if (locked || !rotary || lines.empty()) return false;
        if (tap && (x<0 || x>=dialWidth || y<base || y>=actions)) return false;
        int u=x-cx,v=y-cy;
        if (u*u+v*v<radius*radius/3) {
            if (!tap || lines.size()<=8) return false;
            bank=bank+8<int(lines.size()) ? bank+8 : 0;
            tuned=lines[bank];
            return true;
        }
        int best=0;
        for (int i=1;i<8;++i)
            if (u*dx[i]+v*dy[i]>u*dx[best]+v*dy[best]) best=i;
        if (bank+best>=int(lines.size())) return false;
        tuned=lines[bank+best];
        return true;
    }

    template<class Item>
    void exchange(auto& panel,const Reading& hub,auto target) {
        constexpr int em=ui::em,hole=small ? 28 : 37,rim=radius+hole+6;
        auto& bold=ui::title(panel.theme,em);
        const bool snow=panel.theme==Theme::SnowCrash;
        for (const auto& s:hub.sessions)
            if (!s.offline && !s.ref.empty()) lines.push_back(s.ref);
        ui::key(panel,nav::cancelLeft,0,nav::parentWidth,nav::bar,rotary ? "Names" : "Dial");
        target(Item::Directory,nav::cancelLeft,0,nav::parentWidth,nav::bar,0);
        if (!rotary) return directory<Item>(panel,hub,target);
        if (tuned.empty()) tuned=lines.front();
        auto pos=std::find(lines.begin(),lines.end(),tuned);
        int count=lines.size(),current=pos==lines.end() ? -1 : int(pos-lines.begin());
        bank=current<0 ? 0 : current/8*8;
        auto disc=[&](int x,int y,int r,bool ink) {
            ui::capsule(panel,x-r,y-r,2*r,2*r,ink);
        };
        disc(cx,cy,rim,true);
        disc(cx,cy,rim-3,false);
        disc(cx,cy,rim-7,true);
        if (!snow) disc(cx,cy,rim-9,false);
        for (int i=0;i<8;++i) {
            int x=cx+radius*dx[i]/100,y=cy+radius*dy[i]/100;
            if (bank+i>=count) {
                disc(x,y,6,!snow);
                continue;
            }
            bool active=current==bank+i;
            disc(x,y,hole+2,!snow);
            disc(x,y,hole-1,true);
            if (!active) disc(x,y,hole-4,false);
            panel.text(bold,x-hole,y+em/3,std::to_string(bank+i+1),2*hole,true,active);
            if (active) {
                for (int k=hole;k<=radius/2;++k)
                    disc(x-dx[i]*k/100,y-dy[i]*k/100,5,!snow);
            }
        }
        int spindle=radius/2+6;
        disc(cx,cy,spindle,!snow);
        disc(cx,cy,spindle-3,snow);
        disc(cx,cy,spindle-6,false);
        if (count>8) {
            panel.text(bold,cx-spindle,cy-2,bank+8<count ? "More" : "First",2*spindle,true);
            nav::chevron(panel,cx,cy+em,bank+8<count);
        } else {
            if (current>=0) {
                panel.text(bold,cx-spindle,cy+em/3,"Open",2*spindle,true);
                target(Item::Line,cx-spindle,cy-spindle,2*spindle,2*spindle,current);
            }
        }
        target(Item::Dial,0,base,dialWidth,actions-base,0);

        constexpr int x=dialWidth+6, width=w-left-x;
        auto s=current<0 ? nullptr : hub.session(tuned);
        int y=base+(small ? 39 : 79);
        panel.text(Sans(em),x,y,std::to_string(count)+(count==1 ? " session" : " sessions"),width);
        if (!s) {
            panel.text(bold,x,y+2*em,"Line closed",width);
            panel.text(Sans(em),x,y+4*em,"Dial another",width);
            return;
        }
        y+=small ? 47 : 65;
        ui::plate(panel,x,y-em-6,width,em+19,9);
        panel.text(bold,x,y,"#"+std::to_string(current+1)+"   "+ThumbIndex::status(*s),width,true,true);
        y+=small ? 44 : 67;
        panel.text(bold,x,y,s->project.empty() ? s->host : s->project,width);
        for (auto& row:nav::wrap(s->title,Sans(em),width,small ? 2 : 4)) {
            y+=em+7;
            panel.text(Sans(em),x,y,row,width);
        }
        constexpr int foot=small ? 82 : 106;
        ui::key(panel,x,actions-foot,width,foot,"Open session");
        target(Item::Line,x,base,width,actions-base,current);
    }

    void load(const std::vector<std::string>& saved) {
        if (ports==saved) return;
        ports=saved;
        first=0;
        rotary=false;
        tuned.clear();
        slot=0;
        removing.clear();
    }
    int last() const { return std::min(int(ports.size()),int(Hubs::limit)-1); }
    bool choose(int next) {
        if (locked || !removing.empty() || next<0 || next>last()) return false;
        slot=next;
        return true;
    }
    bool patch(int y,int release) {
        return y>=nav::bar && y<base && release>=0 && release<w && choose(release*4/w);
    }
    std::string selected() const { return slot<int(ports.size()) ? ports[slot] : ""; }

    // Prefer the end of the address. Two services on one host need the
    // port instead. The complete destination is always below the jacks.
    std::string label(int index) const {
        auto& address=ports[index];
        auto colon=address.find(':');
        auto host=address.substr(0,colon);
        auto suffix=host.substr(host.rfind('.'));
        for (auto& other:ports) {
            if (other==address) continue;
            auto peer=other.substr(0,other.find(':'));
            if (peer==host) return address.substr(colon);
            if (peer.ends_with(suffix)) suffix=host.substr(host.rfind('.',host.size()-suffix.size()-1));
        }
        return suffix;
    }

    void cable(auto& panel,int index,bool active,bool dark) const {
        int dest=(index*2+1)*w/8;
        constexpr int start=small ? 155 : 211, length=jack-start-21;
        for (int i=0;i<=length;++i) {
            int x=w/2+(dest-w/2)*int64_t(i)*i*(3*length-2*i)/(int64_t(length)*length*length);
            if (active || i%18<11) {
                int half=(active ? 9 : 6)+std::abs(dest-w/2)/length;
                panel.fill(x-half-2,start+i,2*half+5,1,dark);
                panel.fill(x-half,start+i,2*half+1,1,!dark);
                if (active) panel.fill(x-half/2,start+i,3,1,dark);
            }
        }
    }

    template<class Item>
    void draw(auto& panel,const Reading& hub,bool online,bool readOnly,const std::string& notice,auto target) {
        constexpr int em=ui::em,r=small ? 30 : 41;
        auto& bold=ui::title(panel.theme,em);
        nav::heading(panel,"Settings","Evener Hubs");
        lines.clear();
        auto address=selected();
        bool current=!address.empty() && address==hub.address;
        locked=hub.busy || hub.pending || !hub.comparison.empty();
        if (locked || current || address!=removing || readOnly) removing.clear();
        int source=small ? 154 : 210;
        auto pos=std::find(ports.begin(),ports.end(),hub.address);
        int connected=pos==ports.end() ? -1 : int(pos-ports.begin());
        bool dark=panel.theme==Theme::SnowCrash;
        const int top=nav::bar+10;
        ui::plate(panel,6,top,w-12,base-top-9,18);
        if (!dark) ui::plate(panel,9,top+3,w-18,base-top-15,16,false);
        // The track underneath the plugs stays visible even when the
        // selected input has no saved address.
        for (int y=source+23;y<jack-r-16;y+=9)
            for (int x=left+14;x<w-left-12;x+=12)
                panel.fill(x,y,dark ? 2 : 5,1,!dark);
        int labelWidth=small ? 268 : 374;
        int middle=(w-labelWidth)/2;
        ui::plate(panel,middle,source-55,labelWidth,53,12,!dark);
        panel.text(bold,middle,source-21,connected<0 ? "This reader" : hub.address,labelWidth,true,!dark);
        panel.text(Sans(em),left,source-21,std::to_string(ports.size())+" / 4",middle-left,true,dark);
        panel.text(bold,w-middle,source-21,readOnly ? "Read-only" : online ? "Online" : "Offline",
                   middle-left,true,dark);
        if (connected>=0) cable(panel,connected,true,dark);
        if (!current) cable(panel,slot,false,dark);
        for (int side:{-1,1}) {
            int x=w/2+side*(w/2-22);
            for (int y:{top+17,base-28}) {
                ui::capsule(panel,x-6,y-6,12,12,!dark);
                panel.fill(x-4,y-1,8,2,dark);
            }
        }
        for (int i=0;i<4;++i) {
            int x=(2*i+1)*w/8;
            bool saved=i<int(ports.size()), active=i==connected;
            ui::capsule(panel,x-r-4,jack-r-4,2*r+8,2*r+8,!dark);
            ui::capsule(panel,x-r,jack-r,2*r,2*r);
            ui::capsule(panel,x-r+4,jack-r+4,2*r-8,2*r-8,false);
            if (saved) {
                ui::capsule(panel,x-r+9,jack-r+9,2*r-18,2*r-18);
                if (!active) ui::lozenge(panel,x,jack,8,false);
            } else if (i==last()) {
                panel.fill(x-12,jack-2,25,5);
                panel.fill(x-2,jack-12,5,25);
            }
            if (active || i==slot) {
                ui::plate(panel,x-17,jack-r-21,34,r+36,8,!dark);
                ui::plate(panel,x-14,jack-r-18,28,r+30,6,dark);
                for (int k=0;k<4;++k) panel.fill(x-10,jack-r-11+6*k,20,2,!dark);
                ui::lozenge(panel,x,jack,6,!dark);
            } else if (!saved && i!=last()) {
                ui::capsule(panel,x-r+8,jack-r+8,2*r-16,2*r-16);
                panel.fill(x-12,jack-2,24,4,false);
            }
            std::string legend=active ? "Current" : i==last() ? "Add" : "Empty";
            if (saved && !active) legend=label(i);
            if (i==slot) ui::plate(panel,x-w/8+12,jack+r+8,w/4-24,em+15,8,!dark);
            panel.text(bold,x-w/8,jack+r+em+12,legend,w/4,true,dark!=(i==slot));
            if (!locked && removing.empty() && i<=last())
                target(Item::Socket,i*w/4,jack-r-15,w/4,base-jack+r+15,i);
        }
        bool live=current && online && !locked && notice.empty() && hub.problem.empty() && ThumbIndex::liveReady(hub);
        if (!live && current && online && !locked && hub.paired) {
            ui::key(panel,nav::cancelLeft,0,nav::parentWidth,nav::bar,"Live");
            target(Item::Live,nav::cancelLeft,0,nav::parentWidth,nav::bar,0);
        }
        if (live) exchange<Item>(panel,hub,target);
        else ui::frame(panel,base,actions-6);
        int y=base+(small ? 69 : 111);
        auto line=[&](const auto& font,const std::string& label) {
            panel.text(font,left+10,y,label,span-20,true);
            y+=small ? 44 : 73;
        };
        auto key=[&](Item item,const char* title,int side=-1,bool solid=false) {
            int x=side<0 ? 0 : side*w/2, width=side<0 ? w : w/2;
            ui::key(panel,x,actions,width,h-actions,title,solid);
            target(item,x,actions,width,h-actions,slot);
        };
        if (!live) line(ui::title(panel.theme,books::sizes[1]),address.empty() ? "Pair a Hub" : address);
        if (locked) {
            line(bold,"Waiting for the Hub…");
            return;
        }
        if (!removing.empty()) {
            line(bold,"Forget this Hub?");
            line(Sans(em),"Pair again to reconnect.");
            key(Item::Hubs,"Cancel",0);
            key(Item::ForgetHub,"Forget Hub",1,true);
            return;
        }
        auto pair=[&] {
            if constexpr (small) key(Item::PairHub,"Use invitation",-1,true);
            else {
                key(Item::Listen,"Listen for chirp",0,true);
                key(Item::Reader,"Use card",1);
            }
        };
        if (live) {
            ui::rule(panel,left,actions,span);
            if (ports.size()==Hubs::limit && !readOnly) pair();
            else key(Item::Evener,"All sessions");
            return;
        }
        if (current) {
            line(bold,"Current Hub");
            if (!hub.sessions.empty()) line(Sans(em),std::to_string(hub.sessions.size())+" sessions loaded");
            if (ports.size()==Hubs::limit && !readOnly) {
                line(Sans(em),"Forget a Hub to make room.");
                if (online) pair();
                else key(Item::Network,"Network");
            } else {
                if (!readOnly) line(Sans(em),"Use Add to pair another Hub.");
                key(Item::Evener,"Open Evener",-1,true);
            }
        } else if (!address.empty()) {
            line(bold,"Proposed connection");
            line(Sans(em),"From   "+hub.address);
            if (!readOnly) {
                key(Item::RemoveHub,"Forget…",0);
                key(Item::SwitchHub,"Switch Hub",1,true);
            }
        } else if (readOnly) {
            line(bold,"Read-only preview");
            line(Sans(em),"Pair on the reader.");
        } else if (!online) {
            line(Sans(em),"Connect to Tailscale to pair.");
            key(Item::Network,"Network");
        } else {
            if constexpr (small) {
                line(Sans(em),"Send evener.invite by Taildrop");
                line(Sans(em),"or put it on the card.");
            } else {
                line(Sans(em),"On the Hub, open Settings > Clients.");
                line(Sans(em),"Choose Pair using sound.");
            }
            pair();
        }
        if (!notice.empty()) line(Sans(em),notice);
        else if (!hub.problem.empty()) line(Sans(em),hub.problem);
        else if (last()>0) line(Sans(em),current ? "Touch a socket to inspect it." : "Tap Current to go back.");
    }
};
}
