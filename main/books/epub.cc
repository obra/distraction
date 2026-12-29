#include "epub.h"
#include "sample.h"
#include "images.h"
#include "pugixml.hpp"
#include <algorithm>
#include <cstring>
#include <cctype>
#include <string_view>
#include <set>
#if FREEINK_DEVICE_EEGO_A4
#include <sodium.h>
#endif

namespace books {
namespace {
using Node = pugi::xml_node;
std::string_view local(std::string_view name) {
    return name.substr(name.rfind(':')+1);
}

std::string attr(Node n, std::string_view name) {
    for (auto a : n.attributes()) if (local(a.name()) == name) return a.value();
    return {};
}

Node find(Node n, std::string_view tag) {
    return n.find_node([&](Node item) { return local(item.name()) == tag; });
}

std::string words(Node n) {
    std::string value;
    n.find_node([&](Node child) {
        if (child.type() == pugi::node_pcdata || child.type() == pugi::node_cdata)
            value += child.value();
        return false;
    });
    auto start = value.find_first_not_of(" \r\n\t");
    return start == value.npos ? "" : value.substr(start, value.find_last_not_of(" \r\n\t")-start+1);
}

bool has(const std::string& list, const std::string& token) {
    return (" "+list+" ").find(" "+token+" ") != std::string::npos;
}

bool parse(pugi::xml_document& doc, std::string& text) {
    return !text.empty() && doc.load_buffer_inplace(text.data(), text.size(),
        pugi::parse_default | pugi::parse_ws_pcdata);
}

int hex(char c) {
    if (c >= '0' && c <= '9') return c-'0';
    if (c >= 'A' && c <= 'F') return c-'A'+10;
    if (c >= 'a' && c <= 'f') return c-'a'+10;
    return -1;
}
}

std::string resolve(const std::string& from, const std::string& reference) {
    if (reference.empty() || reference.starts_with("//")) return {};
    std::string url;
    for (size_t i = 0; i < reference.size(); ++i) {
        char c = reference[i];
        if (c == '%' && i+2 < reference.size()) {
            auto a = hex(reference[i+1]), b = hex(reference[i+2]);
            if (a < 0 || b < 0) return {};
            c = char(16*a+b);
            i += 2;
        }
        if (!c || c == '\\') return {};
        url += c;
    }
    const auto marker = url.find('#');
    auto file = url.substr(0, marker);
    if (file.find(':') != file.npos || file.starts_with("//")) return {};
    if (file.empty()) return from.substr(0, from.find('#')) + url;
    std::string path = file.front() == '/' ? "" : from.substr(0, from.rfind('/')+1);
    for (size_t i = 0; i < file.size();) {
        auto end = file.find('/', i);
        auto segment = file.substr(i, end-i);
        if (segment == "..") {
            if (path.empty()) return {};
            path.pop_back();
            path.resize(path.rfind('/')+1);
        } else if (segment != "." && !segment.empty()) path += segment + "/";
        if (end == file.npos) break;
        i = end+1;
    }
    if (path.empty()) return {};
    path.pop_back();
    return marker == url.npos ? path : path + url.substr(marker);
}

struct Publication::Archive {
    mz_zip_archive zip{};
    uint32_t identity=0;
#if FREEINK_DEVICE_EEGO_A4
    std::string source;
#endif
    ~Archive() { if (zip.m_pState) mz_zip_reader_end(&zip); }
};

// The directory includes paths, lengths and member CRCs. Read it lazily so
// shelf scans never pay for a cache key or rely on FAT timestamp granularity.
// Estimate reading length from the ZIP directory, without inflating chapters
// during open or counting a separate raster cover as megabytes of prose.
void Publication::measureSpine() {
    auto& zip=archive->zip;
    uint32_t total=0;
    for (auto& section:spine) {
        if (section.linear) {
            uint32_t weight=1;
            if (!section.raster) {
                int id=mz_zip_reader_locate_file(&zip,section.path.c_str(),nullptr,MZ_ZIP_FLAG_CASE_SENSITIVE);
                mz_zip_archive_file_stat item{};
                if (id>=0 && mz_zip_reader_file_stat(&zip,id,&item))
                    weight=1+std::min<uint64_t>(item.m_uncomp_size,2*1024*1024)/256;
            }
            total+=weight;
        }
        section.cumulative=total;
    }
}

uint32_t Publication::edition() {
    auto& zip=archive->zip;
    if (archive->identity) return archive->identity;
    size_t left=mz_zip_get_central_dir_size(&zip);
    auto at=zip.m_central_directory_file_ofs;
    uint32_t id=0;
    while (left) {
        uint8_t bytes[512];
        auto n=std::min(left,sizeof bytes);
        if (mz_zip_read_archive_data(&zip,at,bytes,n)!=n) return 0;
        id=mz_crc32(id,bytes,n);
        at+=n;
        left-=n;
    }
    return archive->identity=id;
}

Publication::Publication() = default;
Publication::~Publication() = default;

// Inspect only the opening leaf, and only on a jacket cache miss. A figure
// in the middle of a chapter is not evidence of a cover.
Jacket Publication::jacket() {
    if (!cover.empty()) return {{cover},{},{}};
    if (spine.empty()) return {};
    const auto& first=spine.front();
    if (first.raster) return {{first.path},{},{}};
    auto text=member(first.path,128*1024);
    pugi::xml_document doc;
    if (!parse(doc,text)) return {};
    auto body=find(doc,"body");
    if (!body) return {};

    // Accept an image-only page or a scan followed by its OCR transcript.
    // Ignore unrelated illustrations and small publisher marks.
    bool prose=false;
    Node leading;
    auto titlePage=body.find_node([](Node n) {
        return has(attr(n,"type"),"titlepage") || attr(n,"role")=="doc-titlepage";
    });
    body.find_node([&](Node n) {
        if (n.type()==pugi::node_pcdata || n.type()==pugi::node_cdata) {
            if (std::string_view(n.value()).find_first_not_of(" \r\n\t")==std::string_view::npos) return false;
            for (auto parent=n.parent();parent && parent!=body;parent=parent.parent())
                if (has(attr(parent,"class"),"ocr-text")) return false;
            prose=true;
        } else if (local(n.name())=="img" || local(n.name())=="image") {
            if (leading) prose=true;
            leading=n;
        }
        return false;
    });
    if (leading && !prose) {
        auto path=resolve(first.path,attr(leading,local(leading.name())=="img" ? "src" : "href"));
        if (!path.empty()) return {{path},{},{}};
    }
    if (titlePage && !leading) {
        auto byline=titlePage.find_node([](Node n) { return has(attr(n,"class"),"author"); });
        return {{},words(find(titlePage,"h1")),words(byline)};
    }

    // A directory of works can link the individual jackets twice (icon
    // and filename). Use four distinct local plates as a collection cover.
    Jacket collection;
    find(body,"table").find_node([&](Node n) {
        if (local(n.name())!="a") return false;
        auto path=resolve(first.path,attr(n,"href"));
        auto ext=path.substr(path.rfind('.')+1);
        for (auto& c:ext) c=std::tolower(static_cast<unsigned char>(c));
        if (ext!="jpg" && ext!="jpeg" && ext!="png") return false;
        auto& images=collection.images;
        if (std::find(images.begin(),images.end(),path)==images.end() &&
            mz_zip_reader_locate_file(&archive->zip,path.c_str(),nullptr,MZ_ZIP_FLAG_CASE_SENSITIVE)>=0)
            images.push_back(path);
        return images.size()==4;
    });
    if (collection.images.size()==4) return collection;
    return {};
}

uint8_t* Publication::thumbnail(const std::string& path, int& width, int& height, bool (*stop)()) {
    if (!archive || path.empty()) return nullptr;
    auto& zip=archive->zip;
    int id=mz_zip_reader_locate_file(&zip,path.c_str(),nullptr,MZ_ZIP_FLAG_CASE_SENSITIVE);
    mz_zip_archive_file_stat item{};
    if (id<0 || !mz_zip_reader_file_stat(&zip,id,&item) || item.m_is_encrypted ||
        !item.m_is_supported || item.m_uncomp_size>8*1024*1024) return nullptr;

    // Baseline JPEG and PNG need only a ZIP window and the thumbnail bins.
    // Drain the trailing bytes so miniz checks the entire member and its CRC.
    auto ext=path.substr(path.rfind('.')+1);
    for (auto& c:ext) c=std::tolower(static_cast<unsigned char>(c));
    if (ext=="jpg" || ext=="jpeg" || ext=="png") {
        auto* stream=mz_zip_reader_extract_iter_new(&zip,id,0);
        if (!stream) return nullptr;
        bool unsupported=false;
        auto* image=ext=="png" ? book_png(stream,&width,&height,stop) :
            book_jpeg(stream,&width,&height,stop,&unsupported);
        uint8_t tail[512];
        if (image) while (mz_zip_reader_extract_iter_read(stream,tail,sizeof tail)) {}
        bool valid=mz_zip_reader_extract_iter_free(stream);
        if (image && valid) return image;
        free(image);
        // A cancelled baseline decode must never restart through another decoder.
        if (ext=="png" || (stop && !unsupported)) return nullptr;
    }
    // Progressive JPEGs and the other formats use the bounded page decoder.
    auto data=member(path);
    return book_image(reinterpret_cast<const uint8_t*>(data.data()),data.size(),&width,&height,stop);
}

std::string Publication::member(const std::string& path, size_t limit) {
    if (!archive || path.empty()) return {};
    auto& zip = archive->zip;
    int found = mz_zip_reader_locate_file(&zip, path.c_str(), nullptr, MZ_ZIP_FLAG_CASE_SENSITIVE);
    if (found < 0) return {};
    mz_zip_archive_file_stat item{};
    if (!mz_zip_reader_file_stat(&zip, found, &item) || !item.m_uncomp_size ||
        item.m_is_encrypted || !item.m_is_supported || item.m_uncomp_size > limit) return {};
    std::string data(size_t(item.m_uncomp_size), 0);
    if (!mz_zip_reader_extract_to_mem(&zip, found, data.data(), data.size(), 0)) return {};
    return data;
}

#if FREEINK_DEVICE_EEGO_A4
Picture::Key Publication::pictureKey(const std::string& path,int width,int height,bool enlarge) const {
    if (pictures.root.empty() || !archive || path.empty()) return {};
    auto& zip=archive->zip;
    int id=mz_zip_reader_locate_file(&zip,path.c_str(),nullptr,MZ_ZIP_FLAG_CASE_SENSITIVE);
    mz_zip_archive_file_stat item{};
    if (id<0 || !mz_zip_reader_file_stat(&zip,id,&item) || item.m_is_encrypted ||
        !item.m_is_supported || !item.m_uncomp_size || item.m_uncomp_size>2*1024*1024) return {};
    // Use the ZIP directory to identify changed artwork before decompression.
    // Bump the raster version when the sampling or dithering algorithm changes.
    auto label=archive->source+'\0'+path+'\0';
    uint32_t spec[]={1,item.m_crc32,uint32_t(item.m_uncomp_size),uint32_t(width),uint32_t(height),enlarge};
    label.append(reinterpret_cast<const char*>(spec),sizeof spec);
    Picture::Key key;
    crypto_generichash(key.data(),key.size(),reinterpret_cast<const uint8_t*>(label.data()),label.size(),nullptr,0);
    return key;
}
#endif

bool Publication::open(const std::string& file, bool metadataOnly) {
    archive = std::make_unique<Archive>();
#if FREEINK_DEVICE_EEGO_A4
    archive->source=file;
    pictures={};
#endif
    title.clear();
    author.clear();
    cover.clear();
    spine.clear();
    contents.clear();
    positions.clear();
    error = "Cannot open this EPUB.";
    auto& zip = archive->zip;
    // Limit central-directory allocations independently of chapter sizes.
    zip.m_pAlloc = [](void*, size_t n, size_t size) -> void* {
        return n && size <= 2*1024*1024/n ? malloc(n*size) : nullptr;
    };
    zip.m_pRealloc = [](void*, void* p, size_t n, size_t size) -> void* {
        return n && size <= 2*1024*1024/n ? realloc(p, n*size) : nullptr;
    };
    bool ok = file == ":railway" ? mz_zip_reader_init_mem(&zip, railway, railwaySize, 0) :
                                  mz_zip_reader_init_file(&zip, file.c_str(), 0);
    if (!ok || mz_zip_reader_get_num_files(&zip) > 10000) return false;
    auto container = member("META-INF/container.xml", 65536);
    pugi::xml_document root;
    if (!parse(root, container)) return false;
    auto packagePath = resolve("", attr(find(root, "rootfile"), "full-path"));
    if (packagePath.empty() || !package(packagePath,metadataOnly)) return false;
    error.clear();
    return true;
}

size_t Publication::index(const std::string& reference) const {
    auto found = positions.find(reference.substr(0, reference.find('#')));
    return found == positions.end() ? std::string::npos : found->second;
}

bool Publication::package(const std::string& path, bool metadataOnly) {
    auto xml = member(path);
    pugi::xml_document doc;
    if (!parse(doc, xml)) return false;
    auto metadata = find(doc, "metadata");
    title = words(find(metadata, "title"));
    author = words(find(metadata, "creator"));
    if (title.empty()) title = "Untitled";
    if (metadataOnly) return true;
    std::map<std::string, std::string> manifest;
    std::set<std::string> images;
    std::string nav, ncx, coverId;
    for (auto meta : metadata.children())
        if (attr(meta, "name") == "cover") coverId = attr(meta, "content");
    for (auto item : find(doc, "manifest").children()) {
        if (local(item.name()) != "item") continue;
        auto memberPath = resolve(path, attr(item, "href"));
        if (memberPath.empty()) continue;
        auto id = attr(item, "id");
        manifest[id] = memberPath;
        auto type = attr(item,"media-type");
        if (type == "image/png" || type == "image/jpeg" || type == "image/gif") images.insert(id);
        auto props = attr(item, "properties");
        if (has(props, "nav")) nav = memberPath;
        if (has(props, "cover-image") || id == coverId) cover = memberPath;
        if (attr(item, "media-type") == "application/x-dtbncx+xml") ncx = memberPath;
    }
    auto order = find(doc, "spine");
    if (manifest.count(attr(order, "toc"))) ncx = manifest[attr(order, "toc")];
    for (auto ref : order.children()) {
        if (local(ref.name()) != "itemref") continue;
        auto file = manifest.find(attr(ref, "idref"));
        if (file == manifest.end()) continue;
        positions.emplace(file->second, spine.size());
        spine.push_back({file->second, "Section "+std::to_string(spine.size()+1), attr(ref, "linear") != "no",
                         images.count(file->first) != 0});
    }
    if (spine.empty()) return false;
    if (!nav.empty()) navigation(nav, false);
    if (contents.empty() && !ncx.empty()) navigation(ncx, true);
    if (contents.empty()) contents = spine;
    return true;
}

void Publication::navigation(const std::string& path, bool ncx) {
    auto text = member(path);
    pugi::xml_document doc;
    if (!parse(doc, text)) return;
    auto nav = ncx ? find(doc, "navMap") : doc.find_node([](Node n) {
        return local(n.name()) == "nav" && (has(attr(n, "type"), "toc") || attr(n, "role") == "doc-toc");
    });
    if (!nav && !ncx) nav = find(doc, "nav");
    nav.find_node([&](Node n) {
        if (local(n.name()) != (ncx ? "navPoint" : "a")) return false;
        auto dest = resolve(path, ncx ? attr(find(n, "content"), "src") : attr(n, "href"));
        auto pos = index(dest);
        if (pos == std::string::npos) return false;
        auto label = words(ncx ? find(n, "navLabel") : n);
        if (label.empty()) return false;
        if (!spine[pos].headings) spine[pos].label = label;
        ++spine[pos].headings;
        contents.push_back({dest, label});
        return false;
    });
}

namespace {
struct Flow {
    Style style = Style::Body;
    Align align = Align::Default;
    unsigned char mark = 0;
    int8_t baseline = 0;
    std::string href, marker;
};

// Apply the small subset of publisher rules that has a physical meaning
// on this monochrome, user-sized page. Never dereference a remote URL.
struct Rules {
    std::map<std::string,std::string> selectors;

