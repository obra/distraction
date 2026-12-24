#include "volume.h"
#include "sample.h"
#include "zip.h"

#include <algorithm>
#include <cerrno>
#include <charconv>
#include <fcntl.h>
#include <new>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>

namespace pocketbooks {
namespace {
using View = std::string_view;
constexpr size_t MiB = 1024*1024, directoryLimit = 17*1024;
constexpr auto exact = MZ_ZIP_FLAG_CASE_SENSITIVE;

// Keep miniz's validated ZIP directory, but stream each member with a small
// input buffer. Its whole-file reader otherwise uses up to 64 KiB for input.
struct Archive {
    mz_zip_archive zip{};
    size_t directoryBudget = directoryLimit;
    size_t remaining = 24*MiB;

    ~Archive() { if (zip.m_pState) mz_zip_reader_end(&zip); }

    static void* allocate(void* state, size_t n, size_t size) {
        auto& budget = *static_cast<size_t*>(state);
        if (!n || size > budget/n) return nullptr;
        budget -= n*size;
        return malloc(n*size);
    }

    bool open(const std::string& path) {
        zip.m_pAlloc_opaque = &directoryBudget;
        zip.m_pAlloc = allocate;
        zip.m_pRealloc = [](void* state, void* p, size_t n, size_t size) -> void* {
            // Reading a ZIP allocates each directory array once.
            return p ? nullptr : allocate(state,n,size);
        };
        constexpr auto flags = MZ_ZIP_FLAG_DO_NOT_SORT_CENTRAL_DIRECTORY;
        if (path == ":railway")
            return mz_zip_reader_init_mem(&zip,books::railway,books::railwaySize,flags);
        struct stat info{};
        return !stat(path.c_str(),&info) && S_ISREG(info.st_mode) &&
               info.st_size > 0 && info.st_size <= long(128*MiB) &&
               mz_zip_reader_init_file(&zip,path.c_str(),flags);
    }

    bool fetch(size_t offset, void* data, size_t n) const {
        return zip.m_pRead(zip.m_pIO_opaque,offset,data,n) == n;
    }

    int locate(const std::string& path) {
        return path.empty() ? -1 : mz_zip_reader_locate_file(&zip,path.c_str(),nullptr,exact);
    }

    bool checksum(uint32_t& crc) const {
        uint8_t buffer[1024];
        for (size_t pos=0; pos<zip.m_archive_size;) {
            size_t n = std::min<size_t>(sizeof(buffer),zip.m_archive_size-pos);
            if (!fetch(pos,buffer,n)) return false;
            crc = mz_crc32(crc,buffer,n);
            pos += n;
        }
        return true;
    }
};

struct Decoder {
    tinfl_decompressor stream;
    std::unique_ptr<uint8_t[]> window{new(std::nothrow) uint8_t[TINFL_LZ_DICT_SIZE]};
    uint8_t input[1024];

