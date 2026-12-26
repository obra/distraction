#pragma once
#include "edition_reader.h"
#include "folio.h"

namespace folio {
struct Newspaper {
    std::weak_ptr<const evener::Paper> paper;
    evener::edition_ui::BriefPages sections;
    evener::edition_ui::StoryPages storyPages;
    std::vector<std::pair<Hit,evener::NewsRequest>> links;
    evener::NewsRequest back, previous, forward;
    bool loading=false;
    evener::News opening=evener::News::None;

    books::Layout layout;
    books::Chapter chapter;
    books::Format format;
    books::Location anchor, returnTo;
    std::weak_ptr<const evener::Paper> publication;
    std::string article;
    size_t section = 0, page = 0;
    int imageHeight = 0;
    std::vector<size_t> parts;
    // Adjacent pages occupy different slots. Keep the current text for
    // revealing the bars and the preceding sheet for an immediate return.
    struct Cached {
        size_t index=0;
        std::shared_ptr<books::Sheet> sheet;
    };
    std::array<Cached,2> recent;
    std::shared_ptr<books::Sheet> prepared;
    size_t preparedPage = 0;
    void prepare();
    bool predict(Canvas screen, const evener::Issue& issue, bool online) const;
    void navigation(Canvas screen, const evener::Issue& issue, bool online, Bars bars, size_t count);
    bool turn(bool next);
    bool turn(pocketboard::PageTurns turns,const evener::Issue& issue);
    void reflow(const books::Format& type);
    std::shared_ptr<books::Sheet> sheet(const books::Format& type);

    static bool visible(const evener::Issue& issue);
    void draw(Canvas screen, const evener::Issue& issue, const books::Format& type, bool online, bool immersive=false, Bars revealed={}, size_t forecastPages=0);
    void sync(Canvas screen, const evener::Issue& issue, bool readOnly);
    void menu(Canvas screen, const evener::Issue& issue, bool online, bool readOnly);
    void feeds(Canvas screen, const evener::Issue& issue);
    void briefs(Canvas screen, const evener::Issue& issue);
    void stories(Canvas screen, const evener::Issue& issue, bool online);
    void read(Canvas screen, const evener::Issue& issue, const books::Format& type, bool online, Bars bars);
};
}
