#include "markdown.h"
#include "md4c.h"
#include <optional>

namespace evener {
namespace {
char mark(MD_SPANTYPE span) {
    switch (span) {
    case MD_SPAN_STRONG: return Strong;
    case MD_SPAN_EM: return Emphasis;
    case MD_SPAN_A: return Link;
    case MD_SPAN_CODE: return InlineCode;
    case MD_SPAN_DEL: return Strike;
    default: return 0;
    }
}

std::string_view entity(std::string_view value) {
    if (value == "&amp;") return "&";
    if (value == "&lt;") return "<";
    if (value == "&gt;") return ">";
    if (value == "&quot;") return "\"";
    if (value == "&apos;" || value == "&#39;") return "'";
    if (value == "&nbsp;") return " ";
    return value;
}

struct Transcript {
    std::vector<Line>& blocks;
    size_t budget;
    Line line{};
    std::vector<std::optional<unsigned>> lists{};
    std::vector<char> spans{};
    unsigned quotes = 0, cells = 0;
    std::string member{};
    size_t linkStart = 0;

    void append(std::string_view value) {
        char mask = spans.empty() ? 0 : spans.back();
        if (mask || !line.marks.empty()) {
            line.marks.resize(line.text.size());
            line.marks.append(value.size(), mask);
        }
        line.text.append(value);
    }

    void finish() {
        if (!line.text.empty() || line.style == Style::Rule)
            blocks.push_back(std::move(line));
        line = {};
        if (quotes) line.style = Style::Quote;
        else if (!lists.empty()) line.style = Style::Indent;
    }

    static int enter(MD_BLOCKTYPE type, void* detail, void* data) {
        auto& self = *static_cast<Transcript*>(data);
        switch (type) {
        case MD_BLOCK_QUOTE: ++self.quotes; self.finish(); break;
        case MD_BLOCK_OL:
            self.lists.emplace_back(static_cast<MD_BLOCK_OL_DETAIL*>(detail)->start);
            self.finish();
            break;
        case MD_BLOCK_UL:
            self.lists.emplace_back();
            self.finish();
            break;
        case MD_BLOCK_LI: {
            auto& item = *static_cast<MD_BLOCK_LI_DETAIL*>(detail);
            auto& number = self.lists.back();
            if (item.is_task) self.append(item.task_mark == ' ' ? "[ ] " : "[x] ");
            else if (number) self.append(std::to_string((*number)++) + ". ");
            else self.line.style = Style::Bullet;
            break;
        }
        case MD_BLOCK_H: self.line.style = Style::Heading; break;
        case MD_BLOCK_HR: self.line.style = Style::Rule; break;
        case MD_BLOCK_CODE: self.line.style = Style::Code; break;
        case MD_BLOCK_TR: self.cells = 0; break;
        case MD_BLOCK_TH:
            self.line.style = Style::Heading;
            [[fallthrough]];
        case MD_BLOCK_TD:
            // Sparse tables can imply far more cells than fit in a message window.
            if (!self.budget) return 1;
            --self.budget;
            if (self.cells++) self.append("  |  ");
            break;
        default: break;
        }
        return 0;
    }

    static int leave(MD_BLOCKTYPE type, void*, void* data) {
        auto& self = *static_cast<Transcript*>(data);
        if (type == MD_BLOCK_TD || type == MD_BLOCK_TH) return 0;
        if (type == MD_BLOCK_QUOTE) --self.quotes;
        if (type == MD_BLOCK_OL || type == MD_BLOCK_UL) self.lists.pop_back();
        self.finish();
        return 0;
    }

    static int openSpan(MD_SPANTYPE type, void* detail, void* data) {
        auto& self = *static_cast<Transcript*>(data);
        if (type == MD_SPAN_A) {
            const auto& href = static_cast<MD_SPAN_A_DETAIL*>(detail)->href;
            std::string_view url(href.text,href.size);
            if (url.starts_with("article:") && url.size() <= 24) {
                self.member = url.substr(8);
                self.linkStart = self.line.text.size();
            }
        }
        auto& spans = self.spans;
        spans.push_back((spans.empty() ? 0 : spans.back()) | mark(type));
        return 0;
    }

    static int closeSpan(MD_SPANTYPE type, void*, void* data) {
        auto& self = *static_cast<Transcript*>(data);
        if (type == MD_SPAN_A && !self.member.empty()) {
            self.line.citations.push_back({self.linkStart,self.line.text.size(),self.member});
            self.member.clear();
        }
        self.spans.pop_back();
        return 0;
    }

    static int text(MD_TEXTTYPE type, const char* value, MD_SIZE size, void* data) {
        auto& self = *static_cast<Transcript*>(data);
        std::string_view part(value, size);
        if (type == MD_TEXT_SOFTBR) part = " ";
        if (type == MD_TEXT_BR) part = "\n";
        if (type == MD_TEXT_ENTITY) part = entity(part);
        if (type == MD_TEXT_NULLCHAR) part = "?";
        self.append(part);
        return 0;
    }
};
}

bool parseMarkdown(std::string_view input, std::vector<Line>& blocks) {
    MD_PARSER parser{};
    parser.flags = MD_DIALECT_GITHUB | MD_FLAG_NOHTML;
    parser.enter_block = Transcript::enter;
    parser.leave_block = Transcript::leave;
    parser.enter_span = Transcript::openSpan;
    parser.leave_span = Transcript::closeSpan;
    parser.text = Transcript::text;
    Transcript transcript{blocks, input.size()};
    return md_parse(input.data(), input.size(), &parser, &transcript) == 0;
}
}
