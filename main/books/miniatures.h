#pragma once
#include "library.h"
#include "zip.h"
#include <algorithm>
#include <bit>
#include <cerrno>
#include <cstdio>
#include <sys/stat.h>
#ifdef ESP_PLATFORM
#include "ff.h"
#endif

namespace books {
// A bucket has one sector of keys followed by at most sixteen fixed-size
// images. Neither offsets nor allocation lengths come from the card.
class Miniatures {
public:
    enum Kind : uint32_t { Opening, Page, Artwork };
    Miniatures(const std::string& root,Publication& book,const Format& format,bool full,unsigned& hits)
        : folder(root+"/.distraction"),hits(hits) {
        if (root.empty()) return;
        identity=book.edition();
        // A replaceable card font has no stable identity in the publication.
        if (format.font.empty() || faceIndex(format.font) || format.font=="Publisher") {
            type=std::bit_cast<uint32_t>(ReadingSettings(format));
            face=uint32_t(faceIndex(format.font)) | (format.font=="Publisher" ? 8 : 0) | (full ? 16 : 0);
        }
    }
    bool find(Kind kind,size_t n,MiniPage& page,size_t section=0) {
        return access(kind,n,section,&page,nullptr);
    }
    void save(Kind kind,size_t n,const MiniPage& page,size_t section=0) {
        if (page.ink.size()==bytes) access(kind,n,section,nullptr,&page);
    }
    static bool jacket(const std::string& root,uint32_t edition,bool solo,
                       std::shared_ptr<const Cover>& image,bool save) {
        if (!edition || root.empty()) return false;
        int width=solo ? Cover::soloHeight*4/5 : Cover::maxWidth;
        int height=solo ? Cover::soloHeight : Cover::height;
        size_t length=((width+7)/8)*height+4;
        Key key={1,Sheet::width,edition,uint32_t(width),uint32_t(height)};
        auto name="/jackets"+std::to_string(Sheet::width)+(solo ? "-large" : "");
        // Store the dimensions after the packed dots. Zeroes identify
        // publications without artwork, so their bookplates are cheap too.
        // Only negative entries depend on the opening-page discovery rules.
        constexpr uint8_t discovery=1;
        std::vector<uint8_t> data;
        if (save) {
            data.resize(length);
            if (image) {
                if (image->ink.size()>length-4) return false;
                std::copy(image->ink.begin(),image->ink.end(),data.begin());
                data[length-4]=image->width;
                data[length-3]=image->width>>8;
                data[length-2]=image->rows;
                data[length-1]=image->rows>>8;
            } else data.front()=discovery;
        }
        if (!transfer(root+"/.distraction",name,solo ? 32 : 1024,key,length,
                      save ? nullptr : &data,save ? data.data() : nullptr)) return false;
        if (save) return true;
        int w=data[length-4]+256*data[length-3], h=data[length-2]+256*data[length-1];
        if (!w && !h) { image.reset(); return data.front()==discovery; }
        if (!w || !h || w>width || h>height) return false;
        data.resize(((w+7)/8)*h);
        image=std::make_shared<Cover>(Cover{w,h,std::move(data)});
        return true;
    }
private:
    using Key=std::array<uint32_t,7>;
    struct Slot { Key key; uint32_t crc; };
    using Index=std::array<Slot,16>;
    static_assert(sizeof(Index)==512);
    static constexpr int bytes=MiniPage::height*MiniPage::stride;
    std::string folder;
    unsigned& hits;
    uint32_t identity=0,type=0,face=UINT32_MAX;

    bool access(Kind kind,size_t n,size_t section,MiniPage* output,const MiniPage* write) {
        if (!identity || (face==UINT32_MAX && kind!=Artwork)) return false;
        // The renderer revision and target geometry are part of the key.
        Key key={2,Sheet::width,identity,kind==Artwork ? 0u : type,
                 uint32_t(kind)*256+(kind==Artwork ? 0u : face),uint32_t(section),uint32_t(n)};
        if (!transfer(folder,"/minis",256,key,bytes,output ? &output->ink : nullptr,
                      write ? write->ink.data() : nullptr)) return false;
        if (output) ++hits;
        return true;
    }

    static bool transfer(const std::string& folder,const std::string& group,unsigned buckets,
                         const Key& key,size_t bytes,std::vector<uint8_t>* output,const uint8_t* write) {
        auto seed=mz_crc32(0,reinterpret_cast<const uint8_t*>(key.data()),sizeof key);
        auto dir=folder+group;
        auto path=dir+"/"+std::to_string(seed%buckets)+".bin";
        if (write) {
#ifdef ESP_PLATFORM
            FATFS* fs=nullptr;
            DWORD clusters=0;
            if (f_getfree("0:",&clusters,&fs)!=FR_OK || !fs ||
                uint64_t(clusters)*fs->csize*FF_MIN_SS<8*1024*1024) return false;
#endif
            if ((mkdir(folder.c_str(),0700) && errno!=EEXIST) ||
                (mkdir(dir.c_str(),0700) && errno!=EEXIST)) return false;
        }
        std::unique_ptr<FILE,decltype(&fclose)> file(fopen(path.c_str(),write ? "r+b" : "rb"),fclose);
        if (!file && write && errno==ENOENT) file.reset(fopen(path.c_str(),"w+b"));
        if (!file) return false;
        Index index{};
        if (fread(&index,sizeof index,1,file.get())!=1) {
            if (!write || ferror(file.get())) return false;
            index={};
        }
        size_t slot=0;
        while (slot<index.size() && index[slot].key[0] && index[slot].key!=key) ++slot;
        if (slot==index.size()) slot=(seed/buckets)%index.size();
        auto& entry=index[slot];
        if (!write && entry.key!=key) return false;
        if (fseek(file.get(),sizeof index+slot*bytes,SEEK_SET)) return false;
        if (!write) {
            std::vector<uint8_t> ink(bytes);
            if (fread(ink.data(),bytes,1,file.get())!=1 || mz_crc32(seed,ink.data(),bytes)!=entry.crc) return false;
            *output=std::move(ink);
            return true;
        }
        // A torn update can only discard a preview, never move a bookmark.
        entry={key,uint32_t(mz_crc32(seed,write,bytes))};
        return fwrite(write,bytes,1,file.get())==1 && !fflush(file.get()) &&
               !fseek(file.get(),0,SEEK_SET) && fwrite(&index,sizeof index,1,file.get())==1;
    }
};
}