    static std::string trim(std::string_view value) {
        auto first = value.find_first_not_of(" \t\r\n");
        if (first == value.npos) return {};
        return std::string(value.substr(first,value.find_last_not_of(" \t\r\n")-first+1));
    }

    std::vector<Typeface> fonts;

    static std::string normalized(std::string value) {
        std::erase_if(value,[](unsigned char c) { return std::isspace(c) || c == '\'' || c == '"'; });
        for (char& c : value) c = char(std::tolower(static_cast<unsigned char>(c)));
        return value;
    }

    void addFont(const std::string& values, const std::string& origin) {
        if (fonts.size() >= 15) return;
        auto css = normalized(values);
        auto family = css.find("font-family:");
        auto url = values.find("url(");
        if (family == css.npos || url == values.npos) return;
        family += 12;
        auto stop = values.find(')',url+4);
        if (stop == values.npos) return;
        auto path = trim(std::string_view(values).substr(url+4,stop-url-4));
        if (path.size()>=2 && (path.front()=='\'' || path.front()=='"') && path.front()==path.back())
            path = path.substr(1,path.size()-2);
        path = resolve(origin,path);
        if (path.empty()) return;
        unsigned style = (css.find("font-style:italic")!=css.npos ? Emphasis : 0) |
                         (css.find("font-weight:bold")!=css.npos || css.find("font-weight:700")!=css.npos ? Strong : 0);
        fonts.push_back({css.substr(family,css.find(';',family)-family),path,style});
    }

