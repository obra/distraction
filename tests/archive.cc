#include "archive.h"
#include <cassert>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sodium.h>

using namespace evener;
namespace fs = std::filesystem;

void pictures(const std::string& card, const Hub& account) {
    Archive cache;
    assert(cache.mount(card,account,16) && cache.identify("library","generation"));
    assert(cache.commit());
    auto page = R"({"library_id":"library","generation":"generation","topic_id":24,"sections":[
        {"kind":"article","sources":[12],"credits":[{}],"image":{"article_id":12,"version":"0123456789abcdef0123456789abcdef"}},
        {"kind":"story","sources":[13,12],"credits":[{},{}],"image":{"article_id":12,"version":"0123456789abcdef0123456789abcdef"}},
        {"kind":"article","sources":[15],"credits":[{}],"image":{"article_id":12,"version":"0123456789abcdef0123456789abcdef"}},
        {"kind":"article","sources":[16],"credits":[{}],"image":{"article_id":16,"version":"../reads0"}},
        {"kind":"article","sources":[17],"credits":[{}],"image":{"article_id":17.5,"version":"0123456789abcdef0123456789abcdef"}}
    ]})";
    auto topic = cache.topic(1,24,page);
    assert(topic && topic->sections.size()==5);
    auto& story = topic->sections[1];
    assert(story.imageArticle==12 && story.imageVersion=="0123456789abcdef0123456789abcdef");
    for (size_t i=2; i<5; ++i) assert(topic->sections[i].imageVersion.empty());
    auto bitmap = R"({"width":9,"height":2,"bits":"gIAAQA==","version":"0123456789abcdef0123456789abcdef"})";
    auto before = cache.used();
    assert(!cache.image(story));
    assert(!cache.saveImage(story.imageVersion,bitmap)); // Nonzero row padding.
    assert(!cache.saveImage(story.imageVersion,R"({"width":9,"height":2,"bits":"gIA=","version":"0123456789abcdef0123456789abcdef"})"));
    assert(!cache.saveImage(story.imageVersion,R"({"width":8,"height":1,"bits":"g?==","version":"0123456789abcdef0123456789abcdef"})"));
    assert(!cache.saveImage(story.imageVersion,R"({"width":8,"height":1,"bits":"gA==","version":"fedcba9876543210fedcba9876543210"})"));
    assert(cache.used()==before);
    auto valid = R"({"width":9,"height":2,"bits":"gIAAAA==","version":"0123456789abcdef0123456789abcdef"})";
    assert(cache.saveImage(story.imageVersion,valid));
    assert(cache.used()==before+cache.cost(1));
    assert(cache.mount(card,account,16) && cache.used()==before+cache.cost(1));
    auto restored = cache.topic(1,24);
    assert(restored);
    auto image = cache.image(restored->sections[0]);
    assert(image && image->width==9 && image->height==2 && image->bits==std::vector<uint8_t>({128,128,0,0}));
    auto different = account;
    different.token += "-other";
    Archive other;
    assert(other.mount(card,different,16) && !other.image(story));
    cache.keepImages({story.imageVersion});
    assert(cache.image(story));
    for (auto& file : fs::recursive_directory_iterator(card))
        if (file.path().filename()=="i-"+story.imageVersion)
            std::ofstream(file.path(),std::ios::trunc) << "torn";
    assert(!cache.image(story) && cache.topic(1,24));
    assert(cache.saveImage(story.imageVersion,valid) && cache.image(story));
    cache.keepImages({});
    assert(!cache.image(story) && cache.used()==before);
    auto full = [&](size_t width, size_t height) {
        auto reply = "{\"width\":"+std::to_string(width)+",\"height\":"+std::to_string(height)+
                     ",\"bits\":\""+std::string((width+7)/8*height/3*4,'A')+"\",\"version\":\""+story.imageVersion+"\"}";
        return cache.saveImage(story.imageVersion,reply);
    };
    assert(!full(577,288) && !full(576,289));
    assert(full(576,288));
    image = cache.image(story);
    assert(image && image->bits.size()==576*288/8);
    auto room = cache.space(16), used = cache.used();
    assert(room+used<=16*1024*1024);
    cache.keepImages({});
    assert(used>cache.used() && cache.space(16)-room==used-cache.used());
}

void deepLibrary(const std::string& card, const Hub& account) {
    Archive cache;
    assert(cache.mount(card,account,64) && cache.identify("library","generation"));
    Post post;
    post.feed = "8";
    post.title = std::string(460,'a');
    post.date = "2026-12-24";
    post.bytes = 3;
    post.revision = 7;
    for (unsigned i=1;i<=4800;++i) {
        post.id = std::to_string(i);
        post.version = "version-"+post.id;
        assert(cache.append(post,0,"ink"));
        if (i%32==0) assert(cache.commit());
    }
    assert(cache.used() <= 64*1024*1024);
    assert(cache.mark("3110",7));
    assert(cache.updatePaper(R"({"library_id":"library","generation":"generation","sections":[{"kind":"lead","title":"Harbor"}]})"));
    Archive reading;
    assert(reading.savedPaper(card,account) && reading.isRead("3110"));
    assert(!reading.isRead("311") && reading.text("4800")=="ink");
    assert(reading.text("1")=="ink" && !reading.find("4801"));
    Archive again;
    assert(again.mount(card,account,64) && again.posts.size()==4800);
    assert(again.pending.at("3110")==7);
    for (auto id : {"1","3072","3073","4800"}) {
        assert(again.text(id)=="ink" && again.find(id)->title==post.title);
    }
    assert(again.resize(16,"4799") && again.used()<=16*1024*1024);
    Archive small;
    assert(small.mount(card,account,16) && small.posts.size()<4800);
    assert(small.text("3110")=="ink" && small.text("4799")=="ink");
}

