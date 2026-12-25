#pragma once
#include "books/layout.h"
#include "books/zip.h"

namespace evener {
// Fixed text only. Its raster can be compared across the simulator and the
// Plus without recording any bytes from the user's books or newspaper.
inline std::shared_ptr<books::Sheet> japanesePage() {
    books::Chapter passage;
    auto& heading = passage.blocks.emplace_back();
    heading.style = books::Style::Heading;
    heading.text = "日本語の本";
    for (auto text : {
        "朝の光が窓から差し込み、",
        "机の上の本を照らした。",
        "「もう一ページだけ。」",
        "そう思って、私は静かに",
        "ページをめくった。",
        "ひらがな　カタカナ　漢字",
        "あいうえお　アイウエオ",
        "がぎぐげご　ぱぴぷぺぽ",
        "東京から京都まで  513 km"
    }) passage.blocks.emplace_back().text = text;
    books::Publication book;
    books::Layout layout;
    layout.compose(passage,{.size=2,.leading=1,.margin=1,.justified=false,.indent=0});
    if (layout.pages.size() != 1) return {};
    return layout.render(book,passage,0);
}
}
