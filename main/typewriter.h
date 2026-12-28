#pragma once
#include "theme.h"

namespace evener {
// The strip is indexed by printed characters. Requests still use byte
// limits. Never cut a multi-byte character when correcting a draft.
struct Typewriter {
    static constexpr int w=nav::width,h=books::Sheet::height,em=ui::em;
    static constexpr bool small=nav::compact;
#if defined(ESP_PLATFORM) && !FREEINK_DEVICE_EEGO_A4
    static constexpr bool swipes=false;
#else
    static constexpr bool swipes=true;
#endif
    static constexpr int pitch=small ? 32 : 40, top=small ? 132 : 196;
    static constexpr int line=small ? 38 : 50, bed=small ? 365 : 538;
    static constexpr int row=small ? 77 : 130, columns=16, capacity=4*columns;
    static constexpr size_t tail=std::string::npos;
    bool shift=false,symbols=false,inserting=false;
    size_t selected=tail;

    static size_t next(const std::string& text,size_t i) {
        if (i>=text.size()) return text.size();
        ++i;
        while (i<text.size() && (text[i]&0xc0)==0x80) ++i;
        return i;
    }
    static size_t previous(const std::string& text,size_t i) {
        if (i) --i;
        while (i && (text[i]&0xc0)==0x80) --i;
        return i;
    }
    static char flip(char c) {
        if (c>='a' && c<='z') return c-'a'+'A';
        if (c>='A' && c<='Z') return c-'A'+'a';
        return c;
    }
    void lift(size_t offset) {
        selected=offset;
        inserting=false;
    }
    bool step(const std::string& text,int distance) {
        size_t i=std::min(selected,text.size());
        while (distance>0 && i<text.size()) { i=next(text,i); --distance; }
        while (distance<0 && i) { i=previous(text,i); ++distance; }
        if (i==std::min(selected,text.size())) return false;
        lift(i==text.size() ? tail : i);
        return true;
    }
    template<class Item>
    bool apply(std::string& text,size_t limit,Item item,int value=0) {
        size_t i=std::min(selected,text.size());
        if (item==Item::Pick) lift(value);
        else if (item==Item::End) lift(tail);
        else if (item==Item::Shift) shift=!shift;
        else if (item==Item::Symbols) { symbols=!symbols; shift=false; }
        else if (item==Item::Insert) inserting=!inserting;
        else if (item==Item::Flip && i<text.size()) {
            text[i]=flip(text[i]);
            lift(tail);
        } else if (item==Item::Erase) {
            if (i==text.size() || inserting) {
                if (!i) return false;
                auto start=previous(text,i);
                text.erase(start,i-start);
                if (inserting) selected=start;
            } else {
                text.erase(i,next(text,i)-i);
                lift(tail);
            }
        } else if (item==Item::Key) {
            size_t length=inserting ? 0 : next(text,i)-i;
            if (text.size()-length>=limit) return false;
            text.replace(i,length,1,char(value));
            if (inserting) ++selected;
            else lift(tail);
            shift=false;
        } else return false;
        return true;
    }
    template<class Item>
    bool drag(std::string& text,size_t limit,Item item,int value,int dx,int dy) {
        if (item==Item::Pick && std::abs(dx)>=24 && std::abs(dx)>std::abs(dy)) {
            // Pull the paper itself. Space moves the cursor instead.
            size_t at=value;
            int travel=std::max(1,std::abs(dx)/(pitch*3/2));
            while (travel--) at=dx>0 ? previous(text,at) : next(text,at);
            lift(at<text.size() ? at : tail);
            return true;
        }
        if (item!=Item::Key) return false;
        if (value==' ' && std::abs(dx)>=24 && std::abs(dx)>std::abs(dy))
            return step(text,(dx>0 ? 1 : -1)*std::max(1,std::abs(dx)/pitch));
        if (dy<=-24 && -dy>std::abs(dx) && flip(value)!=value)
            return apply(text,limit,item,flip(value));
        return false;
    }

