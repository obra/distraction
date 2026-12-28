#pragma once
#include "typewriter.h"
#include "reader.h"

namespace evener {
// A private working copy. There is no send operation on this surface.
// A piece owns its letters. Spaces, paragraph breaks and the punctuation
// between words stay on the paper when the type moves.
struct Manuscript {
    enum Mode { Type, Words, Sentences };
    enum Result { Idle, Changed, Exit, Review };
    enum class Part { Key, Shift, Symbols, Pick, Flip, Insert, End, Erase, Join,
                      Tab, Piece, Proof, Blank, Prev, Next, Undo, Rewrite, Cut, Add, Clear, Back };
    struct Piece { size_t start,end; };
    struct Hit {
        Part part;
        int x,y,w,h,value;
        bool at(int u,int v) const { return u>=x && u<x+w && v>=y && v<y+h; }
    };
    static constexpr bool small=nav::compact;
    static constexpr int w=nav::width,h=books::Sheet::height,em=ui::em;
    static constexpr int head=Typewriter::top-12,foot=h-(small ? 154 : 209);
    static constexpr auto spaces=" \r\n\t";
    std::string text,fragment;
    std::vector<Piece> parts;
    std::vector<Hit> hits;
    std::vector<std::string> history;
    std::vector<int> pages;
    Typewriter keys;
    size_t limit=1024;
    Mode mode=Type;
    int lifted=-1,first=0,after=0;
    bool rewriting=false,adding=false,local=false;

    void open(std::string source,size_t bytes) {
        *this={};
        text=std::move(source);
        limit=bytes;
    }
    void excerpt(const Conversation& chat) {
        const auto& source=chat.messages.back().text;
        // A scratch copy is ephemeral and never becomes the session draft.
        size_t end=std::min(source.size(),size_t(1024));
        if (end<source.size()) end=Typewriter::previous(source,end+1);
        open(source.substr(0,end),1024);
        local=true;
        set(Words);
    }

    static bool stop(std::string_view token) {
        while (!token.empty() && std::string_view("\"')]}").find(token.back())!=token.npos)
            token.remove_suffix(1);
        if (token=="Dr." || token=="Mr." || token=="Ms." || token=="Mrs." ||
            token=="e.g." || token=="i.e.") return false;
        return token.ends_with('.') || token.ends_with('!') || token.ends_with('?') ||
               token.ends_with("。") || token.ends_with("！") || token.ends_with("？");
    }
    void set(Mode next) {
        mode=next;
        lifted=-1;
        rewriting=adding=false;
        keys={};
        parts.clear();
        pages.clear();
        first=after=0;
        if (mode==Type) return;
        auto start=text.find_first_not_of(spaces);
        for (auto i=start;i<text.size();) {
            auto end=std::min(text.find_first_of(spaces,i),text.size());
            auto at=text.find_first_not_of(spaces,end);
            if (mode==Words) {
                while (end>i+1 && std::string_view(",.:;!?").find(text[end-1])!=text.npos) --end;
                parts.push_back({i,end});
            } else if (at==text.npos || text.find('\n',end)<at || stop(std::string_view(text).substr(i,end-i))) {
                parts.push_back({start,end});
                start=at;
            }
            i=at;
        }
    }