    template<class Sink>
    bool extract(Archive& book, int index, size_t limit, Sink& sink) {
        mz_zip_archive_file_stat item;
        if (!window || index < 0 || !mz_zip_reader_file_stat(&book.zip,index,&item) ||
            item.m_is_encrypted || !item.m_is_supported || item.m_uncomp_size > limit ||
            std::max(item.m_comp_size,item.m_uncomp_size) > book.remaining) return false;
        book.remaining -= std::max(item.m_comp_size,item.m_uncomp_size);
        uint8_t local[30];
        if (item.m_local_header_ofs > book.zip.m_archive_size ||
            !book.fetch(item.m_local_header_ofs,local,sizeof(local)) ||
            MZ_READ_LE32(local) != 0x04034b50 || MZ_READ_LE16(local+8) != item.m_method) return false;
        size_t pos = item.m_local_header_ofs + sizeof(local) + MZ_READ_LE16(local+26) + MZ_READ_LE16(local+28);
        if (pos+item.m_comp_size > book.zip.m_archive_size) return false;

        size_t left = item.m_comp_size, next = 0, available = 0, total = 0;
        uint32_t crc = 0;
        // A malformed back-reference must never expose a previous member.
        if (item.m_method == MZ_DEFLATED) memset(window.get(),0,TINFL_LZ_DICT_SIZE);
        tinfl_init(&stream);
        for (;;) {
            if (!available && left) {
                available = std::min(left,sizeof(input));
                if (!book.fetch(pos,input,available)) return false;
                next = 0;
                pos += available;
                left -= available;
            }
            size_t used = available, n = used;
            auto* out = input;
            auto status = left ? TINFL_STATUS_NEEDS_MORE_INPUT : TINFL_STATUS_DONE;
            if (item.m_method == MZ_DEFLATED) {
                auto offset = total % TINFL_LZ_DICT_SIZE;
                out = window.get()+offset;
                n = TINFL_LZ_DICT_SIZE-offset;
                status = tinfl_decompress(&stream,input+next,&used,window.get(),out,&n,
                                           left ? TINFL_FLAG_HAS_MORE_INPUT : 0);
            }
            if (status < 0 || total+n > item.m_uncomp_size || !sink.accept(out,n)) return false;
            crc = mz_crc32(crc,out,n);
            total += n;
            next += used;
            available -= used;
            if (status == TINFL_STATUS_DONE)
                return !left && !available && total == item.m_uncomp_size && crc == item.m_crc32;
            if (!used && !n) return false;
        }
    }
};

constexpr View space = " \t\r\n";
View local(View name) { return name.substr(name.rfind(':')+1); }

View attr(View text, View key) {
    while (!text.empty()) {
        auto start = text.find_first_not_of(space);
        if (start == text.npos) break;
        text.remove_prefix(start);
        auto eq = text.find('=');
        if (eq == text.npos) break;
        auto name = text.substr(0,std::min(eq,text.find_first_of(space)));
        auto quote = text.find_first_not_of(space,eq+1);
        if (quote == text.npos || (text[quote] != '"' && text[quote] != '\'')) break;
        auto end = text.find(text[quote],quote+1);
        if (end == text.npos) break;
        if (local(name) == key) return text.substr(quote+1,end-quote-1);
        text.remove_prefix(end+1);
    }
    return {};
}

// EPUB references name ZIP members only. No archive path reaches the SD filesystem.
std::string resolve(const std::string& package, View href) {
    href = href.substr(0,href.find_first_of("?#"));
    if (href.empty() || href.size() > 384 || href.starts_with("//")) return {};
    std::string path = href.front() == '/' ? "" : package.substr(0,package.rfind('/')+1);
    std::string part;
    for (size_t i=0; i<=href.size(); ++i) {
        char c = i == href.size() ? '/' : href[i];
        if (c == '%') {
            if (i+2 >= href.size()) return {};
            unsigned byte = 0;
            auto first = href.data()+i+1;
            if (std::from_chars(first,first+2,byte,16).ptr != first+2) return {};
            c = char(byte);
            i += 2;
        } else if (c == '&' && href.substr(i,5) == "&amp;") i += 4;
        if (!c || c == ':' || c == '\\') return {};
        if (c != '/') part += c;
        else {
            if (part == "..") {
                if (path.empty()) return {};
                path.pop_back();
                path.resize(path.rfind('/')+1);
            } else if (!part.empty() && part != ".") path += part+"/";
            part.clear();
        }
    }
    if (path.empty() || path.size() > 384) return {};
    path.pop_back();
    return path;
}

// Keep a bounded list of ZIP member numbers in reading order. The OPF and
// each chapter pass through the same tokenizer, including across input chunks.
struct Reader {
    enum Part { Container, Package, Chapter } part = Container;
    Archive& book;
    std::string package;
    char ids[4096];
    static constexpr int nonText = -2;
    struct Item { uint16_t id; int16_t file; } items[256];
    uint16_t order[512];
    size_t names = 0, count = 0, chapters = 0;
    char token[2048];
    size_t length = 0;
    bool markup = false, comment = false, body = false, entity = false;
    char quote = 0, gap = 0;
    View hidden;

