#pragma once
#include "network.h"
#include "pocket_wifi_connection_model.h"
#include "theme.h"

namespace evener {
// The dial spans scan results, not radio frequencies. A peak's height
// is the measured signal. The cursor only inspects, never joins.
struct Stations {
    static constexpr int w=nav::width, side=nav::inset, span=w-2*side;
    static constexpr bool small=nav::compact;
    static constexpr int top=small ? 117 : 161, base=small ? 239 : 361;
    static constexpr int list=small ? 341 : 507, pitch=small ? 69 : 83;
    static constexpr int rows=small ? 5 : 7, footer=list+rows*pitch;
    int at=0,count=0;
    uint32_t revision=0;

    static constexpr int connectTop=books::Sheet::height-(small ? 96 : 144);

    static void openNetwork(auto& panel,const std::string& ssid) {
        nav::heading(panel,"Wi-Fi","Connect");
        int y=connectTop/2;
        int size=span*2/3;
        art::draw(panel,art::radioPlate,(w-size)/2,y-size*50/96,size);
        panel.text(ui::title(panel.theme,books::sizes[1]),side,y+60,pocket::WifiSsidLabel(ssid),span,true);
        panel.text(Sans(ui::em),side,y+115,"Open network   /   No password",span,true);
        ui::rule(panel,side,connectTop,span);
        ui::key(panel,0,connectTop,w,books::Sheet::height-connectTop,"Connect",true);
    }

    int first() const { return at/rows*rows; }
    bool step(int delta) {
        if (!count) return false;
        int next=std::clamp(at+delta,0,count-1);
        if (at==next) return false;
        at=next;
        return true;
    }
    void tune(int x) {
        at=std::clamp(x-side,0,span-1)*count/span;
    }

    template<class Item>
    void draw(auto& panel,const pocket::WifiConnectionView& wifi,const std::string& status,
              bool inspect,auto target) {
        constexpr int em=ui::em;
        const auto& strong=ui::title(panel.theme,em);
        bool snow=panel.theme==Theme::SnowCrash;
        nav::heading(panel,small || inspect ? "Settings" : "Back","Wi-Fi");
        if (inspect) {
            ui::key(panel,nav::cancelLeft,0,nav::parentWidth,nav::bar,"Try keys");
            target(Item::Practice,nav::cancelLeft,0,nav::parentWidth,nav::bar);
        } else {
            ui::key(panel,nav::cancelLeft,0,nav::parentWidth,nav::bar,wifi.scanning ? "Scanning" : "Rescan");
            if (!wifi.scanning) target(Item::Scan,nav::cancelLeft,0,nav::parentWidth,nav::bar);
        }
        if (revision!=wifi.revision) at=0;
        revision=wifi.revision;
        count=wifi.scanning ? 0 : int(wifi.access_points.size());
        at=std::clamp(at,0,std::max(0,count-1));
        panel.text(Sans(em),side,(nav::bar+top)/2+em/3,status,span,true);
        if (count) {
            if (snow) panel.fill(side,top,span,base-top);
            for (int i=0;i<count;++i) {
                int a=side+i*span/count,b=side+(i+1)*span/count;
                int cx=(a+b)/2, r=std::min((b-a)/2-3,small ? 41 : 60);
                int db=wifi.access_points[i].rssi;
                int high=db<0 ? 16+std::clamp(db+95,0,65)*(base-top-34)/65 : 0;
                // Unknown strength gets a hollow marker at the baseline.
                if (!high) {
                    ui::lozenge(panel,cx,base-13,8,!snow);
                    ui::lozenge(panel,cx,base-13,5,snow);
                }
                for (int j=0;j<high;j+=4) {
                    int half=2+r*(high-j)*(high-j)/(high*high);
                    panel.fill(cx-half,base-j-4,2*half+1,i==at ? 4 : 2,!snow);
                }
                if (i==at) {
                    for (int d=0;d<10;++d) panel.fill(cx-d,top+14-d,2*d+1,1,!snow);
                    for (int d=0;d<10;++d) panel.fill(cx-d,base+d,2*d+1,1);
                }
                panel.fill(a,base-10,1,10,!snow);
            }
            panel.fill(side,base-2,span,2);
            target(Item::Tune,side,top,span,base-top);
            const auto& ap=wifi.access_points[at];
            auto value=ap.rssi<0 ? std::to_string(ap.rssi)+" dBm" : "Signal unknown";
            auto name=pocket::WifiSsidLabel(ap.ssid);
            panel.text(ui::title(panel.theme,books::sizes[1]),side,base+(small ? 42 : 63),name,span-36);
            panel.text(Sans(em),side,list-17,value+"    /    "+(ap.secured ? "Secured" : "Open"),
                       span-120);
            panel.text(strong,w-side-112,list-17,std::to_string(at+1)+" / "+std::to_string(count),112,true);
            if (!inspect) {
                nav::chevron(panel,w-side-15,base+32,true);
                target(Item::Select,side,base,span,list-base,at);
            }
        } else panel.text(strong,side,base,wifi.scanning ? "Looking for Wi-Fi…" : "No networks found",span,true);
        for (int i=first();i<std::min(first()+rows,count);++i) {
            const auto& ap=wifi.access_points[i];
            int y=list+(i-first())*pitch,mid=y+pitch/2;
            bool hot=i==at;
            if (hot) ui::plate(panel,side,y+2,span,pitch-4,10);
            else ui::separator(panel,side,y,span);
            int bars=ap.rssi>=0 ? 0 : pocket::wifi_detail::SignalBars(ap.rssi);
            for (int k=0;k<4;++k) {
                int h=k<bars ? 8+7*k : 2;
                panel.fill(side+12+9*k,mid+14-h,6,h,!hot);
            }
            panel.text(Sans(em,hot),side+65,mid+em/3,pocket::WifiSsidLabel(ap.ssid),span-205,false,hot);
            panel.text(Sans(em),w-side-134,mid+em/3,wifi.connected && ap.ssid==wifi.ssid ?
                       "Joined" : ap.secured ? "Secured" : "Open",124,true,hot);
            target(inspect ? Item::TuneRow : Item::Select,side,y,span,pitch,i);
        }
        constexpr int h=books::Sheet::height-footer, third=w/3;
        ui::rule(panel,side,footer,span);
        auto key=[&](Item item,int x,const char* name) {
            ui::key(panel,x,footer+3,third,h-4,name);
            target(item,x,footer,third,h);
        };
        if (first()) key(Item::Previous,0,"Previous");
        if (first()+rows<count) key(Item::Next,2*third,"More");
        if constexpr (small) {
            if (!inspect) key(Item::Other,third,"Other Wi-Fi");
        }
    }
};
}
