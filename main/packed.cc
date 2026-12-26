#include "packed.h"
#include "books/zip.h"
#ifdef EEGO_A4_CARD_FONTS
#include <sodium/crypto_hash_sha256.h>
#include <algorithm>
#include <cstdio>
#include <string>
#ifdef EEGO_A4_INSTALL_FONTS
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#ifndef FONT_ROOT
#define FONT_ROOT "/sdcard/.distraction"
#endif
#endif
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

namespace evener::assets {
#ifdef EEGO_A4_INSTALL_FONTS
// Only a supervised diagnostic carries the two files. Leave any existing
// file intact and re-read the card through the ordinary font loader.
bool installFonts() {
    if (mkdir(FONT_ROOT,0700)!=0 && errno!=EEXIST) return false;
    for (const auto* asset : {&Body,&Japanese}) {
        std::string path = std::string(FONT_ROOT)+"/"+asset->file;
        int fd = open(path.c_str(),O_CREAT|O_EXCL|O_WRONLY,0600);
        if (fd>=0) {
            size_t at = 0;
            while (at<asset->compressed) {
                auto n = write(fd,asset->data+at,std::min<size_t>(16384,asset->compressed-at));
                if (n<=0) break;
                at += n;
            }
            bool saved = at==asset->compressed && fsync(fd)==0;
            if (close(fd)!=0 || !saved) {
                unlink(path.c_str());
                return false;
            }
        } else if (errno!=EEXIST) return false;
        if (!asset->unpack()) return false;
    }
    return true;
}
#endif

Buffer Packed::unpack() const {
    if (!size || !compressed || glyphTableEnd > size) return {};
#ifdef EEGO_A4_CARD_FONTS
    std::unique_ptr<FILE,decltype(&fclose)> source(nullptr,fclose);
    Buffer chunk;
    constexpr size_t block = 8192;
    if (file) {
        source.reset(fopen((std::string(FONT_ROOT)+"/"+file).c_str(),"rb"));
        chunk.reset(static_cast<uint8_t*>(std::malloc(block)));
        if (!source || !chunk || !digest) return {};
    } else
#endif
    if (!data) return {};
#ifdef ESP_PLATFORM
    Buffer bytes(static_cast<uint8_t*>(heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)));
#else
    Buffer bytes(static_cast<uint8_t*>(std::malloc(size)));
#endif
    // The inflater's tables are too large for the display task's stack.
    std::unique_ptr<tinfl_decompressor> state(new(std::nothrow) tinfl_decompressor);
    if (!bytes || !state) return {};
    tinfl_init(state.get());
    // The compressed Japanese face alone exceeds 1 MiB. Stream it into the
    // final buffer so publication fonts and the network can stay resident.
    size_t consumed = 0, produced = 0;
    while (consumed<compressed) {
        auto* input = data;
        size_t n = compressed-consumed;
#ifdef EEGO_A4_CARD_FONTS
        if (source) {
            n = std::min(n,block);
            if (fread(chunk.get(),1,n,source.get())!=n) return {};
            input = chunk.get();
        }
#endif
        bool more = consumed+n<compressed;
        size_t in = n, out = size-produced;
        auto flags = TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF;
        if (more) flags |= TINFL_FLAG_HAS_MORE_INPUT;
        auto status = tinfl_decompress(state.get(),input,&in,bytes.get(),bytes.get()+produced,&out,flags);
        if (in!=n || status!=(more ? TINFL_STATUS_NEEDS_MORE_INPUT : TINFL_STATUS_DONE)) return {};
        consumed += in;
        produced += out;
    }
    if (produced!=size) return {};
    // Restore the NTF1 metrics in place using the preceding glyph record.
    constexpr size_t header = 64, record = 20;
    for (size_t i = header + record; i < glyphTableEnd; ++i)
        bytes.get()[i] += bytes.get()[i-record];
#ifdef EEGO_A4_CARD_FONTS
    if (source) {
        uint8_t hash[crypto_hash_sha256_BYTES];
        if (fgetc(source.get())!=EOF || ferror(source.get()) ||
            crypto_hash_sha256(hash,bytes.get(),size)!=0 || !std::equal(hash,hash+sizeof(hash),digest)) return {};
    }
#endif
    return bytes;
}
}