    std::string piece(int n) const {
        auto [a,b]=parts[n];
        return text.substr(a,b-a);
    }
    void change(std::string value,int focus) {
        if (value!=text) {
            if (history.size()==4) history.erase(history.begin());
            history.push_back(std::move(text));
            text=std::move(value);
        }
        auto before=pages;
        int offset=first;
        set(mode);
        if (focus>=offset && offset<int(parts.size())) {
            pages=std::move(before);
            first=offset;
        }
    }
    void undo() {
        if (history.empty()) return;
        text=std::move(history.back());
        history.pop_back();
        set(mode);
    }
    void move(int from,int to) {
        if (from==to) { lifted=-1; return; }
        int a=std::min(from,to),b=std::max(from,to);
        std::string result=text.substr(0,parts[a].start);
        for (int i=a;i<=b;++i) {
            result+=piece(i==to ? from : i+(from<to ? 1 : -1));
            if (i<b) result.append(text,parts[i].end,parts[i+1].start-parts[i].end);
        }
        result.append(text,parts[b].end);
        change(std::move(result),to);
    }
    void cut(int n) {
        auto [a,b]=parts[n];
        auto end=std::min(text.find_first_of(spaces,b),text.size());
        // Cutting the final word of a sentence keeps its stop on the
        // previous word. A one-word sentence takes its own stop with it.
        size_t previous=n ? parts[n-1].end : 0;
        size_t gap=n ? text.find_first_of(spaces,previous) : 0;
        if (mode==Words && n && gap==previous && text.find('\n',previous)>=a &&
            b<end && std::string_view(".!?").find(text[b])!=std::string_view::npos) {
            a=previous;
        } else if (n+1<int(parts.size()) && text.find('\n',end)>=parts[n+1].start) {
            b=parts[n+1].start;
        } else {
            if (n) a=gap;
            b=end;
        }
        change(text.substr(0,a)+text.substr(b),n);
    }
    size_t room() const {
        if (!rewriting) return limit;
        return adding ? limit-text.size()-1 : limit-text.size()+parts[lifted].end-parts[lifted].start;
    }
    void apply() {
        if (fragment.find_first_not_of(spaces)==fragment.npos) return;
        auto [a,b]=parts[lifted];
        if (adding) {
            b=a;
            if (fragment.find_last_not_of(spaces)==fragment.size()-1) fragment+=' ';
        }
        if (text.size()-(b-a)+fragment.size()<=limit)
            change(text.substr(0,a)+fragment+text.substr(b),lifted);
    }
    Result step(int direction) {
        if (mode==Type || rewriting)
            return keys.step(rewriting ? fragment : text,direction) ? Changed : Idle;
        if (direction>0 && after<int(parts.size())) {
            pages.push_back(first);
            first=after;
        } else if (direction<0 && !pages.empty()) {
            first=pages.back();
            pages.pop_back();
        } else return Idle;
        return Changed;
    }
    Result back() {
        if (!rewriting) return Exit;
        rewriting=adding=false;
        return Changed;
    }
    Result touch(int x,int y,int releaseX=-1,int releaseY=-1) {
        for (auto& hit:hits) {
            if (!hit.at(x,y)) continue;
            auto [part,left,top,width,height,value]=hit;
            auto& input=rewriting ? fragment : text;
            if (releaseY>=0) {
                if (part==Part::Piece) {
                    for (auto& dest:hits) if (dest.part==part && dest.at(releaseX<0 ? x : releaseX,releaseY)) {
                        move(value,dest.value);
                        return Changed;
                    }
                } else if (keys.drag(input,room(),part,value,releaseX<0 ? 0 : releaseX-x,releaseY-y)) {
                    if (!rewriting) history.clear();
                    return Changed;
                }
                return Idle;
            }
            switch (part) {
            case Part::Back: return back();
            case Part::Join:
                if (!rewriting) return local ? Exit : Review;
                apply();
                break;
            case Part::Blank:
                change({},0);
                set(Type);
                break;
            case Part::Tab: set(Mode(value)); break;
            case Part::Piece:
                if (lifted<0) lifted=value;
                else move(lifted,value);
                break;
            case Part::Prev: return step(-1);
            case Part::Next: return step(1);
            case Part::Undo: undo(); break;
            case Part::Cut: cut(lifted); break;
            case Part::Clear: fragment.clear(); keys={}; break;
            case Part::Proof: lifted=value; [[fallthrough]];
            case Part::Add: case Part::Rewrite:
                adding=part==Part::Add;
                rewriting=true;
                fragment=adding ? "" : piece(lifted);
                keys={};
                break;
            default:
                if (!keys.apply(input,room(),part,value)) return Idle;
                if (!rewriting && (part==Part::Key || part==Part::Flip || part==Part::Erase)) history.clear();
            }
            return Changed;
        }
        return Idle;
    }