    void add(const std::string& sheet, const std::string& origin) {
        if (sheet.size() > 65536) return;
        std::string css;
        for (size_t i=0; i<sheet.size();) {
            if (sheet.compare(i,2,"/*") == 0) {
                auto end = sheet.find("*/",i+2);
                if (end == sheet.npos) break;
                i = end+2;
            } else css += sheet[i++];
        }
        for (size_t i=0; i<css.size() && selectors.size()<512;) {
            auto open = css.find('{',i);
            if (open == css.npos) break;
            auto end = css.find('}',open+1);
            if (end == css.npos) break;
            if (end-open <= 1024) {
                auto values = css.substr(open+1,end-open-1);
                if (trim(std::string_view(css).substr(i,open-i)) == "@font-face")
                    addFont(values,origin);
                while (i<open && selectors.size()<512) {
                    auto comma = std::min(css.find(',',i),open);
                    auto selector = trim(std::string_view(css).substr(i,comma-i));
                    if (selector.size()<=96 && !selector.empty() &&
                        selector.find_first_of(" \t\r\n>:[@") == selector.npos) {
                        auto& current = selectors[selector];
                        if (current.size()+values.size() < 1024) current += values+";";
                    }
                    i = comma+1;
                }
            }
            i = end+1;
        }
    }

