#include "screen.h"
#include "plus_touch.h"
#include "home.h"
#include "navigation.h"
#include "settings_ui.h"
#include "labels.h"
#include "sessions.h"
#include "edition_reader.h"
#include "books/navigator.h"
#include "books/finder.h"
#include "books/typography.h"
#include "typefaces.h"
#include "qrcodegen.h"
#include <algorithm>
#include <ctime>
#include <cstring>
#include <cstdlib>

namespace evener {
namespace {
constexpr char fallback = 32;

int textMargin(const books::Format& f) {
    constexpr int margins[] = {20,36,58};
    return margins[f.margin];
}

const plus_font::Font& readingFace(const plus_font::Font& standard, Style style, char mask,
                                   bool small = false, const books::Format* f = nullptr,
                                   bool edge = false) {
    if (mask & fallback) return standard;
    if (style == Style::Code || (mask & InlineCode))
        return edge ? (f && f->darkEdges() ? DarkMono() : EdgeMono()) : Mono();
    if (f) {
        bool bold = style == Style::Heading || (mask & Strong);
        int pixels = f->pixels();
        if (style == Style::Heading) pixels = pixels<35 ? 35 : pixels==35 ? 42 : 49;
        bool italic = style == Style::Quote || (mask & Emphasis);
        if (!edge) return bodyFace(f->font,pixels,bold,italic);
        bool dark = f->darkEdges();
        if (f->font=="Literata") return (dark ? DarkLiterata : EdgeLiterata)(pixels);
        if (f->font=="Atkinson") return (dark ? DarkAtkinson : EdgeAtkinson)(pixels);
        if (f->font=="Grotesk") return (dark ? DarkSans : EdgeSans)(pixels,bold);
        return (dark ? DarkSerif : EdgeSerif)(pixels,bold,italic);
    }
    if (style == Style::Heading || (mask & Strong)) return small ? SmallBold() : Bold();
    if (mask & Emphasis) return small ? SmallItalic() : Italic();
    return small ? SmallBook() : Book();
}

// A toolbar covers both the monochrome glyphs and their antialiased edges.
void keepRows(uint8_t* plane, int first, int end) {
    std::memset(plane,0,Screen::stride*first);
    std::memset(plane+end*Screen::stride,0,(Screen::height-end)*Screen::stride);
}

struct Panel {
    const plus_font::Font& font;
    uint8_t* pixels;
    std::vector<Button>& controls;
    bool night;
    Theme theme=Theme::SnowCrash;
    std::vector<uint8_t>& edges;
    bool monoOnly = false;

    bool prepareEdges() {
        if (monoOnly) return false;
        if (edges.empty()) {
            try {
                edges.resize(Screen::bytes);
            } catch (const std::bad_alloc&) {
                // The monochrome plane is complete. Avoid retrying for every word.
                monoOnly = true;
                return false;
            }
        }
        return true;
    }

    // Invert pictures and scan codes once here to cancel the final page
    // inversion. Preserve their exact edges, even in a shared byte.
    void keepContrast(int x, int y, int w, int h) {
        if (!night) return;
        int left = std::max(x,0), right = std::min(x+w,Screen::width);
        for (int row=std::max(0,y); row<std::min(y+h,Screen::height); ++row) {
            auto dst = pixels+row*Screen::stride;
            for (int col=left; col<right;) {
                int count = std::min(8-col%8,right-col);
                dst[col/8] ^= (0xff >> (8-count)) << (8-col%8-count);
                col += count;
            }
        }
    }

    void sheet(const books::Sheet& page, int from=0, int to=0, int height=Screen::height) {
        static_assert(Screen::bytes == books::Sheet::stride*books::Sheet::height);
        std::memcpy(pixels+to*Screen::stride,page.ink.data()+from*Screen::stride,height*Screen::stride);
        if (!page.gray.empty() && prepareEdges())
            std::memcpy(edges.data()+to*Screen::stride,page.gray.data()+from*Screen::stride,height*Screen::stride);
        else if (!edges.empty())
            std::memset(edges.data()+to*Screen::stride,0,height*Screen::stride);
        if (night) for (auto& rect : page.pictures) {
            int top = std::max(rect.top,from), bottom = std::min(rect.bottom,from+height);
            if (bottom>top) keepContrast(rect.left,to+top-from,rect.right-rect.left,bottom-top);
        }
    }

    void fill(int x, int y, int w, int h, bool ink=true) {
        const int bottom = std::min(Screen::height,y+h), right = std::min(Screen::width,x+w);
        for (int row = std::max(0,y); row < bottom; ++row)
            for (int col = std::max(0,x); col < right; ++col) {
                auto& byte = pixels[row * Screen::stride + col / 8];
                uint8_t bit = 0x80 >> (col % 8);
                if (!edges.empty()) edges[row*Screen::stride+col/8] &= ~bit;
                if (ink) byte |= bit;
                else byte &= ~bit;
            }
    }

    void picture(const InkImage& image, int width, int height, int y) {
        const int stride = (image.width+7)/8;
        int x = (Screen::width-width)/2;
        if (x<0 || y<0 || y+height>Screen::height ||
            image.bits.size()!=size_t(stride*image.height)) return;
        for (int row=0; row<height; ++row) {
            auto src = image.bits.data()+(row*image.height/height)*stride;
            auto dst = pixels+(row+y)*Screen::stride;
            for (int i=0; i<width; ++i) {
                int bit = i*image.width/width;
                if (src[bit/8] & (128>>(bit%8))) dst[(x+i)/8] |= 128>>((x+i)%8);
            }
        }
        keepContrast(x,y,width,height);
    }

    void type(const plus_font::Font& face, int x, int baseline, std::string value, int width = 612,
              bool center = false, bool black = true) {
        const auto& font = plus_font::MeasureText(face, value.data(), value.size()).missing_glyphs ? this->font : face;
        auto measure = [&] { return plus_font::MeasureText(font, value.data(), value.size()).width; };
        if (measure() > width) value = shorten(font,value,width);
        if (center) x += (width - measure()) / 2;
        plus_font::Surface1bpp surface{pixels, Screen::bytes, Screen::width, Screen::height, Screen::stride, true};
        plus_font::DrawText(font, surface, value.data(), value.size(), x, baseline, black);
    }

    void text(const plus_font::Font& face, int x, int y, const std::string& value, int w, bool center=false, bool inverse=false) {
        type(face,x,y,value,w,center,!inverse);
    }

    void parent(Action action, const std::string& title) {
        nav::parent(*this,title);
        controls.push_back({0,0,nav::parentWidth,nav::bar,action,{}});
    }

    void text(int x, int baseline, const std::string& value, int width = 612, bool center = false,
              bool black = true) {
        type(font, x, baseline, value, width, center, black);
    }

    void transcript(int x, int y, const Line& line, bool small = false, const Section* story = nullptr,
                    const books::Format* f = nullptr, int extra = 0) {
        if (line.style == Style::Rule) {
            fill(x, y-11, (f ? Screen::width-textMargin(*f) : 648)-x, 2);
            return;
        }
        int gaps = extra ? std::count(line.text.begin(),line.text.end(),' ') : 0;
        for (size_t start = 0; start < line.text.size();) {
            char mask = line.marks.empty() ? 0 : line.marks[start];
            size_t end = line.marks.empty() ? line.text.size() : line.marks.find_first_not_of(mask, start);
            if (end == std::string::npos) end = line.text.size();
            size_t member = std::string::npos;
            if (story && (mask & Link)) {
                for (const auto& cite : line.citations) {
                    if (cite.begin > start) end = std::min(end,cite.begin);
                    if (cite.begin > start || cite.end <= start) continue;
                    end = std::min(end,cite.end);
                    auto it = std::find(story->sources.begin(),story->sources.end(),cite.id);
                    if (it != story->sources.end()) member = it-story->sources.begin();
                }
            }
            if (gaps) {
                auto space = line.text.find(' ',start);
                if (space < end) end = space+1;
            }
            const auto& face = readingFace(font, line.style, mask, small, f);
            auto run = line.text.substr(start, end-start);
            int width = plus_font::MeasureText(face, run.data(), run.size()).width;
            bool code = mask & InlineCode;
            if (code) fill(x, y-29, width, 36);
            const plus_font::Font* edge = nullptr;
            if (f && f->smooth && !code && !(mask & fallback) && prepareEdges() &&
                !plus_font::MeasureText(face,run.data(),run.size()).missing_glyphs)
                edge = &readingFace(font,line.style,mask,small,f,true);
            auto strike = [&](int column,int baseline) {
                type(face,column,baseline,run,width,false,!code);
                if (!edge) return;
                plus_font::Surface1bpp plane{edges.data(),Screen::bytes,Screen::width,Screen::height,Screen::stride,true};
                plus_font::DrawText(*edge,plane,run.data(),run.size(),column,baseline,true);
            };
            strike(x,y);
            if (f && !code) {
                // The single-weight faces use a second strike for emphasis.
                bool strong = line.style == Style::Heading || (mask & Strong);
                if (f->thicken() || (strong && face.spec().weight < 600)) strike(x+1,y);
                if (f->thicken() && strong && face.spec().weight < 600) strike(x,y+1);
            }
            if (gaps && line.text[end-1]==' ') {
                int add = extra/gaps--;
                width += add;
                extra -= add;
            }
            if ((mask & Link) && (!story || member < story->credits.size())) fill(x, y+7, width, 2);
            if (member != std::string::npos && member < story->credits.size()) {
                int above = f ? f->pixels()-3 : 29;
                controls.push_back({x,y-above,width,above+10,Action::News,{}});
                controls.back().news = {News::Citation,member};
            }
            if (mask & Strike) fill(x, y-10, width, 2);
            x += width;
            start = end;
        }
    }

    void draftWords(const Line& row, int baseline, const std::string& value, size_t offset, size_t selected) {
        // Only complete words are editable. Touch ranges use original UTF-8 byte indices.
        constexpr std::string_view spaces = " \t\r\n";
        int x = 36;
        for (size_t at = 0; at < row.text.size();) {
            const bool space = spaces.find(row.text[at]) != spaces.npos;
            size_t end = space ? at+1 : std::min(row.text.find_first_of(spaces, at), row.text.size());
            size_t start = offset+at;
            int left = x;
            while (at < end) {
                char mask = row.marks.empty() ? 0 : row.marks[at];
                auto next = row.marks.empty() ? end : std::min(end, row.marks.find_first_not_of(mask, at));
                x += plus_font::MeasureText(readingFace(font, row.style, mask), row.text.data()+at, next-at).width;
                at = next;
            }
            if (space) continue;
            if (start && spaces.find(value[start-1]) == spaces.npos) continue;
            if (offset+end < value.size() && spaces.find(value[offset+end]) == spaces.npos) continue;
            controls.push_back({left,baseline-32,x-left,44,Action::SelectWord,{},false,Operation::None,start});
            if (selected == start) fill(left, baseline+9, x-left, 3);
        }
    }

    void button(Action action, std::string label, int x, int y, int w, int h = 86, bool solid = false) {
        if (solid) {
            fill(x, y, w, h);
        } else {
            fill(x, y, w, 2);
            fill(x, y + h - 2, w, 2);
            fill(x, y, 2, h);
            fill(x + w - 2, y, 2, h);
        }
        text(x + 4, y + h / 2 + 11, label, w - 8, true, !solid);
        controls.push_back({x, y, w, h, action, action == Action::Key ? label : ""});
    }

    void command(Operation op, const std::string& label, int x, int y, int w, bool solid = false) {
        button(Action::Reader, label, x, y, w, 82, solid);
        controls.back().op = op;
    }

    void link(Operation op, const std::string& label, int x, int y, int w, bool solid = false) {
        if (solid) fill(x, y+5, w, 68);
        type(Label(), x+6, y+48, label, w-12, true, !solid);
        controls.push_back({x,y,w,80,Action::Reader,{},false,op});
    }

    void heading(const Session& session) {
        type(Label(), 36, 122, session.project);
        type(Title(), 34, 180, session.title);
    }

    void login(const std::string& url, bool desktop) {
        bool trusted = url.starts_with("https://login.tailscale.com/");
#ifndef ESP_PLATFORM
        constexpr std::string_view prefix = "http://127.0.0.1:";
        auto path = url.find("/auth/");
        if (desktop && url.starts_with(prefix) && path != std::string::npos && path > prefix.size() &&
            url.find_first_not_of("0123456789", prefix.size()) == path &&
            url.find_first_not_of("0123456789abcdef", path+6) == std::string::npos) trusted = true;
#endif
        if (!trusted) {
            text(36, 528, "Unable to show sign-in code.");
            return;
        }
        code(url);
        text(36, 977, desktop ? "Local test network on this Mac" : "Scan with your phone to sign in.", 612, true);
    }

