#include "screen.h"
#include "typefaces.h"
#include "qrcodegen.h"
#include <algorithm>
#include <ctime>
#include <cstring>
#include <cstdlib>

namespace evener {
namespace {
constexpr size_t rows = 7;
constexpr char fallback = 32;

int textMargin(const books::Format& f) {
    constexpr int margins[] = {20,36,58};
    return margins[f.margin];
}

const plus_font::Font& readingFace(const plus_font::Font& standard, Style style, char mask,
                                   bool small = false, const books::Format* f = nullptr) {
    if (mask & fallback) return standard;
    if (style == Style::Code || (mask & InlineCode)) return Mono();
    if (f) {
        bool bold = style == Style::Heading || (mask & Strong);
        int pixels = f->pixels();
        if (style == Style::Heading) pixels = pixels<35 ? 35 : pixels==35 ? 42 : 49;
        return bodyFace(f->font,pixels,bold,style == Style::Quote || (mask & Emphasis));
    }
    if (style == Style::Heading || (mask & Strong)) return small ? SmallBold() : Bold();
    if (mask & Emphasis) return small ? SmallItalic() : Italic();
    return small ? SmallBook() : Book();
}

struct Panel {
    const plus_font::Font& font;
    uint8_t* pixels;
    std::vector<Button>& controls;
    bool night;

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
        if (night) for (auto& rect : page.pictures) {
            int top = std::max(rect.top,from), bottom = std::min(rect.bottom,from+height);
            if (bottom>top) keepContrast(rect.left,to+top-from,rect.right-rect.left,bottom-top);
        }
    }

    void fill(int x, int y, int w, int h) {
        const int bottom = std::min(Screen::height,y+h), right = std::min(Screen::width,x+w);
        for (int row = std::max(0,y); row < bottom; ++row)
            for (int col = std::max(0,x); col < right; ++col)
                pixels[row * Screen::stride + col / 8] |= 0x80 >> (col % 8);
    }

    void picture(const InkImage& image, int x, int y) {
        const int stride = (image.width+7)/8;
        if (x<0 || y<0 || x+image.width>Screen::width || y+image.height>Screen::height ||
            image.bits.size()!=size_t(stride*image.height)) return;
        for (int row=0; row<image.height; ++row) {
            auto src = image.bits.data()+row*stride;
            auto dst = pixels+(row+y)*Screen::stride;
            for (int i=0; i<image.width; ++i)
                if (src[i/8] & (128>>(i%8))) dst[(x+i)/8] |= 128>>((x+i)%8);
        }
        keepContrast(x,y,image.width,image.height);
    }