void importCatalog(const std::string& card, const Hub& account) {
    auto hash = [](const std::string& data, const std::string& key = {}) {
        unsigned char digest[32];
        crypto_generichash(digest,sizeof digest,reinterpret_cast<const unsigned char*>(data.data()),data.size(),
                           reinterpret_cast<const unsigned char*>(key.data()),key.size());
        char hex[65];
        return std::string(sodium_bin2hex(hex,sizeof hex,digest,sizeof digest));
    };
    auto key = hash(account.authority()+"\n"+account.token);
    auto dir = fs::path(card)/".edition"/hash("folder",key).substr(0,24);
    auto active = fs::path(dir.string()+"-sync");
    fs::create_directories(dir/"catalog"/"0.1");
    auto record = [&](std::string name, std::string data) {
        std::string content = "1\n"+data;
        std::ofstream(dir/(name+"1")) << hash(name+content,key) << content;
    };
    std::ofstream(dir/("p-"+hash("version"))) << "ink";
    std::string index = "[\"library\",\"library\",\"generation\",23]\n"
                   "[\"feed\",\"8\",\"Harbor\",\"Water\",1]\n"
                   "[\"post\",\"72\",\"8\",\"Old port\",\"2026-12-24\",\"\",\"\",\"version\",\""+
                   hash("ink",key)+"\",9,3,0,1]\n";
    // A previous issue may occupy space earmarked for future pictures.
    const std::string article(Archive::maxText,'p');
    for (int i=1; i<=19; ++i) {
        auto id = std::to_string(i);
        auto version = "port-"+id;
        std::ofstream(dir/("p-"+hash(version))) << article;
        index += "[\"post\",\""+id+"\",\"8\",\"Port\",\"2026-12-24\",\"\",\"\",\""+version+"\",\""+
                 hash(article,key)+"\",1,"+std::to_string(article.size())+",1,0]\n";
    }
    record("index",index);
    record("reads",R"({"library":"library","generation":"generation","reads":[["72",9]]})");
    Archive cache;
    // A card error writing the first page cannot invalidate the only catalog.
    assert(!cache.mount(card,account,16));
    assert(fs::exists(active/"index1") && !fs::exists(active/"index0"));
    fs::remove(active/"catalog"/"0.1");
    assert(cache.mount(card,account,16) && cache.pending.at("72")==9);
    assert(cache.text("72")=="ink" && cache.completed==23 && cache.find("72")->saved);
    assert(cache.posts.size()==20 && cache.used()<16*1024*1024);
    assert(cache.feeds.size()==1 && cache.feeds.front().name=="Harbor");
    assert(fs::exists(active/"index0") && fs::exists(active/"catalog"/"0.1"));
    // A damaged later root must leave the verified paged copy readable.
    std::ofstream(active/"index1",std::ios::trunc) << "torn";
    Archive restored;
    assert(restored.mount(card,account,16) && restored.pending.at("72")==9);
    for (int i=1; i<=19; ++i) assert(restored.text(std::to_string(i))==article);
    assert(restored.text("72")=="ink" && restored.find("72")->saved);

    // Populate both body layouts, ranked pages, a picture and a partial transfer.
    assert(restored.required(*restored.find("72"))>0 && restored.resize(32,{}));
    Post recent;
    recent.id = "90";
    recent.version = "recent";
    recent.bytes = 4;
    assert(restored.append(recent,0,"tide") && restored.commit());
    recent.id = "91";
    recent.version = "in-flight";
    assert(restored.append(recent,0,"ha") && restored.offset(recent)==2);
    auto paper = R"({"library_id":"library","generation":"generation","sections":[{"kind":"lead","title":"Harbor"}]})";
    auto stories = R"({"library_id":"library","generation":"generation","topic_id":12,"sections":[{"kind":"article","sources":[90],"credits":[{}],"image":{"article_id":90,"version":"0123456789abcdef0123456789abcdef"}}]})";
    assert(!Archive{}.savedPaper(card,account));
    assert(restored.updatePaper(paper));
    // No catalog page or article body should be needed to read the signed front page.
    fs::rename(active/"catalog",active/"away");
    auto front = Archive{}.savedPaper(card,account);
    assert(front && front->sections.front().title=="Harbor" && !fs::exists(active/"catalog"));
    fs::rename(active/"away",active/"catalog");
    Hub other = account;
    other.token += "x";
    assert(!Archive{}.savedPaper(card,other));
    auto alternate = active/"paper0";
    std::ofstream(alternate) << "torn";
    assert(Archive{}.savedPaper(card,account));
    std::string mismatch = R"(2
{"library_id":"library","generation":"other","sections":[{"kind":"lead","title":"Other"}]})";
    std::ofstream(alternate) << hash("paper"+mismatch,key) << mismatch;
    assert(!Archive{}.savedPaper(card,account));
    fs::remove(alternate);
    auto page = restored.topic(16,12,stories);
    assert(page && restored.saveImage(page->sections.front().imageVersion,
           R"({"width":8,"height":1,"bits":"AA==","version":"0123456789abcdef0123456789abcdef"})"));
    // Resolve each kind of body from the paper alone. An unrelated page
    // must never be needed to locate the one containing a particular post.
    Archive reading;
    assert(reading.savedPaper(card,account) && reading.posts.empty());
    assert(reading.pending.at("72")==9);
    assert(reading.text("72")=="ink" && reading.text("90")=="tide");
    assert(!reading.find("91") && !reading.find("92") && reading.isRead("1") && !reading.isRead("90"));
    auto section = reading.topic(16,12);
    assert(section && reading.image(section->sections.front()));
    assert(!reading.topic(16,12,stories));
    auto allocated = restored.used();
    auto flatBody = dir/("p-"+hash("version"));
    assert(fs::exists(flatBody));
    // Recreate a paged library interrupted between directory moves. The
    // journal is already in its destination, while the catalog is not.
    std::vector<fs::path> remaining;
    for (auto& e : fs::directory_iterator(active))
        if (e.path().filename()!="reads1") remaining.push_back(e.path());
    for (auto& path : remaining) fs::rename(path,dir/path.filename());
    std::ofstream(dir/"topic-notes") << "keep";
    std::ofstream(active/"part") << "conflict";
    Archive again;
    assert(!again.mount(card,account,32));
    assert(fs::exists(dir/"part") && fs::file_size(active/"part")==8);
    fs::remove(active/"part");
    for (int i=0;i<2;++i) {
        assert(again.mount(card,account,32) && again.used()==allocated);
        assert(again.posts.size()==21 && again.pending.at("72")==9 && again.offset(recent)==2);
        assert(again.text("72")=="ink" && again.text("90")=="tide");
        assert(again.paper && again.paper->sections.size()==1);
        page = again.topic(16,12);
        assert(page && again.image(page->sections.front()));
        assert(fs::exists(flatBody) && fs::exists(dir/"topic-notes") && !fs::exists(dir/"catalog"));
    }
    assert(again.append(recent,2,"ze") && again.commit() && again.text("91")=="haze");
}