    void code(const std::string& url) {
        constexpr int version = 12;
        uint8_t scratch[qrcodegen_BUFFER_LEN_FOR_VERSION(version)];
        uint8_t qr[sizeof(scratch)];
        if (!qrcodegen_encodeText(url.c_str(), scratch, qr, qrcodegen_Ecc_MEDIUM, 1, version,
                                  qrcodegen_Mask_AUTO, true)) {
            text(36, 528, "Unable to show sign-in code.");
            return;
        }
        const int size = qrcodegen_getSize(qr);
        const int scale = 504 / (size + 8);
        const int left = (Screen::width - size * scale) / 2;
        const int top = 681 - size * scale / 2;
        for (int y = 0; y < size; ++y)
            for (int x = 0; x < size; ++x)
                if (qrcodegen_getModule(qr, x, y)) fill(left + x * scale, top + y * scale, scale, scale);
        keepContrast(left-4*scale,top-4*scale,(size+8)*scale,(size+8)*scale);
    }
};

constexpr size_t linesPerPage = 18;

void wrap(const plus_font::Font& font, const std::string& text, std::vector<Line>& lines,
          Style style = Style::Body, std::string marks = {}, bool article = false,
          bool small = false, const std::vector<Citation>* citations = nullptr, EditionLayout* layout = nullptr,
          bool plain = false) {
    const auto* f = layout ? &layout->format : nullptr;
    const int margin = f ? textMargin(*f) : 0;
    const bool indent = f && style == Style::Body && !lines.empty() && lines.back().style == Style::Body;
    const size_t base = layout && !lines.empty() ? layout->positions.back().offset+lines.back().text.size()+1 : 0;
    if (plain) {
        layout->bodyStart = base;
        auto estimate = std::count(text.begin(),text.end(),'\n')+text.size()/32;
        layout->positions.reserve(lines.size()+std::min(text.size()/2,estimate)+1);
    }
    for (size_t start = 0; start < text.size();) {
        int width = 0, spaceWidth = 0;
        int x = margin;
        if (f && (style==Style::Quote || style==Style::Indent)) x += 32;
        bool first = !start || text[start-1]=='\n';
        if (first && (indent || (f && start && style==Style::Body)))
            x += f->indent==2 ? f->pixels()*3/2 : f->indent*f->pixels();
        int limit = f ? Screen::width-x-margin-2 : small ? 640 : style==Style::Body ? 606 : 566;
        size_t at = start, space = start;
        while (at < text.size() && text[at] != '\n') {
            size_t end = at + 1;
            while (end < text.size() && (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80) ++end;
            char mask = marks.empty() ? 0 : marks[at];
            const auto& face = article ? readingFace(font, style, mask, small, f) : font;
            auto glyph = plus_font::MeasureText(face, text.data()+at, end-at);
            if (article && glyph.missing_glyphs) {
                if (marks.empty()) marks.resize(text.size());
                std::fill(marks.begin()+at, marks.begin()+end, mask | fallback);
                glyph = plus_font::MeasureText(font, text.data()+at, end-at);
            }
            if ((width+glyph.width > limit || (plain && end-start>UINT16_MAX)) && at > start) {
                if (space > start && (!layout || text[at]!=' ')) {
                    at = space;
                    width = spaceWidth;
                }
                break;
            }
            if (text[at] == ' ') {
                space = end;
                spaceWidth = width;
            }
            width += glyph.width;
            at = end;
        }
        size_t last = at;
        if (layout) {
            while (last>start && text[last-1]==' ') --last;
            while (at<text.size() && text[at]==' ') ++at;
            if (last == start) {
                start = at + (at<text.size() && text[at]=='\n');
                continue;
            }
            size_t offset = base+start;
            int extra = 0;
            if (f->justified && style==Style::Body && at<text.size() && text[at]!='\n') {
                int gaps = std::count(text.begin()+start,text.begin()+last,' ');
                if (gaps && limit-width <= gaps*f->pixels()/3) extra = limit-width;
            }
            // Use the gap until pagination assigns the final baseline.
            int gap = first ? f->paragraph*f->pixels()/4 : 0;
            if (!lines.empty() && lines.back().style==Style::Heading && !start) gap = std::max(gap,12);
            layout->positions.emplace_back(offset,x,gap,extra,last-start);
            if (plain) {
                start = at + (at<text.size() && text[at]=='\n');
                continue;
            }
        }
        lines.push_back({text.substr(start, last-start), style,
                         marks.empty() ? std::string{} : std::string(marks.substr(start, last-start))});
        if (citations) for (const auto& cite : *citations) {
            if (cite.begin < last && cite.end > start)
                lines.back().citations.push_back({std::max(start,cite.begin)-start,std::min(last,cite.end)-start,cite.id});
        }
        if (style == Style::Bullet) style = Style::Indent;
        start = at + (at < text.size() && text[at] == '\n');
    }
    if (plain) layout->bodyMarks = std::move(marks);
}

void markdown(const plus_font::Font& font, const Message& item, std::vector<Line>& lines) {
    if (lines.size() % linesPerPage == linesPerPage-1) lines.push_back({});
    lines.push_back({item.user ? "YOU" : "AGENT", item.user ? Style::You : Style::Agent});
    std::vector<Line> blocks;
    if (parseMarkdown(item.text, blocks)) {
        for (const auto& block : blocks) {
            if (block.style == Style::Rule) lines.push_back(block);
            else wrap(font, block.text, lines, block.style, block.marks, true);
        }
        return;
    }
    // Keep the source readable when the parser cannot fit a message.
    bool code = false;
    for (size_t at = 0; at < item.text.size();) {
        auto end = item.text.find('\n', at);
        auto value = item.text.substr(at, end-at);
        at += value.size()+1;
        if (value.starts_with("```")) {
            code = !code;
            continue;
        }
        Style style = code ? Style::Code : Style::Body;
        if (!code) {
            auto level = value.find_first_not_of('#');
            if (level && level <= 6 && value[level] == ' ') {
                style = Style::Heading;
                value.erase(0, level+1);
            } else if (value.starts_with("> ")) {
                style = Style::Quote;
                value.erase(0, 2);
            } else if (value.starts_with("- ") || value.starts_with("* ")) {
                style = Style::Bullet;
                value.erase(0, 2);
            }
        }
        if (value.empty()) lines.push_back({"", style});
        else wrap(font, value, lines, style, {}, true);
    }
}

void composer(Panel& panel, const DraftView& ui, const Reading& view, size_t* page = nullptr,
              size_t selected = std::string::npos) {
    const auto& chat = *view.conversation;
    panel.heading(chat.session);
    if (chat.starting()) {
        panel.type(Label(), 36, 221, chat.target.source + "   " + chat.target.cwd);
        panel.type(Label(), 36, 264, chat.target.model.empty() ? "Hub default" :
                   chat.target.provider + " / " + chat.target.model);
    }
    const auto& messages = chat.messages;
    if (!messages.empty()) {
        auto excerpt = messages.back().text;
        auto start = excerpt.find_last_not_of(" \n\r\t");
        if (start != excerpt.npos) {
            auto paragraph = excerpt.rfind('\n', start);
            if (paragraph != excerpt.npos) excerpt.erase(0, paragraph+1);
            panel.fill(36, 215, 4, 39);
            panel.type(Italic(), 57, 244, excerpt, 587);
        }
    }
    panel.fill(36, 289, 612, 3);
    panel.type(Label(), 36, 336, ui.recording ? "Listening" : ui.finishing ? "Transcribing" :
               ui.uncertain ? "Delivery unconfirmed" : ui.sending ? "Sending" : "Draft", 339);
    if (page && !ui.sending && !ui.uncertain && !ui.retryAudio)
        panel.button(Action::Arrange,"Arrange",422,296,226,62);
    else panel.type(Label(), 394, 336, page ? "Via Hub" : ui.cloud ? "LunaRoute" : "On this Mac", 254, true);
    std::vector<Line> rows;
    auto value = ui.draft;
    if (!page) value.insert(ui.cursor, ui.caption + (ui.sending || ui.uncertain ? "" : "|"));
    wrap(panel.font, value, rows, Style::Body, {}, true);
    size_t focus = 0, bytes = 0;
    while (focus+1 < rows.size() && bytes+rows[focus].text.size() <= ui.cursor+ui.caption.size()) {
        bytes += rows[focus++].text.size();
        if (bytes < value.size() && value[bytes] == '\n') ++bytes;
    }
    size_t first = focus < 12 ? 0 : focus-11;
    if (page) {
        *page = std::min(*page, (first+11)/12);
        if (first > 12 * *page) panel.button(Action::DraftEarlier, "Earlier", 36, 924, 178, 64);
        if (*page) panel.button(Action::DraftLater, "Later", 470, 924, 178, 64);
        first -= std::min(first, 12 * *page);
    }
    size_t offset = 0;
    for (size_t i = 0; i < rows.size() && i < first+12; ++i) {
        const auto& row = rows[i];
        if (i >= first) {
            int baseline = 405+44*(i-first);
            panel.transcript(36, baseline, row);
            if (page && !ui.sending && !ui.uncertain && !ui.retryAudio)
                panel.draftWords(row, baseline, value, offset, selected);
        }
        offset += row.text.size();
        if (offset < value.size() && value[offset] == '\n') ++offset;
    }
    panel.fill(36, 913, 612, 2);
    const char* submit = ui.uncertain ? "Retry" : chat.starting() ? "Start" : view.active ? "Queue" : "Send";
    bool correcting = selected != std::string::npos;
    panel.type(Label(), 36, page ? 1031 : 982,
               correcting ? "Hold AI to replace. Tap again to cancel." : ui.message, 612, true);
    if (ui.sending) return;
    if (page && ui.retryAudio) {
        panel.controls.clear();
        panel.button(Action::DropAudio, "Drop take", 36, 1078, 279, 82);
        panel.button(Action::RetryAudio, "Retry take", 339, 1078, 309, 82, true);
        return;
    }
    if (page) {
        if (!ui.uncertain && !ui.draft.empty() && !correcting && !*page)
            panel.button(Action::UndoWord, "Undo word", 223, 924, 238, 64);
        panel.button(Action::CloseDraft, ui.draft.empty() ? "Back" : "Discard", 36, 1078, 164, 82);
        if (!ui.draft.empty()) panel.button(Action::KeepDraft, "Keep draft", 213, 1078, 221, 82);
        if (!*page && !ui.draft.empty() && !correcting)
            panel.button(Action::Send, submit, 448, 1078, 200, 82, true);
        return;
    }
    if (ui.recording || ui.finishing) {
        panel.button(Action::CancelAudio, "Cancel voice", 36, 1078, 253, 82);
        panel.text(300, 1129, ui.recording ? "Release to review" : "Waiting for Hub", 348, true);
        return;
    }
    panel.button(Action::CloseDraft, "Back", 36, 1078, 134, 82);
    if (!ui.uncertain) panel.button(Action::Talk, "Hold to talk", 180, 1078, 264, 82);
    if (ui.uncertain || ui.draft.find_first_not_of(" \n\r\t") != std::string::npos)
        panel.button(Action::Send, submit, 454, 1078, 194, 82, true);
}

void setting(Panel& panel, Action action, const std::string& title, int x, int y, int w,
             std::string value = {}, bool selected = false) {
    if (action==Action::EditionMenu || action==Action::SessionMenu) ui::key(panel,x,y,w,78,title);
    else nav::choice(panel,x,y,w,78,title,selected);
    panel.controls.push_back({x,y,w,78,action,std::move(value)});
}

Button destination(const Shortcut& link,int x,int y,int w,int h) {
    auto to=link.to;
    Button hit{x,y,w,h,Action::None,{}};
    switch (to) {
    case Destination::Books: hit.action=Action::Books; break;
    case Destination::Edition: hit.action=Action::Edition; break;
    case Destination::Evener: hit.action=Action::Evener; break;
    case Destination::Library: hit.action=Action::Book; hit.book={books::Op::Shelf}; break;
    case Destination::Sections: hit.action=Action::News; hit.news={News::Topics}; break;
    case Destination::Projects: hit.action=Action::Reader; hit.op=Operation::Projects; break;
    case Destination::Live: hit.action=Action::Reader; hit.op=Operation::Live; break;
    case Destination::Settings: hit.action=Action::Settings; break;
    case Destination::Receive: hit.action=Action::Book; hit.book={books::Op::Receive}; break;
    case Destination::Sleep: hit.action=Action::Standby; break;
    }
    if (link.news.action!=News::None) {
        hit.action=Action::News;
        hit.news=link.news;
    }
    if (link.op!=Operation::None) {
        hit.action=Action::Reader;
        hit.op=link.op;
        hit.value=link.ref;
    }
    return hit;
}

void home(Panel& p, const Snapshot& state) {
    Home::RecentBook book;
    if (state.books) book.remember(*state.books);
    if (state.incoming && state.incoming->active)
        book.title = "Receiving   /   "+std::to_string(state.incoming->percent)+"%";
    else if (state.incoming && state.incoming->saved && book.title.empty())
        book.title = "Received   /   "+state.incoming->file;
    std::string status = state.tailnet.stage == Stage::Online ? "Online" : "Offline";
    if (state.battery >= 0) status += "   "+std::to_string(state.battery)+"%";
    Home page{state.books ? &book : nullptr,state.issue.get(),state.reading.get(),status,{},state.readOnly,
              state.books && state.books->sheet && state.books->mode!=books::Mode::Shelf};
    page.render([&](auto& face,int x,int y,const auto& text,int w){ p.type(face,x,y,text,w); },
                p,
                [&](Destination to,int x,int y,int w,int h) {
        p.controls.push_back(destination({to},x,y,w,h));
    });
}

void typography(Panel& p, const books::Format& f, bool edition, books::Drawer drawer, bool immersive, bool fontReady = true) {
    using books::Bounds;
    using books::Op;
    p.type(ui::title(p.theme,42),30,67,edition ? "Edition" : "Books",206);
    ui::rule(p,30,106,624);
    if (!fontReady) p.type(Label(),30,books::Typography::lip(drawer)-20,"Source Serif is filling in for this section.",624,true);
    auto label = [&](Bounds b, const char* name) {
        p.type(ui::title(p.theme,ui::em),b.x,b.y+b.h/2+10,name,b.w);
    };
    auto choice = [&](Op op, size_t index, Bounds b, const std::string& title, bool selected) {
        if (!title.empty()) {
            if (op == Op::Read || (op==Op::Page && (drawer==books::Drawer::Quick || b.y<nav::bar))) ui::key(p,b.x,b.y,b.w,b.h,title);
            else nav::choice(p,b.x,b.y,b.w-(op==Op::Fonts ? 32 : 0),b.h,title,selected);
        }
        bool local = edition || op == Op::Page;
        p.controls.push_back({b.x,b.y,b.w,b.h,local ? Action::Typography : Action::Book,{}});
        p.controls.back().book = {op,index};
    };
    books::Typography::draw(p,f,edition,drawer,immersive,label,choice,edition ? textMargin(f) : f.sideInset());
}

void bookPage(Panel& p, const books::View& view, const Snapshot& state, books::Drawer drawer, bool fromHome, nav::Bars bars) {
    using books::Op;
    using books::Mode;
    auto area = [&](Op op, int x, int y, int w, int h, size_t index = 0) {
        p.controls.push_back({x,y,w,h,Action::Book,{}});
        p.controls.back().book = {op,index};
    };
    auto link = [&](Op op, const std::string& title, int x, int y, int w, bool selected = false, size_t index = 0) {
        if (selected) p.fill(x,y+4,w,72);
        p.type(Sans(books::sizes[3],true),x+4,y+49,title,w-8,true,!selected);
        area(op,x,y,w,80,index);
    };
    auto number = [](size_t i, size_t count) {
        return std::to_string(i+1)+"  /  "+std::to_string(count);
    };
    if (view.mode == Mode::Receive) {
        auto& t = state.incoming;
        nav::heading(p,fromHome ? "Home" : "Library","Receive files");
        if (fromHome) p.controls.push_back({0,0,nav::parentWidth,nav::bar,Action::Home,{}});
        else area(Op::Shelf,0,0,nav::parentWidth,nav::bar);
        p.type(Title(),34,183,"Taildrop");
        if (state.readOnly) {
            p.type(Book(),36,309,"Available on the physical reader");
            return;
        }
        if (!state.taildrop || !t) {
            p.type(Bold(),36,309,!state.taildrop ? "Receiving is off" : "Waiting for Tailscale");
            p.type(Book(),36,380,!state.taildrop ? "Turn on Taildrop in Settings." : "Check Wi-Fi and your card.");
        } else if (t->active) {
            p.type(Bold(),36,309,"Receiving   /   "+std::to_string(t->percent)+"%");
            p.type(Book(),36,380,t->file);
            p.fill(36,455,612,1);
            p.fill(36,451,int(612*t->percent/100),9);
        } else {
            auto saved = std::to_string(t->saved)+(t->saved == 1 ? " file saved" : " files saved");
            p.type(Bold(),36,309,!t->error.empty() ? "Transfer stopped" : t->saved ? saved : "Ready to receive");
            p.type(Book(),36,380,!t->error.empty() ? t->error : t->saved ? t->file : "Use your Mac or phone to share.");
        }
        p.fill(36,540,612,2);
        p.type(Label(),36,604,"FROM YOUR MAC OR PHONE");
        p.type(Book(),36,678,"Share  >  Tailscale");
        if (t && state.taildrop) {
            p.type(Bold(),36,751,t->device.empty() ? t->address : t->device);
            if (!t->device.empty()) p.type(Label(),36,800,t->address);
        }
        p.type(Book(),36,894,"Keep reading while files arrive.");
        p.type(Label(),36,970,"EPUBs go to Library. Fonts go to Typeface.");
        return;
    }
    if (view.mode == Mode::Illustration && view.sheet) {
        p.sheet(*view.sheet);
        area(Op::Read,0,0,684,1216);
        return;
    }
    if (view.mode == Mode::Reading && view.sheet) {
        using Page = books::ReadingPage;
        nav::VisibleRows rows{bars.first(Page::header),bars.end(Page::footer)};
        if (state.immersive && !bars.hidden()) rows.trim(*view.sheet);
        auto [first,end] = rows;
        p.sheet(*view.sheet,first,first,end-first);
        using books::Bounds;
        auto label = [&](Bounds b, const std::string& name, bool strong) {
            p.type(Sans(books::sizes[3],strong),b.x+4,b.y+b.h/2+10,name,b.w-8,true);
        };
        auto target = [&](Bounds b, Op op, size_t index) { area(op,b.x,b.y,b.w,b.h,index); };
        Page::draw(p,view,view.error,first,end,label,target);
        if (!bars.footer) return;
        auto b = Page::number;
        if (!state.readOnly) p.controls.push_back({b.x,b.y,b.w,b.h,Action::CleanScreen,{}});
        return;
    }
    if (view.opening) {
        p.type(Title(),36,586,"Opening library...",612,true);
        return;
    }
    if (view.mode == Mode::Type) {
        if (view.sheet) books::Typography::preview(p,*view.sheet,view.previewTop,!view.fontReady,drawer,view.format);
        typography(p,view.format,false,drawer,state.immersive,view.fontReady);
        return;
    }
    if (view.mode==Mode::Contents) {
        books::PageImages::contents(p,view,area);
        return;
    }
    bool shelf = view.mode == Mode::Shelf;
    if (shelf && view.index.active) return books::Finder::catalog(p,view,area);
    if ((shelf && view.folder.empty()) || view.mode==Mode::Menu) p.parent(Action::Home,"Home");
    else {
        nav::parent(p,shelf ? "Up" : view.mode==Mode::Fonts ? "Type" : "Book");
        area(shelf ? Op::Parent : view.mode==Mode::Fonts ? Op::Type : Op::Read,0,0,nav::parentWidth,nav::bar);
    }
    if (view.mode==Mode::Menu && !view.held.empty()) {
        ui::key(p,nav::parentWidth,0,512-nav::parentWidth,nav::bar,"End swap");
        area(Op::Release,nav::parentWidth,0,512-nav::parentWidth,nav::bar);
    } else p.type(ui::title(p.theme,35),nav::parentWidth,52,"Books",nav::width-2*nav::parentWidth,true);
    if (shelf && view.card) books::Finder::entrance(p,area);
    else if (shelf && !state.readOnly) link(Op::Refresh,"Rescan",512,0,155);
    else if (view.mode==Mode::Menu) {
        ui::key(p,512,0,155,nav::bar,"Close");
        area(Op::Read,512,0,155,nav::bar);
    }
    ui::rule(p,nav::inset,nav::bar-4,nav::width-2*nav::inset);
    if (view.mode == Mode::Menu) {
        p.type(Label(),36,166,"NOW READING",260);
        p.type(Label(),316,166,std::to_string(view.bookProgress()/100)+"% of book",332,true);
        p.type(Title(),34,244,view.title);
        p.type(Italic(),36,298,view.author);
        p.type(Book(),36,384,view.chapter,612);
        p.fill(36,422,612,2);
        int y = 424;
        books::menuItems(view,[&](Op op, const char* name) {
            books::menuIcon(p,op,40,y+51);
            p.type(ui::title(p.theme,30),102,y+64,name,op==Op::ToggleMark ? 450 : 482);
            if (op==Op::ToggleMark) ui::rocker(p,564,y+51,90,"",view.marked);
            else nav::chevron(p,617,y+51,true);
            ui::separator(p,36,y+101,612);
            area(op,24,y,636,102);
            y += 102;
        });
        books::PageDial::draw(p,view);
        if (books::PageDial::enabled(view))
            area(Op::Inspect,0,books::PageDial::top,Screen::width,Screen::height-books::PageDial::top,view.pages);
        return;
    }
    if (shelf) books::Finder::draw(p,view,area);
    else {
        auto title = view.mode == Mode::Fonts ? "Typeface" : view.removingMark ? "Remove which?" : "Bookmarks";
        p.type(Title(), 34, 191, title, 462);
        p.type(Label(), 496, 182, std::to_string(view.total) + (view.total == 1 ? " item" : " items"), 152, true);
        int y = 237;
        for (size_t i = 0; i < view.rows.size(); ++i) {
            auto &row = view.rows[i];
            ui::separator(p, 36, y, 612);
            p.type(Label(), 36, y + 77, std::to_string(view.offset + i + 1), 66, true);
            if (row.recent)
                p.fill(36, y, 612, 4);
            p.type(ui::title(p.theme, 30), 132, y + 60, row.title, 464);
            p.type(Label(), 132, y + 102, row.detail, 464);
            nav::chevron(p, 617, y + 66, true);
            area(Op::Select, 24, y, 636, 132, i);
            y += 132;
        }
    }
    if (!view.total && !shelf) {
        p.type(Bold(),36,476,"No bookmarks yet",612,true);
        p.type(Book(),36,564,"Tap the bookmark beside Aa",612,true);
        p.type(Book(),36,611,"to save your place.",612,true);
    }
    if (!view.error.empty()) p.type(Label(),36,1068,view.error,612,true);
    else if (shelf && !view.total) p.type(Label(),36,536,"This folder is empty",612,true);
    else if (view.mode == Mode::Fonts) p.type(Label(),36,1068,"Add TTF or OTF files in /Fonts on your card.",612,true);
    else if (shelf && !view.card) p.type(Label(),36,1068,"Add EPUBs on a microSD card.",612,true);
    else if (shelf) {
        bool sample=std::any_of(view.rows.begin(),view.rows.end(),[](const books::Row& row){return row.bundled;});
        if (view.canReceive) {
            p.type(Sans(books::sizes[3],true),360,1068,"Receive files",288,true);
            area(Op::Receive,360,1029,288,58);
        }
        if (!sample && view.canReceive) {
            p.type(Sans(books::sizes[3],true),36,1068,"Read sample",288,true);
            area(Op::Sample,36,1029,288,58);
        } else if (!sample && view.folder.empty()) link(Op::Sample,"Read sample",234,1031,216);
    }
    p.fill(36,1087,612,2);
    if (view.previous) link(Op::Previous,"Previous",36,1101,186);
    if (view.next) link(Op::Next,"Next",462,1101,186);
    if (view.previous || view.next) p.type(Label(),225,1150,number(view.offset/view.perPage(),(view.total+view.perPage()-1)/view.perPage()),234,true);
}

struct EditionPanel {
    Panel& panel;
    auto& canvas() { return panel; }
    void selection(int y,int height) { panel.fill(5,y+10,5,height-20); }
    void chevron(int y) { nav::chevron(panel,nav::width-nav::inset-18,y,true); }
    void bookmark(int y,bool marked) { nav::bookmark(panel,nav::width-nav::inset-14,y,marked); }
    void rule(int y) { ui::separator(panel,20,y,644); }
    void text(const plus_font::Font& face, int x, int y, const std::string& label, int width) {
        panel.type(face,x,y,label,width);
    }
    void row(int y, int height, NewsRequest request) {
        panel.controls.push_back({0,y,Screen::width,height,Action::News,{}});
        panel.controls.back().news = request;
    }
};

std::string coverage(const Section& section) {
    auto count = std::to_string(section.count);
    if (section.kind == "topic") return count + (section.count == 1 ? " story" : " stories");
    return count + (section.count == 1 ? " article" : " articles");
}

int lineAdvance(const books::Format& f, Style style) {
    auto& face = readingFace(Book(),style,Strong,false,&f);
    return std::max<int>(face.metrics().line_height,face.spec().pixels+7+5*f.leading);
}

// The same space is available to the lead, a brief, an overview or a source.
// Use one rectangle for pagination and paint so the final line clears the footer.
constexpr int readingTop = 88, readingHeight = 1040, readingFooter = 1136;

int articleTop(const EditionLayout& layout) {
    return layout.immersive ? books::Layout::contentTop(true,layout.format.verticalMargin) : readingTop;
}

void composeArticle(Panel& p, EditionLayout& layout, const books::Format& f, const std::string& key,
                    const std::string& title, const std::string& text, const Section* section,
                    size_t& page, ArticlePosition& origin, int imageHeight, bool immersive) {
    bool same = layout.key == key;
    if (same && page != layout.shown && page < layout.starts.size() && !layout.positions.empty()) {
        layout.anchor = layout.positions[layout.starts[page]].offset;
        layout.shown = page;
    }
    if (same && layout.format == f && layout.imageHeight==imageHeight && layout.immersive==immersive) return;
    // Anchor the first visible byte across repeated size changes and trips
    // through a linked source. A page number has no meaning after reflow.
    size_t anchor = same ? layout.anchor : section && key==origin.key ? origin.offset : 0;
    if (!same && section) origin = {};
    layout = {};
    layout.key = key;
    layout.format = f;
    layout.anchor = anchor;
    layout.imageHeight = imageHeight;
    layout.immersive = immersive;
    auto& lines = layout.lines;
    auto& pos = layout.positions;
    wrap(p.font,title,lines,Style::Heading,{},true,false,nullptr,&layout);
    std::vector<Line> blocks;
    if (section && parseMarkdown(text,blocks)) {
        for (auto& block : blocks) {
            if (block.style == Style::Rule) {
                pos.push_back({pos.empty() ? 0 : pos.back().offset+lines.back().text.size()+1,textMargin(f),0,0});
                lines.push_back(block);
            } else wrap(p.font,block.text,lines,block.style,block.marks,true,false,&block.citations,&layout);
        }
    } else wrap(p.font,text,lines,Style::Body,{},true,false,nullptr,&layout,!section);
    const int bodyAdvance = lineAdvance(f,Style::Body);
    const int height = immersive ? Screen::height-2*articleTop(layout) : readingHeight;
    int y = imageHeight ? imageHeight+14 : 0;
    page = 0;
    layout.starts.push_back(0);
    for (size_t i=0; i<pos.size(); ++i) {
        Style style = i<lines.size() ? lines[i].style : Style::Body;
        int advance = style==Style::Body ? bodyAdvance : lineAdvance(f,style);
        int gap = y ? pos[i].top : 0;
        int keep = style==Style::Heading && i+1<pos.size() ? bodyAdvance+12 : 0;
        if (y && y+gap+advance+keep>height) {
            layout.starts.push_back(i);
            y = gap = 0;
            if (pos[i].offset <= anchor) page = layout.starts.size()-1;
        }
        pos[i].top = y+gap;
        y += gap+advance;
    }
    layout.shown = page;
}

void drawArticle(Panel& p, const EditionLayout& layout, const Section* section, size_t page, bool preview,
                 const Story* source = nullptr, books::Drawer drawer = books::Drawer::Type) {
    const auto& f = layout.format;
    size_t first = preview ? layout.sampleStart() : layout.starts[page];
    size_t end = !preview && page+1<layout.starts.size() ? layout.starts[page+1] : layout.positions.size();
    int top = articleTop(layout);
    bool guides=drawer==books::Drawer::Margins;
    int sampleY=guides ? books::Typography::top(f) : 119;
    int sampleEnd=guides ? books::Typography::bottom(f) : books::Typography::lip(drawer)-14;
    for (size_t i=first; i<end; ++i) {
        const auto& pos = layout.positions[i];
        int y = preview ? sampleY : top+pos.top;
        if (i<layout.lines.size() || source) {
            Line body;
            if (source && i>=layout.lines.size()) {
                size_t start = pos.offset-layout.bodyStart;
                body.text = source->text.substr(start,pos.length);
                if (!layout.bodyMarks.empty()) body.marks = layout.bodyMarks.substr(start,pos.length);
            }
            const auto& line = i<layout.lines.size() ? layout.lines[i] : body;
            int px = readingFace(p.font,line.style,0,false,&f).spec().pixels;
            if (preview) {
                if (y+px+10>sampleEnd) break;
                // Positions restart at the top on each page. Join those
                // pages without losing the paragraph gaps within a page.
                sampleY += i+1<end && layout.positions[i+1].top>pos.top
                    ? layout.positions[i+1].top-pos.top : lineAdvance(f,line.style);
            }
            if (line.style == Style::Quote) p.fill(pos.x-24,y+4,3,px+3);
            p.transcript(pos.x,y+px-2,line,false,section,&f,pos.extra);
        }
    }
    if (preview) p.controls.clear();
}

void editionPage(Panel& p, const Issue& issue, bool online, SectionIndex& index, EditionLayout& layout,
                 size_t& page, size_t& pages, ArticlePosition& origin, const books::Format& f,
                 bool& editing, books::Drawer drawer, bool& menu, bool readOnly, bool immersive, nav::Bars bars) {
    bool readable = issue.paired && !issue.storage &&
                    (issue.article || (issue.front && issue.contents==News::None && issue.brief()));
    bool sectionList = issue.front && issue.paper && issue.contents!=News::None;
    bool sources = issue.front && issue.contents==News::Sources;
    auto photo = issue.image.get();
    if (photo && ((!issue.front || (issue.article && issue.contents!=News::Topic)) ||
        !photo->width || !photo->height || photo->width>576 || photo->height>288 ||
        photo->bits.size()!=size_t((photo->width+7)/8*photo->height))) photo = nullptr;
    int width = immersive ? Screen::width-2*textMargin(f) : Screen::width;
    edition_ui::FrontPage front(p.theme,issue,immersive);
    int imageWidth = photo ? std::min<int>(photo->width,width) : 0;
    int imageHeight = photo ? std::max(1,imageWidth*photo->height/photo->width) : 0;
    if (!readable) editing = false;
    if (!issue.paired || issue.storage || issue.busy) menu = false;
    if (menu) {
        pages = 0;
        p.parent(Action::Home,"Home");
        p.type(ui::title(p.theme,35),nav::parentWidth,52,"Edition",nav::width-2*nav::parentWidth,true);
        setting(p,Action::EditionMenu,"Close",526,0,146);
        edition_ui::menu(EditionPanel{p},issue,online,readOnly);
        return;
    }
    if (!issue.paired) {
        layout = {};
        origin = {};
    }
    if (readable) {
        const Section* section = issue.article ? nullptr : issue.brief();
        bool last=false;
        if (issue.article) {
            const auto& article = *issue.article;
            const auto key = "article/"+article.id+"/"+article.title+"/"+
                             std::to_string(std::hash<std::string>{}(article.text));
            if (issue.front && issue.contents!=News::Topic && layout.key.starts_with("paper/"))
                origin = {layout.key,layout.anchor};
            last=issue.enterAtEnd && issue.contents==News::Topic && layout.key!=key;
            composeArticle(p,layout,f,key,article.title,article.text,nullptr,page,origin,imageHeight,immersive);
        } else {
            auto key = "paper/"+issue.paper->date+"/"+std::to_string(issue.section)+"/"+section->title+
                       "/"+section->kind+"/"+std::to_string(section->credits.size())+
                       "/"+std::to_string(std::hash<std::string>{}(section->text));
            last=issue.enterAtEnd && layout.key!=key;
            composeArticle(p,layout,f,key,section->title,section->text,section,page,origin,imageHeight+front.height,immersive);
        }
        if (last && !layout.positions.empty()) {
            page = layout.shown = layout.starts.size()-1;
            layout.anchor = layout.positions[layout.starts[page]].offset;
        }
        if (editing) {
            drawArticle(p,layout,section,page,true,issue.article.get(),drawer);
            typography(p,f,true,drawer,immersive);
            return;
        }
        pages = layout.starts.size();
        auto storyLink=[&](int x,int y,int w,int h,NewsRequest request) {
            p.controls.push_back({x,y,w,h,Action::News,{}});
            p.controls.back().news=request;
        };
        if (front.height && !page) {
            front.draw(p,issue,articleTop(layout),storyLink);
            if (pages==1 && !layout.positions.empty())
                front.inside(p,issue,articleTop(layout)+layout.positions.back().top+2*f.pixels()+20,storyLink);
        }
        if (photo && !page) p.picture(*photo,imageWidth,imageHeight,articleTop(layout)+front.height);
        drawArticle(p,layout,section,page,false,issue.article.get());
        layout.previous = !issue.busy && !page ? edition_ui::beforeStory(issue,online) : NewsRequest{};
        layout.forward = !issue.busy && page+1==pages ? edition_ui::afterStory(issue,online) : NewsRequest{};
        if (bars.hidden() && !issue.busy) return;
        if (immersive) {
            // Revealing the bars masks the page without moving its first word.
            // Only the uncovered portion of a citation can be tapped.
            if (issue.busy) bars={true,true};
            nav::VisibleRows rows{bars.first(),bars.end(readingFooter-2)};
            auto* edges = p.edges.empty() ? nullptr : p.edges.data();
            rows.trim(p.pixels,edges,!page && photo && articleTop(layout)+imageHeight>rows.first,false);
            auto [first,bottom] = rows;
            keepRows(p.pixels,first,bottom);
            if (edges) keepRows(edges,first,bottom);
            for (auto& button : p.controls) {
                if (button.news.action!=News::Citation) continue;
                int end = std::min(bottom,button.y+button.height);
                button.y = std::max(first,button.y);
                button.height = end-button.y;
            }
            std::erase_if(p.controls,[](const Button& button) { return button.height<=0; });
        }
        if (bars.header) {
            ui::key(p,500,0,88,78,"Aa");
            p.controls.push_back({500,0,88,78,Action::Typography,{}});
            p.controls.back().book = {books::Op::Type};
        }
    }
    auto target = [&](News action,int x,int y,int width,size_t value) {
        if (issue.busy) return;
        p.controls.push_back({x,y,width,80,Action::News,{}});
        p.controls.back().news = {action,value};
    };
    auto choice = [&](News action,const std::string& label,int x,int y,int width,bool selected=false,size_t value=0) {
        nav::choice(p,x,y,width,80,label,selected);
        target(action,x,y,width,value);
    };
    auto link = [&](News action, const std::string& label, int x, int y, int width, bool solid = false, size_t value = 0) {
        if (x==0 && y==0) nav::parent(p,label);
        else {
            if (solid) p.fill(x, y+4, width, 72);
            p.type(Sans(books::sizes[3],true), x+4, y+49, label, width-8, true, !solid);
        }
        target(action,x,y,width,value);
    };
    auto notice = issue.busy ? "Loading..." : !issue.error.empty() ? issue.error : "";
    if (issue.storage) {
        const auto& info = issue.offline;
        link(News::Back,"Edition",0,0,nav::parentWidth);
        p.type(ui::title(p.theme,35),nav::parentWidth,52,"Sync",nav::width-2*nav::parentWidth,true);
        ui::rule(p,nav::inset,nav::bar-4,nav::width-2*nav::inset);
        p.type(Title(),35,251,std::to_string(info.available)+(info.available == 1 ? " post" : " posts"));
        auto used = (info.bytes+1048575)/1048576;
        auto amount = info.budget ? std::to_string(used)+" of "+std::to_string(info.budget)+" MiB used" : "Sync off";
        p.type(Book(),36,307,amount,370);
        p.type(Label(),410,307,std::to_string(info.waiting)+" reads queued",238,true);
        p.fill(36,344,612,2);
        if (info.budget) p.fill(36,338,std::min(612,int(612*used/info.budget)),12);
        p.type(Label(),36,426,"STORAGE   /   MiB");
        if (info.card && !readOnly) {
            int x = 36;
            for (auto mib : {16u,32u,64u,128u,256u,0u}) {
                choice(News::Budget,mib ? std::to_string(mib) : "Off",x,452,102,mib == info.budget,mib);
                x += 102;
            }
        } else p.type(Book(),36,507,readOnly ? "Read-only preview" : "Insert a card, then restart.");
        p.fill(36,605,612,2);
        std::string status = !issue.error.empty() ? issue.error : info.message;
        if (status.empty() && info.budget) {
            if (!online) status = "Will sync when connected.";
            else if (info.syncing) status = "Syncing in the background";
            else if (info.completed > 0) {
                time_t when = info.completed;
                tm stamp{};
                char label[54]{};
                if (gmtime_r(&when,&stamp)) strftime(label,sizeof(label),"Last sync   %b %d   %H:%M UTC",&stamp);
                status = label;
            } else status = "Ready to sync";
        }
        p.type(Label(),36,695,status,612,true);
        if (!readOnly) p.fill(nav::inset,readingFooter-4,nav::width-2*nav::inset,2);
        if (!readOnly && online && !info.syncing)
            link(info.budget ? News::Sync : News::Refresh,"Sync now",420,readingFooter,240,true);
        pages = 0;
        return;
    }
    if (readable || sectionList) {
        const Section* section = readable && !issue.article ? issue.brief() : nullptr;
        bool lead = section && section->kind=="lead";
        bool single = issue.topic && issue.article && issue.contents==News::Topic;
        bool list = !readable && !sources && issue.topic && !issue.topic->sections.empty();
        if (!readable || bars.header) {
            auto header=edition_ui::headingFor(issue);
            if (header.action==News::None) p.parent(Action::Home,header.parent);
            else {
                nav::parent(p,header.parent);
                p.controls.push_back({0,0,nav::parentWidth,nav::bar,Action::News,{}});
                p.controls.back().news = {header.action};
            }
            if ((issue.contents==News::Topics || issue.contents==News::Index) && index.paper.lock()!=issue.paper) {
                index.pages=edition_ui::paginate(*issue.paper);
                index.paper=issue.paper;
            }
            bool directory=issue.contents==News::Topics && !index.pages.empty();
            if (directory) {
                ui::key(p,438,0,150,nav::bar,"Index");
                target(News::Index,438,0,150,edition_ui::indexStart(index.pages,issue.offset));
            } else if (list) {
                index.stories.locate(issue);
                ui::key(p,438,0,150,nav::bar,"Full view");
                target(News::Full,438,0,150,index.stories.resume(issue));
            }
            p.type(Label(),180,48,notice.empty() ? (front.height && !page ? "Front page" : header.title) : notice,(list || directory) ? 254 : readable ? 316 : 404,true);
            nav::menu(p);
            p.controls.push_back({588,0,96,80,Action::EditionMenu,{}});
            ui::rule(p,20,nav::bar-4,644);
        }
        if (readable && !bars.footer) return;
        if (!readable) pages = 0;
        if (readable) {
            p.fill(20,readingFooter,644,1);
            p.fill(20,readingFooter-2,int(644*(page+1)/pages),4);
            p.type(Label(),247,readingFooter+49,std::to_string(page+1)+"  /  "+std::to_string(pages),190,true);
            bool more = page+1 < pages;
            auto nextPage = [&] {
                p.type(Sans(books::sizes[3],true),464,readingFooter+49,"Next",204,true);
                p.controls.push_back({444,readingFooter,240,80,Action::PageNext,{}});
            };
            if (page) {
                p.type(Sans(books::sizes[3],true),20,readingFooter+49,"Previous",204,true);
                p.controls.push_back({0,readingFooter,220,80,Action::PageBack,{}});
            }
            bool prior=layout.previous.action!=News::None;
            if (prior) link(layout.previous.action,"Prev story",0,readingFooter,220,false,layout.previous.row);
            if (single || (issue.topic && !issue.article)) {
                if (!prior && page==0 && single) {
                    if (issue.article->read) p.type(Label(),20,readingFooter+49,"Read",190);
                } else if (!prior && !page) p.type(Label(),20,readingFooter+49,coverage(*section),218);
                if (more) nextPage();
                else if (layout.forward.action==News::Full)
                    link(News::Full,"Next story",444,readingFooter,240,false,layout.forward.row);
                else if (!issue.topic->next.empty()) p.type(Label(),444,readingFooter+49,"More online",240,true);
                else link(single ? News::Back : News::TopicBack,"End  /  List",444,readingFooter,240);
            } else if (issue.article) {
                const auto& article = *issue.article;
                if (!page && article.saved) p.type(Label(),20,readingFooter+49,"Saved",190);
                if (more) nextPage();
                else link(News::Back,sources ? "Sources" : issue.front ? "Back to story" : "Back to list",438,readingFooter,246);
            } else {
                if (!prior && !page) {
                    if (lead && more) link(News::Topics,"Sections",0,readingFooter,220);
                    else if (issue.local && section->credits.empty() && !section->sources.empty())
                        link(News::Sources,"Sources",0,readingFooter,220);
                    else if (section->count) p.type(Label(),20,readingFooter+49,coverage(*section),218);
                }
                if (more) nextPage();
                else if (layout.forward.action!=News::None) {
                    auto action=layout.forward.action;
                    link(action,action==News::Topics ? "Sections" : action==News::Single ? "Next post" : "Next story",
                         444,readingFooter,240,false,layout.forward.row);
                }
            }
            if (issue.busy) p.controls.clear();
            return;
        }
    } else {
        auto header=edition_ui::headingFor(issue);
        if (header.action!=News::None) link(header.action,header.parent,0,0,nav::parentWidth);
        else if (!issue.busy && issue.code.empty()) p.parent(Action::Home,header.parent);
        p.type(Serif(books::sizes[0],true),nav::parentWidth,52,issue.paired && !issue.front ? header.title : "Edition",
               nav::width-2*nav::parentWidth,true);
        if (issue.paired && !issue.busy) {
            nav::menu(p);
            p.controls.push_back({588,0,96,nav::bar,Action::EditionMenu,{}});
        }
        ui::rule(p,nav::inset,nav::bar-4,nav::width-2*nav::inset);
        pages = 0;
        if (!issue.paired) {
            if (issue.code.empty()) {
                p.type(Title(), 34, 277, "Your feeds, on paper");
                p.type(Book(), 36, 379, "Connect your phone to Tailscale.");
                p.type(Book(), 36, 433, "Scan the code, then approve this");
                p.type(Book(), 36, 487, "reader in Edition.");
                p.type(Label(), 36, 876, "Opening an article leaves it unread.");
                p.type(Label(), 36, 918, "Choose Read & next when you finish.");
                if (online && !readOnly) link(News::Pair, "Get sign-in code", 36, 1090, 612, true);
                else notice = readOnly ? "Read-only preview" : "Waiting for Tailscale";
            } else {
                p.type(Book(), 36, 219, "Scan to approve this reader", 612, true);
                p.type(Title(), 36, 338, issue.code, 612, true);
                p.code(issue.url);
                link(News::Cancel, "Cancel", 36, 1090, 612);
            }
            p.type(Label(), 36, 1041, notice, 612, true);
            return;
        }
    }
    // Toggling back to the same story reuses its page and byte anchor.
    if (!issue.topic && !sources) layout = {};
    if (!sources) origin = {};
    auto listFooter = [&](const edition_ui::Pager& pager) {
        p.fill(20,readingFooter,644,2);
        if (pager.previous.action!=News::None)
            link(pager.previous.action,"Previous",0,readingFooter,220,false,pager.previous.row);
        p.type(Label(),218,readingFooter+49,pager.range,248,true);
        if (pager.next.action!=News::None)
            link(pager.next.action,"Next",464,readingFooter,220,false,pager.next.row);
        else if (pager.needsConnection) p.type(Label(),464,readingFooter+49,"More online",220,true);
    };
    if (issue.front) {
        if (!issue.paper || issue.paper->sections.empty()) {
            p.type(Title(),36,436,"Front page",612,true);
            p.type(Book(),36,525,!notice.empty() ? notice : !online ? "Waiting for connection" :
                issue.paper ? "No edition published yet" : "Getting the latest edition...",612,true);
            return;
        }
        if (issue.contents == News::Topics || issue.contents==News::Index) {
            if (issue.contents==News::Index) {
                listFooter(edition_ui::sectionIndex(EditionPanel{p},issue,index.pages));
                return;
            }
            size_t count = index.pages.size();
            if (!count) p.type(Book(),36,550,"No sections yet",612,true);
            else {
                size_t current = std::min(issue.offset,count-1);
                edition_ui::briefs(EditionPanel{p},issue,index.pages[current]);
                p.type(Label(),218,readingFooter+49,std::to_string(current+1)+"  /  "+std::to_string(count),248,true);
                if (current+1<count) link(News::Next,"Next",464,readingFooter,220,false,current+1);
            }
            p.fill(20,readingFooter,644,2);
            if (issue.offset) link(News::Previous,"Previous",0,readingFooter,220,false,issue.offset-1);
            else link(News::Lead,"Lead",0,readingFooter,220);
            if (issue.busy) p.controls.clear();
            return;
        }
        auto pager = edition_ui::list(EditionPanel{p},issue,online,index.stories);
        if (pager.range.empty()) {
            auto message = !issue.topic ? "No stories yet" :
                issue.topic->next.empty() ? "All caught up" : "No unread items on this page";
            p.type(Book(),36,550,message,612,true);
        }
        if (issue.busy) {
            p.controls.clear();
            return;
        }
        listFooter(pager);
        return;
    }
    auto pager=edition_ui::inbox(p,issue,issue.busy,[&](int x,int y,int w,int h,News action,size_t index) {
        p.controls.push_back({x,y,w,h,Action::News,{}});
        p.controls.back().news={action,index};
    });
    if (!issue.busy) listFooter(pager);
}

void hubsPage(Panel& panel, const Snapshot& state, bool online, Patchbay& patch) {
    if (!state.reading) return;
    const auto& hub=*state.reading;
    if (state.readOnly && hub.paired) patch.load({hub.address});
    else patch.load(state.hubs);
    auto notice=state.sound==Sound::Unavailable ? "Microphone unavailable. Try again." :
                state.sound==Sound::Interrupted ? "Audio interrupted. Try again." :
                state.sound==Sound::Timeout ? "No complete chirp. Try again." : "";
    patch.draw<Action>(panel,hub,online,state.readOnly,notice,
        [&](Action item,int x,int y,int w,int h,int port) {
            Button hit{x,y,w,h,item,{}};
            if (item==Action::Reader) hit.op=Operation::Pair;
            if (item==Action::Reel) hit.word=port+1;
            if (item==Action::Live) {
                hit.action=Action::Reader;
                hit.op=Operation::Live;
            }
            if (item==Action::Line) {
                hit.action=Action::Reader;
                hit.op=Operation::Open;
                hit.value=patch.lines[port];
            }
            if (item==Action::Socket) hit.word=port;
            if (item==Action::SwitchHub || item==Action::RemoveHub || item==Action::ForgetHub)
                hit.value=patch.selected();
            panel.controls.push_back(std::move(hit));
        });
}

void launchPicker(Panel& panel, const Reading& view) {
    const auto& menu = *view.picker;
    bool providers = menu.kind == Operation::Providers;
    bool models = menu.kind == Operation::Models;
    bool folders = menu.kind == Operation::Folders;
    bool projects = menu.kind == Operation::LaunchProjects;
    panel.parent(Action::Reader,"Back");
    panel.controls.back().op=Operation::Back;
    panel.type(Label(), 173, 53, projects ? "All hosts" : menu.source, 475, true);
    panel.type(Title(), 34, 142, providers ? "Choose a provider" : models ? "Choose a model" : "Choose a folder");
    if (models || providers) {
        bool useDefault = view.conversation && view.conversation->target.model.empty();
        panel.link(Operation::Models, "All", 36, 162, 130, !menu.allModels);
        panel.link(Operation::Providers, "Providers", 166, 162, 248, providers);
        if (models) panel.link(Operation::Choose, "Hub default", 414, 162, 234, useDefault);
    } else {
        panel.link(Operation::Locations, "Recent", 36, 162, 204, menu.kind == Operation::Locations);
        panel.link(Operation::LaunchProjects, "Projects", 240, 162, 204, projects);
        panel.link(Operation::Folders, "Browse", 444, 162, 204, folders);
    }
    int y = 251;
    if (folders) {
        if (menu.folder != "/") {
            panel.link(Operation::Folders,"Up",24,243,117);
            auto slash = menu.folder.rfind('/');
            panel.controls.back().value = menu.folder.substr(0, std::max(size_t(1), slash));
        }
        auto path = menu.folder;
        if (path.size() > 27) {
            auto at = path.size()-24;
            while ((static_cast<unsigned char>(path[at]) & 0xc0) == 0x80) ++at;
            path = "..." + path.substr(at);
        }
        panel.type(Label(), 145, 291, path, 366);
        panel.link(Operation::Folders, "Home", 521, 243, 127);
        panel.controls.back().value = "~";
        y = 326;
    }
    int height = folders ? 116 : 128;
    panel.fill(36, y-1, 612, 1);
    auto end = std::min(menu.page + LaunchMenu::rows, menu.choices.size());
    for (size_t i = menu.page; i < end; ++i) {
        const auto& choice = menu.choices[i];
        const auto& target = choice.target;
        bool chosen = view.conversation && (models ? target == view.conversation->target :
                                                   target.sameFolder(view.conversation->target));
        auto title = models && choice.name.empty() ? target.model : choice.name;
        auto detail = providers ? "Show models" : models ? target.provider + (choice.name.empty() ? "" : " / " + target.model) :
                      folders ? "Open folder" : projects ? target.source + "   " + target.cwd : target.cwd;
        panel.type(Bold(), 36, y+48, title, 550);
        panel.type(Label(), 36, y+91, detail, 590);
        if (chosen) panel.fill(621, y+28, 22, 22);
        else nav::chevron(panel,618,y+46,true);
        panel.fill(36, y+height-1, 612, 1);
        panel.controls.push_back({24,y,636,height,Action::Reader,target.key(),false,Operation::Choose});
        y += height;
    }
    if (menu.choices.empty())
        panel.type(Book(), 36, 584, folders ? "No subfolders." : models ? "No models available." :
                   projects ? "No project checkouts." : "No recent folders.", 612, true);
    if (view.busy || !view.problem.empty())
        panel.type(Label(), 36, 1076, view.busy ? "Loading..." : view.problem, 612, true);
    if (menu.earlier()) panel.link(Operation::Previous, "Previous", 28, 1100, 176);
    if (folders) panel.link(Operation::UseFolder, "Use folder", 213, 1100, 258, true);
    else if ((models || providers) && !menu.choices.empty()) panel.type(Label(), 206, 1150, std::to_string(menu.page / LaunchMenu::rows + 1) +
        " / " + std::to_string((menu.choices.size()+LaunchMenu::rows-1) / LaunchMenu::rows), 272, true);
    if (menu.later()) panel.link(Operation::Next, "Next", 480, 1100, 169);
    if (view.busy) panel.controls.clear();
}

const char* wifiProblem(pocket::WifiFailure problem) {
    using enum pocket::WifiFailure;
    switch (problem) {
        case Authentication: return "Check the Wi-Fi password.";
        case NoIp: return "No IP address from the router.";
        case Association: return "Could not join this network.";
        case Timeout: return "Connection timed out.";
        case None: return "Choose a nearby network.";
        default: return "Wi-Fi unavailable. Try again.";
    }
}
}

bool Snapshot::needsRefresh(const Snapshot& displayed) const {
    if (immersive != displayed.immersive || readOnly != displayed.readOnly) return true;
    if (books != displayed.books) return true;
    if (issue != displayed.issue) return true;
    if (sound != displayed.sound) return true;
    // Both display feed tasks outrank capture. Defer incidental updates until
    // the microphone is released, including Wi-Fi revisions with identical text.
    if (sound == Sound::Starting || sound == Sound::Listening || sound == Sound::Recording) return false;
    if (review != displayed.review || kept != displayed.kept || hubs != displayed.hubs) return true;
    if (!matchesReading(displayed.reading)) return true;
    // Refresh the battery label with the next user or content change. Neither
    // signal drift nor a new Wi-Fi revision should wake a resting page.
    const auto& old = displayed.wifi;
    return tailnet != displayed.tailnet || storageError != displayed.storageError ||
           wifi.connected != old.connected || wifi.connecting != old.connecting ||
           wifi.startup_complete != old.startup_complete || wifi.failure != old.failure ||
           wifi.ssid != old.ssid || wifi.ip != old.ip || wifi.scanning != old.scanning ||
           !std::equal(wifi.access_points.begin(), wifi.access_points.end(),
                       old.access_points.begin(), old.access_points.end(), [](const auto& a, const auto& b) {
                           return a.ssid == b.ssid && a.secured == b.secured;
                       });
}

void Screen::waiting(const plus_font::Font& font, uint8_t* pixels, const char* message, bool keepPassage,
                     const Session* opening) {
    switcher=canSwitch=switcherTab=false;
    // Keep the passage stationary. The previous navigation must disappear
    // while only Cancel is available, including in a night-mode window.
    bool chat=keepPassage && paging;
    buttons.clear();
    browsing = paging = fullPage = false;
    int rows = keepPassage ? (chat ? 204 : readingTop) : height;
    int end=keepPassage ? (chat ? 1040 : readingFooter) : height;
    keepRows(pixels,rows,end);
    if (!keepPassage) edges.clear();
    else if (!edges.empty()) keepRows(edges.data(),rows,end);
    Panel panel{font,pixels,buttons,bool(display.night),appearance.theme(),edges};
    nav::waiting(panel,message);
    if (opening) sessionPreview(panel,*opening);
    if (display.night) {
        for (int y=0;y<height;++y) {
            if (y>=rows && y<readingFooter) continue;
            for (int x=0;x<stride;++x) pixels[y*stride+x]^=0xff;
            pixels[(y+1)*stride-1]&=0xf0;
        }
    }
}

void Screen::draw(const plus_font::Font& font, uint8_t* pixels, const Snapshot& state) {
    edges.clear();
    compose(font,pixels,state);
    if (adjustingType && drawer==books::Drawer::Margins)
        previewStyle=booksVisible() && state.books ? state.books->format : editionStyle;
    canSwitch=state.books && state.issue && state.reading && !state.review && !adjustingType &&
              !state.reading->busy && !state.reading->picker && !state.issue->busy &&
              state.sound==Sound::Idle && (homeVisible() || readingPage ||
              (booksVisible() && state.books->mode==books::Mode::Shelf) ||
              (editionVisible() && state.issue->paired && !editionMenu && !state.issue->storage) ||
              (page==Page::Status && state.reading->paired && (browsing || paging) && !sessionMenu));
    // The book ruler also opens the page stack in Books-only builds.
    if (!canSwitch && !(booksVisible() && readingPage && thumb.pages() && state.books->sample)) switcher=false;
    switcherTab=canSwitch && !switcher && (homeVisible() || booksVisible() || readingPage) &&
                (!fullPage || revealed.header);
    if (switcherTab) {
        Panel panel{font,pixels,buttons,bool(display.night),appearance.theme(),edges};
        settings_ui::switcherTab(panel,homeVisible());
    }
    if (switcher) {
        edges.clear();
        Panel panel{font,pixels,buttons,bool(display.night),appearance.theme(),edges};
        auto active=display.active(settings);
        auto current=homeVisible() ? Action::Home : booksVisible() ? Action::Books :
                     editionVisible() ? Action::Edition : Action::Evener;
        buttons.clear();
        Home::RecentBook book;
        book.remember(*state.books);
        Home index{&book,state.issue.get(),state.reading.get(),{}, {},state.readOnly,bool(state.books->sheet)};
        if (booksVisible()) index.volume=state.books.get();
        settings_ui::switcher<Action>(panel,[&](Action action,int x,int y,int w,int h) {
            buttons.push_back({x,y,w,h,action==current ? Action::Reveal : action,{}});
        },active.brightness,active.warmth,current,index,[&](const Shortcut& link,int x,int y,int w,int h){
            buttons.push_back(destination(link,x,y,w,h));
        },thumb);
    }
    if (!edges.empty() && std::none_of(edges.begin(),edges.end(),[](uint8_t b){return b!=0;})) edges.clear();
    if (display.night) {
        for (size_t i=0; i<bytes; ++i) pixels[i] = ~pixels[i];
        for (int y=0; y<height; ++y) pixels[(y+1)*stride-1] &= 0xf0;
    }
}

void Screen::compose(const plus_font::Font& font, uint8_t* pixels, const Snapshot& state) {
    buttons.clear();
    bool updating = localPaging;
    browsing = paging = localPaging = false;
    readingPage = viewingIllustration = adjustingType = false;
    std::memset(pixels, 0, bytes);
    Panel panel{font, pixels, buttons, bool(display.night),appearance.theme(),edges};
    const auto& wifi = state.wifi;
    if (!state.review) {
        selectedWord=std::string::npos;
        edited.reset();
    }
    fullPage = false;
    auto view = state.reading.get();
    auto ui = state.desktop;
    const bool online = state.tailnet.stage == Stage::Online && wifi.connected;
    const bool live = ui && !ui->liveHub.empty();
    const bool speaking = state.sound == Sound::Preparing || state.sound == Sound::Recording ||
                          state.sound == Sound::Transcribing;
    // Stay in Settings until the worker has saved and activated the requested Hub.
    if (page == Page::Hubs && selected.op == Operation::SwitchHub && view &&
        view->paired && view->comparison.empty() && view->address == selected.ref) {
        page = Page::Status;
        selected = {};
    }
    const bool paired = view && view->paired && page == Page::Status && view->comparison.empty() &&
                        state.sound != Sound::Starting && state.sound != Sound::Listening;
    showingConversation = paired && !view->picker && view->conversation && state.sound == Sound::Idle;
    if (editing) {
        if (showingConversation && writingTo && writingTo->session.ref==view->conversation->session.ref &&
            writingTo->instance==view->conversation->instance && state.review==edited.lock()) {
            showingConversation=false;
            editing->draw(panel,writingTo->starting() ? "First prompt" : "Reply");
            return;
        }
        editing.reset();
    }
    if (!hasHome && (state.issue || state.books)) {
        page = Page::Home;
        hasHome = true;
        showingConversation = false;
    }
    if (page == Page::Home && (state.issue || state.books)) {
        home(panel, state);
        return;
    }
    if (booksVisible() && state.books) {
        readingPage = state.books->mode==books::Mode::Reading && state.books->sheet;
        viewingIllustration=state.books->mode==books::Mode::Illustration;
        adjustingType = state.books->mode==books::Mode::Type;
        fullPage = state.immersive && readingPage;
        bookPage(panel, *state.books, state, drawer, receiveFromHome, fullPage ? revealed : nav::Bars{true,true});
        return;
    }
    if (page == Page::Edition && state.issue) {
        editionPage(panel, *state.issue, online, sections, article, articlePage, articlePages, sourceOrigin,
                    editionStyle, editingEdition, drawer, editionMenu, state.readOnly,
                    state.immersive, state.immersive ? revealed : nav::Bars{true,true});
        adjustingType = editingEdition;
        readingPage = articlePages && !editingEdition && !editionMenu && !state.issue->busy;
        fullPage = state.immersive && readingPage;
        return;
    }
    if (paired && view->loadingModels) {
        showingConversation = false;
        panel.type(Title(), 36, 148, "Finding models");
        panel.fill(36, 198, 612, 2);
        panel.type(Book(), 36, 282, "Checking providers for this folder.");
        panel.type(Book(), 36, 338, "The first check can take a moment.");
        panel.link(Operation::CancelModels, "Cancel", 36, 1074, 612, true);
        return;
    }
    if (paired && view->picker) {
        browsing = !view->busy;
        launchPicker(panel, *view);
        return;
    }
#ifdef EVENER_TRIAL
    if (page == Page::CrossPoint) {
        panel.parent(Action::Settings,"Settings");
        panel.type(Title(), 34, 160, "Return to CrossPoint?");
        panel.fill(36, 195, 612, 2);
        panel.type(Book(), 36, 278, "Restarting closes all apps.");
        panel.type(Book(), 36, 334, "To reopen, go to System settings");
        panel.type(Book(), 36, 390, "in CrossPoint and tap Open Evener.");
        panel.type(Bold(), 36, 522, "Unsent drafts will be lost.");
        panel.type(Book(), 36, 583, "Wi-Fi and Hub pairings stay saved.");
        panel.type(Label(), 36, 922, "To keep Evener running, choose Sleep");
        panel.type(Label(), 36, 960, "in Settings or tap the power button.");
        panel.button(Action::Settings, "Cancel", 36, 1074, 260, 90, true);
        if (!view || !view->busy) panel.button(Action::RestartCrossPoint, "Restart", 320, 1074, 328, 90);
        return;
    }
#endif
    if ((page == Page::Settings || page == Page::Themes || page == Page::ReadingControls || page == Page::MacConnection ||
         page == Page::Hubs) &&
        (!view || view->comparison.empty()) && state.sound != Sound::Starting && state.sound != Sound::Listening) {
        const bool root = page == Page::Settings;
        auto target = [&](Action action,int x,int y,int w,int h,int value=-1) {
            buttons.push_back({x,y,w,h,action,value<0 ? "" : std::to_string(value)});
        };
        target(root ? Action::Sessions : Action::Settings,0,0,nav::parentWidth,nav::bar);
        if (!root && state.battery >= 0) panel.type(Label(), 536, 55, std::to_string(state.battery)+"%", 112, true);
        std::string note=settingsError || state.storageError ? "Could not apply or save settings." : "";
        if (root) {
            auto active=display.active(settings);
            settings_ui::Settings values{active.brightness,active.warmth,state.immersive,state.readOnly,
                state.wifi.connected ? pocket::WifiSsidLabel(state.wifi.ssid) : "Offline",note};
            values.precise=preciseLight;
            values.night=display.night;
            auto alternate=display;
            alternate.toggle(settings);
            values.otherLight=alternate.active(settings);
            values.taildrop=state.taildrop;
            values.hub=view && view->paired ? view->address : "Pair a Hub";
#ifdef EVENER_TRIAL
            values.crosspoint=!view || !view->busy;
#endif
            settings_ui::root<Action>(panel,target,values,settingsReturn==Page::Home ? "Home" : "Evener");
            if (state.battery>=0 && note.empty() && !state.readOnly)
                panel.type(Label(),36,1186,std::to_string(state.battery)+"%",156);
        } else if (page==Page::Themes) {
            Home::RecentBook book;
            if (state.books) book.remember(*state.books);
            Home sample{&book,state.issue.get(),view,online ? "Online" : "Offline",{},state.readOnly,
                        state.books && state.books->sheet && state.books->mode!=books::Mode::Shelf};
            settings_ui::themes<Action>(panel,target,sample,themeSplit);
        } else if (page==Page::ReadingControls) {
            settings_ui::Reading values{state.immersive,state.readOnly,display.interval,note};
            values.sample=samplePage;
            values.sleepMinutes=settings.sleepMinutes;
            values.feedback=settings.feedback;
            settings_ui::reading<Action>(panel,target,values);
        } else if (page==Page::MacConnection) {
            settings_ui::macConnection(panel,view,state.issue.get());
            constexpr auto top=settings_ui::serviceTop, h=settings_ui::serviceHeight;
            if (state.issue && state.issue->paired) target(Action::Edition,0,top,width,h);
            if (view && view->paired) target(Action::Evener,0,top+h,width,h);
        } else hubsPage(panel,state,online,hubPanel);
        return;
    }
    if (paired) {
        if (bookmarkHub != view->address) {
            bookmarks.clear();
            bookmarkHub = view->address;
        }
        bool composing=state.review || (ui && ui->composing);
        bool transcriptOpen=view->conversation && !view->conversation->starting() && !composing;
        if (!transcriptOpen || speaking) sessionMenu=false;
        if (sessionMenu) {
            showingConversation=false;
            if (hasHome) panel.parent(Action::Home,"Home");
            panel.type(Serif(35,true),nav::parentWidth,52,"Evener",nav::width-2*nav::parentWidth,true);
            setting(panel,Action::SessionMenu,"Close",526,0,146);
            panel.fill(24,80,636,2);
            panel.heading(view->conversation->session);
            int y=220;
            auto row = [&](const char* title, Action action, Operation op=Operation::None) {
                panel.fill(24,y,636,1);
                panel.type(Bold(),36,y+72,title,544);
                nav::chevron(panel,621,y+60,true);
                buttons.push_back({0,y,width,120,action,{},false,op});
                y+=120;
            };
            conversationActions(*view,[&](const char* title,Operation op){ row(title,Action::Reader,op); });
            if (!state.readOnly) row(ui ? "Network" : "Settings",ui ? Action::Network : Action::Settings);
            return;
        }
        if (view->conversation && (state.readOnly || !composing)) {
            nav::parent(panel,"Sessions",240);
            buttons.push_back({0,0,240,80,Action::Reader,{},false,Operation::Back});
        } else if (!state.readOnly) panel.type(Label(), 36, 55, !view->conversation ? "Evener" :
                                               view->conversation->starting() ? "First prompt" : "Reply to", 288);
        if ((state.issue || state.books) && view->conversation && !transcriptOpen && !view->busy && !composing)
            setting(panel, Action::Home, "Home", 258, 5, 145);
        if (state.battery >= 0 && (!state.readOnly || view->conversation)) {
            panel.type(Label(), 401, 55, std::to_string(state.battery)+"%", 80, true);
            panel.fill(484, 34, 39, 2);
            panel.fill(484, 56, 39, 2);
            panel.fill(484, 34, 2, 24);
            panel.fill(521, 34, 2, 24);
            panel.fill(523, 41, 4, 10);
            panel.fill(489, 39, std::clamp(state.battery, 0, 100)*29/100, 14);
        }
        if (transcriptOpen) {
            nav::menu(panel);
            buttons.push_back({nav::menuLeft,0,width-nav::menuLeft,nav::bar,Action::SessionMenu,{}});
            panel.fill(24,nav::bar-2,width-48,2);
        } else if (!state.readOnly && !composing) {
            setting(panel,ui ? Action::Network : Action::Settings,ui ? "Network" : "Settings",542,4,140);
        }
    } else if (page!=Page::Networks && page!=Page::Password) {
        panel.fill(36, 42, 33, 6);
        panel.fill(36, 55, 23, 6);
        panel.fill(36, 68, 33, 6);
#ifdef EVENER_TRIAL
        panel.text(88, 69, "EVENER TRIAL");
#else
        panel.text(88, 69, live ? "EVENER / LIVE" : "EVENER");
#endif
        if (state.battery >= 0) panel.text(544, 69, std::to_string(state.battery) + "%", 104, true);
        panel.fill(36, 105, 612, 3);
    }
    if (state.sound == Sound::Starting || state.sound == Sound::Listening) {
        const bool ready = state.sound == Sound::Listening;
        panel.text(36, 213, "Pair Hub by sound", 612, true);
        panel.fill(36, 279, 612, 2);
        panel.text(36, 406, "In Hub Settings, open Clients.");
        panel.text(36, 468, "Choose Pair using sound.");
        panel.text(36, 558, "Use the Hub's Tailscale IPv4");
        panel.text(36, 620, "address and create an invitation.");
        panel.fill(36, 734, 612, 2);
        panel.text(36, 835, ready ? "Listening for 20 seconds" : "Starting microphone...", 612, true);
        panel.text(36, 906, ready ? "Play setup sound on the Hub now." : "Wait to play the setup sound.", 612, true);
        panel.button(Action::CancelAudio, "Stop listening", 36, 1078, 612);
        return;
    }
    if (view && !view->comparison.empty()) {
        page = Page::Status;
        panel.text(36, 192, "Pair with Hub", 612, true);
        panel.text(36, 255, view->address, 612, true);
        panel.fill(96, 319, 492, 2);
        for (int i = 0; i < 4; ++i) {
            auto row = view->comparison.substr(i*10, 9);
            row[4] = ' ';
            panel.text(36, 418+i*86, row, 612, true);
        }
        panel.fill(96, 752, 492, 2);
        panel.text(36, 830, "Compare all four lines.", 612, true);
        panel.text(36, 884, "Approve the match on your Hub.", 612, true);
        panel.text(36, 1000, !online ? "Waiting for Tailscale..." : !view->problem.empty() ? view->problem :
                   view->pending ? "Waiting for approval..." : "Contacting Hub...", 612, true);
        panel.command(Operation::Cancel, "Cancel", 176, 1078, 332);
        return;
    }
    if (paired) {
        if (!state.readOnly && state.review && view->conversation && !speaking) {
            if (edited.lock() != state.review) {
                edited = state.review;
                selectedWord = std::string::npos;
                draftPage = 0;
            }
            writingTo=view->conversation;
            composer(panel, *state.review, *view, &draftPage, selectedWord);
            return;
        }
        if (!state.readOnly && ui && ui->composing && view->conversation) {
            composer(panel, *ui, *view);
            return;
        }
        if (view->busy && !view->conversation && selected.op==Operation::Open) {
            buttons.clear();
            panel.fill(0,0,width,nav::bar,false);
            nav::waiting(panel,"Opening conversation…");
            buttons.push_back({nav::cancelLeft,0,nav::parentWidth,nav::bar,Action::Reader,{},false,Operation::CancelRead});
            if (auto session=view->session(selected.ref)) sessionPreview(panel,*session);
            return;
        }
        // Keep the cached page unchanged until automatic recovery has fresh rows.
        auto notice = !view->problem.empty() ? view->problem :
                      !online || view->restoringList ? "Offline. Last loaded copy." :
                      view->busy ? "Loading..." : "";
        if (auto chat = view->conversation) {
            if (displayed != chat) {
                updating = updating && displayed && displayed->session.ref==chat->session.ref && selected.op==Operation::Open;
                displayed = chat;
                lines.clear();
                if (chat->partial) lines.push_back({"[Some messages omitted by Hub]"});
                for (const auto& item : chat->messages) {
                    if (!lines.empty()) lines.emplace_back();
                    markdown(font, item, lines);
                }
                if (lines.empty() && !chat->starting()) {
                    wrap(font,chat->emptyText(view->history,view->active),lines,Style::Body,{});
                }
                transcript.open((lines.size() + linesPerPage - 1) / linesPerPage, selected.op, *view, updating);
                auto mark = bookmarks.find(chat->instance.empty() ? chat->session.ref : chat->instance);
                if (!updating && selected.op == Operation::Open && mark != bookmarks.end())
                    transcript.page = std::min(mark->second, transcript.count-1);
            }
            const size_t leaf = transcript.page, leaves = transcript.count;
            if (!chat->starting() && panel.theme==Theme::SnowCrash) {
                ui::plate(panel,10,84,width-20,112,19);
                activity::mask(panel,chat->session,30,108,6,false);
                panel.text(Sans(ui::em),126,124,chat->session.project,width-165,false,true);
                panel.text(Sans(books::sizes[1],true),126,171,chat->session.title,width-165,false,true);
            } else panel.heading(chat->session);
            if (chat->starting()) {
                panel.fill(36, 214, 612, 2);
                panel.type(Label(), 36, 280, "HOST");
                panel.type(Bold(), 36, 335, chat->target.source, 406);
                const auto& targets = view->project.targets;
                if (!speaking && targets.size() > 1 && std::any_of(targets.begin(), targets.end(),
                        [&](const ProjectTarget& target) { return target.sameFolder(chat->target); }))
                    panel.link(Operation::NewSession, "Change", 448, 278, 200, true);
                panel.type(Label(), 36, 420, "WORKING DIRECTORY");
                panel.link(Operation::Locations, "Choose", 448, 363, 200, true);
                std::vector<Line> path;
                wrap(font, chat->target.cwd, path, Style::Body, {}, true);
                for (size_t i = 0; i < std::min(path.size(), size_t(4)); ++i) {
                    if (path.size() > 4 && i == 2) panel.type(Label(), 36, 476 + 44*i, "...");
                    else panel.transcript(36, 476 + 44*i, path[i == 3 ? path.size()-1 : i]);
                }
                panel.fill(36, 642, 612, 2);
                panel.type(Label(), 36, 704, "SESSION MODEL");
                panel.link(Operation::Models, "Choose", 448, 652, 200, true);
                if (chat->target.model.empty()) panel.type(Bold(), 36, 777, "Hub default");
                else {
                    std::vector<Line> model;
                    wrap(Bold(), chat->target.model, model);
                    panel.type(Bold(), 36, 766, model.front().text);
                    if (model.size() > 1) panel.type(Bold(), 36, 807, model.back().text);
                    panel.type(Label(), 36, model.size() > 1 ? 848 : 811, chat->target.provider);
                }
                panel.fill(36, 869, 612, 2);
                panel.type(Bold(), 36, 929, ui ? "Write or dictate a prompt." : "Hold AI and speak.");
                panel.type(Book(), 36, 981, "Review, then tap Start.");
            }
            for (size_t row = 0; row < linesPerPage; ++row) {
                size_t index = leaf*linesPerPage + row;
                if (index >= lines.size()) break;
                auto& line = lines[index];
                int y = 246 + 44*row;
                int x = 36;
                if (line.style == Style::You || line.style == Style::Agent) {
                    panel.type(Label(), 36, y, line.text, 112);
                    int rule = line.style == Style::You ? 105 : 139;
                    panel.fill(rule, y-9, 648-rule, 1);
                    continue;
                }
                if (line.style == Style::Code || line.style == Style::Quote) {
                    panel.fill(36, y-30, line.style == Style::Code ? 6 : 3, 44);
                    x += 26;
                }
                if (line.style == Style::Bullet || line.style == Style::Indent) {
                    if (line.style == Style::Bullet) panel.fill(40, y-16, 9, 9);
                    x += 26;
                }
                panel.transcript(x, y, line);
            }
            panel.fill(36, 1034, 612, 2);
            if (speaking) {
                buttons.clear();
                const bool recording = state.sound == Sound::Recording;
                const bool waiting = state.sound == Sound::Transcribing;
                if (recording) panel.fill(36, 1081, 22, 22);
                panel.type(Bold(), recording ? 76 : 36, 1106,
                           recording ? "Listening" : waiting ? "Transcribing" : "Starting microphone", 395);
                panel.type(Label(), 36, 1157, recording ? "Release AI to review" :
                           waiting ? "Waiting for your Hub" : "Keep holding AI", 385);
                panel.button(Action::CancelAudio, "Cancel", 440, 1070, 208, 94);
                return;
            }
            if (view->busy) {
                if (auto message=loadingTranscript(selected.op,*view)) {
                    paging = localPaging = true;
                    buttons.clear();
                    deck::loading(panel,transcript,message);
                    buttons.push_back({nav::cancelLeft,0,nav::parentWidth,nav::bar,Action::Reader,{},false,Operation::CancelRead});
                    auto turn=[&](int x,Action action) {
                        buttons.push_back({x,deck::transportTop,width/3,height-deck::transportTop,action,{}});
                    };
                    if (earlierPage()) turn(0,Action::PageBack);
                    if (laterPage()) turn(width*2/3,Action::PageNext);
                    return;
                }
            }
            paging = !view->busy && !chat->starting();
            auto counter=transcript.counter(!state.readOnly && !chat->previewOnly);
            if (state.readOnly || chat->previewOnly) {
                bool sample=state.readOnly && !chat->previewOnly && !chat->messages.empty();
                panel.type(Label(),36,1084,notice.empty() ? counter : notice,sample ? 410 : 612,true);
                if (sample) panel.button(Action::Remix,"Remix",460,1042,188,72);
            } else if (ui && notice.empty()) {
                panel.button(Action::Compose, "Write", 36, 1046, 195, 72);
                panel.button(Action::Talk, "Hold to talk", 242, 1046, 243, 72);
                panel.type(Label(), 492, 1092, view->active ? "Active" : "Ready", 156, true);
            } else if (!notice.empty()) panel.type(Label(), 36, 1084, notice);
            else if (state.hasDraft()) {
                panel.type(Label(), 36, 1084, "Unsent draft");
                panel.fill(424, 1045, 224, 70);
                panel.type(Label(), 426, 1090, "Review draft", 220, true, false);
                buttons.push_back({424,1042,224,76,Action::ResumeDraft,{}});
            } else {
                panel.type(Label(),36,1084,view->canTranscribe ? "Hold AI to dictate" : "Reply",277);
                if (!chat->starting()) panel.type(Label(),317,1084,counter,135,true);
                if (!chat->instance.empty()) panel.button(Action::Arrange,"Write",464,1042,184,72);
            }
            if (chat->starting()) return;
            if (panel.theme==Theme::SnowCrash) {
                deck::transport(panel,transcript,view->updates);
                auto add=[&](int n,Action action,Operation op=Operation::None) {
                    buttons.push_back({n*width/3,deck::transportTop,width/3,height-deck::transportTop,action,{},false,op});
                };
                if (paging && transcript.previous()) add(0,Action::PageBack);
                add(1,Action::Reader,Operation::Refresh);
                if (paging && transcript.next()) add(2,Action::PageNext);
                return;
            }
            panel.fill(36,1122,612,1);
            if (!transcript.partial()) panel.fill(36,1120,int(612*(leaf+1)/leaves),4);
            if (paging && transcript.previous()) setting(panel,Action::PageBack,transcript.backLabel(),12,1122,210);
            panel.link(Operation::Refresh,view->updates ? "New reply" : "Latest",232,1122,220,view->updates);
            if (paging && transcript.next()) setting(panel,Action::PageNext,transcript.forwardLabel(),462,1122,210);
            return;
        }
        displayed.reset();
        lines.clear();
        browsing = !view->busy;
        SessionList list{*view, state.readOnly, hasHome, state.readOnly ? 0 : 83, notice,
                         selected.op == Operation::Open ? selected.ref : "", state.kept.get()};
        list.draw(panel, [&](const auto& face, int x, int y, const auto& value, int width) {
            panel.type(face, x, y, value, width);
        }, [&](int x, int y, int w, int h, Request request) {
            auto action = request.op == Operation::None ? Action::Home : Action::Reader;
            buttons.push_back({x,y,w,h,action,std::move(request.ref),false,request.op});
        });
        return;
    }
    if (page == Page::Networks) {
        buttons.push_back({0,0,nav::parentWidth,nav::bar,Action::Back,{}});
        auto status=state.readOnly ? "Signal preview   /   No changes" :
                    wifi.connected ? "Joined   /   "+pocket::WifiSsidLabel(wifi.ssid) : std::string("Tap a signal to inspect it");
        dial.draw<Action>(panel,wifi,status,state.readOnly,[&](Action action,int x,int y,int w,int h,int index=0){
            Button hit{x,y,w,h,action,{}};
            if (action==Action::Select) {
                auto& ap=wifi.access_points[index];
                hit.value=ap.ssid;
                hit.secured=ap.secured;
            }
            hit.word=index;
            buttons.push_back(hit);
        });
        return;
    }
    if (page == Page::Password) {
        buttons.push_back({0,0,nav::parentWidth,nav::bar,Action::Back,{}});
        if (!secured) {
            Stations::openNetwork(panel,ssid);
            buttons.push_back({0,Stations::connectTop,width,height-Stations::connectTop,Action::Join,{}});
        } else {
            nav::heading(panel,"Wi-Fi",state.readOnly ? "Try keys" : "Password");
            typewriter.draw<Action>(panel,password,64,
                state.readOnly ? "Practice only   /   Nothing sent" : pocket::WifiSsidLabel(ssid),
                state.readOnly ? "Done" : password.empty() ? "" : "Join",
                [&](Action action,int x,int y,int w,int h,int value) {
                    if (state.readOnly && action==Action::Join) action=Action::Back;
                    Button hit{x,y,w,h,action,{}};
                    if (action==Action::Key) hit.value=std::string(1,char(value));
                    hit.word=value;
                    buttons.push_back(hit);
                });
        }
        return;
    }

    if (live && view) {
        panel.text(36, 201, "Evener Hub on this Mac", 612, true);
        panel.text(36, 274, "http://" + ui->liveHub, 612, true);
        panel.fill(36, 338, 612, 2);
        if (view->paired) {
            panel.text(36, 475, "Paired. Sends reach real sessions.", 612, true);
            panel.button(Action::Sessions, "Sessions", 36, 1072, 612, 86, true);
            return;
        }
        panel.text(36, 425, "In Hub Settings, open Clients.");
        panel.text(36, 485, "Choose Pair using sound.");
        panel.text(36, 553, "Use the address above and select");
        panel.text(36, 603, "Tailscale. Create an invitation.");
        panel.text(36, 685, "Start listening here, then click");
        panel.text(36, 735, "Play setup sound in the Hub.");
        panel.fill(36, 822, 612, 2);
        panel.text(36, 932, ui->message.empty() ? view->problem : ui->message, 612, true);
        if (ui->listening) panel.button(Action::CancelAudio, "Stop listening", 36, 1072, 612);
        else panel.button(Action::Listen, "Listen on Mac", 36, 1072, 612, 86, true);
        return;
    }
    panel.text(36, 183, "Wi-Fi");
    panel.text(226, 183, wifi.ssid.empty() ? "No network" : pocket::WifiSsidLabel(wifi.ssid), 422);
    if (wifi.connected) panel.text(226, 237, wifi.ip, 422);
    panel.fill(36, 281, 612, 1);
    panel.text(36, 355, "Tailscale");
    if (!wifi.connected) {
        panel.text(226, 355, "Offline");
        panel.text(36, 558, wifi.connecting ? "Joining Wi-Fi..." :
                   !wifi.startup_complete ? "Starting Wi-Fi..." : wifiProblem(wifi.failure), 612, true);
    } else {
        auto label = [&](const char* name) { panel.text(226, 355, name, 422); };
        switch (state.tailnet.stage) {
            case Stage::Login:
                label("Approval needed");
                panel.login(state.tailnet.detail, ui);
                break;
            case Stage::Online:
                label(ui ? "Connected via DERP" : "Connected");
                panel.text(226, 409, state.tailnet.detail, 422);
                panel.text(36, 547, ui ? "Local test network" : "This reader is on your tailnet.", 612, true);
                break;
            case Stage::Failed: label("Could not start"); break;
            case Stage::Denied: label("Access denied"); break;
            case Stage::Stopping: label("Disconnecting..."); break;
            case Stage::Clock: label("Setting the clock..."); break;
            default: label("Connecting..."); break;
        }
    }
    if (ui) {
        if (state.tailnet.stage == Stage::Login)
            panel.button(Action::Approve, "Approve on this Mac", 86, 1078, 512, 82, true);
        if (online && view->paired) panel.button(Action::Sessions, "Sessions", 318, 16, 196, 74);
        else if (online) {
            panel.fill(36, 610, 612, 2);
            panel.text(36, 693, "Pair Hub by sound", 612, true);
            panel.text(36, 765, ui->message.empty() ? view->problem : ui->message, 612, true);
            if (ui->listening) panel.button(Action::CancelAudio, "Stop listening", 36, 1078, 612);
            else {
                panel.button(Action::Chirp, "Use test chirp", 36, 834, 612, 86, true);
                panel.button(Action::Listen, "Listen on Mac", 36, 953, 612);
                panel.button(Action::Play, "Play chirp and listen", 36, 1072, 612);
            }
        }
        return;
    }
    if (view && online) {
        panel.fill(36, 610, 612, 2);
        panel.text(36, 684, view->paired ? "Pair another Hub" : "Pair Evener Hub", 612, true);
        auto notice = state.sound == Sound::Unavailable ? "Microphone unavailable. Try again." :
                      state.sound == Sound::Interrupted ? "Audio interrupted. Try again." :
                      state.sound == Sound::Timeout ? "No complete chirp. Try again." :
                      !view->problem.empty() ? view->problem : "Clients > Pair using sound";
        panel.text(36, 757, notice, 612, true);
        panel.button(Action::Listen, "Listen for chirp", 36, 834, 352, 82, true);
        panel.command(Operation::Pair, "Use card", 414, 834, 234);
    }
    if ((state.issue || state.books) && !showsLogin(state)) setting(panel, Action::Home, "Home", 360, 950, 268);
    if (view && view->paired) panel.button(Action::Sessions, "Sessions", 318, 16, 196, 74);
    if (view && view->paired) panel.button(Action::Settings, "Settings", 36, 945, 292, 76);
    else panel.button(Action::Settings, "Settings", 318, 16, 196, 74);
    if (state.storageError && !showsLogin(state)) panel.text(36, 1036, "Unable to save device settings.", 612, true);
    panel.button(Action::Scan, "Choose Wi-Fi", 36, 1078, 292, 86, !wifi.connected);
    if (wifi.connected || canRejoin(wifi))
        panel.button(Action::Retry, wifi.connected ? "Reconnect" : "Retry Wi-Fi", 356, 1078, 292);
}

Action Screen::previewItem() {
    if (!thumb.pages()) return Action::Reveal;
    bookRequest=thumb.inspect();
    return Action::Book;
}

Action Screen::write(Manuscript::Result result) {
    if (result==Manuscript::Idle) return Action::None;
    if (result==Manuscript::Changed) return Action::Reveal;
    bool apply=result==Manuscript::Review && !editing->local &&
               editing->text.find_first_not_of(Manuscript::spaces)!=std::string::npos;
    if (apply) revision=std::make_shared<Revision>(Revision{writingTo,edited.lock(),std::move(editing->text)});
    editing.reset();
    return apply ? Action::Revise : Action::Reveal;
}

Action Screen::scroll(int steps) {
    if (editing) return steps ? write(editing->step(steps>0 ? -1 : 1)) : Action::None;
    if (page==Page::Password && secured)
        return typewriter.step(password,-steps) ? Action::Reveal : Action::None;
    if (page==Page::Hubs && steps)
        return hubPanel.step(steps>0 ? -1 : 1) ? Action::Reveal : Action::None;
    if (page==Page::Networks && steps)
        return dial.step(steps>0 ? -1 : 1) ? Action::Reveal : Action::None;
    if (page==Page::Themes && steps) {
        themeSplit=settings_ui::splitAt(themeSplit-(steps>0 ? 1 : -1)*height/6);
        return Action::Reveal;
    }
    if (page==Page::ReadingControls && steps) {
        samplePage=settings_ui::turnSample(samplePage,steps<0);
        return Action::Reveal;
    }
    if (switcher) return thumb.open && steps && thumb.turn(steps>0 ? -1 : 1) ? previewItem() : Action::None;
    if (steps) revealed={};
    if (booksVisible() && steps) {
        auto op = steps > 0 ? books::Op::Previous : books::Op::Next;
        if (viewingIllustration) {
            bookRequest={op};
            return Action::Book;
        }
        for (auto& b : buttons) if (b.book.op == op) {
            bookRequest = b.book;
            return Action::Book;
        }
        return Action::None;
    }
    if (editionVisible() && steps) {
        if (editingEdition || editionMenu) return Action::None;
        if (articlePages) {
            if (steps > 0 && articlePage) {
                --articlePage;
                return Action::PageBack;
            }
            if (steps < 0 && articlePage+1 < articlePages) {
                ++articlePage;
                return Action::PageNext;
            }
        }
        auto turn=steps>0 ? article.previous : article.forward;
        if (articlePages && turn.action!=News::None) {
            newsRequest = turn;
            return Action::News;
        }
        const auto action = steps > 0 ? News::Previous : News::Next;
        for (const auto& b : buttons) {
            if (b.news.action != action && b.news.action != (steps > 0 ? News::TopicPrevious : News::TopicNext)
                && !(steps>0 && b.news.action==News::Lead)) continue;
            newsRequest = b.news;
            return Action::News;
        }
        return Action::None;
    }
    if (browsing && steps) {
        auto op = steps > 0 ? Operation::Previous : Operation::Next;
        for (const auto& button : buttons) {
            if (button.op != op) continue;
            selected = {op,button.value};
            browsing = false;
            return Action::Reader;
        }
    }
    if (!paging || !steps) return Action::None;
    if (localPaging) return transcript.moveWithin(steps) ? Action::Reveal : Action::None;
    auto before = transcript.page;
    auto op = transcript.turn(steps);
    if (transcript.page != before) return steps > 0 ? Action::PageBack : Action::PageNext;
    if (op == Operation::None) return Action::None;
    selected = {op};
    paging = false;
    return Action::Reader;
}

Action Screen::drag(int x,int y,int dx,int dy,Profile& request) {
    if (editing) return write(editing->touch(x,y,x+dx,y+dy));
    if (page==Page::Password && secured) {
        for (const auto& b:buttons)
            if ((b.action==Action::Key || b.action==Action::Pick) && x>=b.x && x<b.x+b.width && y>=b.y && y<b.y+b.height)
                return typewriter.drag(password,64,b.action,b.word,dx,dy) ? Action::Reveal : Action::None;
        return Action::None;
    }
    if (paging && showingConversation && !switcher && appearance.theme()==Theme::SnowCrash &&
        deck::shuttle(transcript,x,y,dx,dy)) return Action::Reveal;
    if (browsing && !switcher && appearance.theme()==Theme::SnowCrash) {
        auto hit=deck::drag(x,y,dx,dy,[&](int px,int py) {
            for (const auto& b:buttons)
                if (b.action==Action::Reader && px>=b.x && py>=b.y && px<b.x+b.width && py<b.y+b.height)
                    return Request{b.op,b.value};
            return Request{};
        });
        if (hit.op==Operation::Previous || hit.op==Operation::Next)
            return scroll(hit.op==Operation::Previous ? 1 : -1);
        if (hit.op!=Operation::None) {
            selected=std::move(hit);
            return Action::Reader;
        }
    }
    if (page==Page::Hubs && std::abs(dy)>std::abs(dx) && hubPanel.pull(y,y+dy)) return Action::Reveal;
    if (page==Page::Hubs && std::abs(dx)>=24 && hubPanel.patch(y,x+dx)) return Action::Reveal;
    if (page==Page::Networks && y>=Stations::top && y<Stations::base && dial.count) {
        dial.tune(x+dx);
        return Action::Reveal;
    }
    if (page==Page::Themes && y>=nav::bar && y<settings_ui::proofEnd)
        return touch(x,settings_ui::splitAt(y+dy),request);
    if (adjustingType && drawer==books::Drawer::Margins &&
        y>=books::Typography::sampleTop && y<books::Typography::sampleBottom) {
        auto edit=books::Typography::drag(x,y,dx,dy,previewStyle);
        if (edit.op==books::Op::None) return Action::None;
        if (booksVisible()) {
            bookRequest=edit;
            return Action::Book;
        }
        editionStyle=books::adjusted(editionStyle,edit,true);
        return Action::Typography;
    }
    if (std::max(std::abs(dx),std::abs(dy))>=24) {
        for (const auto& b:buttons) {
            if (b.action!=Action::Sky || y<b.y || y>=b.y+b.height || x<b.x || x>=b.x+b.width) continue;
            int release=x<Sky::scale ? x : std::clamp(x+dx,Sky::west,Sky::east);
            return touch(release,std::clamp(y+dy,b.y,b.y+b.height-1),request);
        }
    }
    if (std::abs(dx)>=24 && std::abs(dx)>=2*std::abs(dy)) {
        for (const auto& b:buttons) {
            if (y<b.y || y>=b.y+b.height || x<b.x || x>=b.x+b.width) continue;
            if (b.action==Action::RefreshEvery || b.action==Action::Timeout)
                return touch(std::clamp(x+dx,nav::inset,width-nav::inset-1),y,request);
            if (page==Page::ReadingControls && y>=settings_ui::sampleTop && y<settings_ui::sampleBottom)
                return scroll(dx<0 ? -1 : 1);
            if (b.book.op==books::Op::Inspect) return touch(std::clamp(x+dx,0,width-1),y,request);
            if (b.action==Action::Brightness || b.action==Action::Warmth) {
                auto scale=settings_ui::lightScale;
                if (!scale.onTrack(x)) return Action::None;
                return touch(scale.clamp(x+dx),y,request);
            }
        }
    }
    auto direction=books::pull(width,height,x,y,dx,dy);
    if (switcher && dy<=-24 && thumb.lift(x,y,std::max(0,y+dy))) return previewItem();
    if (switcher && thumb.open && x>=ThumbIndex::edge && y>=nav::bar &&
        y<ThumbIndex::bottom && std::abs(dy)>=24) {
        thumb.touch(x,std::clamp(y+dy,nav::bar,ThumbIndex::bottom-1));
        return previewItem();
    }
    if (direction==books::Pull::Down && y<nav::bar && canSwitch && !switcher) {
        thumb.pull(y+dy);
        switcher=true;
        return Action::Reveal;
    }
    if (switcher && dy<=-height/10 && -dy>=2*std::abs(dx)) {
        switcher=false;
        return Action::Reveal;
    }
    return pull(direction);
}

Action Screen::pull(books::Pull direction) {
    if (switcher) return Action::None;
    if (readingPage && direction==books::Pull::Up) {
        revealed={};
        drawer=books::Drawer::Quick;
        if (booksVisible()) {
            bookRequest={books::Op::Type};
            return Action::Book;
        }
        editingEdition=true;
        return Action::Typography;
    }
    if (!adjustingType) {
        if (direction==books::Pull::Left || direction==books::Pull::Right)
            return scroll(direction==books::Pull::Left ? -1 : 1);
        return Action::None;
    }
    if (direction==books::Pull::Down) {
        if (booksVisible()) {
            bookRequest={books::Op::Read};
            return Action::Book;
        }
        editingEdition=false;
        return Action::Typography;
    }
    auto next=books::slide(drawer,direction);
    if (next==drawer) return Action::None;
    drawer=next;
    return Action::Reveal;
}

Action Screen::touch(int x, int y, Profile& request) {
    if (y>=height) {
        auto key=frontKey(x,y);
        if (key==FrontKey::Previous) return scroll(1);
        if (key==FrontKey::Next) return scroll(-1);
        if (key!=FrontKey::Home || !hasHome || (homeVisible() && !switcher)) return Action::None;
        // Respect modal screens that require an explicit decision or dismissal.
        bool homeButton=std::any_of(buttons.begin(),buttons.end(),[](const Button& b) {
            return b.action==Action::Home;
        });
        if (!canSwitch && !homeButton && !readingPage && !viewingIllustration &&
            !(booksVisible() && !adjustingType) && page!=Page::Settings &&
            page!=Page::ReadingControls && page!=Page::Themes) return Action::None;
        switcher=sessionMenu=false;
        revealed={};
        openHome();
        return Action::Home;
    }
    if (editing) return write(editing->touch(x,y));
    if (switcherTab && settings_ui::tabAt(x,y,booksVisible() && std::any_of(buttons.begin(),buttons.end(),
        [](const Button& b){ return b.book.op==books::Op::Swap; }))) {
        thumb={};
        switcher=true;
        return Action::Reveal;
    }
    if (fullPage && !switcher) {
        bool link=std::any_of(buttons.begin(),buttons.end(),[&](const Button& b) {
            if (x<b.x || y<b.y || x>=b.x+b.width || y>=b.y+b.height) return false;
            return b.news.action==News::Citation || b.book.op==books::Op::Follow || b.book.op==books::Op::Illustration;
        });
        using Page = books::ReadingPage;
        if (revealed.tap(x,y,link,booksVisible() ? Page::header : nav::bar,booksVisible() ? Page::footer : readingFooter-2))
            return Action::Reveal;
    }
    for (const auto& b : buttons) {
        if (x < b.x || y < b.y || x >= b.x + b.width || y >= b.y + b.height) continue;
        if (switcher) {
            if (b.action==Action::Peek) {
                if (thumb.commitPage(x,y)) {
                    switcher=false;
                    bookRequest={books::Op::Seek,size_t(thumb.at)};
                    return Action::Book;
                }
                thumb.touch(x,y);
                return previewItem();
            }
            if (b.action!=Action::Sky) switcher=false;
            if (b.action==Action::Reveal) return Action::Reveal;
            if (b.action==Action::Settings) settingsReturn=Page::Home;
            if (b.action==Action::Reader || b.action==Action::News || b.action==Action::Book) {
                revealed={};
                openHome();
            }
        } else if (fullPage && b.action!=Action::CleanScreen) revealed={};
        if (b.action!=Action::SessionMenu) sessionMenu=false;
        switch (b.action) {
            case Action::Reader:
                if (homeVisible() || (page==Page::Hubs && (b.op==Operation::Open || b.op==Operation::Live))) page=Page::Status;
                if (b.op == Operation::Back && displayed && !displayed->starting()) {
                    if (bookmarks.size() >= 32) bookmarks.erase(bookmarks.begin());
                    bookmarks[displayed->instance.empty() ? displayed->session.ref : displayed->instance] = transcript.page;
                }
                selected = {b.op, b.value};
                break;
            case Action::Home: openHome(); break;
            case Action::EditionMenu: editionMenu = !editionMenu; break;
            case Action::SessionMenu: sessionMenu = !sessionMenu; break;
            case Action::Evener: page = Page::Status; break;
            case Action::Books: page = Page::Books; break;
            case Action::Book:
                if (homeVisible() && b.book.op==books::Op::Shelf) page=Page::Books;
                if (b.book.op == books::Op::Receive) {
                    receiveFromHome = page == Page::Home;
                    page = Page::Books;
                }
                if (b.book.op == books::Op::Type) drawer = books::Drawer::Type;
                if (b.book.op==books::Op::Keep) revealed={true,false};
                bookRequest = b.book;
                if (b.book.op==books::Op::Inspect) {
                    thumb.previewPage(books::PageDial::destination(x,b.book.index),b.book.index);
                    switcher=true;
                    return previewItem();
                }
                break;
            case Action::Typography:
                if (b.book.op == books::Op::Type) {
                    editingEdition = true;
                    drawer = books::Drawer::Type;
                } else if (b.book.op == books::Op::Read) editingEdition = false;
                else if (b.book.op == books::Op::Page) drawer = books::Drawer(b.book.index);
                else editionStyle = books::adjusted(editionStyle,b.book,true);
                break;
            case Action::Edition: openEdition(); break;
            case Action::PageBack: return scroll(1);
            case Action::PageNext: return scroll(-1);
            case Action::News:
                if (homeVisible()) openEdition();
                editionMenu = false;
                newsRequest = b.news;
                break;
            case Action::Themes: themeSplit=settings_ui::proofMiddle; page=Page::Themes; break;
            case Action::Compare: themeSplit=settings_ui::splitAt(y); return Action::Reveal;
            case Action::ChooseTheme:
                appearance.id=uint8_t(std::atoi(b.value.c_str()));
                page=Page::Settings;
                break;
            case Action::ReadingControls: samplePage=0; page=Page::ReadingControls; break;
            case Action::SampleNext:
            case Action::SampleBack:
                samplePage=settings_ui::turnSample(samplePage,b.action==Action::SampleNext);
                return Action::Reveal;
            case Action::MacConnection: page=Page::MacConnection; break;
            case Action::Settings:
                if (page == Page::Home || page == Page::Status) settingsReturn = page;
                page = Page::Settings;
                break;
            case Action::CrossPoint:
                if (page == Page::Home) settingsReturn = page;
                page = Page::CrossPoint;
                break;
            case Action::HubPreview:
            case Action::Hubs: selected={}; hubPanel={}; page=Page::Hubs; break;
            case Action::Reel: return hubPanel.browse(int(b.word)-1) ? Action::Reveal : Action::None;
            case Action::Socket:
                hubPanel.choose(int(b.word));
                selected={};
                return Action::Reveal;
            case Action::SwitchHub:
                selected = {Operation::SwitchHub, b.value};
                break;
            case Action::RemoveHub: hubPanel.removing=b.value; break;
            case Action::ForgetHub:
                hubPanel.removing.clear();
                selected = {Operation::ForgetHub, b.value};
                page = Page::Hubs;
                break;
            case Action::Scales: preciseLight=!preciseLight; break;
            case Action::Sky:
                (display.night ? display.brightness : settings.brightness)=Sky::brightness(y-b.y+Sky::top);
                if (x>=Sky::scale) (display.night ? display.warmth : settings.warmth)=Sky::warmth(x);
                break;
            case Action::NightMode: display.toggle(settings); break;
            case Action::RefreshEvery: display.interval = std::atoi(b.value.c_str()); break;
            case Action::Brightness: {
                auto& level = display.night ? display.brightness : settings.brightness;
                level = settings_ui::lightScale.select(x,level,false);
                break;
            }
            case Action::Warmth: {
                auto& level = display.night ? display.warmth : settings.warmth;
                level = settings_ui::lightScale.select(x,level,true);
                break;
            }
            case Action::Timeout: settings.sleepMinutes = std::atoi(b.value.c_str()); break;
            case Action::Feedback: settings.feedback = !settings.feedback; break;
            case Action::Network: page = Page::Network; break;
            case Action::Remix:
                if (!displayed || displayed->messages.empty()) return Action::None;
                writingTo=displayed;
                editing.emplace().excerpt(*displayed);
                return Action::Reveal;
            case Action::Arrange: {
                auto review=edited.lock();
                if (!review) writingTo=displayed;
                if (!writingTo || (review && (review->sending || review->uncertain || review->retryAudio))) return Action::None;
                editing.emplace().open(review ? review->draft : "",8000);
                if (review && !review->draft.empty()) editing->set(Manuscript::Words);
                selectedWord=std::string::npos;
                return Action::Reveal;
            }
            case Action::SelectWord:
                selectedWord = selectedWord == b.word ? std::string::npos : b.word;
                break;
            case Action::DraftEarlier: ++draftPage; selectedWord = std::string::npos; break;
            case Action::DraftLater: if (draftPage) --draftPage; selectedWord = std::string::npos; break;
            case Action::CloseDraft:
            case Action::UndoWord: draftPage = 0; break;
            case Action::Sessions: page = page == Page::Settings ? settingsReturn : Page::Status; break;
            case Action::Tune: dial.tune(x); return Action::Reveal;
            case Action::TuneRow: dial.at=int(b.word); return Action::Reveal;
            case Action::Survey:
            case Action::Scan:
                if (page != Page::Networks) networkReturn = page;
                page = Page::Networks;
                dial={};
                break;
            case Action::Previous: dial.at=dial.first()-Stations::rows; break;
            case Action::Next: dial.at=dial.first()+Stations::rows; break;
            case Action::Practice:
            case Action::Select:
                ssid = b.value;
                secured = b.secured || b.action==Action::Practice;
                password.clear();
                typewriter={};
                page = Page::Password;
                break;
            case Action::Back:
                password.clear();
                page = page == Page::Password ? Page::Networks : networkReturn;
                break;
            case Action::Pick: case Action::Flip: case Action::Insert: case Action::End:
                return typewriter.apply(password,64,b.action,b.word) ? Action::Reveal : Action::None;
            case Action::Key: case Action::Shift: case Action::Symbols: case Action::Erase:
                typewriter.apply(password,64,b.action,b.word);
                break;
            case Action::Join:
                request = {};
                ssid.copy(request.ssid, sizeof(request.ssid) - 1);
                password.copy(request.password, sizeof(request.password) - 1);
                password.clear();
                page = networkReturn;
                break;
            default: break;
        }
        return b.action;
    }
    // Links and explicit controls take precedence over the reading zones.
    if (fullPage && editionVisible() && y>=revealed.first() && y<revealed.end(readingFooter-2))
        return nav::middleThird(x) ? Action::None : scroll(x<width/3 ? 1 : -1);
    if (paging && y>=nav::bar && y<1034) {
        if (x<width/3 || x>=2*width/3) return scroll(x<width/3 ? 1 : -1);
        sessionMenu=true;
        return Action::SessionMenu;
    }
    if (switcher) return Action::None;
    if (editionVisible() && articlePages && !buttons.empty() && !editingEdition && !editionMenu && y>=readingTop) {
        if (y>=readingFooter) {
            if (x>=220 && x<444) return Action::CleanScreen;
        } else if (x<width/3 || x>=2*width/3) return scroll(x<width/3 ? 1 : -1);
        else {
            editionMenu=true;
            return Action::EditionMenu;
        }
    }
    return Action::None;
}
}
