#pragma once
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace books {
// Only the folded keys, displayed author names and two permutations stay
// resident. Paths and unabridged titles are read for the visible window.
class Catalog {
public:
    struct Labels {
        std::string_view titleKey,authorKey,author;
        bool available;
        size_t article;
        uint32_t edition;
        bool matches(std::string_view query) const;
        std::string_view filingTitle() const { return titleKey.substr(article); }
    };
    struct Record { std::string path,title; };
    bool load(const std::string& root);
    void begin(const std::string& root);
    bool add(const Record& book,Labels labels);
    bool finish(bool publish);
    size_t size() const { return entries.size(); }
    Labels operator[](size_t n) const;
    bool read(size_t n,Record& record) const;
    bool samePath(size_t n,const std::string& path) const;
    std::vector<uint32_t> titles,authors;
private:
    struct Entry {
        uint32_t start,labels,pathHash,checksum,edition;
        uint16_t path,title,titleKey,authorKey,author;
        uint8_t article,available;
    };
    static_assert(sizeof(Entry)==32);
    static constexpr size_t budget=1536*1024;
    static constexpr size_t perBook=sizeof(Entry)+4*sizeof(uint32_t);
    struct Close { void operator()(FILE* f) const { fclose(f); } };
    std::unique_ptr<FILE,Close> file;
    std::string target,keys;
    std::vector<Entry> entries;
    uint32_t end=0;
    // A read-only card can still browse and search within the RAM budget.
    std::vector<Record> local;
    size_t localBytes=0;
};
}