void replacement(const std::string& root, const Hub& account) {
    Archive cache;
    assert(cache.mount(root,account,16) && cache.identify("library","generation"));
    Post p;
    p.feed = "1";
    p.date = "2026-12-24";
    p.saved = true;
    p.bytes = 32768;
    const std::string body(p.bytes,'s');
    for (int i=1;i<1024;++i) {
        p.id = std::to_string(i);
        p.version = "saved-"+p.id;
        if (cache.required(p)) break;
        assert(cache.append(p,0,body));
        if (i%16==0) assert(cache.commit());
    }
    assert(cache.commit());
    auto old = cache.find("1");
    old->saved = false;
    old->read = true;
    assert(cache.update(*old) && cache.commit());
    p.id = "1025";
    p.version = "incoming";
    p.bytes = Archive::maxText;
    Archive::Evictions victims;
    assert(!cache.select(p,{},{},victims) && victims.empty());
    assert(cache.text("1")==body);
    p.bytes = body.size();
    assert(!cache.select(p,"1",{},victims));
    assert(cache.select(p,{},{},victims) && victims.size()==1);
    assert(cache.append(p,0,body.substr(0,123),victims));
    assert(cache.commit() && cache.mount(root,account,16));
    assert(cache.text("1")==body && !cache.find(p.id));
    assert(cache.select(p,{},{},victims));
    assert(cache.append(p,123,body.substr(123),victims) && cache.commit());
    assert(cache.mount(root,account,16) && cache.text(p.id)==body && !cache.find("1"));
}

int main() {
    assert(sodium_init() >= 0);
    char card[] = "/tmp/edition-card-XXXXXX";
    assert(mkdtemp(card));
    Hub account{"100.64.0.6", 8080, "personal-test-pairing"};
    replacement(card,account);
    fs::remove_all(fs::path(card)/".edition");
    importCatalog(card,account);
    fs::remove_all(fs::path(card)/".edition");
    deepLibrary(card,account);
    fs::remove_all(fs::path(card)/".edition");
    pictures(card,account);
    fs::remove_all(fs::path(card)/".edition");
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
    for (auto& file : fs::recursive_directory_iterator(folder))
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
    for (auto& entry : fs::recursive_directory_iterator(folder))
        if (entry.is_regular_file()) total += clean.cost(entry.file_size());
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