    static constexpr int proofHeight=small ? 144 : 259;

    // Print the passage as prose on a separate roller. Each printed
    // word leads back to the corresponding piece, even across a wrap.
    void proof(auto& panel) {
        constexpr int y=foot-proofHeight, rim=small ? 38 : 48, start=rim+14;
        constexpr int advance=books::sizes[1]+8;
        auto& font=Serif(books::sizes[1]);
        bool dark=panel.theme==Theme::SnowCrash;
        ui::plate(panel,8,y,w-16,proofHeight-9,15);
        if (!dark) ui::plate(panel,10,y+2,w-20,proofHeight-13,13,false);
        panel.fill(rim-2,y+3,w-2*rim+4,proofHeight-16);
        panel.fill(rim,y+6,w-2*rim,proofHeight-24,false);
        for (int side:{(rim+8)/2,w-(rim+8)/2}) {
            for (int row=y+16;row<foot-20;row+=13) {
                if (dark) panel.fill(side-7,row,14,4,false);
                else ui::lozenge(panel,side,row,4);
            }
        }
        int at=lifted>=0 ? lifted : first;
        // Fit at most one line of context so the selected word and
        // its edit target stay on the proof even after wide tokens.
        if (mode==Words && lifted>=0) {
            int room=w-2*start;
            while (at>0) {
                auto before=parts[at-1].start;
                auto end=text.find_first_of(spaces,before);
                if (text.find('\n',end)<parts[at].start) break;
                room-=nav::measure(font,text.substr(before,end-before))+10;
                if (room<0) break;
                --at;
            }
        }
        int x=start,line=y+14;
        for (auto i=parts[at].start;i<text.size();) {
            while (at+1<int(parts.size()) && i>=parts[at+1].start) ++at;
            size_t end=std::min(text.find_first_of(spaces,i),text.size());
            auto word=text.substr(i,end-i);
            int width=std::min(w-2*start,nav::measure(font,word));
            if (x!=start && x+width>w-start) {
                x=start;
                line+=advance;
            }
            if (line+advance>foot-11) break;
            if (lifted==at) panel.fill(x-4,line,width+8,advance);
            panel.text(font,x,line+books::sizes[1],word,width+2,false,lifted==at);
            hits.push_back({Part::Proof,x-4,line,width+8,advance,at});
            auto next=text.find_first_not_of(spaces,end);
            x+=width+10;
            if (text.find('\n',end)<next) { x=start; line+=advance; }
            i=next;
        }
    }