    // Enlarge the part of the tape under the cursor. The large keys and
    // the small printed characters point at the same byte offsets.
    template<class Item>
    void carriage(auto& panel,const std::string& text,auto target) const {
        constexpr int pitch=w/9, y=top+2*line, height=2*line;
        bool snow=panel.theme==Theme::SnowCrash;
        if (text.empty()) {
            ui::key(panel,w/2-2*pitch,y,4*pitch,height,shift ? "A   >   a" : "a   >   A",shift);
            target(Item::Shift,w/2-2*pitch,y,4*pitch,height,0);
            return;
        }
        size_t focus=std::min(selected,previous(text,text.size()));
        ui::plate(panel,6,y,w-12,height,12);
        if (!snow) ui::plate(panel,8,y+2,w-16,height-4,10,false);
        for (int x:{pitch/2,w-pitch/2}) {
            ui::capsule(panel,x-11,y+9,22,height-18,!snow);
            for (int dy=14;dy<height-12;dy+=7) panel.fill(x-8,y+dy,16,3,snow);
        }
        for (int k=-3;k<=3;++k) {
            int x=(w-pitch)/2+k*pitch;
            size_t at=focus;
            for (int j=0;j<std::abs(k);++j) {
                if (k<0 && !at) { at=text.size(); break; }
                at=k<0 ? previous(text,at) : next(text,at);
            }
            if (at==text.size()) {
                panel.fill(x+pitch/2-5,y+height/2,10,2,!snow);
                continue;
            }
            bool dark=at==selected;
            ui::plate(panel,x+2,y+5,pitch-4,height-10,9,!snow);
            ui::plate(panel,x+4,y+7,pitch-8,height-14,7,dark);
            if (text[at]==' ') panel.fill(x+13,y+height-22,pitch-26,4,!dark);
            else panel.text(ui::title(panel.theme,books::sizes[4]),x,y+line+books::sizes[4]/3,
                            text.substr(at,next(text,at)-at),pitch,true,dark);
            target(Item::Pick,x,y,pitch,height,int(at));
        }
    }