    void type(const plus_font::Font& face, int x, int baseline, std::string value, int width = 612,
              bool center = false, bool black = true) {
        const auto& font = plus_font::MeasureText(face, value.data(), value.size()).missing_glyphs ? this->font : face;
        auto measure = [&] { return plus_font::MeasureText(font, value.data(), value.size()).width; };
        if (measure() > width) {
            const int budget = width - plus_font::MeasureText(font, "...", 3).width;
            if (budget < 0) return;
            int used = 0;
            size_t last = 0;
            while (last < value.size()) {
                size_t end = last+1;
                while (end < value.size() && (static_cast<unsigned char>(value[end]) & 0xc0) == 0x80) ++end;
                used += plus_font::MeasureText(font, value.data()+last, end-last).width;
                if (used > budget) break;
                last = end;
            }
            value.resize(last);
            value += "...";
        }
        if (center) x += (width - measure()) / 2;
        plus_font::Surface1bpp surface{pixels, Screen::bytes, Screen::width, Screen::height, Screen::stride, true};
        plus_font::DrawText(font, surface, value.data(), value.size(), x, baseline, black);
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
            type(face, x, y, run, width, false, !code);
            if (f && !code) {
                // The single-weight faces use a second strike for emphasis.
                bool strong = line.style == Style::Heading || (mask & Strong);
                if (f->heavier || (strong && face.spec().weight < 600)) type(face,x+1,y,run,width);
                if (f->heavier && strong && face.spec().weight < 600) type(face,x,y+1,run,width);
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
    panel.type(Label(), 394, 336, page ? "Via Hub" : ui.cloud ? "LunaRoute" : "On this Mac", 254, true);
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
    if (selected) panel.fill(x, y+4, w, 70);
    panel.type(Label(), x+3, y+48, title, w-6, true, !selected);
    panel.controls.push_back({x,y,w,78,action,std::move(value)});
}

void home(Panel& p, const Snapshot& state) {
    p.type(Label(), 36, 62, "METALIO   /   PLUS");
    if (state.battery >= 0) p.type(Label(), 540, 62, std::to_string(state.battery)+"%", 108, true);
    p.fill(36, 91, 612, 3);
    p.type(Title(), 34, 183, "Home");
    setting(p, Action::Settings, "Settings", 481, 132, 167);
    auto app = [&](Action action, int y, const char* title, const std::string& detail) {
        p.fill(36, y, 612, 2);
        const int x = 48;
        if (action == Action::Books) {
            for (int j=0; j<3; ++j) {
                const int spine = x+24*j;
                const int h = j==1 ? 73 : 61;
                p.fill(spine, y+125-h, 18, h-16);
                p.fill(spine, y+115, 18, 10);
            }
        } else if (action == Action::Edition) {
            p.fill(x, y+54, 76, 7);
            for (int i = 0; i < 4; ++i) {
                p.fill(x, y+72+i*13, 34, 5);
                p.fill(x+42, y+72+i*13, i == 3 ? 17 : 34, 5);
            }
        } else {
            for (int i = 0; i < 3; ++i) p.fill(x, y+56+i*22, i == 1 ? 46 : 76, 12);
        }
        p.type(Title(), 171, y+90, title);
        p.type(Label(), 171, y+145, detail, 418);
        for (int i = 0; i < 14; ++i) {
            p.fill(617+i, y+86+i, 4, 4);
            p.fill(617+i, y+114-i, 4, 4);
        }
        p.controls.push_back({24,y,636,205,action,{}});
    };
    auto view = state.reading;
    app(Action::Evener, 242, "Evener", view && view->conversation ?
        view->conversation->session.title : "Sessions and projects");
    int y = 447;
    if (state.issue) {
        app(Action::Edition, y, "Edition", state.issue->article ? state.issue->article->title : "Front page and stories");
        y += 205;
    }
    if (state.books) {
        auto detail = state.books->title.empty() ? "Library and bookmarks" : state.books->title;
        if (state.incoming && state.incoming->active)
            detail = "Taildrop   /   "+std::to_string(state.incoming->percent)+"%";
        else if (state.incoming && state.incoming->saved && state.books->title.empty())
            detail = "Received   /   "+state.incoming->file;
        app(Action::Books, y, "Books", detail);
        y += 205;
    }
    p.fill(36, y, 612, 2);
    p.type(Label(), 36, 1020, state.tailnet.stage == Stage::Online ? "Tailscale connected" : "Network settings", 371);
    p.controls.push_back({24,960,385,82,Action::Network,{}});
#ifdef EVENER_TRIAL
    setting(p, Action::CrossPoint, "CrossPoint", 436, 972, 212);
#endif
    p.button(Action::Standby, "Sleep now", 36, 1074, 612, 90);
}

void typography(Panel& p, const books::Format& f, bool edition, bool page, bool fontReady = true) {
    using books::Op;
    auto choice = [&](Op op, size_t index, int x, int y, int w, const std::string& title, bool selected) {
        bool local = edition || op == Op::Page;
        if (selected) p.fill(x+3,y+5,w-6,70);
        p.type(Label(),x+6,y+49,title,w-12,true,!selected);
        p.controls.push_back({x,y,w,80,local ? Action::Typography : Action::Book,{}});
        p.controls.back().book = {op,index};
    };
    p.type(Serif(42,true),30,67,edition ? "Edition" : "Books",206);
    p.type(Label(),246,64,"READING",204,true);
    choice(Op::Read,0,504,14,154,"Done",true);
    p.fill(30,106,624,3);
    p.fill(30,429,624,2);
    if (!fontReady) p.type(Label(),30,471,"Source Serif is filling in for this section.",624,true);
    const char* presets[] = {"Compact","Classic","Open"};
    for (size_t i=0; i<3; ++i) {
        auto config = books::adjusted(f,{Op::Preset,i},edition);
        choice(Op::Preset,i,30+208*i,482,208,presets[i],config==f);
    }
    p.fill(30,585,624,1);
    for (int i=0; i<2; ++i) {
        int x = 30+i*312;
        p.type(Serif(35,true),x,640,i ? "Page" : "Type",312,true);
        p.controls.push_back({x,586,312,82,Action::Typography,{}});
        p.controls.back().book = {Op::Page,size_t(i)};
    }
    p.fill(30,663,624,1);
    p.fill(page ? 342 : 30,658,312,6);
    auto row = [&](Op op, const char* name, int y, int selected, std::initializer_list<const char*> values) {
        p.type(SmallBold(),30,y+50,name,186);
        int i = 0, w = 438/int(values.size());
        for (auto value : values) {
            choice(op,i,216+w*i,y,w,value,selected==i);
            ++i;
        }
    };
    if (!page) {
        p.type(Label(),30,707,"Typeface",200);
        if (!edition) {
            bool builtIn = f.font == books::readingFaces[books::faceIndex(f.font)];
            p.type(Label(),240,707,builtIn ? "Publisher & card fonts  >" : f.font+"  >",414,true);
            p.controls.push_back({216,668,438,54,Action::Book,{}});
            p.controls.back().book = {Op::Fonts};
        }
        for (size_t i=0;i<books::readingFaces.size();++i)
            choice(Op::Face,i,30+156*i,722,156,i ? books::readingFaces[i] : "Serif",f.font==books::readingFaces[i]);
        p.type(SmallBold(),30,877,"Size",156);
        constexpr int sizes[] = {3,0,1,2,4};
        for (int i=0; i<5; ++i) {
            books::Format option{sizes[i]};
            choice(Op::Size,sizes[i],194+92*i,827,92,std::to_string(option.pixels()),f.size==sizes[i]);
        }
        row(Op::Weight,"Ink",953,f.heavier,{"Regular","Darker"});
        row(Op::Leading,"Line space",1079,f.leading,{"Tight","Normal","Open"});
    } else {
        constexpr int gap = 103;
        row(Op::Margin,"Margins",692,f.margin,{"Slim","Normal","Wide"});
        row(Op::Justify,"Alignment",692+gap,f.justified,{"Left","Justified"});
        row(Op::Paragraph,"Paragraph",692+2*gap,f.paragraph,{"None","Small","Open"});
        row(Op::Indent,"First line",692+3*gap,f.indent,{"Flush","Indent","Deep"});
        if (!edition) row(Op::Hyphens,"Hyphens",692+4*gap,f.hyphens,{"Off","Book"});
    }
}

void bookPage(Panel& p, const books::View& view, const Snapshot& state, bool pageOptions) {
    using books::Op;
    using books::Mode;
    auto area = [&](Op op, int x, int y, int w, int h, size_t index = 0) {
        p.controls.push_back({x,y,w,h,Action::Book,{}});
        p.controls.back().book = {op,index};
    };
    auto link = [&](Op op, const std::string& title, int x, int y, int w, bool selected = false, size_t index = 0) {
        if (selected) p.fill(x,y+4,w,72);
        p.type(Label(),x+4,y+49,title,w-8,true,!selected);
        area(op,x,y,w,80,index);
    };
    auto number = [](size_t i, size_t count) {
        return std::to_string(i+1)+"  /  "+std::to_string(count);
    };
    if (view.mode == Mode::Receive) {
        auto& t = state.incoming;
        p.type(Label(),36,62,"BOOKS   /   TAILSCALE");
        p.fill(36,91,612,3);
        p.type(Title(),34,183,"Taildrop");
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
        p.fill(36,1038,612,2);
        link(Op::Shelf,"Back to library",36,1072,612,true);
        return;
    }
    if (view.mode == Mode::Illustration && view.sheet) {
        p.sheet(*view.sheet);
        area(Op::Read,0,0,684,1216);
        return;
    }
    if (view.mode == Mode::Reading && view.sheet) {
        p.sheet(*view.sheet);
        p.type(Label(),104,40,view.page ? view.chapter : view.title,476,true);
        if (!view.canReturn) {
            p.type(SmallBold(),0,43,"Aa",100,true);
            area(Op::Type,0,0,104,68);
        }
        if (view.canReturn) link(Op::Return,"<",0,0,76);
        if (view.marked) {
            p.fill(614,0,30,37);
            for (int j=0; j<14; ++j) {
                p.fill(614,37+j,15-j,1);
                p.fill(629+j,37+j,15-j,1);
            }
        }
        area(Op::ToggleMark,580,0,104,80);
        p.fill(42,1154,600,1);
        p.fill(42,1152,int(600*(view.page+1)/view.pages),5);
        if (view.error.empty()) {
            p.type(Label(),42,1194,"Chapter "+number(view.section,view.sections),378);
            p.type(Label(),416,1194,"Page "+number(view.page,view.pages),244,true);
        } else p.type(Label(),42,1194,view.error,600,true);
        for (size_t i=0; i<view.sheet->links.size(); ++i) {
            auto& h = view.sheet->links[i];
            area(Op::Follow,h.left-8,h.top,h.right-h.left+16,h.bottom-h.top,i);
        }
        for (size_t i=0; i<view.sheet->pictures.size(); ++i) {
            auto& h = view.sheet->pictures[i];
            area(Op::Illustration,h.left,h.top,h.right-h.left,h.bottom-h.top,i);
        }
        p.controls.push_back({410,1152,274,64,Action::CleanScreen,{}});
        if (view.previous) area(Op::Previous,0,72,222,1080);
        if (view.next) area(Op::Next,462,72,222,1080);
        area(Op::Menu,0,0,684,1216);
        return;
    }
    if (view.opening) {
        p.type(Title(),36,586,"Opening library...",612,true);
        return;
    }
    if (view.mode == Mode::Type) {
        if (view.sheet) {
            // Cut between lines so descenders and diacritics stay intact.
            auto start = view.sheet->ink.data()+60*Screen::stride;
            int h = 294;
            while (h>218 && std::any_of(start+h*Screen::stride,start+(h+1)*Screen::stride,
                                         [](uint8_t byte) { return byte != 0; })) --h;
            p.sheet(*view.sheet,60,121,h==218 ? 294 : h);
        }
        typography(p,view.format,false,pageOptions,view.fontReady);
        return;
    }
    bool shelf = view.mode == Mode::Shelf;
    if (shelf && !view.folder.empty()) link(Op::Parent,"< Up",12,12,145);
    else if (shelf || view.mode == Mode::Menu) setting(p,Action::Home,"< Home",12,12,145);
    else if (view.mode == Mode::Fonts) link(Op::Type,"< Type",12,12,145);
    else link(Op::Menu,"< Book",12,12,145);
    p.type(Title(),164,68,"Books",356,true);
    if (shelf) link(Op::Refresh,"Rescan",512,12,155);
    else link(Op::Read,"Read",512,12,155,true);
    p.fill(36,102,612,3);
    if (view.mode == Mode::Menu) {
        p.type(Label(),36,166,"NOW READING");
        p.type(Title(),34,244,view.title);
        p.type(Italic(),36,298,view.author);
        p.type(Book(),36,384,view.chapter,390);
        p.type(Label(),436,384,number(view.page,view.pages),212,true);
        p.fill(36,422,612,2);
        auto row = [&](Op op, int y, const std::string& name) {
            p.type(Bold(),48,y+64,name,545);
            p.type(Label(),594,y+60,">",54,true);
            p.fill(36,y+101,612,1);
            area(op,24,y,636,102);
        };
        row(Op::Contents,424,"Contents");
        row(Op::Type,526,"Reading settings");
        row(Op::ToggleMark,628,view.marked ? "Remove bookmark" : "Bookmark this page");
        row(Op::Marks,730,"Bookmarks");
        row(Op::Shelf,832,"Library");
        if (view.canReturn) row(Op::Return,934,"Return to passage");
        p.type(Label(),36,1090,view.error.empty() ? "Turn pages with the side keys or tap the edges." : view.error,612,true);
        p.type(Label(),36,1138,"Tap the page number to clean the screen.",612,true);
        return;
    }
    auto title = shelf ? (view.folder.empty() ? "Library" : view.folder.substr(0,view.folder.size()-1)) :
                 view.mode == Mode::Fonts ? "Typeface" :
                 view.mode == Mode::Contents ? "Contents" : "Bookmarks";
    p.type(Title(),34,191,title,462);
    p.type(Label(),496,182,std::to_string(view.total)+(view.total == 1 ? " item" : " items"),152,true);
    int y = 237;
    for (size_t i=0; i<view.rows.size(); ++i) {
        auto& row = view.rows[i];
        p.fill(36,y,612,1);
        if (row.folder) {
            p.fill(44,y+47,34,7);
            p.fill(44,y+56,58,40);
        } else if (shelf) {
            p.fill(51,y+35,45,65);
            for (int j=0; j<4; ++j)
                p.fill(40,y+39+j*17,6,10);
        } else p.type(Label(),36,y+77,std::to_string(view.offset+i+1),66,true);
        if (row.recent) p.fill(36,y,612,4);
        p.type(Bold(),132,y+60,row.title,511);
        p.type(Label(),132,y+102,row.detail,511);
        area(Op::Select,24,y,636,132,i);
        y += 132;
    }
    if (!view.total && !shelf) {
        p.type(Bold(),36,476,"No bookmarks yet",612,true);
        p.type(Book(),36,564,"Tap the top right of a page",612,true);
        p.type(Book(),36,611,"to save your place.",612,true);
    }
    if (!view.error.empty()) p.type(Label(),36,1068,view.error,612,true);
    else if (view.mode == Mode::Fonts) p.type(Label(),36,1068,"Add TTF or OTF files in /Fonts on your card.",612,true);
    else if (shelf && !view.card) p.type(Label(),36,1068,"Add EPUBs on a microSD card.",612,true);
    else if (shelf && view.canReceive) {
        p.type(Label(),36,1068,"Read sample",288,true);
        p.type(Label(),360,1068,"Taildrop",288,true);
        area(Op::Sample,36,1029,288,58);
        area(Op::Receive,360,1029,288,58);
    } else if (shelf) link(Op::Sample,"Read sample",234,1031,216);
    p.fill(36,1087,612,2);
    if (view.previous) link(Op::Previous,"Previous",36,1101,186);
    if (view.next) link(Op::Next,"More",462,1101,186);
    if (view.total) p.type(Label(),225,1150,number(view.offset/6,(view.total+5)/6),234,true);
}

std::string topicName(const Section& story) {
    return story.topic.empty() ? "More stories" : story.topic;
}

void sectionPreview(Panel& p, const Section& story, size_t index, int y, bool heading, int height) {
    p.fill(20,y,644,heading ? 3 : 1);
    if (heading) p.type(Label(),20,y+32,topicName(story),644);
    auto continued = [&](const plus_font::Font& face, int baseline, std::string line) {
        // Leave the last whole word visible. The panel can still clip an
        // unbroken string at a UTF-8 boundary when it fills the entire row.
        int available = 644 - plus_font::MeasureText(face,"...",3).width;
        while (plus_font::MeasureText(face,line.data(),line.size()).width > available) {
            auto space = line.rfind(' ');
            if (space == line.npos || !space) break;
            line.resize(space);
        }
        p.type(face,20,baseline,line+"...",644);
    };
    std::vector<Line> title, blocks, teaser;
    wrap(p.font,story.title,title,Style::Heading,{},true,true);
    int baseline = y + (heading ? 75 : 50);
    for (size_t i=0; i<title.size() && i<2; ++i) {
        if (i == 1 && title.size()>2) continued(SmallBold(),baseline,title[i].text);
        else p.transcript(20,baseline,title[i],true);
        baseline += 36;
    }
    std::string text;
    if (parseMarkdown(story.text,blocks)) {
        for (const auto& block : blocks) {
            if (block.text.empty()) continue;
            if (!text.empty()) text += " ";
            text += block.text;
            if (text.size()>600) break;
        }
    } else text = story.text;
    wrap(p.font,text,teaser,Style::Body,{},true,true);
    baseline += title.size() > 1 ? 2 : 8;
    for (size_t i=0; i<teaser.size() && i<3; ++i) {
        if (i == 2 && teaser.size()>3) continued(SmallBook(),baseline,teaser[i].text);
        else p.transcript(20,baseline,teaser[i],true);
        baseline += 37;
    }
    std::string names;
    std::vector<std::string> outlets;
    for (const auto& source : story.credits) {
        if (source.outlet.empty() || std::find(outlets.begin(),outlets.end(),source.outlet)!=outlets.end()) continue;
        outlets.push_back(source.outlet);
        if (!names.empty()) names += "  /  ";
        names += source.outlet;
    }
    p.type(Label(),20,std::min(y+height-16,baseline+9),names,644);
    p.controls.push_back({12,y,660,height,Action::News,{}});
    p.controls.back().news = {story.kind=="article" ? News::Single : News::Section,index};
}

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

void composeSections(Panel& p, const std::shared_ptr<const Paper>& paper, SectionIndex& index) {
    if (index.paper.lock()==paper) return;
    index.paper = paper;
    index.pages.clear();
    int remaining = 0;
    for (size_t i=0; i<paper->sections.size(); ++i) {
        const auto& story = paper->sections[i];
        if (story.kind!="topic") continue;
        std::vector<Line> lines, blocks;
        wrap(p.font,story.title,lines,Style::Heading,{},true,true);
        size_t heading = lines.size();
        if (parseMarkdown(story.text,blocks)) {
            for (const auto& b : blocks)
                wrap(p.font,b.text,lines,b.style,b.marks,true,true);
        } else wrap(p.font,story.text,lines,Style::Body,{},true,true);
        // Keep a short brief together. For a multi-page brief repeat its
        // heading when practical, leaving at least two lines on the last page.
        constexpr size_t capacity = (readingHeight-84)/37;
        size_t start = 0;
        do {
            SectionIndex::Brief brief{i,{}};
            if (start && heading<=2) brief.lines.assign(lines.begin(),lines.begin()+heading);
            size_t count = std::min(lines.size()-start,capacity-brief.lines.size());
            if (lines.size()-start==count+1) --count;
            brief.lines.insert(brief.lines.end(),lines.begin()+start,lines.begin()+start+count);
            if (brief.height()>remaining) {
                index.pages.emplace_back();
                remaining = readingHeight;
            }
            remaining -= brief.height();
            index.pages.back().push_back(std::move(brief));
            start += count;
        } while (start<lines.size());
    }
}

void drawBrief(Panel& p, const Issue& issue, const SectionIndex::Brief& brief, int y) {
    size_t index = brief.index;
    const auto& story = issue.paper->sections[index];
    int height = brief.height();
    p.fill(20,y,644,1);
    int baseline = y+43;
    for (const auto& line : brief.lines) {
        p.transcript(20,baseline,line,true);
        baseline += 37;
    }
    int footer = y+height-60;
    if (!story.topicID) {
        bool sources = issue.local && !story.sources.empty();
        std::string label = story.dimmed ? "Muted   /   " : "";
        p.type(Label(),20,footer+42,label+(sources ? "Brief sources  >" : "Brief only"));
        if (sources) {
            p.controls.push_back({0,footer,320,60,Action::News,{}});
            p.controls.back().news = {News::Sources,index};
        }
        return;
    }
    // Only the First story link is outside the brief's story list target.
    std::string label = story.dimmed ? "Muted   /   " : "Story list   /   ";
    p.type(Label(),20,footer+42,label+std::to_string(story.unread)+" unread  >",414);
    p.type(Label(),444,footer+42,"First story  >",240,true);
    p.controls.push_back({0,y,Screen::width,footer-y,Action::News,{}});
    p.controls.back().news = {News::Topic,index};
    p.controls.push_back({0,footer,444,60,Action::News,{}});
    p.controls.back().news = {News::Topic,index};
    p.controls.push_back({444,footer,240,60,Action::News,{}});
    p.controls.back().news = {News::Full,index};
}

void composeArticle(Panel& p, EditionLayout& layout, const books::Format& f, const std::string& key,
                    const std::string& title, const std::string& text, const Section* section,
                    size_t& page, size_t& returnOffset, int imageHeight) {
    bool same = layout.key == key;
    if (same && layout.format == f && layout.imageHeight==imageHeight) {
        if (page != layout.shown && page < layout.starts.size()) {
            layout.anchor = layout.positions[layout.starts[page]].offset;
            layout.shown = page;
        }
        return;
    }
    // Anchor the first visible byte across repeated size changes and trips
    // through a linked source. A page number has no meaning after reflow.
    size_t anchor = same ? layout.anchor : section ? returnOffset : 0;
    if (!same && section) returnOffset = 0;
    layout = {};
    layout.key = key;
    layout.format = f;
    layout.anchor = anchor;
    layout.imageHeight = imageHeight;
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
    if (section && section->kind=="story") {
        size_t at = pos.empty() ? 0 : pos.back().offset+lines.back().text.size()+1;
        for (size_t i=0; i<section->credits.size(); ++i) pos.push_back({at+i,20,i==0 ? 12 : 0,0});
    }
    const int bodyAdvance = lineAdvance(f,Style::Body);
    int y = imageHeight ? imageHeight+14 : 0;
    page = 0;
    layout.starts.push_back(0);
    for (size_t i=0; i<pos.size(); ++i) {
        bool credit = section && i>=lines.size();
        Style style = i<lines.size() ? lines[i].style : Style::Body;
        int advance = credit ? 80 : style==Style::Body ? bodyAdvance : lineAdvance(f,style);
        int gap = y ? pos[i].top : 0;
        int keep = style==Style::Heading && i+1<pos.size() ? bodyAdvance+12 : 0;
        if (y && y+gap+advance+keep>readingHeight) {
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
                 const Story* source = nullptr) {
    const auto& f = layout.format;
    size_t first = preview ? layout.sampleStart() : layout.starts[page];
    size_t end = !preview && page+1<layout.starts.size() ? layout.starts[page+1] : layout.positions.size();
    int sampleY = 119;
    for (size_t i=first; i<end; ++i) {
        const auto& pos = layout.positions[i];
        int y = preview ? sampleY : readingTop+pos.top;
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
                if (y+px+10>420) break;
                // Positions restart at the top on each page. Join those
                // pages without losing the paragraph gaps within a page.
                sampleY += i+1<end && layout.positions[i+1].top>pos.top
                    ? layout.positions[i+1].top-pos.top : lineAdvance(f,line.style);
            }
            if (line.style == Style::Quote) p.fill(pos.x-24,y+4,3,px+3);
            p.transcript(pos.x,y+px-2,line,false,section,&f,pos.extra);
        } else if (section) {
            if (preview && y+80>420) break;
            sampleY += 80;
            size_t index = i-layout.lines.size();
            if (index >= section->credits.size()) break;
            const auto& credit = section->credits[index];
            p.fill(20,y,644,1);
            p.type(Label(),20,y+29,credit.outlet,588);
            p.type(Label(),618,y+29,">",44,true);
            p.type(SmallBold(),20,y+65,credit.title,644);
            p.controls.push_back({12,y,660,80,Action::News,{}});
            p.controls.back().news = {News::Citation,index};
        }
    }
    if (preview) p.controls.clear();
}

void editionPage(Panel& p, const Issue& issue, bool online, SectionIndex& index, EditionLayout& layout,
                 size_t& page, size_t& pages, size_t& returnOffset, const books::Format& f,
                 bool& editing, bool pageOptions, bool& menu) {
    bool readable = issue.paired && !issue.storage &&
                    (issue.article || (issue.front && issue.contents==News::None && issue.brief()));
    bool sectionList = issue.front && (issue.contents==News::Topics || issue.contents==News::Topic);
    auto photo = issue.image.get();
    if (photo && ((!issue.front || (issue.article && issue.contents!=News::Topic)) ||
        !photo->width || !photo->height || photo->width>576 || photo->height>288 ||
        photo->bits.size()!=size_t((photo->width+7)/8*photo->height))) photo = nullptr;
    int imageHeight = photo ? photo->height : 0;
    if (!readable) editing = false;
    if ((!readable && !sectionList) || issue.storage) menu = false;
    if (menu) {
        pages = 0;
        setting(p,Action::Home,"< Home",12,12,146);
        p.type(Title(),168,68,"Edition",348,true);
        setting(p,Action::EditionMenu,"Close",526,12,146);
        int y = 112;
        auto destination = [&](News action, const char* name) {
            p.fill(30,y,624,1);
            p.type(Serif(35,true),36,y+74,name,528);
            p.type(Label(),586,y+70,">",72,true);
            p.controls.push_back({20,y,644,116,Action::News,{}});
            p.controls.back().news = {action};
            y += 116;
        };
        destination(News::Paper,"Paper");
        destination(News::Topics,"Sections");
        destination(News::Stories,"Stories");
        destination(News::Inbox,"Inbox");
        destination(News::Feeds,"Feeds");
        destination(News::Saved,"Saved");
        if (issue.topic && issue.article && issue.contents==News::Topic && online)
            destination(News::Save,issue.article->saved ? "Unsave" : "Save");
        destination(News::Storage,"Sync");
        if (readable && !issue.article && issue.local && !issue.brief()->sources.empty() &&
            issue.brief()->credits.empty()) destination(News::Sources,"Brief sources");
        return;
    }
    if (!issue.paired) {
        layout = {};
        returnOffset = 0;
    }
    if (readable) {
        const Section* section = issue.article ? nullptr : issue.brief();
        if (issue.article) {
            const auto& article = *issue.article;
            const auto key = "article/"+article.id+"/"+article.title+"/"+
                             std::to_string(std::hash<std::string>{}(article.text));
            if (issue.front && issue.contents!=News::Topic && layout.key != key) returnOffset = layout.anchor;
            composeArticle(p,layout,f,key,article.title,article.text,nullptr,page,returnOffset,imageHeight);
        } else {
            auto key = "paper/"+issue.paper->date+"/"+std::to_string(issue.section)+"/"+section->title+
                       "/"+section->kind+"/"+std::to_string(section->credits.size())+
                       "/"+std::to_string(std::hash<std::string>{}(section->text));
            bool last = issue.endOfLead && layout.key.empty();
            composeArticle(p,layout,f,key,section->title,section->text,section,page,returnOffset,imageHeight);
            if (last && !layout.positions.empty()) {
                page = layout.shown = layout.starts.size()-1;
                layout.anchor = layout.positions[layout.starts[page]].offset;
            }
        }
        if (editing) {
            drawArticle(p,layout,section,page,true,issue.article.get());
            typography(p,f,true,pageOptions);
            return;
        }
        p.type(SmallBold(),504,49,"Aa",80,true);
        p.controls.push_back({500,0,88,78,Action::Typography,{}});
        p.controls.back().book = {books::Op::Type};
    }
    auto link = [&](News action, const std::string& label, int x, int y, int width, bool solid = false, size_t value = 0) {
        if (solid) p.fill(x, y+4, width, 72);
        p.type(Label(), x+4, y+49, label, width-8, true, !solid);
        if (issue.busy) return;
        p.controls.push_back({x,y,width,80,Action::News,{}});
        p.controls.back().news = {action,value};
    };
    auto row = [&](int y, int height, size_t index) {
        p.fill(36, y, 612, 1);
        if (issue.busy) return;
        p.controls.push_back({24,y,636,height,Action::News,{}});
        p.controls.back().news = {News::Open, index};
    };
    auto notice = issue.busy ? "Loading..." : !issue.error.empty() ? issue.error : "";
    if (issue.storage) {
        const auto& info = issue.offline;
        link(News::Back, "< Back", 12, 13, 146);
        p.type(Title(), 170, 69, "Edition", 344, true);
        p.fill(36,101,612,4);
        p.type(Label(),36,172,"SYNC");
        p.type(Title(),35,251,std::to_string(info.available)+(info.available == 1 ? " post" : " posts"));
        auto used = (info.bytes+1048575)/1048576;
        auto amount = info.budget ? std::to_string(used)+" of "+std::to_string(info.budget)+" MiB used" : "Sync off";
        p.type(Book(),36,307,amount,370);
        p.type(Label(),410,307,std::to_string(info.waiting)+" reads queued",238,true);
        p.fill(36,344,612,2);
        if (info.budget) p.fill(36,338,std::min(612,int(612*used/info.budget)),12);
        p.type(Label(),36,426,"STORAGE   /   MiB");
        if (info.card) {
            int x = 36;
            for (auto mib : {0u,16u,32u,64u,128u,256u}) {
                link(News::Budget,mib ? std::to_string(mib) : "Off",x,452,102,mib == info.budget,mib);
                x += 102;
            }
        } else p.type(Book(),36,507,"Insert a card, then restart.");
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
        if (online && !info.syncing)
            link(info.budget ? News::Sync : News::Refresh,"Sync now",36,768,612,true);
        link(News::Back,"Done",36,1077,612);
        pages = 0;
        return;
    }
    if (readable || sectionList) {
        const Section* section = readable && !issue.article ? issue.brief() : nullptr;
        bool lead = section && section->kind=="lead";
        bool single = issue.topic && issue.article && issue.contents==News::Topic;
        bool list = !readable && issue.topic && !issue.topic->sections.empty();
        std::string context;
        if (issue.article) {
            link(News::Back,single ? "< Story list" : "< Back",0,0,170);
            context = issue.article->source;
        } else if (lead) {
            setting(p,Action::Home,"< Home",0,1,154);
            context = "Edition   /   "+issue.paper->date;
        } else if (sectionList && !issue.topic) {
            link(News::Paper,"< Paper",0,0,152);
            context = "Sections";
        } else if (sectionList) {
            link(News::Topics,"< Sections",0,0,170);
            context = issue.paper->sections[issue.topicIndex].title;
        } else {
            link(issue.topic ? News::TopicBack : News::Stories,issue.topic ? "< Story list" : "< Stories",0,0,170);
            context = topicName(*section);
        }
        if (!notice.empty()) context = notice;
        if (list) {
            size_t resume = issue.section>=issue.offset && issue.section<issue.offset+Issue::sectionRows
                          ? issue.section : issue.offset;
            link(News::Full,"Full view",438,0,150,false,resume);
        }
        p.type(Label(),172,48,context,list ? 262 : readable ? 324 : 410,true);
        for (int k=0;k<3;++k) p.fill(613,26+11*k,36,4);
        p.controls.push_back({588,0,96,80,Action::EditionMenu,{}});
        p.fill(20,78,644,2);
        pages = 0;
        if (readable) {
            pages = layout.starts.size();
            if (photo && !page) p.picture(*photo,(Screen::width-photo->width)/2,readingTop);
            drawArticle(p,layout,section,page,false,issue.article.get());
            p.fill(20,readingFooter,644,1);
            p.fill(20,readingFooter-2,int(644*(page+1)/pages),4);
            p.type(Label(),247,readingFooter+49,std::to_string(page+1)+"  /  "+std::to_string(pages),190,true);
            bool more = page+1 < pages;
            auto nextPage = [&] {
                p.type(Label(),464,readingFooter+49,"Next  >",204,true);
                p.controls.push_back({444,readingFooter,240,80,Action::PageNext,{}});
            };
            if (single || (issue.topic && !issue.article)) {
                if (single) {
                    if (!issue.article->read) link(News::ReadNext,"Mark read",0,readingFooter,220);
                    else p.type(Label(),20,readingFooter+49,"Read",190);
                } else p.type(Label(),20,readingFooter+49,coverage(*section),218);
                auto next = issue.section+1;
                if (more) nextPage();
                else if (next<issue.topic->sections.size() || (online && !issue.topic->next.empty()))
                    link(News::Full,"Next story  >",444,readingFooter,240,false,next);
                else if (!issue.topic->next.empty()) p.type(Label(),444,readingFooter+49,"More online",240,true);
                else link(single ? News::Back : News::TopicBack,"End  /  List",444,readingFooter,240);
            } else if (issue.article) {
                const auto& article = *issue.article;
                if (online) link(News::Save,article.saved ? "Unsave" : "Save",0,readingFooter,210);
                else if (article.saved) p.type(Label(),20,readingFooter+49,"Saved",190);
                if (issue.front) link(article.read ? News::Back : News::ReadNext,
                    article.read ? (issue.contents==News::Topic ? "Back to list" : "Back to story") : "Mark read",438,readingFooter,246);
                else link(News::ReadNext,article.read ? "Next article" : "Read & next",438,readingFooter,246);
            } else {
                const auto& paper = *issue.publication();
                const auto next = issue.section+1;
                if (lead && more) link(News::Topics,"Sections",0,readingFooter,220);
                else if (issue.local && section->credits.empty() && !section->sources.empty())
                    link(News::Sources,"Sources",0,readingFooter,220);
                else if (section->count) p.type(Label(),20,readingFooter+49,coverage(*section),218);
                if (more) nextPage();
                else if (next<paper.sections.size() && paper.sections[next].kind=="topic") {
                    link(News::Topics,"Sections  >",444,readingFooter,240);
                } else if (next<paper.sections.size()) {
                    bool post = paper.sections[next].kind=="article";
                    link(post ? News::Single : News::Section,post ? "Next post  >" : "Next story  >",
                         444,readingFooter,240,false,next);
                }
            }
            if (issue.busy) p.controls.clear();
            return;
        }
    } else {
        if (issue.grouped() || issue.scope == "sources") link(News::Back, "< Back", 12, 13, 146);
        else if (!issue.busy && issue.code.empty()) setting(p, Action::Home, "< Home", 12, 13, 146);
        p.type(Title(), 173, 69, "Edition", 338, true);
        if (issue.grouped()) {
            if (!issue.busy) setting(p, Action::Home, "Home", 514, 13, 149);
        } else if (issue.paired) link(News::Storage, "Sync", 514, 13, 149);
        p.fill(36, 101, 612, 4);
        p.fill(36, 111, 612, 1);
        pages = 0;
        if (!issue.paired) {
            if (issue.code.empty()) {
                p.type(Title(), 34, 277, "Your feeds, on paper");
                p.type(Book(), 36, 379, "Connect your phone to Tailscale.");
                p.type(Book(), 36, 433, "Scan the code, then approve this");
                p.type(Book(), 36, 487, "reader in Edition.");
                p.type(Label(), 36, 876, "Opening an article leaves it unread.");
                p.type(Label(), 36, 918, "Choose Read & next when you finish.");
                if (online) link(News::Pair, "Get sign-in code", 36, 1090, 612, true);
                else notice = "Waiting for Tailscale";
            } else {
                p.type(Book(), 36, 219, "Scan to approve this reader", 612, true);
                p.type(Title(), 36, 338, issue.code, 612, true);
                p.code(issue.url);
                link(News::Cancel, "Cancel", 36, 1090, 612);
            }
            p.type(Label(), 36, 1041, notice, 612, true);
            return;
        }
        if (!issue.grouped()) {
            link(News::Paper,"Paper",26,124,122,issue.front && issue.contents!=News::Stories);
            link(News::Stories,"Stories",148,124,144,issue.contents==News::Stories);
            link(News::Inbox,"Inbox",292,124,120,!issue.front && !issue.directory && issue.scope == "all");
            link(News::Feeds,"Feeds",412,124,122,issue.directory || issue.scope == "feed");
            link(News::Saved,"Saved",534,124,124,issue.scope == "saved" && !issue.directory);
        }
    }
    // Toggling back to the same story reuses its page and byte anchor.
    if (!issue.topic) layout = {};
    returnOffset = 0;
    if (issue.front) {
        if (!issue.paper || issue.paper->sections.empty()) {
            p.type(Title(),36,436,"Front page",612,true);
            p.type(Book(),36,525,!notice.empty() ? notice : !online ? "Waiting for connection" :
                issue.paper ? "No edition published yet" : "Getting the latest edition...",612,true);
            return;
        }
        if (issue.contents == News::Topics) {
            composeSections(p,issue.paper,index);
            size_t count = index.pages.size();
            int y = readingTop;
            if (!count) p.type(Book(),36,550,"No sections yet",612,true);
            else {
                size_t current = std::min(issue.offset,count-1);
                for (const auto& part : index.pages[current]) {
                    drawBrief(p,issue,part,y);
                    y += part.height();
                }
                p.type(Label(),218,readingFooter+49,std::to_string(current+1)+"  /  "+std::to_string(count),248,true);
                if (current+1<count) link(News::Next,"Next  >",464,readingFooter,220,false,current+1);
            }
            p.fill(20,readingFooter,644,2);
            if (issue.offset) link(News::Previous,"Previous",0,readingFooter,220,false,issue.offset-1);
            else link(News::Lead,"< Lead",0,readingFooter,220);
            if (issue.busy) p.controls.clear();
            return;
        }
        const bool scoped = bool(issue.topic);
        std::vector<size_t> items;
        const auto& sections = issue.publication()->sections;
        for (size_t i=0; i<sections.size(); ++i)
            if (scoped || sections[i].kind == "story") items.push_back(i);
        const size_t count = sectionList ? Issue::sectionRows : Issue::storyRows;
        int y = sectionList ? readingTop : 224;
        int footer = sectionList ? readingFooter : 1090;
        const int height = sectionList ? readingHeight/int(count) : 278;
        for (size_t i=issue.offset; i<std::min(items.size(),issue.offset+count); ++i) {
            auto& section = sections[items[i]];
            bool heading = !scoped && (i==issue.offset || section.topic!=sections[items[i-1]].topic);
            sectionPreview(p,section,items[i],y,heading,height);
            y += height;
        }
        if (items.empty()) {
            auto message = !scoped ? "No stories yet" :
                issue.topic->next.empty() ? "All caught up" : "No unread items on this page";
            p.type(Book(),36,550,message,612,true);
        }
        if (issue.busy) {
            p.controls.clear();
            return;
        }
        p.fill(20,sectionList ? footer : 1060,644,2);
        if (issue.offset) link(News::Previous,"Previous",0,footer,220,false,issue.offset-count);
        else if (scoped && !issue.pages.empty() && (online || issue.pages.size()==1))
            link(News::TopicPrevious,"Previous",0,footer,220);
        if (!sectionList) link(News::Paper,"Front page",228,footer,228);
        else if (!items.empty()) {
            auto end = std::min(items.size(),issue.offset+count);
            auto range = std::to_string(issue.offset+1)+"-"+std::to_string(end)+" of "+
                         std::to_string(items.size())+(scoped && !issue.topic->next.empty() ? "+" : "");
            p.type(Label(),218,footer+49,range,248,true);
        }
        if (issue.offset+count < items.size()) link(News::Next,"Next  >",464,footer,220,false,issue.offset+count);
        else if (scoped && !issue.topic->next.empty()) {
            if (online) link(News::TopicNext,"More",464,footer,220);
            else p.type(Label(),464,footer+49,"More online",220,true);
        }
        return;
    }
    if (issue.directory) {
        p.type(Label(), 36, 258, "FEEDS BY CATEGORY");
        p.type(Label(), 506, 258, "UNREAD", 142, true);
        int y = 285;
        for (size_t i = issue.offset; i < std::min(issue.feeds.size(), issue.offset+Issue::feedRows); ++i) {
            auto& feed = issue.feeds[i];
            row(y, 85, i);
            p.type(Bold(), 36, y+38, feed.name, 504);
            p.type(Label(), 36, y+72, feed.category.empty() ? "Unfiled" : feed.category, 504);
            p.type(Book(), 550, y+55, std::to_string(feed.unread), 98, true);
            y += 85;
        }
        if (issue.feeds.empty()) p.type(Book(), 36, 511, "No feeds yet.", 612, true);
    } else {
        if (issue.grouped()) {
            p.type(Label(), 36, 169, "SOURCES");
            p.type(Bold(), 36, 246, issue.stories[issue.group].title);
        } else {
            p.type(Bold(), 36, 264, issue.name, 350);
            link(News::Unread, "Unread", 402, 212, 143, !issue.all);
            link(News::All, "All", 545, 212, 103, issue.all);
        }
        int y = 301;
        auto& list = issue.rows();
        for (size_t i = issue.offset; i < std::min(list.size(), issue.offset+Issue::pageSize); ++i) {
            auto& item = list[i];
            row(y, 151, i);
            if (!item.read) p.fill(36, y+25, 12, 12);
            p.type(Label(), 61, y+41, item.source, 354);
            p.type(Label(), 421, y+41, item.saved ? "Saved" : item.date, 227, true);
            std::vector<Line> title;
            wrap(p.font, item.title.substr(0, 512), title, Style::Heading, {}, true);
            if (!title.empty()) p.transcript(36, y+88, title.front());
            if (title.size() > 1) p.type(Bold(), 36, y+131, title[1].text + (title.size()>2 ? "..." : ""));
            y += 151;
        }
        if (list.empty() && (notice.empty() || (issue.local && issue.error.empty()))) {
            p.type(Title(), 36, 535, issue.scope == "sources" ? "Sources not synced yet" : issue.all ? "Nothing here yet" : "All caught up", 612, true);
            if (issue.nextFeed != std::string::npos) link(News::NextFeed, "Next unread feed", 136, 612, 412, true);
            if (!issue.all) link(News::All, "Browse all articles", 136, 712, 412);
        }
    }
    p.fill(36, 1060, 612, 2);
    if (issue.earlier()) link(News::Previous, "Previous", 36, 1090, 192);
    if (issue.later()) link(News::Next, "More", 456, 1090, 192);
    if (notice.empty()) {
        auto number = issue.directory ? issue.offset/Issue::feedRows :
                      issue.grouped() ? issue.offset/Issue::pageSize : issue.pages.size();
        p.type(Label(), 228, 1139, "Page " + std::to_string(number+1), 228, true);
    } else p.type(Label(), 36, 1090, notice, 612, true);
}

void lightControl(Panel& panel, Action action, const char* title, int value, int y) {
    panel.type(Bold(), 36, y, title, 356);
    auto label = std::to_string(value) + "%";
    if (action == Action::Warmth) label += " warm";
    else if (value == 0) label = "Off";
    panel.type(Label(), 442, y, label, 206, true);
    const int step = action == Action::Warmth ? 5 : 1;
    y += 18;
    panel.button(action, "-", 36, y, 78, 78);
    panel.controls.back().value = std::to_string(std::max(0, value-step));
    panel.button(action, "+", 570, y, 78, 78);
    panel.controls.back().value = std::to_string(std::min(100, value+step));
    for (int i = 0; i <= 10; ++i) {
        int x = 122 + 40*i;
        panel.controls.push_back({x,y,40,78,action,std::to_string(i*10)});
        int h = i == (value+5)/10 ? 48 : 20;
        if (i*10 <= value || h == 48) panel.fill(x+3, y+39-h/2, 34, h);
        else panel.fill(x+3, y+37, 34, 4);
    }
}

void settingsPage(Panel& panel, const Snapshot& state, DeviceSettings settings, DisplaySettings display, bool failed) {
    panel.type(Title(), 34, 134, "Settings");
    panel.type(Book(), 297, 134, "Night mode", 232);
    panel.button(Action::NightMode, display.night ? "On" : "Off", 538, 82, 110, 72, display.night);
    panel.controls.back().x = 285;
    panel.controls.back().width = 363;
    panel.fill(36, 162, 612, 2);
    lightControl(panel, Action::Brightness, "Brightness", settings.brightness, 202);
    lightControl(panel, Action::Warmth, "Light temperature", settings.warmth, 333);
    panel.type(Bold(), 36, 467, "Full refresh every");
    auto count = display.interval;
    auto cadence = !count ? "Automatic" : count==1 ? "Every change" : std::to_string(count)+" changes";
    panel.type(Label(), 442, 467, cadence, 206, true);
    int x = 36;
    for (unsigned n : refreshOptions) {
        setting(panel, Action::RefreshEvery, n ? std::to_string(n) : "Auto",
                x, 479, 102, std::to_string(n), n==count);
        x += 102;
    }
    panel.type(Bold(), 36, 595, "Sleep after");
    x = 36;
    for (unsigned minutes : sleepOptions) {
        setting(panel, Action::Timeout, minutes ? std::to_string(minutes)+" min" : "Never",
                x, 605, 120, std::to_string(minutes), minutes == settings.sleepMinutes);
        x += 123;
    }
    panel.fill(36, 688, 612, 1);
    panel.type(Book(), 36, 748, "Vibration", 175);
    setting(panel, Action::Feedback, settings.feedback ? "On" : "Off", 212, 697, 98, {}, settings.feedback);
    panel.type(Book(), 359, 748, "Taildrop", 175);
    setting(panel, Action::Taildrop, state.taildrop ? "On" : "Off", 550, 697, 98, {}, state.taildrop);
    auto row = [&](Action what, int y, const char* title, const std::string& detail) {
        panel.fill(36, y, 612, 1);
        panel.type(Book(), 36, y+58, title, 264);
        panel.type(Label(), 308, y+55, detail, 280);
        for (int i = 0; i < 12; ++i) {
            panel.fill(627+i, y+35+i, 4, 4);
            panel.fill(627+i, y+57-i, 4, 4);
        }
        panel.controls.push_back({24,y,636,94,what,{}});
    };
    row(Action::Network, 787, "Network", state.wifi.connected ? pocket::WifiSsidLabel(state.wifi.ssid) : "Offline");
    row(Action::Hubs, 881, "Evener Hubs", state.reading && state.reading->paired ? state.reading->address : "Pair a Hub");
    panel.fill(36, 975, 612, 1);
    if (failed || state.storageError)
        panel.type(Label(), 36, 1030, "Could not apply or save settings.", 612, true);
#ifdef EVENER_TRIAL
    else if (!state.reading || !state.reading->busy)
        row(Action::CrossPoint, 975, "CrossPoint", "Restart options");
#endif
    panel.button(Action::CleanScreen, "Clean screen", 36, 1074, 295, 90);
    panel.button(Action::Standby, "Sleep now", 353, 1074, 295, 90, true);
}

void hubsPage(Panel& panel, const Snapshot& state, bool online, const std::string& removing) {
    auto current = state.reading ? state.reading->address : "";
    const bool busy = state.reading && state.reading->busy;
    if (!busy && !removing.empty() && removing != current &&
        std::find(state.hubs.begin(), state.hubs.end(), removing) != state.hubs.end()) {
        panel.type(Title(), 34, 155, "Forget this Hub?");
        panel.type(Bold(), 36, 295, removing);
        panel.type(Book(), 36, 411, "This removes the saved pairing");
        panel.type(Book(), 36, 460, "from this reader. To reconnect,");
        panel.type(Book(), 36, 509, "pair with the Hub again.");
        panel.button(Action::Hubs, "Cancel", 36, 1074, 295, 90);
        panel.button(Action::ForgetHub, "Forget Hub", 353, 1074, 295, 90, true);
        panel.controls.back().value = removing;
        return;
    }
    panel.type(Title(), 34, 145, "Evener Hubs");
    panel.type(Label(), 36, 200, state.hubs.empty() ? "No saved Hubs" : "Tap an address to switch Hubs.");
    int y = 242;
    for (const auto& host : state.hubs) {
        panel.fill(36, y, 612, 1);
        bool active = host == current;
        panel.type(active ? Bold() : Book(), 36, y+68, host, 454);
        if (active) panel.type(Label(), 496, y+65, "Current", 152, true);
        else if (!busy) {
            panel.controls.push_back({24,y,466,108,Action::SwitchHub,host});
            setting(panel, Action::RemoveHub, "Forget", 496, y+15, 152, host);
        }
        y += 108;
    }
    panel.fill(36, y, 612, 1);
    if (busy) {
        panel.type(Label(), 36, 740, "Waiting for the current Hub...");
        return;
    }
    if (state.reading && !state.reading->problem.empty())
        panel.type(Label(), 36, 740, state.reading->problem);
    else if (state.hubs.size() == 4)
        panel.type(Label(), 36, 740, "Four Hubs saved. Forget one to add a new Hub.");
    if (online && state.reading) {
        panel.type(Bold(), 36, 838, "Pair a Hub");
        panel.type(Label(), 36, 905,
                   state.sound == Sound::Unavailable ? "Microphone unavailable. Try again." :
                   state.sound == Sound::Interrupted ? "Audio interrupted. Try again." :
                   state.sound == Sound::Timeout ? "No complete chirp. Try again." :
                   "On the Hub, open Settings > Clients.");
        panel.type(Label(), 36, 948, "Choose Pair using sound.");
        panel.button(Action::Listen, "Listen for chirp", 36, 1074, 352, 90, true);
        panel.command(Operation::Pair, "Use card", 414, 1078, 234);
    } else {
        panel.type(Book(), 36, 864, "Connect to Tailscale to pair.");
        panel.button(Action::Network, "Network", 36, 1074, 612, 90);
    }
}

void launchPicker(Panel& panel, const Reading& view) {
    const auto& menu = *view.picker;
    bool providers = menu.kind == Operation::Providers;
    bool models = menu.kind == Operation::Models;
    bool folders = menu.kind == Operation::Folders;
    bool projects = menu.kind == Operation::LaunchProjects;
    panel.link(Operation::Back, "< Back", 16, 4, 146);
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
            panel.link(Operation::Folders, "< Up", 24, 243, 117);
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
        else panel.type(Bold(), 605, y+54, ">", 43, true);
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
    if (menu.later()) panel.link(Operation::Next, "More", 480, 1100, 169);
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
    if (books != displayed.books) return true;
    if (issue != displayed.issue) return true;
    if (sound != displayed.sound) return true;
    // Both display feed tasks outrank capture. Defer incidental updates until
    // the microphone is released, including Wi-Fi revisions with identical text.
    if (sound == Sound::Starting || sound == Sound::Listening || sound == Sound::Recording) return false;
    if (review != displayed.review || kept != displayed.kept || hubs != displayed.hubs) return true;
    if (!matchesReading(displayed.reading)) return true;
    // Refresh the battery label with the next user or content change. Neither
    // signal strength nor the Wi-Fi worker's revision is rendered on the panel.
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

void Screen::draw(const plus_font::Font& font, uint8_t* pixels, const Snapshot& state) {
    compose(font,pixels,state);
    if (display.night) {
        for (size_t i=0; i<bytes; ++i) pixels[i] = ~pixels[i];
        for (int y=0; y<height; ++y) pixels[(y+1)*stride-1] &= 0xf0;
    }
}

void Screen::compose(const plus_font::Font& font, uint8_t* pixels, const Snapshot& state) {
    buttons.clear();
    browsing = paging = false;
    std::memset(pixels, 0, bytes);
    Panel panel{font, pixels, buttons, bool(display.night)};
    const auto& wifi = state.wifi;
    if (!state.review) selectedWord = std::string::npos;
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
        bookPage(panel, *state.books, state, pageOptions);
        return;
    }
    if (page == Page::Edition && state.issue) {
        editionPage(panel, *state.issue, online, sections, article, articlePage, articlePages, storyOffset,
                    editionStyle, editingEdition, pageOptions, editionMenu);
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
        setting(panel, Action::Settings, "< Settings", 14, 5, 177);
        panel.type(Title(), 34, 160, "Return to CrossPoint?");
        panel.fill(36, 195, 612, 2);
        panel.type(Book(), 36, 278, "Restarting closes all apps.");
        panel.type(Book(), 36, 334, "To reopen, go to System settings");
        panel.type(Book(), 36, 390, "in CrossPoint and tap Open Evener.");
        panel.type(Bold(), 36, 522, "Unsent drafts will be lost.");
        panel.type(Book(), 36, 583, "Wi-Fi and Hub pairings stay saved.");
        panel.type(Label(), 36, 922, "To keep Evener running, choose Sleep now");
        panel.type(Label(), 36, 960, "in Settings or tap the power button.");
        panel.button(Action::Settings, "Cancel", 36, 1074, 260, 90, true);
        if (!view || !view->busy) panel.button(Action::RestartCrossPoint, "Restart", 320, 1074, 328, 90);
        return;
    }
#endif
    if ((page == Page::Settings || page == Page::Hubs || page == Page::RemoveHub) &&
        (!view || view->comparison.empty()) && state.sound != Sound::Starting && state.sound != Sound::Listening) {
        const bool settingsPageOpen = page == Page::Settings;
        setting(panel, settingsPageOpen ? Action::Sessions : Action::Settings,
                settingsPageOpen ? "< Back" : "< Settings", 14, 5, 177);
        if (state.battery >= 0) panel.type(Label(), 536, 55, std::to_string(state.battery)+"%", 112, true);
        if (settingsPageOpen) settingsPage(panel, state, display.active(settings), display, settingsError);
        else hubsPage(panel, state, online, page == Page::RemoveHub ? removingHub : "");
        return;
    }
    if (paired) {
        if (bookmarkHub != view->address) {
            bookmarks.clear();
            bookmarkHub = view->address;
        }
        if (view->conversation && !state.review && !(ui && ui->composing)) {
            for (int i = 0; i < 12; ++i) {
                panel.fill(37+i, 45-i, 4, 4);
                panel.fill(37+i, 45+i, 4, 4);
            }
            panel.type(Label(), 68, 55, "Sessions", 250);
            buttons.push_back({16,5,240,80,Action::Reader,{},false,Operation::Back});
        } else if (!view->conversation && !view->project.key.empty()) {
            panel.link(Operation::Projects, "< Projects", 16, 5, 188);
        } else panel.type(Label(), 36, 55, !view->conversation ? "Evener" :
                          view->conversation->starting() ? "First prompt" : "Reply to", 288);
        if ((state.issue || state.books) && !view->busy && !state.review && !(ui && ui->composing))
            setting(panel, Action::Home, "Home", 258, 5, 145);
        if (state.battery >= 0) {
            panel.type(Label(), 431, 55, std::to_string(state.battery)+"%", 86, true);
            panel.fill(526, 34, 39, 2);
            panel.fill(526, 56, 39, 2);
            panel.fill(526, 34, 2, 24);
            panel.fill(563, 34, 2, 24);
            panel.fill(565, 41, 4, 10);
            panel.fill(531, 39, std::clamp(state.battery, 0, 100)*29/100, 14);
        }
        if (!view->conversation || (!state.review && !(ui && ui->composing))) {
            for (int i = 0; i < 3; ++i) panel.fill(608, 34+10*i, i == 1 ? 27 : 38, 4);
            buttons.push_back({586,4,88,78,ui ? Action::Network : Action::Settings,{}});
        }
    } else {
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
        if (state.review && view->conversation && !speaking) {
            if (edited.lock() != state.review) {
                edited = state.review;
                selectedWord = std::string::npos;
                draftPage = 0;
            }
            composer(panel, *state.review, *view, &draftPage, selectedWord);
            return;
        }
        if (ui && ui->composing && view->conversation) {
            composer(panel, *ui, *view);
            return;
        }
        // Keep the cached page unchanged until automatic recovery has fresh rows.
        auto notice = !view->problem.empty() ? view->problem :
                      !online || view->restoringList ? "Offline. Last loaded copy." :
                      view->busy ? "Loading..." : "";
        if (auto chat = view->conversation) {
            if (displayed != chat) {
                const bool forward = selected.op == Operation::Newer;
                displayed = chat;
                lines.clear();
                if (chat->partial) lines.push_back({"[Some messages omitted by Hub]"});
                for (const auto& item : chat->messages) {
                    if (!lines.empty()) lines.emplace_back();
                    markdown(font, item, lines);
                }
                if (lines.empty() && !chat->starting()) {
                    lines.emplace_back(!chat->older.empty() ? "No messages on this page." :
                                       view->active ? "Waiting for a reply." : "No messages yet.");
                    if (!chat->older.empty()) lines.emplace_back("Press up for earlier messages.");
                }
                leaves = std::max(size_t(1), (lines.size() + linesPerPage - 1) / linesPerPage);
                leaf = forward ? 0 : leaves-1;
                auto mark = bookmarks.find(chat->instance.empty() ? chat->session.ref : chat->instance);
                if (selected.op == Operation::Open && mark != bookmarks.end())
                    leaf = std::min(mark->second, leaves-1);
            }
            panel.heading(chat->session);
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
            paging = !view->busy && !chat->starting();
            history = view->history;
            if (ui && notice.empty()) {
                panel.button(Action::Compose, "Write", 36, 1046, 195, 72);
                panel.button(Action::Talk, "Hold to talk", 242, 1046, 243, 72);
                panel.type(Label(), 492, 1092, view->active ? "Active" : "Ready", 156, true);
            } else if (!notice.empty()) panel.type(Label(), 36, 1084, notice);
            else if (state.hasDraft()) {
                panel.type(Label(), 36, 1084, "Unsent draft");
                panel.fill(424, 1045, 224, 70);
                panel.type(Label(), 426, 1090, "Review draft", 220, true, false);
                buttons.push_back({424,1042,224,76,Action::ResumeDraft,{}});
            } else if (chat->starting() && view->canTranscribe) {
                panel.type(Label(), 36, 1084, "Release AI to review. Nothing sent yet.");
            } else panel.type(Label(), 36, 1084, view->canTranscribe ? "Hold AI to dictate" : "Dictation unavailable on this Hub");
            if (chat->starting()) return;
            panel.type(Label(), 36, 1170, std::to_string(leaf+1) + " / " + std::to_string(leaves), 163);
            constexpr size_t ticks = 12;
            size_t steps = std::min(leaves, ticks);
            for (size_t i = 0; i < steps; ++i) {
                bool here = i == leaf*steps/leaves;
                panel.fill(204+i*17, here ? 1142 : 1152, 10, here ? 28 : 8);
            }
            panel.link(Operation::Refresh, view->updates ? "New reply" : "Latest", 430, 1122, 218, view->updates);
            return;
        }
        displayed.reset();
        lines.clear();
        browsing = !view->busy;
        auto section = view->section;
        bool catalog = section == Operation::Projects;
        bool inProject = !view->project.key.empty();
        int y = catalog ? 165 : 245;
        if (inProject) {
            panel.type(Title(), 34, 139, view->project.name, 390);
            if (!view->project.targets.empty()) panel.link(Operation::NewSession, "New session", 438, 85, 210, true);
            panel.link(Operation::Current, "Current", 36, 165, 204, section == Operation::Current);
            panel.link(Operation::Recent, "Recent", 240, 165, 204, section == Operation::Recent);
            panel.link(Operation::Archived, "Archived", 444, 165, 204, section == Operation::Archived);
        } else {
            panel.type(catalog ? Label() : Title(), 34, 139, "Live", 220);
            buttons.push_back({24,85,145,80,Action::Reader,{},false,Operation::Live});
            panel.link(Operation::NewSession, "+ New", 183, 85, 166, true);
            panel.type(catalog ? Title() : Label(), 412, 139, "Projects", 236, true);
            buttons.push_back({370,85,278,80,Action::Reader,{},false,catalog ? Operation::Live : Operation::Projects});
            for (int i = 0; i < 10; ++i) {
                panel.fill(392+i, 116+i, 4, 4);
                panel.fill(catalog ? 412-i : 392+i, catalog ? 116+i : 136-i, 4, 4);
            }
            if (!catalog) {
                panel.link(Operation::Attention, "Needs you", 36, 165, 182, section == Operation::Attention);
                panel.link(Operation::Working, "Working", 218, 165, 164, section == Operation::Working);
                panel.link(Operation::Waiting, "Waiting", 382, 165, 151, section == Operation::Waiting);
                panel.link(Operation::Idle, "Idle", 533, 165, 115, section == Operation::Idle);
            }
        }
        panel.fill(36, y-1, 612, 1);
        for (const auto& project : view->projects) {
            panel.type(Bold(), 36, y+56, project.name, 548);
            panel.type(Label(), 36, y+100, std::to_string(project.count)+(project.count == 1 ? " session" : " sessions"));
            panel.type(Bold(), 602, y+81, ">", 46, true);
            panel.fill(36, y+144, 612, 1);
            buttons.push_back({24,y,636,144,Action::Reader,project.key,false,Operation::Project});
            y += 145;
        }
        for (const auto& session : view->sessions) {
            const bool draft = state.kept && state.kept->contains(session.ref);
            auto tag = draft ? "Draft" : session.reason.empty() ? session.state : session.reason;
            if (!inProject && !draft && session.reason.empty()) {
                if (session.group == Operation::Working) tag = "Working";
                if (session.group == Operation::Waiting) tag = "Waiting";
                if (session.group == Operation::Idle && tag == "awaiting") tag = "Idle";
            }
            if (!tag.empty() && tag[0] >= 'a' && tag[0] <= 'z') tag[0] -= 'a'-'A';
            panel.type(Label(), 36, y+38, session.project, 414);
            if (draft || !session.reason.empty()) panel.fill(476, y+9, 172, 40);
            panel.type(Label(), 480, y+38, tag, 164, true, !draft && session.reason.empty());
            panel.type(Bold(), 35, y+81, session.title);
            if (view->busy && selected.op == Operation::Open && selected.ref == session.ref) {
                panel.fill(36, y+88, 612, 40);
                panel.type(Label(), 36, y+118, "Opening...", 612, true, false);
            } else panel.type(Label(), 36, y+119, session.preview);
            panel.fill(36, y+131, 612, 1);
            buttons.push_back({24,y,636,131,Action::Reader,session.ref,false,Operation::Open});
            y += 132;
        }
        if (view->sessions.empty() && view->projects.empty() && notice.empty())
            panel.type(Book(), 36, 570, catalog ? "No projects." : section == Operation::Attention ?
                       "Nothing needs you." : "No sessions here.", 612, true);
        if (!notice.empty()) panel.type(Label(), 36, 1081, notice, 612, true);
        if (view->offset) panel.link(Operation::Previous, "Previous", 36, 1101, 196);
        panel.link(Operation::Refresh, "Refresh", 244, 1101, 196);
        if (view->more) panel.link(Operation::Next, "More", 452, 1101, 196);
        return;
    }
    if (page == Page::Networks) {
        panel.text(36, 175, wifi.scanning ? "Searching..." : "Choose Wi-Fi");
        if (!wifi.scanning && wifi.access_points.empty()) panel.text(36, 290, "No networks found.");
        if (!wifi.scanning) {
            for (size_t i = offset; i < std::min(offset + rows, wifi.access_points.size()); ++i) {
                auto& ap = wifi.access_points[i];
                int y = 218 + 102 * (i - offset);
                panel.fill(36, y + 95, 612, 1);
                panel.text(36, y + 60, pocket::WifiSsidLabel(ap.ssid), 466);
                panel.text(522, y + 60, ap.secured ? "Locked" : "Open", 126, true);
                buttons.push_back({36, y, 612, 96, Action::Select, ap.ssid, ap.secured});
            }
        }
        if (offset) panel.button(Action::Previous, "Previous", 36, 946, 292);
        if (offset + rows < wifi.access_points.size()) panel.button(Action::Next, "More", 356, 946, 292);
        panel.button(Action::Back, "Back", 36, 1078, 292);
        panel.button(Action::Scan, "Rescan", 356, 1078, 292);
        return;
    }
    if (page == Page::Password) {
        panel.text(36, 158, pocket::WifiSsidLabel(ssid));
        panel.text(36, 210, secured ? "Wi-Fi password" : "Open network");
        if (secured) {
            panel.text(543, 210, std::to_string(password.size()) + "/64", 105, true);
            // Four rows fit all 64 keys even at the widest ASCII advance.
            constexpr size_t columns = 16;
            for (size_t start = 0; start < password.size(); start += columns) {
                const auto line = password.substr(start, columns);
                const int baseline = 262 + 42 * (start / columns);
                panel.text(36, baseline, line);
                if (start + line.size() == password.size()) {
                    const int end = plus_font::MeasureText(font, line.data(), line.size()).width;
                    panel.fill(39 + end, baseline - 27, 2, 32);
                }
            }
            panel.fill(36, 406, 612, 2);
            const char* letters[] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"};
            const char* punctuation[] = {"1234567890", "!@#$%^&*()", "-_=+[]{}|~", R"(;:'",.<>/?)", "\\`"};
            for (int row = 0; row < (symbols ? 5 : 4); ++row) {
                std::string keys = symbols ? punctuation[row] : letters[row];
                int x = (width - 66 * int(keys.size())) / 2;
                for (char key : keys) {
                    if (!symbols && shift && key >= 'a' && key <= 'z') key -= 'a' - 'A';
                    panel.button(Action::Key, std::string(1, key), x, 425 + row * 98, 62, 91);
                    x += 66;
                }
            }
            panel.button(Action::Symbols, symbols ? "ABC" : "#+=", 12, 922, 133);
            panel.button(Action::Shift, "Shift", 151, 922, 143, 86, shift);
            panel.button(Action::Key, " ", 300, 922, 202);
            panel.text(300, 976, "Space", 202, true);
            panel.button(Action::Erase, "Delete", 508, 922, 164);
        }
        panel.button(Action::Back, "Back", 36, 1078, 292);
        if (!secured || !password.empty()) panel.button(Action::Join, "Connect", 356, 1078, 292, 86, true);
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
    if ((state.issue || state.books) && !showsLogin(state)) setting(panel, Action::Home, "< Home", 360, 950, 268);
    if (view && view->paired) panel.button(Action::Sessions, "Sessions", 318, 16, 196, 74);
    if (view && view->paired) panel.button(Action::Settings, "Settings", 36, 945, 292, 76);
    else panel.button(Action::Settings, "Settings", 318, 16, 196, 74);
    if (state.storageError && !showsLogin(state)) panel.text(36, 1036, "Unable to save device settings.", 612, true);
    panel.button(Action::Scan, "Choose Wi-Fi", 36, 1078, 292, 86, !wifi.connected);
    if (wifi.connected || canRejoin(wifi))
        panel.button(Action::Retry, wifi.connected ? "Reconnect" : "Retry Wi-Fi", 356, 1078, 292);
}

Action Screen::scroll(int steps) {
    if (booksVisible() && steps) {
        auto op = steps > 0 ? books::Op::Previous : books::Op::Next;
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
        if (articlePages && steps < 0) {
            for (auto& b : buttons) if (b.news.action == News::Full || b.news.action == News::Section || b.news.action == News::Single) {
                newsRequest = b.news;
                return Action::News;
            }
            for (auto& b : buttons) if (b.news.action == News::Topics) {
                newsRequest = b.news;
                return Action::News;
            }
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
            selected = {op};
            browsing = false;
            return Action::Reader;
        }
    }
    if (!paging || !steps) return Action::None;
    if (steps > 0 && earlierPage()) {
        leaf -= std::min(leaf, size_t(steps));
        return Action::PageBack;
    }
    if (steps < 0 && laterPage()) {
        leaf += std::min(leaves-leaf-1, size_t(-int64_t(steps)));
        return Action::PageNext;
    }
    if (steps > 0 ? displayed->older.empty() : !history) return Action::None;
    selected = {steps > 0 ? Operation::Older : Operation::Newer};
    paging = false;
    return Action::Reader;
}

Action Screen::touch(int x, int y, Profile& request) {
    for (const auto& b : buttons) {
        if (x < b.x || y < b.y || x >= b.x + b.width || y >= b.y + b.height) continue;
        switch (b.action) {
            case Action::Reader:
                if (b.op == Operation::Back && displayed && !displayed->starting()) {
                    if (bookmarks.size() >= 32) bookmarks.erase(bookmarks.begin());
                    bookmarks[displayed->instance.empty() ? displayed->session.ref : displayed->instance] = leaf;
                }
                selected = {b.op, b.value};
                break;
            case Action::Home: editionMenu = false; page = Page::Home; break;
            case Action::EditionMenu: editionMenu = !editionMenu; break;
            case Action::Evener: page = Page::Status; break;
            case Action::Books: page = Page::Books; break;
            case Action::Book:
                if (b.book.op == books::Op::Type) pageOptions = false;
                bookRequest = b.book;
                break;
            case Action::Typography:
                if (b.book.op == books::Op::Type) {
                    editingEdition = true;
                    pageOptions = false;
                } else if (b.book.op == books::Op::Read) editingEdition = false;
                else if (b.book.op == books::Op::Page) pageOptions = b.book.index != 0;
                else editionStyle = books::adjusted(editionStyle,b.book,true);
                break;
            case Action::Edition: openEdition(); break;
            case Action::PageNext: if (editionVisible() && articlePage+1 < articlePages) ++articlePage; break;
            case Action::News: editionMenu = false; newsRequest = b.news; break;
            case Action::Settings:
                if (page == Page::Home || page == Page::Status) settingsReturn = page;
                page = Page::Settings;
                break;
            case Action::CrossPoint:
                if (page == Page::Home) settingsReturn = page;
                page = Page::CrossPoint;
                break;
            case Action::Hubs: selected = {}; page = Page::Hubs; break;
            case Action::SwitchHub:
                selected = {Operation::SwitchHub, b.value};
                break;
            case Action::RemoveHub: removingHub = b.value; page = Page::RemoveHub; break;
            case Action::ForgetHub:
                selected = {Operation::ForgetHub, b.value};
                page = Page::Hubs;
                break;
            case Action::NightMode: display.toggle(settings); break;
            case Action::RefreshEvery: display.interval = std::atoi(b.value.c_str()); break;
            case Action::Brightness:
                (display.night ? display.brightness : settings.brightness) = std::atoi(b.value.c_str());
                break;
            case Action::Warmth:
                (display.night ? display.warmth : settings.warmth) = std::atoi(b.value.c_str());
                break;
            case Action::Timeout: settings.sleepMinutes = std::atoi(b.value.c_str()); break;
            case Action::Feedback: settings.feedback = !settings.feedback; break;
            case Action::Network: page = Page::Network; break;
            case Action::SelectWord:
                selectedWord = selectedWord == b.word ? std::string::npos : b.word;
                break;
            case Action::DraftEarlier: ++draftPage; selectedWord = std::string::npos; break;
            case Action::DraftLater: if (draftPage) --draftPage; selectedWord = std::string::npos; break;
            case Action::CloseDraft:
            case Action::UndoWord: draftPage = 0; break;
            case Action::Sessions: page = page == Page::Settings ? settingsReturn : Page::Status; break;
            case Action::Scan:
                if (page != Page::Networks) networkReturn = page;
                page = Page::Networks;
                offset = 0;
                break;
            case Action::Previous: offset -= rows; break;
            case Action::Next: offset += rows; break;
            case Action::Select:
                ssid = b.value;
                secured = b.secured;
                shift = symbols = false;
                page = Page::Password;
                break;
            case Action::Back:
                password.clear();
                page = page == Page::Password ? Page::Networks : networkReturn;
                break;
            case Action::Key:
                if (password.size() < 64) password += b.value;
                break;
            case Action::Shift: shift = !shift; break;
            case Action::Symbols: symbols = !symbols; break;
            case Action::Erase:
                if (!password.empty()) password.pop_back();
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
    return Action::None;
}
}
