#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace evener {
enum class Style { Body, You, Agent, Code, Heading, Quote, Bullet, Indent, Rule };
enum Mark { Strong = 1, Emphasis = 2, Link = 4, InlineCode = 8, Strike = 16 };
struct Citation {
    size_t begin, end;
    std::string id;
};
struct Line {
    std::string text;
    Style style = Style::Body;
    // Empty for plain text, otherwise one mask per UTF-8 byte so wrapping can slice both together.
    std::string marks{};
    std::vector<Citation> citations{};
};

bool parseMarkdown(std::string_view input, std::vector<Line>& blocks);
}
