#pragma once
#include <array>
#include <deque>
#include <dirent.h>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace books {
enum class Group { Titles, Authors, Recent, Marked };

// Only the current window and these controls cross the display boundary.
struct CollectionView {
    Group group=Group::Titles;
    bool active=false, scanning=false, alphabet=false, typing=false, partial=false;
    int initial=-1;
    std::string query, author, cardQuery;
    std::array<unsigned,27> counts{};
    bool progress(size_t before,size_t now) const {
        // Give early feedback, then avoid hundreds of ink updates on a big card.
        return !scanning || (before<100 && now>=100) || before/500!=now/500;
    }
    bool writers() const { return group==Group::Authors && author.empty(); }
};

struct Collection {
    struct Volume {
        std::string path,title,author,titleKey,authorKey;
        bool matches(std::string_view query) const;
        bool available;
        size_t article=0;
        std::string_view filingTitle() const { return std::string_view(titleKey).substr(article); }
    };
    struct Hit { size_t book, count=1; };
    struct Close { void operator()(DIR* dir) const { closedir(dir); } };
    std::unique_ptr<DIR,Close> dir;
    std::deque<std::string> folders;
    std::deque<Volume> books;
    std::vector<Hit> matches;
    std::vector<size_t> titles,authors;
    std::deque<std::pair<size_t,std::shared_ptr<const struct Cover>>> jackets;
    size_t bytes=0, offset=0, authorOffset=0, scanned=0;
    int authorInitial=-1;
    bool ready=false, covers=true, folderIcons=false;
    size_t folderOffset=0;
    CollectionView filters;
    void add(const std::string& path,const std::string& file);
    const std::vector<size_t>& order(bool writers);
    void filter();
};
}
