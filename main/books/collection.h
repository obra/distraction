#pragma once
#include <array>
#include <deque>
#include <dirent.h>
#include <memory>
#include <string>
#include <vector>

namespace books {
enum class Group { Titles, Authors, Recent, Marked };

// Only the current window and these controls cross the display boundary.
struct CollectionView {
    Group group=Group::Titles;
    bool active=false, scanning=false, alphabet=false, typing=false, partial=false;
    int initial=-1;
    std::string query, author;
    std::array<unsigned,27> counts{};
    bool writers() const { return group==Group::Authors && author.empty(); }
};

struct Collection {
    struct Volume {
        std::string path,title,author,titleKey,authorKey;
        bool available;
    };
    struct Hit { size_t book, count=1; };
    struct Close { void operator()(DIR* dir) const { closedir(dir); } };
    std::unique_ptr<DIR,Close> dir;
    std::deque<std::string> folders;
    std::deque<Volume> books;
    std::vector<Hit> matches;
    size_t bytes=0, offset=0, authorOffset=0;
    int authorInitial=-1;
    bool ready=false;
    CollectionView filters;
    void add(const std::string& path,const std::string& file);
    void filter();
};
}