    template<class Item>
    void draw(auto& panel,const std::string& text,size_t limit,const std::string& caption,
              const std::string& confirm,auto target) const {
        auto& face=ui::title(panel.theme,em);
        const bool snow=panel.theme==Theme::SnowCrash;
        panel.text(Sans(em),nav::cancelLeft,nav::bar/2+em/3,
                   std::to_string(text.size())+"/"+std::to_string(limit),nav::parentWidth,true);
        panel.text(face,16,top-em-6,caption,w-32,true);
        constexpr int left=(w-columns*pitch)/2;
        for (int y:{top-10,top+4*line+6}) {
            panel.fill(0,y,w,4);
            for (int x=left+pitch/2;x<w-left;x+=pitch) {
                panel.fill(x-6,y,12,4,false);
                ui::lozenge(panel,x,y+1,4);
            }
        }
        // Keep the selected slug visible even in a long first prompt.
        size_t cursor=std::min(selected,text.size()),first=0;
        for (size_t i=0,n=0;i<cursor;) {
            i=next(text,i);
            if (++n%capacity==0 && i<text.size()) first=i;
        }
        size_t i=first;
        for (int k=0;k<capacity;++k) {
            int x=left+(k%columns)*pitch,y=top+(k/columns)*line;
            if (i==text.size()) {
                if (cursor==i && i<limit) panel.fill(x+5,y+line-7,pitch-10,5);
                break;
            }
            auto end=next(text,i);
            bool active=selected==i && !inserting;
            if (active) ui::plate(panel,x,y+1,pitch,line-2,5);
            if (inserting && selected==i) panel.fill(x-2,y,5,line);
            if (text[i]==' ') {
                panel.fill(x+6,y+line-10,pitch-12,2,!active);
                for (int dx:{6,pitch-8}) panel.fill(x+dx,y+line-15,2,5,!active);
            } else panel.text(Sans(em,true),x,y+line/2+em/3,text.substr(i,end-i),pitch,true,active);
            if (k%4==3) panel.fill(x+pitch-1,y+line-9,2,6);
            target(Item::Pick,x,y,pitch,line,int(i));
            i=end;
        }
        if (text.size()<=2*columns && (!text.empty() || !symbols)) carriage<Item>(panel,text,target);
        constexpr int rail=top+4*line+14,rh=bed-rail;
        if (selected<text.size()) {
            auto control=[&](Item item,int x,int span,const std::string& title,bool down=false) {
                ui::key(panel,x,rail,span,rh,title,down);
                target(item,x,rail,span,rh,0);
            };
            char c=text[selected];
            constexpr int unit=w/4;
            panel.text(face,0,rail+rh/2+em/3,"#"+std::to_string(selected+1),unit,true);
            if (flip(c)!=c) control(Item::Flip,unit,unit,std::string(1,c)+" > "+flip(c));
            control(Item::Insert,2*unit,unit,inserting ? "Replace" : "Insert",inserting);
            control(Item::End,3*unit,unit,"End");
        } else {
            std::string hint=text.empty() ? (symbols ? "Tap ABC to return to letters" :
                             swipes ? "Flick a letter up for capitals" : "Tap Shift for capitals") :
                             i==limit ? "Full   /   Tap a character to replace it" :
                             swipes ? "Tap to replace    /    Slide on Space to move" :
                             "Tap to replace    /    Side keys to move";
            panel.text(Sans(em),4,rail+rh/2+em/3,hint,w-8,true);
        }

        // Half-key units stagger the home row. The entire cell is live,
        // including the gap around a round or beveled key.
        auto key=[&](Item item,int lane,int start,int units,const std::string& title,
                     char glyph=0,bool dark=false) {
            int x=start*w/20,width=(start+units)*w/20-x;
            int y=bed+lane*row,height=lane==4 ? h-y : row;
            int cap=std::min(height-10,small ? 59 : 89);
            int t=y+(height-cap)/2-2;
            auto stamp=[&](int d,int rise,bool ink) {
                int side=x+3+d,span=width-6-2*d,high=cap-2*d;
                if (snow) ui::plate(panel,side,t+d,span,high+rise,10,ink);
                else ui::capsule(panel,side,t+d,span,high+rise,ink);
            };
            stamp(0,ui::depth,true);
            if (!dark) stamp(ui::stroke,0,false);
            else if (!snow) { stamp(2,0,false); stamp(4,0,true); }
            auto& font=units==2 && lane!=4 ? ui::title(panel.theme,books::sizes[1]) : face;
            panel.text(font,x+4,t+cap/2+(units==2 && lane!=4 ? books::sizes[1] : em)/3,title,width-8,true,dark);
            if (glyph=='f' || glyph=='j') panel.fill(x+width/2-7,t+cap-9,14,2,!dark);
            if (swipes && glyph==' ' && units>4) {
                nav::chevron(panel,x+18,t+cap/2,false);
                nav::chevron(panel,x+width-18,t+cap/2,true);
            }
            target(item,x,y,width,height,int(glyph));
        };
        const char* rows[]={"qwertyuiop","asdfghjkl","zxcvbnm","1234567890"};
        const char* marks[]={"!@#$%^&*()","-_=+[]{}|~",R"(;:'",.<>/?)","1234567890"};
        for (int lane=0;lane<4;++lane) {
            std::string_view letters=symbols ? marks[lane] : rows[lane];
            int pos=10-int(letters.size());
            for (char c:letters) {
                if (shift) c=flip(c);
                key(Item::Key,lane,pos,2,std::string(1,c),c);
                pos+=2;
            }
        }
        if (!symbols) {
            key(Item::Shift,2,0,3,"Shift",0,shift);
            key(Item::Erase,2,17,3,"Del");
        }
        key(Item::Symbols,4,0,4,symbols ? "ABC" : "#+=",0,symbols);
        if (symbols) {
            key(Item::Key,4,4,2,"\\",'\\');
            key(Item::Key,4,6,2,"\x60",'\x60');
            key(Item::Key,4,8,4,"Space",' ');
            key(Item::Erase,4,12,4,"Del");
        } else {
            key(Item::Key,4,4,2,".",'.');
            key(Item::Key,4,6,8,"Space",' ');
            key(Item::Key,4,14,2,",",',');
        }
        if (!confirm.empty()) key(Item::Join,4,16,4,confirm,0,true);
    }
};
}