    void draw(auto& panel,const std::string& title) {
        hits.clear();
        auto target=[&](Part part,int x,int y,int width,int height,int value=0) {
            hits.push_back({part,x,y,width,height,value});
        };
        auto key=[&](Part part,int x,int y,int width,int height,const std::string& label,bool down=false,int value=0) {
            ui::key(panel,x,y,width,height,label,down);
            target(part,x,y,width,height,value);
        };
        nav::heading(panel,rewriting ? "Cancel" : local ? "Close" : "Back",
                     rewriting ? (adding ? "Insert before" : "Rewrite") : local ? "Scratch copy" : title);
        target(Part::Back,0,0,nav::parentWidth,nav::bar);
        const auto& bold=ui::title(panel.theme,em);
        int tab= head-nav::bar;
        if (rewriting) {
            panel.text(bold,16,nav::bar+tab/2+em/3,piece(lifted),w-nav::parentWidth-22);
            if (!fragment.empty()) key(Part::Clear,nav::cancelLeft,nav::bar,nav::parentWidth,tab,"Clear");
        } else {
            const char* labels[]={"Type","Words","Sentences"};
            for (int i=0;i<3;++i) key(Part::Tab,i*w/3,nav::bar,w/3,tab,labels[i],mode==i,i);
        }
        if (mode==Type || rewriting) {
            const auto& value=rewriting ? fragment : text;
            auto accept=rewriting ? (value.find_first_not_of(spaces)==value.npos ? "" : "Set") :
                        local ? "Done" : "Review";
            keys.draw<Part>(panel,value,room(),{},accept,target);
            return;
        }
        key(Part::Join,nav::cancelLeft,0,nav::parentWidth,nav::bar,local ? "Done" : "Review");
        constexpr int side=nav::inset,span=w-2*side;
        const auto& font=ui::title(panel.theme,books::sizes[0]);
        int x=side,y=head+12;
        constexpr int pitch=small ? 63 : 85;
        for (after=first;after<int(parts.size());++after) {
            auto label=piece(after);
            bool on=lifted==after;
            if (mode==Words) {
                auto end=parts[after].end;
                auto suffix=text.substr(end,text.find_first_of(spaces,end)-end);
                int punctuation=nav::measure(font,suffix);
                int width=std::clamp(nav::measure(font,label)+28,pitch,span);
                if (x>side && x+width+punctuation>w-side) { x=side; y+=pitch; }
                if (y+pitch>foot-proofHeight) break;
                ui::plate(panel,x,y,width-6,pitch-7,9);
                if (!on) ui::plate(panel,x+2,y+2,width-10,pitch-15,7,false);
                panel.text(font,x+7,y+pitch/2+em/3-5,label,width-20,true,on);
                target(Part::Piece,x,y,width,pitch,after);
                x+=width;
                if (punctuation) panel.text(font,x-4,y+pitch/2+em/3-5,suffix,punctuation+4);
                x+=punctuation;
            } else {
                auto rows=nav::wrap(label,font,span-100,3);
                int high=int(rows.size())*(books::sizes[0]+7)+34;
                if (y+high>foot-proofHeight) break;
                ui::plate(panel,side,y,span,high-8,10);
                if (!on) ui::plate(panel,side+2,y+2,span-4,high-16,8,false);
                ui::capsule(panel,side+8,y+high/2-25,42,42,!on);
                panel.text(bold,side+8,y+high/2+em/3-4,std::to_string(after+1),42,true,!on);
                for (int i=0;i<int(rows.size());++i)
                    panel.text(font,side+61,y+books::sizes[0]+8+i*(books::sizes[0]+7),
                               rows[i],span-99,false,on);
                for (int i=-1;i<=1;++i) panel.fill(w-side-29,y+high/2-4+i*8,16,3,!on);
                target(Part::Piece,side,y,span,high,after);
                y+=high;
            }
        }
        if (!parts.empty()) proof(panel);
        if (parts.empty()) panel.text(bold,side,(head+foot)/2,"Tap Type to start writing.",span,true);
        int controls=h-(small ? 79 : 104);
        int rail=controls-foot;
        if (!pages.empty()) key(Part::Prev,0,foot,w/5,rail,"Prev");
        if (after<int(parts.size())) key(Part::Next,4*w/5,foot,w/5,rail,"Next");
        if (lifted>=0) {
            panel.text(bold,w/5,foot+rail/2+em/3,"Tap a new position",3*w/5,true);
            if (!history.empty()) key(Part::Undo,0,controls,w/4,h-controls,"Undo");
            if (limit>text.size()+1) key(Part::Add,w/4,controls,w/4,h-controls,"Before");
            key(Part::Rewrite,w/2,controls,w/4,h-controls,"Rewrite",true);
            key(Part::Cut,3*w/4,controls,w/4,h-controls,"Cut");
        } else {
            if (!parts.empty()) panel.text(Sans(em),w/5,foot+rail/2+em/3,
                "Tap the proof to edit",3*w/5,true);
            int start=history.empty() ? 0 : w/4;
            int right=local && !start ? 3*w/4 : w;
            if (start) key(Part::Undo,0,controls,start,h-controls,"Undo");
            if (right<w) key(Part::Blank,right,controls,w-right,h-controls,"Blank");
            if (!parts.empty()) panel.text(Sans(em),start,controls+(h-controls)/2+em/3,
                "Lift a "+std::string(mode==Words ? "word" : "sentence")+" to move it",right-start,true);
        }
    }
};
}
