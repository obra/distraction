#pragma once
#include "catalog.h"
#include <array>
#include <deque>
#include <dirent.h>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace books {
enum class Group { Titles, Authors, Recent, Marked };

struct Selection {
    Group group=Group::Titles;
    int initial=-1;
    std::string query, author;
    bool operator==(const Selection&) const = default;
};

// Only the current window and these controls cross the display boundary.
struct CollectionView : Selection {
    bool active=false, scanning=false, alphabet=false, typing=false, partial=false;
    std::string cardQuery;
    std::array<unsigned,27> counts{};
    bool progress(size_t before,size_t now) const {
        // Give early feedback, then avoid hundreds of ink updates on a big card.
        return !scanning || (before<100 && now>=100) || before/500!=now/500;
    }
    bool writers() const { return group==Group::Authors && author.empty(); }
};

struct Collection {
    struct Hit { uint32_t book, count=1; };
    struct Close { void operator()(DIR* dir) const { closedir(dir); } };
    std::unique_ptr<DIR,Close> dir;
    std::deque<std::string> folders;
    std::string parent;
    Catalog books;
    std::vector<Hit> matches;
    std::deque<std::pair<uint32_t,std::shared_ptr<const struct Cover>>> jackets;
    size_t offset=0, authorOffset=0, scanned=0;
    int authorInitial=-1;
    bool ready=false, covers=true, folderIcons=false;
    size_t folderOffset=0;
    CollectionView filters;
    std::optional<Selection> applied;
    bool add(const std::string& path,const std::string& file);
    const std::vector<uint32_t>& order(bool writers);
    void filter();
};
}