    FILE* output = nullptr;
    uint8_t buffer[1024];
    size_t buffered = 0, bytes = 0;
    uint32_t crc = 0;

    explicit Reader(Archive& archive) : book(archive) {}

    bool flush() {
        if (fwrite(buffer,1,buffered,output) != buffered) return false;
        crc = mz_crc32(crc,buffer,buffered);
        buffered = 0;
        return true;
    }

    bool put(uint8_t c) {
        if (bytes >= 24*MiB || (buffered == sizeof(buffer) && !flush())) return false;
        buffer[buffered++] = c;
        ++bytes;
        return true;
    }

    bool text(unsigned c) {
        if (c <= 32 || c == 160) {
            if (!gap) gap = ' ';
            return true;
        }
        if (c == 0xad || c == 0xfeff) return true;
        if (bytes && gap && !put(gap)) return false;
        gap = 0;
        if (c < 128) return put(c);
        if (c < 2048) return put(0xc0|(c>>6)) && put(0x80|(c&63));
        if (c < 65536) return put(0xe0|(c>>12)) && put(0x80|((c>>6)&63)) && put(0x80|(c&63));
        return put(0xf0|(c>>18)) && put(0x80|((c>>12)&63)) &&
               put(0x80|((c>>6)&63)) && put(0x80|(c&63));
    }

    bool reference(View ref) {
        static constexpr struct { View name; unsigned value; } entities[] = {
            {"amp",'&'}, {"lt",'<'}, {"gt",'>'}, {"quot",'"'}, {"apos",'\''}, {"nbsp",160},
            {"shy",173}, {"ndash",8211}, {"mdash",8212}, {"hellip",8230},
            {"lsquo",8216}, {"rsquo",8217}, {"ldquo",8220}, {"rdquo",8221}
        };
        for (auto e : entities) if (ref == e.name) return text(e.value);
        if (ref.starts_with("#")) {
            bool hex = ref.starts_with("#x") || ref.starts_with("#X");
            unsigned c = 0;
            auto end = ref.data()+ref.size();
            auto parsed = std::from_chars(ref.data()+(hex ? 2 : 1),end,c,hex ? 16 : 10);
            if (parsed.ec != std::errc{} || parsed.ptr != end || c > 0x10ffff ||
                (c >= 0xd800 && c <= 0xdfff)) return false;
            return text(c);
        }
        if (!text('&')) return false;
        for (unsigned char c : ref) if (!text(c)) return false;
        return text(';');
    }

    bool tag(View raw) {
        bool end = raw.starts_with("/");
        if (end) raw.remove_prefix(1);
        auto cut = std::min(raw.find_first_of(" \r\n\t/"),raw.size());
        auto name = local(raw.substr(0,cut));
        auto attrs = raw.substr(cut);
        if (part == Container && name == "rootfile" && !end && package.empty())
            package = resolve("",attr(attrs,"full-path"));
        if (part == Package && !end && name == "item") {
            auto id = attr(attrs,"id"), type = attr(attrs,"media-type");
            if (id.empty() || names+id.size()+1 > sizeof(ids) || count == std::size(items)) return false;
            auto& item = items[count++];
            item.id = names;
            memcpy(ids+names,id.data(),id.size());
            names += id.size();
            ids[names++] = 0;
            item.file = type == "application/xhtml+xml" || type == "text/html"
                      ? book.locate(resolve(package,attr(attrs,"href"))) : nonText;
        }
        if (part == Package && !end && name == "itemref" && attr(attrs,"linear") != "no") {
            auto id = attr(attrs,"idref");
            for (size_t i=0; i<count; ++i) {
                if (id != ids+items[i].id) continue;
                if (items[i].file == nonText) return true;
                if (items[i].file < 0 || chapters == std::size(order)) return false;
                order[chapters++] = items[i].file;
                return true;
            }
            return false;
        }
        if (part != Chapter) return true;
        if (!hidden.empty()) {
            if (end && name == hidden) hidden = {};
        } else if (name == "body") body = !end && !raw.ends_with("/");
        else if (body) {
            if (!end && !raw.ends_with("/")) {
                for (View skip : {"style","script","svg"})
                    if (name == skip) hidden = skip;
            }
            for (View block : {"p","div","section","br","li","blockquote","tr","h1","h2","h3","h4","h5","h6"})
                if (name == block) gap = '\n';
            if (name == "td" && !gap) gap = ' ';
        }
        return true;
    }