    std::string style(Node n, std::string_view tag) const {
        std::string result;
        auto apply = [&](const std::string& key) {
            auto entry = selectors.find(key);
            if (entry != selectors.end() && result.size() < 4096) result += entry->second;
        };
        if (!selectors.empty()) {
            apply(std::string(tag));
            auto classes = attr(n,"class");
            for (size_t i=0; i<classes.size();) {
                auto end = std::min(classes.find_first_of(" \r\n\t",i),classes.size());
                auto cls = classes.substr(i,end-i);
                if (!cls.empty()) {
                    apply("."+cls);
                    apply(std::string(tag)+"."+cls);
                }
                i = end+1;
            }
            auto id = attr(n,"id");
            if (!id.empty()) apply("#"+id);
        }
        result += attr(n,"style");
        return normalized(std::move(result));
    }
};

std::string_view property(std::string_view style, std::string_view key) {
    auto pos = style.rfind(key);
    if (pos == style.npos) return {};
    style.remove_prefix(pos+key.size());
    return style.substr(0,style.find_first_of(";!"));
}

void punctuation(std::string& xml) {
    // EPUB 2 XHTML often uses named punctuation outside XML’s built-in
    // entities. Substitute only a fixed list without expanding DTDs.
    static constexpr std::pair<std::string_view,std::string_view> entities[] = {
        {"&nbsp;","\u00a0"},{"&mdash;","—"},{"&ndash;","–"},{"&hellip;","…"},
        {"&lsquo;","‘"},{"&rsquo;","’"},{"&ldquo;","“"},{"&rdquo;","”"},
        {"&shy;","\u00ad"},{"&copy;","©"},{"&bull;","•"},{"&thinsp;"," "}
    };
    size_t to = 0;
    for (size_t from=0; from<xml.size();) {
        if (xml[from] == '&') {
            auto rest = std::string_view(xml).substr(from);
            bool decoded = false;
            for (auto [name,text] : entities) if (rest.starts_with(name)) {
                std::memcpy(xml.data()+to,text.data(),text.size());
                to += text.size();
                from += name.size();
                decoded = true;
                break;
            }
            if (decoded) continue;
        }
        xml[to++] = xml[from++];
    }
    xml.resize(to);
}

struct Text {
    Chapter& chapter;
    const std::string& path;
    size_t section;
    const Rules& rules;
    bool boundary = true, space = false, newPage = false;

