#include "archive.h"
#include "json.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sodium.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef ESP_PLATFORM
#include "ff.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#endif

namespace evener {
namespace {
constexpr size_t catalogLimit = 2*1024*1024, journalLimit = 128*1024;

std::string digest(const std::string& data, const std::string& key = {}) {
    unsigned char hash[32];
    crypto_generichash(hash,sizeof hash,reinterpret_cast<const unsigned char*>(data.data()),data.size(),
                       reinterpret_cast<const unsigned char*>(key.data()),key.size());
    char hex[65];
    sodium_bin2hex(hex,sizeof hex,hash,sizeof hash);
    return hex;
}

int entryInfo(const std::string& path, struct stat& info) {
#ifdef ESP_PLATFORM
    return stat(path.c_str(),&info);
#else
    return lstat(path.c_str(),&info);
#endif
}

bool directory(const std::string& path) {
    if (!mkdir(path.c_str(),0700)) return true;
    if (errno != EEXIST) return false;
    struct stat info{};
    return !entryInfo(path,info) && S_ISDIR(info.st_mode);
}

bool writeCard(const std::string& path, const std::string& data, bool append = false) {
    FILE* file = fopen(path.c_str(),append ? "ab" : "wb");
    if (!file) return false;
    bool ok = fwrite(data.data(),1,data.size(),file) == data.size() &&
              !fflush(file) && !fsync(fileno(file));
    return !fclose(file) && ok;
}

size_t length(const std::string& path) {
    struct stat info{};
    return stat(path.c_str(),&info) || info.st_size < 0 ? 0 : size_t(info.st_size);
}

std::string readCard(const std::string& path, size_t maximum) {
    auto count = length(path);
    if (!count || count > maximum) return {};
    FILE* file = fopen(path.c_str(),"rb");
    if (!file) return {};
    std::string data(count,0);
    if (fread(data.data(),1,count,file) != count) data.clear();
    fclose(file);
    return data;
}

std::string value(const cJSON* row, int n) {
    auto data = cJSON_GetStringValue(cJSON_GetArrayItem(row,n));
    return data ? data : "";
}

int64_t number(const cJSON* row, int n) {
    auto data = cJSON_GetArrayItem(row,n);
    return cJSON_IsNumber(data) ? int64_t(data->valuedouble) : 0;
}

uint64_t positive(const cJSON* row, const char* name) {
    double n = cJSON_GetNumberValue(get(row,name));
    return n>=1 && n<=9007199254740991. && uint64_t(n)==n ? uint64_t(n) : 0;
}

#if !FREEINK_DEVICE_X4
constexpr size_t imageLimit = 32*1024;

bool imageVersion(const std::string& version) {
    return version.size()==32 && version.find_first_not_of("0123456789abcdef")==version.npos;
}

std::shared_ptr<const InkImage> decodeImage(const std::string& version, const std::string& data) {
    auto doc = parse(data);
    auto width = positive(doc.get(),"width"), height = positive(doc.get(),"height");
    auto bits = cJSON_GetStringValue(get(doc.get(),"bits"));
    if (!width || width>576 || !height || height>288 || !bits || field(doc.get(),"version")!=version) return {};
    size_t stride = (width+7)/8, bytes = stride*height;
    auto encoded = std::strlen(bits);
    if (encoded!=sodium_base64_encoded_len(bytes,sodium_base64_VARIANT_ORIGINAL)-1) return {};
    auto image = std::make_shared<InkImage>();
    image->width = width;
    image->height = height;
    image->bits.resize(bytes);
    size_t decoded = 0;
    if (sodium_base642bin(image->bits.data(),bytes,bits,encoded,nullptr,&decoded,nullptr,
                          sodium_base64_VARIANT_ORIGINAL) || decoded!=bytes) return {};
    unsigned padding = (1u<<(stride*8-width))-1;
    for (size_t end=stride; end<=bytes; end+=stride)
        if (image->bits[end-1]&padding) return {};
    return image;
}
#endif
// Only these names belong to sync. The card may also hold unrelated files.
bool syncEntry(const std::string& name, bool dir) {
    if (dir) return name=="catalog" || (name.size()==3 && name.starts_with("b-") &&
                                        std::strchr("0123456789abcdef",name.back()));
    if (name=="part") return true;
#if !FREEINK_DEVICE_X4
    if (name.starts_with("i-")) return imageVersion(name.substr(2));
#endif
    if (!name.ends_with("0") && !name.ends_with("1")) return false;
    auto base = name.substr(0,name.size()-1);
    if (base=="index" || base=="reads" || base=="paper") return true;
    if (!base.starts_with("topic-")) return false;
    for (unsigned slot=1; slot<=Archive::topicSlots; ++slot)
        if (base=="topic-"+std::to_string(slot)+"-") return true;
    return false;
}

struct CardEntry {
    std::string name;
    size_t bytes;
    bool dir;
};

// A same-volume rename keeps the file data in place. The remaining source
// entries are the work list after a restart. Never replace a conflicting copy.
bool moveSyncEntries(const std::string& source, const std::string& dest,
                     const std::vector<CardEntry>& entries) {
    struct stat info{};
    for (auto& entry : entries)
        if (!entryInfo(dest+entry.name,info) || errno!=ENOENT) return false;
    for (auto& entry : entries) {
        auto target = dest+entry.name;
        if (rename((source+entry.name).c_str(),target.c_str()) || entryInfo(target,info)) return false;
        if (entry.dir) {
            if (!S_ISDIR(info.st_mode)) return false;
        } else if (!S_ISREG(info.st_mode) || size_t(info.st_size)!=entry.bytes) return false;
    }
    return true;
}

}

// Each file has two generations. A failed write can only damage the inactive
// copy. Bind the record type and sequence to the pairing as the card is removable.
bool Archive::load(const std::string& name, unsigned& sequence, std::string& data, size_t& size) const {
    bool present = false;
    for (unsigned copy = 0; copy < 2; ++copy) {
        auto path = folder + name + std::to_string(copy);
        struct stat info{};
        if (stat(path.c_str(),&info)) {
            if (errno != ENOENT) return false;
            continue;
        }
        present = true;
        size += cost(info.st_size);
        auto file = readCard(path,name == "index" ? catalogLimit : journalLimit);
        if (file.size() < 67 || file.compare(0,64,digest(name + file.substr(64),key))) continue;
        auto line = file.find('\n',64);
        if (line == file.npos) continue;
        auto serial = strtoul(file.c_str()+64,nullptr,10);
        if (serial > sequence) {
            sequence = serial;
            data = file.substr(line+1);
        }
    }
    return sequence || !present;
}

bool Archive::store(const std::string& name, unsigned& sequence, const std::string& data, size_t& size) const {
    auto path = folder + name + std::to_string((sequence+1)%2);
    auto record = std::to_string(sequence+1) + "\n" + data;
    record.insert(0,digest(name + record,key));
    auto maximum = name == "index" ? catalogLimit : journalLimit;
    if (record.size() > maximum || !writeCard(path,record)) return false;
    // Verify the inactive bytes before publishing a page or retiring
    // the other catalog. An interrupted import can restart from that copy.
    if ((name=="index" || name.starts_with("catalog/")) && readCard(path,maximum)!=record)
        return false;
    ++sequence;
    size = cost(length(folder+name+"0")) + cost(length(folder+name+"1"));
    return true;
}

namespace {
constexpr unsigned pageRows = 64;
constexpr size_t pageLimit = 96*1024;
std::string encode(const Post& p) {
    using std::to_string;
    return "[\"post\","+quote(p.id)+","+quote(p.feed)+","+quote(p.title)+","+quote(p.date)+","+
           quote(p.cluster)+","+quote(p.headline)+","+quote(p.version)+","+quote(p.digest)+","+
           to_string(p.revision)+","+to_string(p.bytes)+","+to_string(p.read)+","+to_string(p.saved)+","+to_string(p.rootBody)+"]\n";
}

Post decode(const cJSON* row) {
    return {value(row,1),value(row,2),value(row,3),value(row,4),value(row,5),
            value(row,6),value(row,7),value(row,8),number(row,9),size_t(number(row,10)),
            bool(number(row,11)),bool(number(row,12)),bool(number(row,13))};
}
}

uint64_t Archive::keyOf(const std::string& id) {
    return strtoull(id.c_str(),nullptr,10);
}

std::string Archive::pageName(unsigned page) {
    return "catalog/"+std::to_string(page)+".";
}

bool Archive::readPage(unsigned page) const {
    if (loadedPage==page) return true;
    loadedPage = UINT32_MAX;
    loaded.clear();
    auto& block = blocks[page];
    if (block.serial) {
        auto name = pageName(page);
        auto record = readCard(folder+name+std::to_string(block.serial%2),journalLimit);
        auto header = std::to_string(block.serial)+"\n";
        if (record.size()<64+header.size() || record.compare(64,header.size(),header) ||
            record.compare(0,64,digest(name+record.substr(64),key))) return false;
        for (size_t start=64+header.size(); start<record.size();) {
            auto end = record.find('\n',start);
            if (end==record.npos) return false;
            auto item = parse(record.substr(start,end-start));
            if (!item || value(item.get(),0)!="post") return false;
            auto post = decode(item.get());
            auto id = keyOf(post.id);
            if (!id || !loaded.emplace(id,std::move(post)).second) return false;
            start=end+1;
        }
    }
    loadedPage = page;
    return true;
}

uint64_t Archive::timestamp(const std::string& date) {
    // Edition sorts publication timestamps in descending UTC order.
    uint64_t stamp = 0;
    for (char c : date) if (c>='0' && c<='9' && stamp<10000000000000ULL)
        stamp = stamp*10+c-'0';
    if (stamp) while (stamp<10000000000000ULL) stamp *= 10;
    return stamp;
}

void Archive::catalog(const Post& post, unsigned page) {
    posts[keyOf(post.id)] = {keyOf(post.feed),keyOf(post.cluster),timestamp(post.date),uint32_t(post.bytes),page,post.read,post.saved};
    bodiesSize += cost(post.bytes);
    ++blocks[page].count;
    blocks[page].bytes += encode(post).size();
}

bool Archive::update(const Post& post) {
    const auto id = keyOf(post.id);
    const auto bytes = encode(post).size();
    if (!id || bytes>pageLimit) return false;
    unsigned page = blocks.size();
    if (auto it=posts.find(id); it!=posts.end()) {
        auto old = find(post.id);
        if (!old) return false;
        page = it->second.page;
        bodiesSize -= cost(old->bytes);
        --blocks[page].count;
        blocks[page].bytes -= encode(*old).size();
        dirty.insert(page);
        if (blocks[page].bytes+bytes>pageLimit) page = blocks.size();
    }
    if (page==blocks.size()) {
        for (unsigned i=blocks.size(); i>0; --i) {
            auto& b = blocks[i-1];
            if (b.count<pageRows && b.bytes+bytes<=pageLimit) {
                page=i-1;
                break;
            }
        }
        if (page==blocks.size()) blocks.emplace_back();
    }
    catalog(post,page);
    edits[id] = post;
    dirty.insert(page);
    return true;
}

void Archive::selectFolder(const std::string& root, const Hub& account) {
    key = digest(account.authority()+"\n"+account.token);
    flatBodies = root+"/.edition/"+digest("folder",key).substr(0,24);
    // Keep the catalog, body buckets and sync state beside the large flat
    // directory. FatFs scans the parent from the start on every path lookup.
    folder = flatBodies+"-sync";
}

// The signed root identifies the library without opening a single article
// bucket or catalog page. This path never creates, migrates or repairs files.
std::shared_ptr<const Paper> Archive::savedPaper(const std::string& root, const Hub& account) {
    if (root.empty() || account.token.empty()) return {};
    *this = {};
    selectFolder(root,account);
    folder += "/";
    flatBodies += "/";
    std::string data;
    if (!load("index",catalogNumber,data,catalogBytes)) return {};
    auto end = data.find('\n');
    if (end==data.npos) return {};
    auto header = parse(data.substr(0,end));
    if (value(header.get(),0)!="library" ||
        !identify(value(header.get(),1),value(header.get(),2))) return {};
    // Page hints are disposable. A hit must still pass the page serial,
    // authentication, exact post ID and body digest checks.
    for (auto start=end+1; start<data.size(); start=end+1) {
        end = data.find('\n',start);
        if (end==data.npos) return {};
        auto row = parse(data.substr(start,end-start));
        if (value(row.get(),0)!="page") continue;
        unsigned page = blocks.size();
        blocks.push_back({unsigned(number(row.get(),1))});
        auto ids = value(row.get(),2);
        const char* at = ids.data();
        const char* last = at+ids.size();
        while (at<last) {
            bool read = *at=='-';
            if (read) ++at;
            uint64_t id = 0;
            auto result = std::from_chars(at,last,id);
            if (result.ec!=std::errc{} || result.ptr==last || *result.ptr!=' ') break;
            locations.push_back({id,page,read});
            at = result.ptr+1;
        }
    }
    std::sort(locations.begin(),locations.end(),[](auto& a, auto& b){ return a.id<b.id; });
    data.clear();
    if (!loadReads() || !load("paper",paperNumber,data,paperBytes) || data.empty()) return {};
    paper = decodePaper(data,0);
    return paper;
}

const Archive::Location* Archive::locate(uint64_t id) const {
    auto it = std::lower_bound(locations.begin(),locations.end(),id,
                               [](auto& entry, auto key){ return entry.id<key; });
    return it!=locations.end() && it->id==id ? &*it : nullptr;
}

bool Archive::isRead(const std::string& id) const {
    if (pending.count(id)) return true;
    auto key = keyOf(id);
    if (auto entry = locate(key)) return entry->read;
    auto post = posts.find(key);
    return post!=posts.end() && post->second.read;
}

bool Archive::loadReads() {
    std::string data;
    if (!load("reads",readsNumber,data,readsBytes)) return false;
    if (readsNumber) {
        auto entry = parse(data);
        if (!entry || field(entry.get(),"library") != library ||
            field(entry.get(),"generation") != generation) return false;
        cJSON* item;
        cJSON_ArrayForEach(item,get(entry.get(),"reads")) pending[value(item,0)] = number(item,1);
    }
    return true;
}

bool Archive::mount(const std::string& root, const Hub& account, unsigned mib,
                    const std::function<void()>& serve) {
    if (root.empty() || account.token.empty() || !mib) return false;
    *this = {};
#ifdef ESP_PLATFORM
    auto mountStart = esp_timer_get_time();
    FATFS* fs = nullptr;
    DWORD freeClusters;
    if (f_getfree("0:",&freeClusters,&fs) != FR_OK || !fs) return false;
#if FF_MAX_SS != FF_MIN_SS
    cluster = size_t(fs->csize)*fs->ssize;
#else
    cluster = size_t(fs->csize)*FF_MAX_SS;
#endif
    if (!cluster) return false;
#endif
    selectFolder(root,account);
    auto parent = root+"/.edition";
    if (!directory(parent) || !directory(flatBodies) || !directory(folder)) return false;
    flatBodies += "/";
    folder += "/";
    // FAT resolves a long filename by scanning the directory. Walk each
    // bucket once and keep binary hashes instead of allocating full paths.
    struct BodyFile {
        std::array<unsigned char,32> hash;
        uint32_t size;
        bool root;
    };
    std::vector<BodyFile> bodies;
    std::vector<CardEntry> moves;
    auto scan = [&](const std::string& path, const std::string& bucket) {
        const bool flat = path==flatBodies;
        size_t inspected = 0;
        auto record = [&](const std::string& name, size_t size, bool dir) {
            if (serve && ++inspected%64==0) serve();
            if (flat && !name.starts_with("p-") && syncEntry(name,dir))
                moves.push_back({name,size,dir});
            if (dir) return;
            if (!flat && bucket.empty()) {
                if (name.starts_with("topic-")) topicBytes += cost(size);
#if !FREEINK_DEVICE_X4
                if (name.starts_with("i-") && imageVersion(name.substr(2))) {
                    images.emplace(name.substr(2),cost(size));
                    imageBytes += cost(size);
                }
#endif
                return;
            }
            if (name.size()==66 && name.starts_with("p-") && (flat || name[2]==bucket.back())) {
                BodyFile file{{},uint32_t(size),flat};
                if (!sodium_hex2bin(file.hash.data(),32,name.c_str()+2,64,nullptr,nullptr,nullptr))
                    bodies.push_back(file);
            }
        };
#ifdef ESP_PLATFORM
        FF_DIR dir{};
        auto fat = "0:"+path.substr(std::string("/sdcard").size());
        if (f_opendir(&dir,fat.c_str()) != FR_OK) return false;
        FILINFO entry{};
        FRESULT result;
        while ((result = f_readdir(&dir,&entry)) == FR_OK && entry.fname[0]) {
            // Short FAT names may be reported in uppercase on a removable card.
            if (flat) for (char* c=entry.fname; *c; ++c)
                if (*c>='A' && *c<='Z') *c += 'a'-'A';
            record(entry.fname,entry.fsize,entry.fattrib & AM_DIR);
        }
        return f_closedir(&dir)==FR_OK && result==FR_OK;
#else
        DIR* dir = opendir(path.c_str());
        if (!dir) return false;
        while (auto entry = readdir(dir)) {
            struct stat info{};
            if (entryInfo(path+"/"+entry->d_name,info)) {
                closedir(dir);
                return false;
            }
            if (S_ISREG(info.st_mode) || S_ISDIR(info.st_mode))
                record(entry->d_name,info.st_size,S_ISDIR(info.st_mode));
        }
        return !closedir(dir);
#endif
    };
    if (!scan(flatBodies,{}) || !moveSyncEntries(flatBodies,folder,moves)) return false;
#ifdef ESP_PLATFORM
    ESP_LOGI("Evener","layout_ms=%u moved=%u",unsigned((esp_timer_get_time()-mountStart)/1000),unsigned(moves.size()));
#endif
    std::string data;
    if (!directory(folder+"catalog") || !load("index",catalogNumber,data,catalogBytes) ||
        !scan(folder,{})) return false;
    for (char digit : std::string("0123456789abcdef")) {
        if (serve) serve();
        auto bucket = std::string("b-")+digit;
        if (!directory(folder+bucket) || !scan(folder+bucket,bucket)) return false;
    }
    std::sort(bodies.begin(),bodies.end(),[](auto& a, auto& b){ return a.hash<b.hash; });
    auto present = [&](const Post& post) {
        auto name = digest(post.version);
        std::array<unsigned char,32> hash;
        if (sodium_hex2bin(hash.data(),32,name.c_str(),64,nullptr,nullptr,nullptr)) return false;
        auto it = std::lower_bound(bodies.begin(),bodies.end(),hash,
                                  [](auto& file, auto& key){ return file.hash<key; });
        while (it!=bodies.end() && it->hash==hash && it->root!=post.rootBody) ++it;
        if (it==bodies.end() || it->hash!=hash || it->size!=post.bytes) return false;
        it->size = UINT32_MAX;
        return true;
    };
    bool importing = false;
    // Parse one row at a time so the DOM never contains the whole library.
    for (size_t start = 0; start < data.size();) {
        auto end = data.find('\n',start);
        if (end == data.npos) return false;
        auto item = parse(data.substr(start,end-start));
        start = end+1;
        auto row = item.get();
        auto kind = value(row,0);
        if (kind == "library") {
            library = value(row,1);
            generation = value(row,2);
            completed = number(row,3);
        } else if (kind == "feed") {
            feeds.push_back({value(row,1),value(row,2),value(row,3),int(number(row,4))});
        } else if (kind == "post") {
            // Leave bodies in place. Both the original and staged catalogs
            // can resolve them if the reader loses power during conversion.
            auto post = decode(row);
            post.rootBody = true;
            if (!present(post) || !update(post)) return false;
            importing = true;
        } else if (kind == "page") {
            if (serve) serve();
            if (importing) return false;
            unsigned page = blocks.size();
            auto serial = unsigned(number(row,1));
            if (!serial) return false;
            auto name = folder+pageName(page);
            size_t bytes = cost(length(name+"0"))+cost(length(name+"1"));
            blocks.push_back({serial,bytes});
            pagesSize += bytes;
            if (!readPage(page)) return false;
            for (auto& [id,post] : loaded) {
                if (present(post)) {
                    if (posts.count(id)) return false;
                    catalog(post,page);
                } else {
                    // A missing bucket during relocation must not turn into
                    // a published catalog that forgets downloaded articles.
                    if (!moves.empty()) return false;
                    dirty.insert(page);
                }
            }
        } else return false;
    }
    std::string().swap(data);
    if (!loadReads()) return false;
    std::string edition;
    if (load("paper",paperNumber,edition,paperBytes) && !edition.empty()) updatePaper(edition);
    limit = mib;
    // Only collect our own content-addressed files. A reset may have happened
    // between renaming a completed body and committing the matching index.
    for (const auto& file : bodies) if (file.size!=UINT32_MAX) {
        char hex[65];
        sodium_bin2hex(hex,sizeof hex,file.hash.data(),file.hash.size());
        obsolete.insert((file.root ? flatBodies : folder+"b-"+hex[0]+"/")+"p-"+hex);
    }
    if ((!dirty.empty() || !obsolete.empty()) && !commit()) return false;
    if (importing) {
        // The paged root and each page have passed readback. Mirror the
        // root so either journal generation can reopen this library.
        if (!commit()) return false;
        report("imported");
    }
    // Opening a card must not evict articles to reserve space for future
    // downloads. Apply those reserves when admitting new items or resizing.
    if (used()>size_t(mib)*1024*1024 && !resize(mib,{})) return false;
#ifdef ESP_PLATFORM
    ESP_LOGI("Evener","catalog_ms=%u pages=%u used=%u budget=%u psram=%u",
             unsigned((esp_timer_get_time()-mountStart)/1000),unsigned(blocks.size()),
             unsigned(used()),mib,unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
#endif
    return true;
}

std::shared_ptr<Paper> Archive::decodePaper(const std::string& data, uint64_t topicID) const {
    auto doc = parse(data);
    auto sections = get(doc.get(),"sections");
    if (!cJSON_IsArray(sections) || field(doc.get(),"library_id") != library ||
        field(doc.get(),"generation") != generation || data.size()>65536) return {};
    if (positive(doc.get(),"topic_id") != topicID) return {};
    auto next = std::make_shared<Paper>();
    next->library = library;
    next->generation = generation;
    next->next = field(doc.get(),"next_cursor");
    if (topicID) next->version = field(doc.get(),"sync_version");
    if (next->next.size()>128 || next->next.find_first_not_of(
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") != std::string::npos) return {};
    next->date = field(doc.get(),"date");
    cJSON* item;
    cJSON_ArrayForEach(item,sections) {
        Section s;
        s.kind = field(item,"kind");
        if (topicID ? s.kind!="story" && s.kind!="article" :
                      s.kind!="lead" && s.kind!="story" && s.kind!="topic") return {};
        s.topicID = positive(item,"topic_id");
        if (auto unread = get(item,"unread_count"); cJSON_IsNumber(unread)) s.unread = unread->valueint;
        s.dimmed = cJSON_IsTrue(get(item,"is_dimmed"));
        s.title = field(item,"title");
        s.text = field(item,"text");
        auto count = get(item,"count");
        s.count = cJSON_IsNumber(count) ? count->valueint : 0;
        cJSON* source;
        cJSON_ArrayForEach(source,get(item,"sources")) {
            if (!cJSON_IsNumber(source) || !(source->valuedouble>=1 && source->valuedouble<=9007199254740991.))
                return {};
            s.sources.push_back(std::to_string(int64_t(source->valuedouble)));
        }
        s.topic = field(item,"topic");
        cJSON_ArrayForEach(source,get(item,"credits"))
            s.credits.push_back({field(source,"outlet"),field(source,"title")});
        if (!s.credits.empty() && s.credits.size()!=s.sources.size()) return {};
        if (topicID && (s.credits.empty() || (s.kind=="article" && s.sources.size()!=1))) return {};
#if !FREEINK_DEVICE_X4
        if (auto ref = get(item,"image"); ref && (topicID || s.kind=="story")) {
            auto article = positive(ref,"article_id");
            auto version = field(ref,"version");
            if (article && imageVersion(version) &&
                std::find(s.sources.begin(),s.sources.end(),std::to_string(article))!=s.sources.end()) {
                s.imageArticle = article;
                s.imageVersion = std::move(version);
            }
        }
#endif
        next->sections.push_back(std::move(s));
    }
    if (next->sections.empty() && !next->next.empty()) return {};
    return next;
}

#if !FREEINK_DEVICE_X4
// A torn image is disposable. Authenticate the file against the pairing and
// version so a damaged or swapped card entry can only produce a missing image.
std::shared_ptr<const InkImage> Archive::image(const Section& section) const {
    const auto& version = section.imageVersion;
    if (!imageVersion(version) || (limit && !images.count(version))) return {};
    auto data = readCard(folder+"i-"+version,imageLimit);
    if (data.size()<=64 || data.compare(0,64,digest("i-"+version+data.substr(64),key))) return {};
    return decodeImage(version,data.substr(64));
}

bool Archive::imageRoom(const std::string& version) const {
    return images.count(version) || (images.size()<maxImages && bodyBytes()+cost(1)<=space(limit));
}

bool Archive::saveImage(const std::string& version, const std::string& data) {
    if (!limit || !imageVersion(version) || data.size()>imageLimit-64 || !decodeImage(version,data)) return false;
    auto prior = images.find(version);
    if (prior==images.end() && images.size()>=maxImages) return false;
    auto old = prior==images.end() ? 0 : prior->second;
    if (bodyBytes()+cost(data.size()+64)>space(limit)+old) return false;
    auto path = folder+"i-"+version;
    auto ok = writeCard(path,digest("i-"+version+data,key)+data);
    auto bytes = ok ? cost(data.size()+64) : cost(length(path));
    imageBytes = imageBytes-old+bytes;
    if (bytes) images[version] = bytes;
    else images.erase(version);
    return ok;
}

void Archive::keepImages(const std::set<std::string>& versions) {
    for (auto it=images.begin(); it!=images.end();) {
        auto file = it++;
        if (versions.count(file->first)) continue;
        if (unlink((folder+"i-"+file->first).c_str()) && errno!=ENOENT) continue;
        imageBytes -= file->second;
        images.erase(file);
    }
}
#endif

// Slots follow the published order. A changed order cannot open a different
// topic because each signed page must also match the requested topic ID.
std::shared_ptr<Paper> Archive::topic(size_t slot, uint64_t id, const std::string& data) {
    if (!id || (!limit && (!paper || !data.empty())) || !slot || slot>topicSlots) return {};
    auto name = "topic-"+std::to_string(slot)+"-";
    unsigned sequence = 0;
    size_t bytes = 0;
    std::string prior;
    load(name,sequence,prior,bytes);
    if (data.empty()) return decodePaper(prior,id);
    auto page = decodePaper(data,id);
    if (!page || data == prior) return page;
    auto old = bytes;
    if (!store(name,sequence,data,bytes)) {
        topicBytes = topicBytes - old + cost(length(folder+name+"0")) + cost(length(folder+name+"1"));
        return {};
    }
    topicBytes = topicBytes - old + bytes;
    return page;
}

bool Archive::updatePaper(const std::string& data) {
    auto next = decodePaper(data,0);
    if (!next) return false;
    // During mount the authenticated record is already on the card.
    if (limit && !store("paper",paperNumber,data,paperBytes)) return false;
    paper = std::move(next);
#ifdef ESP_PLATFORM
    ESP_LOGI("Evener","paper=%s sections=%u",limit ? "saved" : "restored",unsigned(paper->sections.size()));
#endif
    return true;
}

bool Archive::identify(const std::string& id, const std::string& history) {
    if (id.empty() || history.empty()) return false;
    if (!library.empty()) return id == library && history == generation;
    library = id;
    generation = history;
    return true;
}

void Archive::report([[maybe_unused]] const char* stage) const {
#ifdef ESP_PLATFORM
    unsigned text = 0;
    for (auto& [id,post] : posts) if (post.bytes) ++text;
    ESP_LOGI("Evener","cache=%s posts=%u waiting=%u text=%u",stage,unsigned(posts.size()),unsigned(pending.size()),text);
#endif
}

bool Archive::commit() {
    using std::to_string;
    if (library.empty()) return false;
    std::string data = "[\"library\","+quote(library)+","+quote(generation)+","+to_string(completed)+"]\n";
    for (auto& f : feeds)
        data += "[\"feed\","+quote(f.id)+","+quote(f.name)+","+quote(f.category)+","+to_string(f.unread)+"]\n";
    // Write inactive pages first. Only the final root write publishes
    // them. Retrying a torn commit writes the same inactive copies.
    auto next = blocks;
    size_t total = pagesSize;
    for (auto page : dirty) {
        if (!readPage(page)) return false;
        std::string contents;
        for (auto& [id,post] : loaded) {
            auto it = posts.find(id);
            if (it!=posts.end() && it->second.page==page && !edits.count(id))
                contents += encode(post);
        }
        for (auto& [id,post] : edits) if (posts.at(id).page==page) contents += encode(post);
        auto& b = next[page];
        total -= b.used;
        if (contents.size()!=b.bytes || !store(pageName(page),b.serial,contents,b.used)) return false;
        total += b.used;
    }
    // Store compact signed IDs beside each page serial. A minus sign means
    // read. Never let this accelerator crowd out the actual catalog.
    std::vector<std::string> ids(next.size());
    size_t hintBytes = next.size()*3;
    for (auto& [id,post] : posts) {
        auto& list = ids[post.page];
        auto start = list.size();
        if (post.read) list += '-';
        list += to_string(id)+" ";
        hintBytes += list.size()-start;
    }
    // Reserve a full uint32 serial and the record header even at rollover.
    bool include = data.size()+hintBytes+next.size()*20+80 <= catalogLimit;
    for (size_t page=0; page<next.size(); ++page) {
        data += "[\"page\","+to_string(next[page].serial);
        if (include) data += ",\""+ids[page]+"\"";
        data += "]\n";
    }
    if (!store("index",catalogNumber,data,catalogBytes)) return false;
    blocks.swap(next);
    pagesSize = total;
    if (!dirty.empty()) loadedPage = UINT32_MAX;
    dirty.clear();
    edits.clear();
    for (auto& path : obsolete) if (unlink(path.c_str()) && errno != ENOENT) return false;
    obsolete.clear();
    return true;
}

bool Archive::saveReads(const Reads& reads) {
    std::string data = "{\"library\":"+quote(library)+",\"generation\":"+quote(generation)+",\"reads\":[";
    for (auto& [id,revision] : reads) {
        if (data.back() != '[') data += ',';
        data += "["+quote(id)+","+std::to_string(revision)+"]";
    }
    return store("reads",readsNumber,data+"]}",readsBytes);
}

bool Archive::mark(const std::string& id, int64_t revision) {
    if (pending.count(id)) return true;
    if (!find(id) || revision < 0 || library.empty() || !catalogNumber) return false;
    pending.emplace(id,revision);
    if (saveReads(pending)) return true;
    pending.erase(id);
    return false;
}

bool Archive::acknowledge(const std::vector<std::string>& ids) {
    Reads remaining = pending;
    for (auto& id : ids) remaining.erase(id);
    if (!saveReads(remaining)) return false;
    pending.swap(remaining);
    return true;
}

std::string Archive::body(const Post& post) const {
    auto name = digest(post.version);
    return (post.rootBody ? flatBodies : folder+"b-"+name[0]+"/")+"p-"+name;
}
size_t Archive::cost(size_t bytes) const { return (bytes+cluster-1)/cluster*cluster; }
size_t Archive::space(unsigned mib) const {
    // Reserve both generations of every journal and page, a partial body
    // and FAT directory entries before selecting article bodies.
    size_t reserve = 2*(cost(catalogLimit)+cost(journalLimit)+(1+topicSlots)*cost(65536+128))+cost(maxText+128)+cost(768*1024);
#if !FREEINK_DEVICE_X4
    reserve += imageBytes;
#endif
    // Reserve both page generations, including changes waiting for commit.
    for (auto& b : blocks) reserve += std::max(b.used,2*cost(b.bytes+80));
    size_t budget = size_t(mib)*1024*1024;
    return budget > reserve ? budget-reserve : 0;
}

size_t Archive::bodyBudget(unsigned mib) const {
    auto available = space(mib);
#if !FREEINK_DEVICE_X4
    // Reserve one allocation per picture at its maximum encoded size.
    // Yesterday's pictures may be retired only after receiving today's pages.
    auto pictures = maxImages*cost(imageLimit);
    const size_t reserve = pictures>imageBytes ? pictures-imageBytes : 0;
    available = available>reserve ? available-reserve : 0;
#endif
    return available;
}

size_t Archive::used() const {
    size_t count = catalogBytes + pagesSize + readsBytes + paperBytes + topicBytes + cost(length(folder+"part")) + bodyBytes();
#if !FREEINK_DEVICE_X4
    count += imageBytes;
#endif
    return count;
}

bool Archive::discard(const std::string& id) {
    auto old = find(id);
    if (!old) return false;
    auto n = keyOf(id);
    unsigned page = posts.at(n).page;
    obsolete.insert(body(*old));
    bodiesSize -= cost(old->bytes);
    dirty.insert(page);
    --blocks[page].count;
    blocks[page].bytes -= encode(*old).size();
    edits.erase(n);
    posts.erase(n);
    return true;
}

bool Archive::resize(unsigned mib, const std::string& held) {
    size_t bytes = 0;
    std::vector<uint64_t> victims;
    for (auto& [id,p] : posts) {
        bytes += cost(p.bytes);
        if (id != keyOf(held) && !pending.count(std::to_string(id))) victims.push_back(id);
    }
#if !FREEINK_DEVICE_X4
    if (bytes > space(mib)) keepImages({});
#endif
    if (bytes > bodyBudget(mib)) {
        std::sort(victims.begin(),victims.end(),[&](auto left, auto right) {
            auto& a = posts.at(left);
            auto& b = posts.at(right);
            if (a.saved != b.saved) return b.saved;
            if (a.read != b.read) return a.read;
            return a.date < b.date;
        });
        size_t count = 0;
        for (auto p : victims) {
            ++count;
            bytes -= cost(posts.at(p).bytes);
            if (bytes <= bodyBudget(mib)) break;
        }
        if (bytes > space(mib)) return false;
        // Visit each affected page once, independent of publication order.
        victims.resize(count);
        std::sort(victims.begin(),victims.end(),[&](auto a, auto b) {
            return posts.at(a).page < posts.at(b).page;
        });
        for (auto id : victims) if (!discard(std::to_string(id))) return false;
        if (!commit()) return false;
    }
    limit = mib;
    return true;
}

std::shared_ptr<Post> Archive::find(const std::string& id) const {
    const auto n = keyOf(id);
    if (auto e = edits.find(n); e!=edits.end()) return std::make_shared<Post>(e->second);
    auto it = posts.find(n);
    auto entry = locate(n);
    if (!entry && it==posts.end()) return {};
    if (!readPage(entry ? entry->page : it->second.page)) return {};
    auto found = loaded.find(n);
    if (found==loaded.end() || found->second.id!=id) return {};
    return std::make_shared<Post>(found->second);
}

size_t Archive::offset(const Post& post) const {
    auto file = folder+"part";
    auto size = length(file);
    if (size < 64 || size > 64+post.bytes) return 0;
    FILE* f = fopen(file.c_str(),"rb");
    if (!f) return 0;
    std::string header(64,0);
    bool ok = fread(header.data(),1,64,f) == 64;
    fclose(f);
    return ok && header == digest(post.version,key) ? size-64 : 0;
}

size_t Archive::required(const Post& post) const {
    auto it = posts.find(keyOf(post.id));
    size_t prior = it==posts.end() ? 0 : cost(it->second.bytes);
    auto needed = bodiesSize-prior+cost(post.bytes)+2*cost(encode(post).size()+144);
    auto available = bodyBudget(limit);
    return needed>available ? needed-available : 0;
}

// Plan only. No record is retired until the replacement body has been flushed.
// Keep only the lowest-ranked victims needed for this article, even on a full card.
bool Archive::select(const Post& post, const std::string& held, const std::set<std::string>& newspaper,
                     Evictions& victims) const {
    victims.clear();
    if (post.bytes>maxText || post.id==held || pending.count(post.id)) return false;
    auto needed = required(post);
    if (!needed) return true;
    auto score = [&](uint64_t id, bool saved, bool read, uint64_t date) {
        int rank = saved ? 3 : newspaper.count(std::to_string(id)) ? 2 : !read ? 1 : 0;
        return std::pair{rank,date};
    };
    auto rank = [&](uint64_t id) {
        auto& p = posts.at(id);
        return score(id,p.saved,p.read,p.date);
    };
    auto lower = [&](uint64_t a, uint64_t b) { return rank(a)<rank(b); };
    auto incoming = score(keyOf(post.id),post.saved,post.read,timestamp(post.date));
    size_t reclaimed = 0;
    for (const auto& [id,row] : posts) {
        if (!row.bytes || id==keyOf(held) || id==keyOf(post.id) ||
            (!pending.empty() && pending.count(std::to_string(id))) || rank(id)>=incoming) continue;
        if (reclaimed>=needed && !lower(id,victims.front())) continue;
        victims.push_back(id);
        std::push_heap(victims.begin(),victims.end(),lower);
        reclaimed += cost(row.bytes);
        while (!victims.empty()) {
            auto bytes = cost(posts.at(victims.front()).bytes);
            if (reclaimed-bytes<needed) break;
            std::pop_heap(victims.begin(),victims.end(),lower);
            victims.pop_back();
            reclaimed -= bytes;
        }
    }
    if (reclaimed>=needed) return true;
    victims.clear();
    return false;
}

bool Archive::append(const Post& post, size_t at, const std::string& chunk, const Evictions& victims) {
    if (post.bytes > maxText || post.version.empty() || at > post.bytes ||
        chunk.size() > post.bytes-at || (at && at != offset(post))) return false;
    size_t reclaimed = 0;
    for (auto id : victims) {
        auto it = posts.find(id);
        if (it==posts.end() || pending.count(std::to_string(id))) return false;
        reclaimed += cost(it->second.bytes);
    }
    if (reclaimed<required(post)) return false;
#ifdef ESP_PLATFORM
    // While the inactive root is being written, both the incoming body and
    // the previous files must fit on the physical volume at the same time.
    FATFS* fs = nullptr;
    DWORD freeClusters;
    if (f_getfree("0:",&freeClusters,&fs)!=FR_OK || !fs ||
        uint64_t(freeClusters)*cluster < 2*cost(post.bytes+64)+cost(catalogLimit)+cost(journalLimit)) return false;
#endif
    // A complete body already lives in the reply. Only multi-part downloads
    // need the resumable scratch file. The catalog publishes completed files.
    std::string assembled;
    if (at || chunk.size() != post.bytes) {
        auto path = folder+"part";
        if (!writeCard(path,at ? chunk : digest(post.version,key)+chunk,at != 0)) return false;
        if (at+chunk.size() < post.bytes) return true;
        assembled = readCard(path,maxText+64);
        if (assembled.size() != 64+post.bytes) return false;
        assembled.erase(0,64);
        if (unlink(path.c_str())) return false;
    }
    const auto& content = at ? assembled : chunk;
    auto entry = post;
    entry.digest = digest(content,key);
    auto final = body(post);
    if (!writeCard(final,content)) return false;
    for (auto id : victims) if (!discard(std::to_string(id))) return false;
    if (auto before = find(post.id); before && before->version != post.version && !discard(post.id)) return false;
    obsolete.erase(final);
    return update(entry);
}

std::string Archive::text(const std::string& id) const {
    auto item = find(id);
    if (!item) return {};
    auto data = readCard(body(*item),maxText);
    return data.size() == item->bytes && digest(data,key) == item->digest ? data : std::string{};
}
}
