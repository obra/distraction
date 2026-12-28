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
    // One detent per session. Keep the center pinned to its reference
    // if the roster moves. A vanished reference leaves an empty stop
    // until the next advance, never another conversation under the tap.
    std::vector<std::string> lines;
    std::string tuned;
    static constexpr int middle=(base+actions)/2;
    static constexpr int roller=w-(small ? 84 : 100);
    static constexpr int pitch=small ? 78 : 92;
    static constexpr int focus=small ? 104 : 132;

    int currentLine() const {
        auto found=std::find(lines.begin(),lines.end(),tuned);
        return found==lines.end() ? -1 : int(found-lines.begin());
    }
    bool browse(int steps) {
        if (locked || lines.empty() || !steps) return false;
        int current=currentLine(),count=int(lines.size());
        if (current<0) current=steps>0 ? -1 : count;
        int next=((current+steps)%count+count)%count;
        if (tuned==lines[next]) return false;
        tuned=lines[next];
        return true;
    }
    bool step(int steps) {
        return lines.empty() ? choose(slot+steps) : browse(steps);
    }
    bool pull(int y,int end) {
        if (y<base || y>=actions || std::abs(y-end)<24) return false;
        int steps=std::max(1,(std::abs(y-end)+pitch/2)/pitch);
        return browse(end<y ? steps : -steps);
    }

    template<class Item>
    void reel(auto& panel,const Reading& hub,auto target) {
        for (const auto& s:hub.sessions)
            if (!s.offline && !s.ref.empty()) lines.push_back(s.ref);
        if (tuned.empty()) tuned=lines.front();
        int current=currentLine(),count=int(lines.size());
        auto& bold=ui::title(panel.theme,ui::em);
        bool snow=panel.theme==Theme::SnowCrash;
        constexpr int em=ui::em, x=small ? 28 : 36, text=x+(small ? 62 : 85);
        constexpr int span=roller-text-22;
        ui::plate(panel,6,base,w-12,actions-base,16);
        // The paper rolls away under the two combs. The teeth and the
        // counter both advance with the center strip.
        for (int side:{-1,1}) {
            for (int i=0;i<8;++i) {
                int y=middle+side*(focus/2+8+(current+1)%7+i*7);
                panel.fill(roller-11,y,7,2,false);
            }
        }
        auto strip=[&](int delta,int top,int high) {
            const bool active=!delta;
            if (current<0 && active) {
                panel.text(bold,x,middle+em/3,"Line closed. Turn to continue.",roller-x,true,true);
                return;
            }
            int pos=((current<0 ? (delta<0 ? 0 : -1) : current)+delta+count)%count;
            auto& s=*hub.session(lines[pos]);
            int inset=active ? 0 : std::abs(delta)*6;
            int edge=x+inset, width=roller-edge-14-inset;
            bool dark=active && snow;
            if (active) {
                ui::plate(panel,edge-4,top,width+8,high,10,false);
                ui::plate(panel,edge-1,top+3,width+2,high-6,8);
                for (int i=-13;i<=13;++i) panel.fill(7,middle+i,16-std::abs(i),1,false);
            }
            if (!dark) ui::plate(panel,edge+1,top+5,width-2,high-10,7,false);
            int baseline=top+high/2;
            int codeWidth=text-edge-10;
            ui::plate(panel,edge+6,baseline-em,codeWidth,2*em,5,!dark);
            std::string number=(pos<9 ? "0" : "")+std::to_string(pos+1);
            panel.text(bold,edge+6,baseline+em/3,number,codeWidth,true,!dark);
            int statusWidth=small ? 146 : 187;
            int title=baseline-(active ? 15 : 4);
            panel.text(bold,text,title,s.project.empty() ? s.host : s.project,span-statusWidth-8,false,dark);
            panel.text(Sans(em,true),text+span-statusWidth,title,ThumbIndex::status(s),statusWidth,true,dark);
            int y=title+em+6;
            if (active) {
                auto rows=nav::wrap(s.title,Sans(em),span-12,2);
                for (const auto& row:rows) {
                    panel.text(Sans(em),text,y,row,span-12,false,dark);
                    y+=em+4;
                }
            } else panel.text(Sans(em),text,y,s.title,span-2*inset-7,false,dark);
            target(Item::Line,0,top,roller-3,high,pos);
        };
        int shown=std::min(small ? 3 : 5,count+(current<0));
        int above=(shown-1)/2,below=shown-1-above;
        for (int i=-above;i<=below;++i) {
            int y=i<0 ? middle-focus/2+i*pitch : !i ? middle-focus/2 : middle+focus/2+(i-1)*pitch;
            strip(i,y,i ? pitch : focus);
        }

        constexpr int r=roller+5, rw=w-r-13, mid=r+rw/2;
        ui::plate(panel,r,base+9,rw,actions-base-18,12,false);
        ui::plate(panel,r+3,base+12,rw-6,actions-base-24,9);
        auto arrow=[&](int dir) {
            int center=dir<0 ? base+45 : actions-45;
            if (count>1 || current<0) {
                for (int i=0;i<17;++i)
                    panel.fill(mid-18+i,center+dir*(i-8),37-2*i,1,false);
                target(Item::Reel,roller,dir<0 ? base : middle,w-roller,(actions-base)/2,dir);
            }
        };
        arrow(-1);
        arrow(1);
        int range=(actions-base)/2-68;
        for (int i=-range+(current+1)*4%9;i<=range;i+=9) {
            if (std::abs(i)<em+14) continue;
            int shrink=i*i*rw/(6*range*range);
            panel.fill(r+9+shrink,middle+i,rw-18-2*shrink,4,false);
        }
        panel.text(bold,r,middle-7,current<0 ? "-" : std::to_string(current+1),rw,true,true);
        panel.fill(r+11,middle,rw-22,2,false);
        panel.text(bold,r,middle+em+3,std::to_string(count),rw,true,true);
    }

    void load(const std::vector<std::string>& saved) {
        if (ports==saved) return;
        ports=saved;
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
        if (current && online && !locked && hub.paired) {
            ui::key(panel,nav::cancelLeft,0,nav::parentWidth,nav::bar,"Live");
            target(Item::Live,nav::cancelLeft,0,nav::parentWidth,nav::bar,0);
        }
        if (live) reel<Item>(panel,hub,target);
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