    Location location() const {
        const auto& blocks = chapter.blocks;
        if (boundary || blocks.empty()) return {section, blocks.size(), 0};
        return {section, blocks.size()-1, blocks.back().text.size()};
    }

    Block& block(const Flow& flow) {
        if (boundary) {
            auto& b = chapter.blocks.emplace_back();
            b.style = flow.style;
            b.align = flow.align;
            b.newPage = newPage;
            boundary = space = newPage = false;
        }
        return chapter.blocks.back();
    }

    void append(std::string_view value, const Flow& flow) {
        constexpr auto whitespace = " \t\r\n";
        for (size_t i = 0; i < value.size();) {
            if (flow.style == Style::Verse) {
                if (value[i] == '\n') {
                    boundary = true;
                    ++i;
                    continue;
                }
                auto end = std::min(value.find('\n',i),value.size());
                auto& b = block(flow);
                for (; i<end; ++i) {
                    if (value[i] == '\t') b.text.append(4-b.text.size()%4,' ');
                    else if (value[i] != '\r') b.text += value[i];
                }
                b.marks.resize(b.text.size(),char(flow.mark));
                continue;
            }
            auto start = value.find_first_not_of(whitespace, i);
            if (start != i) {
                space = true;
            }
            if (start == value.npos) break;
            auto end = std::min(value.find_first_of(whitespace, start), value.size());
            auto& b = block(flow);
            if (space && !b.text.empty()) b.text += ' ';
            space = false;
            auto first = b.text.size();
            b.text.append(value.substr(start, end-start));
            if (flow.baseline || !b.baseline.empty()) {
                b.baseline.resize(first);
                b.baseline.resize(b.text.size(),flow.baseline);
            }
            if (flow.mark || !b.marks.empty()) {
                b.marks.resize(first, char(flow.mark & 0xf0));
                b.marks.resize(b.text.size(), char(flow.mark));
            }
            if (!flow.href.empty()) {
                auto& links = chapter.links;
                size_t pos = location().block;
                if (!links.empty() && links.back().block == pos && links.back().target == flow.href &&
                    links.back().end+1 >= first) links.back().end = b.text.size();
                else links.push_back({pos, first, b.text.size(), flow.href});
            }
            i = end;
        }
    }

