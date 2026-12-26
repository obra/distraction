#include "folio.h"
#include "qrcodegen.h"
#include <algorithm>
#include <array>

namespace folio {
using namespace evener;
using namespace pocketboard;

void Canvas::fill(int x, int y, int w, int h) {
    for (int row=y; row<y+h && row<height; ++row)
        for (int col=x; col<x+w && col<width; ++col)
            if (row>=0 && col>=0) pixel(col,row,true);
}

static size_t after(std::string_view text, size_t i) {
    do ++i; while (i<text.size() && (text[i]&0xc0)==0x80);
    return i;
}

// Rasterize one line at a time. The driver owns the only full frame and
// maps logical coordinates to the panel's orientation and bit polarity.
void Canvas::text(const Face& face, int x, int baseline, std::string_view label, int w,
                  bool center, bool inverse, bool heavier) {
    static uint8_t scratch[69*64];
    w = std::min({width-x,w,552});
    if (w<=0 || label.empty()) return;
    const int stride = (w+7)/8, ascent = face.metrics().ascent;
    const int h = std::min<int>(face.metrics().line_height,64);
    std::fill_n(scratch,stride*h,0);
    plus_font::Surface1bpp line{scratch,sizeof(scratch),w,h,size_t(stride),true};
    size_t end = label.find('\n');
    if (end!=label.npos) label = label.substr(0,end);
    int used = plus_font::MeasureText(face,label.data(),label.size()).width;
    int left = center ? std::max(0,(w-used)/2) : 0;
    plus_font::DrawText(face,line,label.data(),label.size(),left,ascent);
    for (int r=0;r<h;++r) {
        int y = baseline-ascent+r;
        if (y<0 || y>=height) continue;
        for (int i=0;i<w;++i) if (scratch[r*stride+i/8] & (128>>(i%8))) {
            pixel(x+i,y,!inverse);
            if (heavier && i+1<w) pixel(x+i+1,y,!inverse);
        }
    }
}

void Canvas::heading(const std::string& label) {
    text(Serif(titleSize,true),18,49,label,width-36);
    fill(18,69,width-36,3);
    fill(18,77,width-36,1);
}

void Canvas::button(const Hit& hit, bool selected) {
    if (selected) fill(hit.x+2,hit.y+3,hit.w-4,hit.h-6);
    text(Sans(labelSize,true),hit.x+5,hit.y+hit.h/2+9,hit.label,hit.w-10,true,selected);
}

void Canvas::qr(const std::string& value) {
    constexpr int version = 14;
    static uint8_t tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(version)], bits[sizeof(tmp)];
    if (!qrcodegen_encodeText(value.c_str(),tmp,bits,qrcodegen_Ecc_MEDIUM,1,version,qrcodegen_Mask_AUTO,true)) {
        text(Sans(labelSize),18,220,"Sign-in link too long",width-36);
        return;
    }
    const int n = qrcodegen_getSize(bits), cell = std::min(width,500)/(n+8);
    const int left = (width-n*cell)/2;
    for (int y=0; y<n; ++y)
        for (int x=0; x<n; ++x) if (qrcodegen_getModule(bits,x,y))
            fill(left+x*cell,137+y*cell,cell,cell);
}

#if FREEINK_DEVICE_EEGO_A4
void Canvas::choice(const Hit& hit, bool selected) {
    button(hit,false);
    if (selected) {
        int w=std::min<int>(hit.w-16,12+plus_font::MeasureText(Sans(labelSize,true),hit.label.data(),hit.label.size()).width);
        fill(hit.x+(hit.w-w)/2,hit.y+hit.h-9,w,4);
    }
}

void Canvas::sheet(const books::Sheet& page, int first, int y, int rows) {
    if (!page.gray.empty()) grayPixels(page.gray.data(),first,y,rows);
    // Skip whole runs of white paper, including the margins of an image.
    for (int i=0;i<rows && first+i<page.height && y+i<height;++i) {
        auto row=page.ink.data()+(first+i)*page.stride;
        for (int x=0;x<width;x+=8) {
            unsigned ink=row[x/8];
            while (ink) {
                int bit=__builtin_ctz(ink);
                pixel(x+7-bit,y+i,true);
                ink&=ink-1;
            }
        }
    }
}
#endif

