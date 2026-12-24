#include "archive.h"
#include <cassert>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sodium.h>

using namespace evener;
namespace fs = std::filesystem;

int main() {
    assert(sodium_init() >= 0);
    char card[] = "/tmp/edition-card-XXXXXX";
    assert(mkdtemp(card));
    Hub account{"100.64.0.6", 8080, "personal-test-pairing"};
    Post post;
    post.id = "12";
    post.feed = "8";
    post.title = "Morning tide";
    post.date = "2027-01-01";
    post.revision = 17;
    post.bytes = 11;
    post.version = "text-1";
    {
        Archive cardCopy;
        assert(cardCopy.mount(card,account,16));
        assert(cardCopy.identify("library","generation"));
        cardCopy.feeds = {{"8","Harbor","Water",1}};
        assert(cardCopy.commit());
        assert(cardCopy.append(post,0,"hello"));
        assert(!cardCopy.find("12"));
    }
    fs::path folder;
    for (auto& entry : fs::recursive_directory_iterator(card)) {
        if (!entry.is_regular_file()) continue;
        folder = entry.path().parent_path();
        std::ifstream file(entry.path());
        std::string data((std::istreambuf_iterator<char>(file)),{});
        assert(data.find(account.token) == std::string::npos);
    }
    assert(!folder.empty());
    {
        Archive cache;
        assert(cache.mount(card,account,16));
        assert(!cache.identify("library","other"));
        assert(cache.identify("library","generation"));
        assert(cache.offset(post) == 5);
        auto changed = post;
        changed.version = "text-2";
        assert(cache.offset(changed) == 0);
        assert(!cache.append(post,6,"abc"));
        assert(cache.append(post,5," world"));
        assert(cache.commit());
        assert(cache.find("12") && cache.text("12") == "hello world");
        auto page = R"({"library_id":"library","generation":"generation","topic_id":24,"sections":[{"kind":"article","text":"A story","sources":[12],"credits":[{"title":"Morning tide"}]}]})";
        assert(cache.topic(1,24,page));
        assert(!cache.topic(1,13,page));
        assert(!cache.topic(1,24,R"({"library_id":"other","generation":"generation","topic_id":24,"sections":[]})"));
        assert(!cache.topic(1,24,R"({"library_id":"library","generation":"generation","topic_id":24,"sections":[{"kind":"article"}]})"));
        assert(cache.mark("12",17));
        assert(cache.pending.at("12") == 17);
        assert(cache.mark("12",18));
        assert(cache.pending.at("12") == 17);
        assert(cache.used() <= 16*1024*1024);
    }
    // Losing power while rewriting the inactive copy must preserve the last read.
    std::ofstream(folder/"reads0",std::ios::trunc) << "partial";
    Archive restored;
    assert(restored.mount(card,account,16));
    assert(restored.pending.at("12") == 17);
    auto topic = restored.topic(1,24);
    assert(topic && topic->sections.size()==1 && topic->sections[0].sources[0]=="12");
    assert(!restored.topic(1,13));
    assert(restored.feeds.size() == 1 && restored.feeds[0].name == "Harbor");
    assert(restored.text("12") == "hello world");
    Archive other;
    auto different = account;
    different.token += "-different";
    assert(other.mount(card,different,16));
    assert(other.pending.empty() && !other.find("12") && !other.topic(1,24));
    assert(restored.acknowledge({"12"}));
    Archive clean;
    assert(clean.mount(card,account,32));
    assert(clean.pending.empty() && clean.find("12"));
    Post empty = post;
    empty.bytes = 0;
    empty.id = "73";
    empty.version = "empty";
    assert(clean.append(empty,0,"") && clean.commit());
    for (auto& file : fs::directory_iterator(folder))
        if (file.path().filename().string().starts_with("p-") && file.file_size()==0) fs::remove(file.path());
    assert(clean.mount(card,account,32) && !clean.find("73") && clean.find("12"));
    Post large = post;
    large.bytes = Archive::maxText;
    const std::string text(large.bytes,'d');
    for (int n = 1; n <= 31; ++n) {
        large.id = std::to_string(100+n);
        large.version = "article-" + large.id;
        large.date = "2026-12-" + std::to_string(n+100).substr(1);
        large.read = n < 8;
        large.saved = n == 1;
        assert(clean.append(large,0,text));
    }
    assert(clean.commit());
    assert(clean.mark("102",17));
    assert(clean.resize(16,"103"));
    assert(clean.find("101") && clean.find("102") && clean.find("103"));
    assert(!clean.find("104") && clean.find("131"));
    assert(clean.used() <= 16*1024*1024);
    size_t total = 0;
    for (auto& entry : fs::directory_iterator(folder)) total += clean.cost(entry.file_size());
    assert(total == clean.used());
    large.id = "999";
    large.version = "over-the-limit";
    assert(!clean.append(large,0,text) && !clean.find("999"));
    assert(clean.acknowledge({"102"}));
    fs::rename(folder,folder.string()+"-removed");
    assert(!clean.mark("12",17) && clean.pending.empty());
    assert(clean.text("12").empty());
    fs::remove_all(card);
    std::cout << "Card, interrupted download, journal recovery and pairing isolation passed\n";
}