    void visit(Node n, Flow flow, int depth) {
        if (depth > 64 || chapter.blocks.size() > 16000 || !chapter.error.empty()) {
            chapter.error = "Chapter structure is too complex.";
            return;
        }
        if (n.type() == pugi::node_pcdata || n.type() == pugi::node_cdata)
            return append(n.value(), flow);
        auto tag = local(n.name());
        if (tag == "script" || tag == "style" || tag == "head" || tag == "audio" ||
            tag == "video" || tag == "iframe" || n.attribute("hidden")) return;
        auto css = rules.style(n,tag);
        if (property(css,"display:") == "none") return;
        if (tag == "br" || tag == "hr") { boundary = true; return; }
        bool heading = tag.size() == 2 && tag[0]=='h' && tag[1]>='1' && tag[1]<='6';
        bool image = tag == "img" || tag == "image";
        bool paragraph = heading || image || tag == "p" || tag == "div" || tag == "section" ||
            tag == "article" || tag == "blockquote" || tag == "li" || tag == "pre" || tag == "tr" ||
            tag == "aside" || tag == "figcaption" || tag == "figure" || tag == "dt" || tag == "dd";
        if (paragraph) boundary = true;
        auto id = attr(n, "id");
        if (id.empty() && tag == "a") id = attr(n, "name");
        if (!id.empty()) chapter.anchors.emplace(id, location());
        if (image) {
            auto target = resolve(path, attr(n, tag == "img" ? "src" : "href"));
            auto& b = block(flow);
            b.media = target;
            b.text = attr(n, "alt");
            boundary = true;
            return;
        }
        if (heading) flow.style = tag == "h1" ? Style::Heading : Style::Subheading;
        if (tag == "blockquote") flow.style = Style::Quote;
        if (tag == "pre") flow.style = Style::Verse;
        if (tag == "figcaption") flow.style = Style::Caption;
        auto vertical = property(css,"vertical-align:");
        if (tag == "sup" || vertical == "super") flow.baseline = 1;
        if (tag == "sub" || vertical == "sub") flow.baseline = -1;
        if (tag == "strong" || tag == "b" || tag == "th") flow.mark |= Strong;
        if (tag == "i" || tag == "em" || tag == "cite") flow.mark |= Emphasis;
        if (tag == "code" || tag == "kbd" || tag == "pre") flow.mark |= Code;
        if (tag == "a") {
            flow.href = resolve(path, attr(n, "href"));
            if (!flow.href.empty()) flow.mark |= Reference;
        }
        if (tag == "center" || attr(n, "align") == "center") flow.align = Align::Center;
        auto align = property(css,"text-align:");
        if (align == "center") flow.align = Align::Center;
        if (align == "right") flow.align = Align::Right;
        if (align == "left") flow.align = Align::Left;
        auto family = property(css,"font-family:");
        if (!family.empty()) {
            flow.mark &= 15;
            for (size_t i=0; i<rules.fonts.size(); ++i)
                if ((","+std::string(family)+",").find(","+rules.fonts[i].family+",") != std::string::npos) {
                    flow.mark |= (i+1)<<4;
                    break;
                }
        }
        auto weight = property(css,"font-weight:");
        if (weight == "bold" || weight == "700" || weight == "800" || weight == "900") flow.mark |= Strong;
        if (property(css,"font-style:") == "italic") flow.mark |= Emphasis;
        auto split = property(css,"break-before:");
        if (split == "page" || split == "always") newPage = true;
        if (tag == "li") {
            flow.style = Style::List;
            append(flow.marker.empty() ? "• " : flow.marker, flow);
        }
        if ((tag == "td" || tag == "th") && !boundary) append("  |  ", flow);
        unsigned ordinal = tag == "ol" ? n.attribute("start").as_uint(1) : 0;
        for (auto child : n.children()) {
            if (local(child.name()) == "li") {
                if (tag == "ol") {
                    ordinal = child.attribute("value").as_uint(ordinal);
                    flow.marker = std::to_string(ordinal++)+". ";
                } else flow.marker.clear();
            }
            visit(child, flow, depth+1);
        }
        auto after = property(css,"break-after:");
        if (after == "page" || after == "always") newPage = boundary = true;
        if (paragraph) boundary = true;
    }
};
}

Chapter Publication::chapter(size_t pos,bool imagesOnly) {
    Chapter result;
    if (pos >= spine.size()) {
        result.error = "No such section.";
        return result;
    }
    auto& path = spine[pos].path;
    if (spine[pos].raster) {
        result.blocks.emplace_back().media = path;
        return result;
    }
    auto xml = member(path, 1536*1024);
    if (imagesOnly && xml.find("img")==xml.npos && xml.find("image")==xml.npos) return result;
    punctuation(xml);
    pugi::xml_document doc;
    if (!parse(doc, xml)) {
        result.error = "This section cannot be opened.";
        return result;
    }
    auto root = find(doc, "body");
    if (!root) root = doc.document_element();
    Rules rules;
    size_t sheets = 0;
    for (auto n : find(doc,"head").children()) {
        if (sheets >= 8) break;
        if (local(n.name()) == "style") {
            rules.add(words(n),path);
            ++sheets;
        } else if (local(n.name()) == "link" && has(attr(n,"rel"),"stylesheet")) {
            auto stylesheet = resolve(path,attr(n,"href"));
            rules.add(member(stylesheet,65536),stylesheet);
            ++sheets;
        }
    }
    Text{result, path, pos, rules}.visit(root, {}, 0);
    result.fonts = std::move(rules.fonts);
    return result;
}
}
