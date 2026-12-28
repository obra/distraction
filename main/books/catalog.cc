#include "catalog.h"
#include "zip.h"
#include <algorithm>
#include <cerrno>
#include <sys/stat.h>
#include <unistd.h>

namespace books {
namespace {
// The trailer is written last. All integer fields are little-endian on
// both readers and the simulators. Incompatible cache files are disposable.
struct Trailer {
    uint32_t magic,records,books,bytes,checksum;
};
constexpr uint32_t magic=0x324b5342;
static_assert(sizeof(Trailer)==20);

uint32_t crc(const void* bytes,size_t size,uint32_t seed=0) {
    return mz_crc32(seed,static_cast<const uint8_t*>(bytes),size);
}

uint32_t hash(const std::string& path) { return crc(path.data(),path.size()); }

std::string filename(const std::string& root) { return root+"/.distraction/books.idx"; }
}

Catalog::Labels Catalog::operator[](size_t n) const {
    const auto& e=entries[n];
    std::string_view words(keys.data()+e.labels,size_t(e.titleKey)+e.authorKey+e.author);
    return {words.substr(0,e.titleKey),words.substr(e.titleKey,e.authorKey),
            words.substr(e.titleKey+e.authorKey),bool(e.available),e.article,e.edition};
}

bool Catalog::read(size_t n,Record& record) const {
    if (!file) {
        record=local[n];
        return true;
    }
    const auto& e=entries[n];
    record.path.resize(e.path);
    record.title.resize(e.title);
    return !fseek(file.get(),e.start,SEEK_SET) &&
        fread(record.path.data(),1,e.path,file.get())==e.path &&
        fread(record.title.data(),1,e.title,file.get())==e.title &&
        hash(record.path)==e.pathHash && crc(record.title.data(),e.title,e.pathHash)==e.checksum;
}

uint32_t Catalog::find(const std::string& path) const {
    auto id=hash(path);
    for (uint32_t n=0;n<entries.size();++n) {
        Record record;
        if (entries[n].pathHash==id && read(n,record) && record.path==path) return n;
    }
    return size();
}

void Catalog::begin(const std::string& root) {
    auto dir=root+"/.distraction";
    if (mkdir(dir.c_str(),0700) && errno!=EEXIST) return;
    target=filename(root);
    file.reset(fopen((target+".tmp").c_str(),"w+b"));
}

bool Catalog::add(const Record& book,Labels labels) {
    const auto& [path,title]=book;
    auto chars=labels.titleKey.size()+labels.authorKey.size()+labels.author.size();
    auto bytes=path.size()+title.size();
    if (!file) localBytes+=bytes+sizeof(Record)+32;
    if ((entries.size()+1)*perBook+keys.size()+chars+localBytes>budget ||
        bytes>UINT16_MAX || chars>UINT16_MAX) return false;
    auto id=hash(path);
    Entry e{end,uint32_t(keys.size()),id,crc(title.data(),title.size(),id),labels.edition,
            uint16_t(path.size()),uint16_t(title.size()),uint16_t(labels.titleKey.size()),
            uint16_t(labels.authorKey.size()),uint16_t(labels.author.size()),
            uint8_t(labels.article),uint8_t(labels.available)};
    if (file) {
        if (fwrite(path.data(),1,e.path,file.get())!=e.path ||
            fwrite(title.data(),1,e.title,file.get())!=e.title) return false;
    } else local.push_back(book);
    entries.push_back(e);
    keys.append(labels.titleKey).append(labels.authorKey).append(labels.author);
    end+=bytes;
    return true;
}

bool Catalog::finish(bool publish) {
    if (!file) return true;
    if (!publish) return !fflush(file.get());
    Trailer footer{magic,end,uint32_t(size()),uint32_t(keys.size()),0};
    auto put=[&](const auto& data) {
        size_t bytes=data.size()*sizeof(data[0]);
        if (!bytes) return true;
        footer.checksum=crc(data.data(),bytes,footer.checksum);
        return fwrite(data.data(),1,bytes,file.get())==bytes;
    };
    if (!put(entries) || !put(keys) || !put(titles) || !put(authors)) return false;
    footer.checksum=crc(&footer,offsetof(Trailer,checksum),footer.checksum);
    if (fwrite(&footer,sizeof footer,1,file.get())!=1 || fflush(file.get()) || fsync(fileno(file.get()))) return false;
    // FAT requires closing the file before renaming, and cannot replace
    // an existing file. Keep the previous complete snapshot across the gap.
    if (fclose(file.release())) return false;
    auto prior=target+".old";
    auto stage=target+".tmp";
    if (rename(target.c_str(),prior.c_str()) && errno!=ENOENT) return false;
    if (rename(stage.c_str(),target.c_str())) {
        rename(prior.c_str(),target.c_str());
        return false;
    }
    remove(prior.c_str());
    file.reset(fopen(target.c_str(),"rb"));
    return bool(file);
}

bool Catalog::load(const std::string& root) {
    auto path=filename(root);
    file.reset(fopen(path.c_str(),"rb"));
    if (!file && errno==ENOENT) file.reset(fopen((path+".old").c_str(),"rb"));
    Trailer footer{};
    if (!file || fseek(file.get(),-long(sizeof footer),SEEK_END)) return false;
    long length=ftell(file.get());
    if (length<0 || fread(&footer,sizeof footer,1,file.get())!=1 || footer.magic!=magic ||
        footer.books>budget/perBook || footer.bytes>budget-footer.books*perBook ||
        uint64_t(length)!=uint64_t(footer.records)+footer.bytes+
            footer.books*(sizeof(Entry)+2*sizeof(uint32_t)) || fseek(file.get(),footer.records,SEEK_SET)) return false;
    uint32_t sum=0;
    auto get=[&](auto& data,size_t count) {
        data.resize(count);
        size_t bytes=count*sizeof(data[0]);
        if (!bytes) return true;
        if (fread(data.data(),1,bytes,file.get())!=bytes) return false;
        sum=crc(data.data(),bytes,sum);
        return true;
    };
    if (!get(entries,footer.books) || !get(keys,footer.bytes) ||
        !get(titles,footer.books) || !get(authors,footer.books) ||
        crc(&footer,offsetof(Trailer,checksum),sum)!=footer.checksum) return false;
    for (size_t i=0;i<size();++i) {
        const auto& e=entries[i];
        if (uint64_t(e.labels)+e.titleKey+e.authorKey+e.author>keys.size() ||
            uint64_t(e.start)+e.path+e.title>footer.records || e.article>e.titleKey ||
            titles[i]>=size() || authors[i]>=size()) return false;
    }
    return true;
}
}