    unsigned point = 0, minimum = 0, needed = 0;
    bool accept(const uint8_t* data, size_t n) {
        for (size_t i=0; i<n; ++i) {
            auto c = data[i];
            if (!c) return false;
            if (comment) {
                if (c == '>' && length >= 2) comment = false;
                length = c == '-' ? length+1 : 0;
            } else if (markup) {
                if (!quote && c == '>') {
                    if (!tag({token,length})) return false;
                    markup = false;
                } else {
                    if (c == quote) quote = 0;
                    else if (!quote && (c == '"' || c == '\'')) quote = c;
                    if (length < sizeof(token)) token[length++] = char(c);
                    else if (part != Chapter) return false;
                    if (length == 3 && View(token,length) == "!--") {
                        comment = true;
                        markup = false;
                        length = 0;
                    }
                }
            } else if (needed) {
                if ((c&0xc0) != 0x80) return false;
                point = (point<<6) | (c&63);
                if (!--needed && (point < minimum || point > 0x10ffff ||
                    (point >= 0xd800 && point <= 0xdfff) || !text(point))) return false;
            } else if (entity) {
                if (c == ';') {
                    if (!reference({token,length})) return false;
                    entity = false;
                } else if (length >= 32 || c >= 128 || c == '<') return false;
                else token[length++] = char(c);
            } else if (c == '<') {
                markup = true;
                length = 0;
            } else if (body && hidden.empty()) {
                if (c == '&') {
                    entity = true;
                    length = 0;
                } else if (c < 128) {
                    if (!text(c)) return false;
                } else {
                    if (c < 0xc2 || c > 0xf4) return false;
                    needed = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
                    minimum = needed == 1 ? 128 : needed == 2 ? 2048 : 65536;
                    point = c & (63>>needed);
                }
            }
        }
        return true;
    }

