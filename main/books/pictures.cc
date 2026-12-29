#include "layout.h"
#include "zip.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <sys/stat.h>
#ifdef ESP_PLATFORM
#include "ff.h"
#endif

namespace books {
namespace {
// One sector of metadata per bucket. The fixed bucket and entry counts
// bound storage even with full-screen images in every slot.
struct Entry {
    Picture::Key key;
    uint32_t offset, checksum;
    uint16_t width, height;
    uint32_t header;
    uint32_t check() const {
        return mz_crc32(0,reinterpret_cast<const uint8_t*>(this),offsetof(Entry,header));
    }
};
using Index = std::array<Entry,16>;
static_assert(sizeof(Index)==512);
constexpr unsigned buckets=128;
constexpr size_t limit=sizeof(Index)+16*Sheet::height*Sheet::stride;

std::string bucket(const std::string& folder,const Picture::Key& key) {
    // A full row has a different stride on each panel, even for the same image.
    return folder+"/"+std::to_string(key[0]%buckets)+(Sheet::width==552 ? ".a4i" : ".plus");
}

bool directory(const std::string& path) {
    return mkdir(path.c_str(),0700)==0 || errno==EEXIST;
}

using File = std::unique_ptr<FILE,decltype(&fclose)>;

bool load(const std::string& root,Picture& image,int width,int height) {
    auto path=bucket(root+"/.distraction/pictures",image.key);
    File file(fopen(path.c_str(),"rb"),fclose);
    Index index;
    if (!file || fread(&index,sizeof index,1,file.get())!=1) return false;
    for (const auto& e:index) {
        if (e.key!=image.key || e.header!=e.check() || !e.width || e.width>width ||
            !e.height || e.height>height) continue;
        size_t bytes=e.height*Sheet::stride;
        if (e.offset<sizeof index || e.offset>limit-bytes || fseek(file.get(),e.offset,SEEK_SET)) return false;
        std::vector<uint8_t> ink(bytes);
        if (fread(ink.data(),bytes,1,file.get())!=1 || mz_crc32(0,ink.data(),bytes)!=e.checksum) return false;
        image.width=e.width;
        image.height=e.height;
        image.ink=std::move(ink);
        return true;
    }
    return false;
}

void store(const std::string& root,const Picture& image) {
#ifdef ESP_PLATFORM
    FATFS* fs=nullptr;
    DWORD freeClusters;
    if (f_getfree("0:",&freeClusters,&fs)!=FR_OK || !fs ||
        uint64_t(freeClusters)*fs->csize*FF_MIN_SS < 8*1024*1024) return;
#endif
    auto parent=root+"/.distraction";
    auto folder=parent+"/pictures";
    if (!directory(parent) || !directory(folder)) return;
    auto path=bucket(folder,image.key);
    File file(fopen(path.c_str(),"r+b"),fclose);
    if (!file && errno==ENOENT) file.reset(fopen(path.c_str(),"w+b"));
    if (!file) return;
    Index index{};
    size_t slot=0, offset=sizeof index;
    if (fread(&index,sizeof index,1,file.get())==1) {
        for (;slot<index.size();++slot) {
            auto& e=index[slot];
            if (e.header!=e.check() || e.offset!=offset || !e.height || e.height>Sheet::height ||
                e.key==image.key) break;
            offset+=e.height*Sheet::stride;
        }
    } else if (ferror(file.get())) return;
    // Recycle a full bucket. Never seek to an unchecked position on the card.
    if (slot==index.size()) {
        offset=sizeof index;
        slot=0;
    }
    if (offset+image.ink.size()>limit) return;
    // Repair a damaged payload in place when its original extent matches.
    const auto& previous=index[slot];
    if (previous.key!=image.key || previous.header!=previous.check() ||
        previous.height!=image.height || previous.offset!=offset)
        std::fill(index.begin()+slot,index.end(),Entry{});
    auto& e=index[slot];
    e.key=image.key;
    e.width=image.width;
    e.height=image.height;
    e.offset=offset;
    e.checksum=mz_crc32(0,image.ink.data(),image.ink.size());
    e.header=e.check();
    // Publish only after writing the payload. A torn record is a cache miss.
    if (fseek(file.get(),offset,SEEK_SET) ||
        fwrite(image.ink.data(),image.ink.size(),1,file.get())!=1 ||
        fflush(file.get()) || fseek(file.get(),0,SEEK_SET)) return;
    fwrite(&index,sizeof index,1,file.get());
}
}

bool PictureCache::find(Picture& image,int width,int height) {
    if (root.empty() || image.key==Picture::Key{}) return false;
    for (const auto& p:pending) {
        if (p.key==image.key) {
            image=p;
            ++hits;
            return true;
        }
    }
    if (!load(root,image,width,height)) return false;
    ++hits;
    return true;
}

void PictureCache::queue(Picture image) {
    // Drop speculative writes before they can accumulate during rapid paging.
    if (pending.size()==3) pending.erase(pending.begin());
    try {
        pending.push_back(std::move(image));
    } catch (const std::bad_alloc&) {
        // Refuse the optional write without losing the finished page.
    }
}

bool PictureCache::flushOne() {
    if (pending.empty()) return false;
    auto image=std::move(pending.front());
    pending.erase(pending.begin());
    try {
        store(root,image);
    } catch (const std::bad_alloc&) {
        // The decoded sheet is already usable without a persistent copy.
    }
    return true;
}
}
