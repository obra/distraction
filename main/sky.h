#pragma once
#include "navigation.h"

namespace evener {
// The sun travels within the skyline, so zero and full scale are reachable
// without a finger over the bezel. Sun height sets intensity and horizontal distance sets the mix.
struct Sky {
    static constexpr int width=nav::width, left=nav::inset;
    static constexpr int top=nav::compact ? 116 : 126, bottom=nav::compact ? 310 : 326;
    static constexpr int radius=ui::em+5, scale=left+ui::em*3+18;
    static constexpr int low=bottom-radius-8, east=width-left-radius-8, west=scale+radius+8;
    static constexpr int range=east-west, rise=low-top-radius-8;

    static int azimuth(int warmth) { return west+(warmth*range+50)/100; }
    static int altitude(int brightness) { return low-(brightness*rise+50)/100; }

    static int brightness(int y) {
        return std::clamp(((low-y)*100+rise/2)/rise,0,100);
    }

    static int warmth(int x) {
        return std::clamp(((x-west)*100+range/2)/range,0,100);
    }

    static void draw(auto& panel,int brightness,int warmth,int offset=0) {
        int top=Sky::top+offset, bottom=Sky::bottom+offset;
        constexpr int span=width-2*left, em=ui::em;
        int x=azimuth(warmth), y=altitude(brightness)+offset;
        bool snow=panel.theme==Theme::SnowCrash;
        auto& face=ui::title(panel.theme,em);
        auto level=brightness ? std::to_string(brightness)+"%" : std::string("Off");
        auto heat="Warmth "+std::to_string(warmth)+"%";
        int label=nav::measure(face,heat);
        panel.text(face,left,top-11,"Brightness "+level,span-label);
        panel.text(face,width-left-label,top-11,heat,label);
        // The sky itself is a light scale. Stars give way to paper white
        // at the zenith. Use runs of ink, never gray panel pixels.
        constexpr int far=width-left, field=far-scale;
        panel.fill(scale,top,field,2);
        int depth=snow ? bottom-top : bottom-top-field*art::valley.height/art::valley.width+18;
        for (int b=8;b<depth-3;b+=6) {
            int size=1+b*b*5/(depth*depth);
            for (int a=scale+1+(b/6%2)*3;a<far-6;a+=6)
                panel.fill(a,top+b,size,size);
        }
        if (snow) {
            // Windows light up across the skyline as the sun rises.
            int i=0;
            for (int a=scale;a<far;++i) {
                int w=std::min(far-a,10+(i*43)%17);
                int h=11+(i*i*17+13*i)%52;
                if (i%4==1) {
                    panel.fill(a+w/2,bottom-h-22,2,22);
                    panel.fill(a+w/4,bottom-h-8,w/2,8);
                }
                if (w>1) panel.fill(a,bottom-h,w-1,h);
                for (int j=5;j<h-2;j+=6)
                    for (int k=3;k<w-4;k+=6)
                        if ((k*11+a+j*13)%101<brightness+12)
                            panel.fill(a+k,bottom-h+j,3,3,false);
                a+=w;
            }
        } else {
            int horizon=bottom-field*art::valley.height/art::valley.width;
            panel.fill(scale,horizon,field,bottom-horizon,false);
            art::draw(panel,art::valley,scale,horizon,field);
        }
        panel.fill(scale,bottom-2,field,2);
        // The height cursor and mix cursor point at the same intersection.
        for (int a=scale;a<far-8;a+=10) {
            panel.fill(a,y-2,8,5,false);
            panel.fill(a+1,y-1,6,3);
        }
        for (int b=top;b<bottom-7;b+=9) {
            panel.fill(x-2,b,5,8,false);
            panel.fill(x-1,b+1,3,6);
        }
        for (int i=0;i<=100;i+=10) {
            int length=i%50==0 ? 14 : 7;
            panel.fill(scale-length,altitude(i)+offset-1,length-2,2);
        }
        panel.text(Sans(em,true),left,top+em,"Bright",scale-left-3);
        panel.text(Sans(em,true),left,bottom-5,"Off",scale-left-2);
        panel.fill(left+em,top+em+19,3,bottom-top-2*em-38);
        for (int i=0;i<10;++i) {
            panel.fill(left+em-i,top+em+12+i,2*i+3,1);
            panel.fill(scale-12+i,y-10+i,1,21-2*i);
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
        for (int i=0;i<8;++i) panel.fill(x-i,bottom+i+1,2*i+1,1);
        if constexpr (!nav::compact) panel.keepContrast(left,top,span,bottom-top);
        int base=bottom+em+10;
        panel.text(face,scale-6,base,"Cool",field/4);
        panel.text(Sans(em),scale,base,"Place the sun",field,true);
        panel.text(face,far-nav::measure(face,"Warm"),base,"Warm",field/3);
    }
};
}