    bool parse(Decoder& decoder, Part kind, int index, size_t limit) {
        part = kind;
        return decoder.extract(book,index,limit,*this) && !markup && !entity && !comment &&
               !needed && !body && hidden.empty();
    }
};

// Leave space for stdio buffers, short paths and allocator overhead on C3.
static_assert(sizeof(Decoder)+sizeof(Reader)+TINFL_LZ_DICT_SIZE+directoryLimit <= 68*1024);

constexpr View marker = "Distraction EPUB text v1\n";
constexpr View pending = "------------------\n";
constexpr size_t stamp = pending.size(), header = marker.size()+stamp;
void signature(char* dest, uint32_t source, uint32_t text) {
    snprintf(dest,stamp+1,"=%08lx %08lx\n",static_cast<unsigned long>(source),static_cast<unsigned long>(text));
}
}

bool Volume::open(const std::string& epubFile, const std::string& cacheDirectory) {
    cache.reset();
    bytes = 0;
    message = "Unsupported or oversized EPUB.";
    Archive book;
    uint32_t source = 0;
    if (!book.open(epubFile) || !book.checksum(source)) return false;

    message = "Cannot use the SD book cache.";
    if (cacheDirectory.empty()) return false;
    const auto path = cacheDirectory+"/volume.txt";
    int fd = ::open(path.c_str(),O_CREAT|O_EXCL|O_RDWR,0600);
    bool fresh = fd >= 0;
    if (!fresh && errno == EEXIST) {
        int flags = O_RDWR;
#ifdef O_NOFOLLOW
        flags |= O_NOFOLLOW;
#endif
        fd = ::open(path.c_str(),flags);
    }
    if (fd < 0) return false;
    decltype(cache) candidate(fdopen(fd,"r+b"),fclose);
    if (!candidate) {
        close(fd);
        return false;
    }
    auto* file = candidate.get();
    struct stat info{};
    if (fstat(fd,&info) || !S_ISREG(info.st_mode) || info.st_nlink > 1) return false;
    char expected[stamp+1];
    if (fresh) {
        if (fwrite(marker.data(),1,marker.size(),file) != marker.size() || fflush(file)) return false;
    } else {
        char name[marker.size()], saved[stamp];
        if (fread(name,1,sizeof(name),file) != sizeof(name) || View(name,sizeof(name)) != marker)
            return false;
        signature(expected,source,0);
        if (fread(saved,1,stamp,file) == stamp && !memcmp(expected,saved,9) &&
            info.st_size > long(header) && info.st_size <= long(header+24*MiB)) {
            uint32_t crc = 0;
            uint8_t chunk[1024];
            while (auto n = fread(chunk,1,sizeof(chunk),file)) crc = mz_crc32(crc,chunk,n);
            signature(expected,source,crc);
            if (!ferror(file) && !memcmp(saved,expected,stamp)) {
                cache = std::move(candidate);
                bytes = info.st_size-header;
                message.clear();
                return true;
            }
        }
        if (ferror(file)) return false;
    }

    message = "Not enough memory to read this book.";
    std::unique_ptr<Decoder> decoder(new(std::nothrow) Decoder);
    std::unique_ptr<Reader> reader(new(std::nothrow) Reader(book));
    if (!reader || !decoder || !decoder->window) return false;
    message = "Cannot find the EPUB reading order.";
    if (!reader->parse(*decoder,Reader::Container,book.locate("META-INF/container.xml"),65536) ||
        reader->package.empty() ||
        !reader->parse(*decoder,Reader::Package,book.locate(reader->package),MiB) ||
        !reader->chapters) return false;

    // Invalidate the signature before replacing text. A reset during import
    // leaves an owned cache that can be rebuilt, never a partial book hit.
    message = "Cannot write the SD book cache.";
    if (fseek(file,marker.size(),SEEK_SET) || fwrite(pending.data(),1,stamp,file) != stamp ||
        fflush(file) || ftruncate(fd,header) || fsync(fd)) return false;
    reader->output = file;
    for (size_t i=0; i<reader->chapters; ++i) {
        if (reader->bytes && !reader->put('\n')) return false;
        reader->gap = '\n';
        if (!reader->parse(*decoder,Reader::Chapter,reader->order[i],8*MiB)) {
            if (!ferror(file)) message = "Cannot read this EPUB chapter.";
            return false;
        }
    }
    if (!reader->bytes) {
        message = "No readable text in this EPUB.";
        return false;
    }
    if (!reader->flush() || fflush(file) || fsync(fd)) return false;
    signature(expected,source,reader->crc);
    if (fseek(file,marker.size(),SEEK_SET) || fwrite(expected,1,stamp,file) != stamp ||
        fflush(file) || fsync(fd)) return false;
    cache = std::move(candidate);
    bytes = reader->bytes;
    message.clear();
    return true;
}

std::string Volume::read(size_t byte, size_t length) {
    if (byte >= bytes || !length) return {};
    std::string result(std::min<size_t>({length,bytes-byte,16384}),0);
    if (fseek(cache.get(),header+byte,SEEK_SET) ||
        fread(result.data(),1,result.size(),cache.get()) != result.size()) {
        message = "Cannot read the SD book cache.";
        return {};
    }
    return result;
}
}
