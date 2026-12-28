#pragma once
#include "reader.h"
#include "theme.h"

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

    void load(const std::vector<std::string>& saved) {
        if (ports==saved) return;
        ports=saved;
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

    void cable(auto& panel,int index,bool active) const {
        int dest=(index*2+1)*w/8;
        constexpr int start=small ? 155 : 211, length=jack-start-21;
        for (int i=0;i<=length;++i) {
            int x=w/2+(dest-w/2)*int64_t(i)*i*(3*length-2*i)/(int64_t(length)*length*length);
            if (active || i%14<9) {
                panel.fill(x-6,start+i,13,1);
                if (active) panel.fill(x-2,start+i,3,1,false);
            }
        }
        ui::plate(panel,dest-14,jack-30,28,28,5);
        for (int y:{-25,-20,-15}) panel.fill(dest-9,jack+y,18,2,false);
    }

    template<class Item>
    void draw(auto& panel,const Reading& hub,bool online,bool readOnly,const std::string& notice,auto target) {
        constexpr int em=ui::em,r=small ? 30 : 41;
        auto& bold=ui::title(panel.theme,em);
        nav::heading(panel,"Settings","Evener Hubs");
        auto address=selected();
        bool current=!address.empty() && address==hub.address;
        locked=hub.busy || hub.pending || !hub.comparison.empty();
        if (locked || current || address!=removing || readOnly) removing.clear();
        int source=small ? 154 : 210;
        auto pos=std::find(ports.begin(),ports.end(),hub.address);
        int connected=pos==ports.end() ? -1 : int(pos-ports.begin());
        if (connected>=0) cable(panel,connected,true);
        if (!current) cable(panel,slot,false);
        ui::plate(panel,w/2-100,source-55,200,60,12);
        panel.text(bold,w/2-100,source-17,"This reader",200,true,true);
        panel.text(Sans(em),left,source-17,std::to_string(ports.size())+" of 4",w/2-left-110,true);
        panel.text(bold,w/2+110,source-17,readOnly ? "Read-only" : online ? "Online" : "Offline",
                   w/2-left-110,true);
        for (int i=0;i<4;++i) {
            int x=(2*i+1)*w/8;
            bool saved=i<int(ports.size()), active=i==connected;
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
                ui::plate(panel,x-13,jack-r-13,26,r+25,7);
                ui::lozenge(panel,x,jack,6,false);
            }
            std::string legend=active ? "Current" : i==last() ? "Add" : "Empty";
            if (saved && !active) legend=label(i);
            if (i==slot) ui::plate(panel,x-w/8+6,jack+r+9,w/4-12,em+19,10);
            panel.text(bold,x-w/8,jack+r+em+13,legend,w/4,true,i==slot);
            if (!locked && removing.empty() && i<=last())
                target(Item::Socket,i*w/4,jack-r-15,w/4,base-jack+r+15,i);
        }
        ui::frame(panel,base,actions-6);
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
        line(ui::title(panel.theme,books::sizes[1]),address.empty() ? "Pair a Hub" : address);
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
            line(bold,"Ready to switch");
            line(Sans(em),"Current   /   "+hub.address);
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
        else if (last()>0) line(Sans(em),"Tap a socket or drag the cable.");
    }
};
}
