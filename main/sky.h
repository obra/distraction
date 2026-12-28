#pragma once
#include "navigation.h"

namespace evener {
// The sun travels within the skyline, so zero and full scale are reachable
// without a finger over the bezel. Sun height sets intensity and horizontal distance sets the mix.
struct Sky {
    static constexpr int width=nav::width, left=nav::inset;
    static constexpr int top=nav::compact ? 116 : 126, bottom=nav::compact ? 310 : 326;
    static constexpr int radius=ui::em+5, side=left+radius+8;
    static constexpr int range=width-2*side, rise=bottom-top-2*radius-16;

    static int brightness(int y) {
        return std::clamp(((bottom-radius-8-y)*100+rise/2)/rise,0,100);
    }

    static int warmth(int x) {
        return std::clamp(((x-side)*100+range/2)/range,0,100);
    }

    static void draw(auto& panel,int brightness,int warmth) {
        constexpr int span=width-2*left, em=ui::em;
        int x=side+(warmth*range+50)/100, y=bottom-radius-8-(brightness*rise+50)/100;
        bool snow=panel.theme==Theme::SnowCrash;
        auto& face=ui::title(panel.theme,em);
        auto level=brightness ? std::to_string(brightness)+"%" : std::string("Off");
        auto heat="Warmth "+std::to_string(warmth)+"%";
        int label=nav::measure(face,heat);
        panel.text(face,left,top-11,"Brightness "+level,span-label);
        panel.text(face,width-left-label,top-11,heat,label);
        if (snow) {
            panel.fill(left,top,span,bottom-top);
            for (int i=0;i<48;++i) {
                int a=left+6+(i*83)%(span-12), b=top+7+(i*i*23)%(bottom-top-19);
                panel.fill(a,b,i%4 ? 2 : 4,2,false);
            }
            // The open windows brighten as the sun climbs.
            for (int a=left+5;a<width-left-15;a+=15) {
                int h=12+(a*17+a*a/7)%51;
                panel.fill(a,bottom-h,12,2,false);
                panel.fill(a,bottom-h,2,h,false);
                for (int j=5;j<h;j+=6)
                    if ((a+j*13)%101<=brightness) panel.fill(a+5,bottom-h+j,5,2,false);
            }
            for (int d=-4;d<=4;++d)
                for (int k=0;k<bottom-y;++k) {
                    int a=x+k*d;
                    if (a>left && a<width-left-2) panel.fill(a,y+k,2,1,false);
                }
        } else {
            art::draw(panel,art::valley,left,bottom-span*art::valley.height/art::valley.width,span);
            panel.fill(left,top,span,2);
            panel.fill(left,bottom,span,2);
        }
        // A contrasting disc and hairlines keep the exact point visible
        // over the buildings and the engraved hills in either night setting.
        int half=0;
        for (int d=radius;d>=0;--d) {
            while ((half+1)*(half+1)+d*d<=radius*radius) ++half;
            for (int b:{y+d,y-d}) {
                panel.fill(x-half-4,b,2*half+9,1,snow);
                panel.fill(x-half,b,2*half+1,1,!snow);
                if (half>5 && (snow ? b>=y && (b-y)%7<3 : d<radius-3))
                    panel.fill(x-half+3,b,2*half-5,1,snow);
            }
        }
        if (!snow) art::draw(panel,art::sun,x-em+4,y-em+4,2*em-8);
        for (int a=left+4;a<width-left;a+=9)
            if (std::abs(a-x)>radius+5) panel.fill(a,y,4,2,!snow);
        for (int b=top+3;b<bottom;b+=8)
            if (std::abs(b-y)>radius+5) panel.fill(x,b,2,4,!snow);
        int base=bottom+em+9;
        panel.text(face,left,base,"Cool",width/4);
        panel.text(Sans(em),width/5,base,"Place the sun",width*3/5,true);
        panel.text(face,width-left-nav::measure(face,"Warm"),base,"Warm",width/4);
    }
};
}