size_t Canvas::passage(const std::string& title, std::string_view content, const books::Format& f,
                       unsigned percent) {
    text(Sans(labelSize,true),18,39,title,width-124);
    text(Sans(labelSize),width-96,39,std::to_string(percent)+"%",82,true);
    fill(18,56,width-36,1);
    fill(18,54,(width-36)*int(std::min(100u,percent))/100,4);
    const auto& face = bodyFace(f.font,f.pixels());
    const int margin = 14+14*f.margin;
    const int advance = std::max<int>(face.metrics().line_height,f.pixels()+6)+f.leading*4;
    int y = 72;
    size_t at = 0;
    while (at<content.size()) {
        if (content[at]=='\n' || content[at]==' ') { ++at; continue; }
        bool paragraph = at && content[at-1]=='\n';
        if (paragraph) y += f.paragraph*f.pixels()/4;
        if (y+advance>height-86) break;
        int x = margin + (paragraph ? f.indent*f.pixels()*3/4 : 0);
        int limit = width-margin-x-1;
        size_t start = at, space = at;
        int used = 0;
        while (at<content.size() && content[at]!='\n') {
            size_t end = after(content,at);
            auto glyph = plus_font::MeasureText(face,content.data()+at,end-at);
            if (used+glyph.width>limit && at!=start) {
                if (space>start && content[at]!=' ') at = space;
                break;
            }
            if (content[at]==' ') space = at;
            used += glyph.width;
            at = end;
        }
        auto row = content.substr(start,at-start);
        const int baseline = y+face.metrics().ascent;
        int gaps = std::count(row.begin(),row.end(),' ');
        int extra = limit-plus_font::MeasureText(face,row.data(),row.size()).width;
        if (!f.justified || at==content.size() || content[at]=='\n' || extra>gaps*f.pixels()/3) gaps=0;
        while (gaps>0) {
            size_t end = row.find(' ')+1;
            int word = plus_font::MeasureText(face,row.data(),end).width;
            text(face,x,baseline,row.substr(0,end),word,false,false,f.heavier);
            int add = extra/gaps--;
            x += word+add;
            extra -= add;
            row.remove_prefix(end);
        }
        text(face,x,baseline,row,width-margin-x,false,false,f.heavier);
        y += advance;
    }
    return at;
}

void Keyboard::draw(Canvas& screen, const std::string& title, const std::string& value) {
    screen.heading(title);
    int top = screen.height-430;
    size_t start = value.size()>120 ? value.size()-120 : 0;
    std::vector<std::string_view> lines;
    while (start<value.size()) {
        size_t end=start;
        int w=0;
        while (end<value.size()) {
            size_t next = after(value,end);
            w += plus_font::MeasureText(Serif(textSize),value.data()+end,next-end).width;
            if (w>screen.width-48 || value[end]=='\n') break;
            end = next;
        }
        lines.emplace_back(value.data()+start,end-start);
        start = end+(end<value.size() && value[end]=='\n');
    }
    size_t shown = std::min<size_t>(lines.size(),(top-104)/42);
    for (size_t i=0;i<shown;++i) screen.text(Serif(textSize),18,126+i*42,lines[lines.size()-shown+i],screen.width-36);
    screen.fill(18,top-12,screen.width-36,2);
    hits.clear();
    const std::string letters = symbols ? "12345678\\`!@#$%^&*()-_=+[]{}<>/?:;.,'~|\""
                                        : "qwertyuiopasdfghjkl'zxcvbnm,.?1234567890";
    int w = (screen.width-12)/10;
    for (size_t i=0;i<letters.size();++i) {
        char ch=letters[i];
        if (capitals && ch>='a' && ch<='z') ch -= 'a'-'A';
        hits.push_back({6+int(i%10)*w,top+int(i/10)*80,w,78,std::string(1,ch)});
    }
    for (const auto& label : {capitals ? "abc" : "ABC",symbols ? "abc" : "#+","Space","Del","Done"}) {
        int i = hits.size()-40;
        hits.push_back({6+2*w*i,top+326,2*w,88,label});
    }
    for (size_t i=0;i<hits.size();++i) screen.button(hits[i],focus==i);
}

Edit Keyboard::press(const Canvas& screen, Input input, std::string& value, size_t limit) {
    if (hits.empty()) return Edit::Idle;
    if (input.key==Key::Back) return Edit::Cancel;
    if (input.key==Key::Tap) {
        auto it = std::find_if(hits.begin(),hits.end(),[&](const Hit& h){return h.contains(input);});
        if (it==hits.end()) return Edit::Idle;
        focus = it-hits.begin();
    } else if (input.key!=Key::Confirm) {
        size_t row = focus/10, n = row==4 ? 5 : 10;
        if (input.key==Key::Left) focus = 10*row+(focus%n+n-1)%n;
        else if (input.key==Key::Right) focus = 10*row+(focus%n+1)%n;
        else if (input.key==Key::Up || input.key==Key::Down) {
            size_t next = (row+(input.key==Key::Up ? 4 : 1))%5;
            int center = hits[focus].x+hits[focus].w/2;
            focus = 10*next+std::min<int>((center-6)/((screen.width-12)/10)/(next==4 ? 2 : 1),next==4 ? 4 : 9);
        } else return Edit::Idle;
        return Edit::Changed;
    }
    const auto& label=hits[focus].label;
    if (focus==40) capitals=!capitals;
    else if (focus==41) symbols=!symbols;
    else if (label=="Done") return Edit::Done;
    else if (label=="Del") {
        if (!value.empty()) {
            size_t end = value.size()-1;
            while (end && (value[end]&0xc0)==0x80) --end;
            value.resize(end);
        }
    } else if (value.size()<limit) value += label=="Space" ? " " : label;
    return Edit::Changed;
}
}
