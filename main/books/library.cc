#include "library.h"
#include "miniatures.h"
#include <algorithm>
#include <bit>
#include <chrono>
#include <dirent.h>
#include <new>
#include <set>
#include <sys/stat.h>
#include <strings.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

namespace books {
namespace {
constexpr size_t maxRecent = 16, maxMarks = 32, maxPath = 768;
const std::string sample = ":railway";

bool epub(const std::string& path) {
    return path.size() > 5 && strcasecmp(path.c_str()+path.size()-5, ".epub") == 0;
}

std::string name(const std::string& path) {
    return path.substr(path.rfind('/')+1);
}

bool cardFont(const std::string& file) {
    if (file.size()<5 || file.size()>120 || file.front()=='.' ||
        file.find_first_of("\\/:") != file.npos || file.find('\0') != file.npos) return false;
    const char* ext = file.c_str()+file.size()-4;
    return !strcasecmp(ext,".ttf") || !strcasecmp(ext,".otf") || !strcasecmp(ext,".ttc");
}

bool safe(const std::string& path) {
    return path == sample || (epub(path) && path[0] != '/' && path[0] != '.' &&
        path.find("/.") == path.npos && path.find_first_of("\\:") == path.npos &&
        path.find('\0') == path.npos);
}
}

// Explicit field widths keep the simulator and RV32 records identical. Keep
// sources relative to the card, never opening a path supplied by an EPUB.
std::string Library::progress() const {
    auto& f = view.format;
    std::string bytes = "BK1";
    // Size code 3 reserves two more bytes for extended typography. Book
    // positions and the optional card font remain independent of text size.
    bool extended = f.size>2 || f.verticalMargin || f.paragraph!=1 || f.indent!=1 || f.heavier || !f.hyphens || f.smooth;
    bytes += char((extended ? 3 : f.size) + 4*f.leading + 16*f.margin + 64*f.justified + 128*!f.font.empty());
    if (extended) {
        bytes += char(f.size + 8*f.verticalMargin);
        bytes += char(f.paragraph + 4*f.indent + 16*f.heavier + 32*f.hyphens + 64*f.smooth);
    }
    if (!f.font.empty()) {
        bytes += char(f.font.size());
        bytes += f.font;
    }
    auto word = [&](size_t w) {
        bytes += char(w);
        bytes += char(w>>8);
    };
    auto position = [&](Location at) {
        word(at.section);
        word(at.block);
        word(at.byte);
        word(at.byte>>16);
    };
    for (auto& r : recent) {
        if (bytes.size()+11+r.path.size()+8*r.marks.size() > 2000) break;
        word(r.path.size());
        bytes += r.path;
        // A picture is a temporary reference. Reopening the book should
        // resume the reading passage even if the picture was on screen.
        position(&r==&recent.front() && !focus.image.empty() ? other.at : r.at);
        bytes += char(r.marks.size());
        for (auto m : r.marks) position(m);
    }
    return bytes;
}

bool Library::restore(const std::string& bytes) {
    if (!bytes.starts_with("BK1") || bytes.size()<4 || bytes.size()>2000) return false;
    unsigned char f = bytes[3];
    Format format{f&3, (f>>2)&3, (f>>4)&3, bool(f&64)};
    if (format.leading>2 || format.margin>2) return false;
    size_t i = 4;
    if (format.size == 3) {
        if (bytes.size()-i < 2) return false;
        unsigned size = uint8_t(bytes[i++]);
        format.size = size&7;
        format.verticalMargin = size>>3;
        if (format.size>4 || format.verticalMargin>2) return false;
        unsigned options = uint8_t(bytes[i++]);
        format.paragraph = options&3;
        format.indent = (options>>2)&3;
        format.heavier = options&16;
        format.hyphens = options&32;
        format.smooth = options&64;
        if (options>127 || format.paragraph>2 || format.indent>2) return false;
    }
    if (f&128) {
        if (i==bytes.size()) return false;
        size_t length = uint8_t(bytes[i++]);
        if (length>bytes.size()-i) return false;
        format.font = bytes.substr(i,length);
        if (!faceIndex(format.font) && format.font!="Publisher" && !cardFont(format.font)) return false;
        i += length;
    }
    auto word = [&]() -> size_t {
        size_t w = uint8_t(bytes[i]) + 256u*uint8_t(bytes[i+1]);
        i += 2;
        return w;
    };
    auto position = [&] {
        Location at{word(), word(), word()};
        at.byte += word()<<16;
        return at;
    };
    std::vector<Record> records;
    while (i<bytes.size()) {
        if (bytes.size()-i < 11 || records.size() >= maxRecent) return false;
        auto length = word();
        if (length > maxPath || bytes.size()-i < length+9) return false;
        auto path = bytes.substr(i,length);
        if (!safe(path)) return false;
        i += length;
        auto& r = records.emplace_back(Record{path,position(),{}});
        size_t count = uint8_t(bytes[i++]);
        if (count > maxMarks || bytes.size()-i < 8*count) return false;
        while (count--) r.marks.push_back(position());
    }
#if FREEINK_DEVICE_EEGO_A4
    // The page-turn setting belongs to the display, outside book history.
    format.darkText = view.format.darkText;
#endif
    view.format = format;
    recent = std::move(records);
    return true;
}

std::string Library::filename(const std::string& path) const {
    return path == sample ? path : root+"/"+path;
}

View Library::catalog(std::string directory, const std::string& saved, Format format, bool fullPage) {
    nearby.clear();
    illustrated = {};
    layout.fullPage = fullPage;
    collection={};
    view.index={};
    root = std::move(directory);
    view.format = std::move(format);
    view.card = !root.empty();
    if (!saved.empty() && !restore(saved)) view.error = "Reading history unavailable";
    scan();
    return view;
}

// Incoming books surface on the next visit to the shelf. They enter
// reading history only when the reader actually opens them.
bool Arrivals::add(const std::string& file) {
    if (!epub(file)) return false;
    changed=true;
    std::erase(files,file);
    files.insert(files.begin(),file);
    if (files.size()>3) files.pop_back();
    return true;
}

bool Arrivals::receive(const Transfer& state) {
    // The saved count spans multiple uploads. Only the commit of the
    // current file reports 100 percent without an active upload or error.
    return state.saved && !state.active && state.error.empty() && state.percent==100 && add(state.file);
}

void Library::release() {
    // Unopened deliveries outlive the open publication and its fonts.
    auto pending=std::move(arrivals);
    bool icons=view.icons;
    *this=Library{};
    view.icons=icons;
    arrivals=std::move(pending);
}

void Library::scan() {
    entries.clear();
    view.shortcuts=0;
    auto parent = root+"/"+folder;
    auto* dir = root.empty() ? nullptr : opendir(parent.c_str());
    if (dir) {
        while (auto* item = readdir(dir)) {
            if (item->d_name[0] == '.') continue;
            std::string path = folder+item->d_name;
            if (path.size()>maxPath || !strcasecmp(path.c_str(),"Fonts")) continue;
            bool directory = item->d_type == DT_DIR;
            if (item->d_type == DT_UNKNOWN) {
                struct stat st{};
                directory = !stat(filename(path).c_str(), &st) && S_ISDIR(st.st_mode);
            }
            if (directory || safe(path)) entries.push_back({path,directory,false});
            if (entries.size() >= 4096) {
                view.error = "Showing the first 4096 entries";
                break;
            }
        }
        closedir(dir);
    } else if (!root.empty()) view.error = "Card unavailable";
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        if (a.folder != b.folder) return a.folder;
        return strcasecmp(a.path.c_str(),b.path.c_str())<0;
    });
    if (folder.empty()) {
        entries.push_back({sample,false,false});
        size_t front = 0;
        for (const auto& file : arrivals.files) {
            auto it = std::find_if(entries.begin()+front, entries.end(),
                [&](auto& e) { return !e.folder && e.path == file; });
            if (it != entries.end()) {
                std::rotate(entries.begin()+front,it,it+1);
                ++front;
            }
        }
        auto limit = front+3;
        for (auto& r : recent) {
            if (front == limit) break;
            if (r.path != sample && root.empty()) continue;
            if (r.path.find('/') != r.path.npos) {
                struct stat st{};
                if (stat(filename(r.path).c_str(), &st) != 0 || !S_ISREG(st.st_mode)) continue;
                entries.insert(entries.begin()+front, {r.path,false,true});
                ++view.shortcuts;
            } else {
                auto it = std::find_if(entries.begin()+front, entries.end(),
                    [&](auto& e) { return e.path == r.path; });
                if (it == entries.end()) continue;
                it->recent = true;
                std::rotate(entries.begin()+front,it,it+1);
            }
            ++front;
        }
    }
    list(Mode::Shelf);
}

namespace {
// Keep the displayed spelling intact. Fold common Latin accents and ignore
// punctuation for the small on-screen keyboard and the alphabetical index.
std::string searchKey(const std::string& text) {
    std::string key;
    for (size_t i=0;i<text.size();++i) {
        unsigned char c=text[i];
        if (c==0xc3 && i+1<text.size() && (text[i+1]&0xc0)==0x80) {
            constexpr char latin[]="AAAAAAACEEEEIIIIDNOOOOO OUUUUYPS";
            c=latin[uint8_t(text[++i])%32];
        }
        if (c>='a' && c<='z') c-='a'-'A';
        if ((c>='A' && c<='Z') || (c>='0' && c<='9') || c>=128) key+=c;
    }
    return key;
}

int initialOf(std::string_view key) {
    return !key.empty() && key[0]>='A' && key[0]<='Z' ? key[0]-'A' : 26;
}

std::string parentOf(const std::string& path) {
    auto slash=path.rfind('/');
    return slash==path.npos ? "" : path.substr(0,slash);
}
}

bool Catalog::Labels::matches(std::string_view query) const {
    while (!query.empty()) {
        auto space=query.find(' ');
        auto term=query.substr(0,space);
        if (titleKey.find(term)==titleKey.npos && authorKey.find(term)==authorKey.npos) return false;
        if (space==query.npos) break;
        query.remove_prefix(space+1);
    }
    return true;
}

bool Collection::add(const std::string& path,const std::string& file) {
    ++scanned;
    Publication metadata;
    bool available=metadata.open(file,true);
    auto title=metadata.title, author=metadata.author;
    auto parent=parentOf(path);
    if (!available || title=="Untitled") {
        title=name(path);
        title.resize(title.size()-5);
        // A Calibre export can truncate the filename. The enclosing folder
        // carries the full title followed by the numeric catalogue number.
        auto label=name(parent);
        auto id=label.rfind(" (");
        if (id!=label.npos && id+3<label.size() && label.back()==')' &&
            label.find_first_not_of("0123456789",id+2)==label.size()-1) {
            title=label.substr(0,id);
            author=name(parentOf(parent));
        } else if (!available) author=name(parent);
    }
    if (author.empty()) author="Unknown author";
    auto titleKey=searchKey(title);
    auto authorKey=searchKey(author);
    Catalog::Labels labels{titleKey,authorKey,author,available,0,available ? metadata.edition() : 0};
    if (!labels.matches(filters.cardQuery)) return true;
    for (auto prefix:{"The ","A ","An "}) {
        size_t len=std::char_traits<char>::length(prefix);
        if (!strncasecmp(title.c_str(),prefix,len) && titleKey.size()>=len)
            labels.article=len-1;
    }
    return books.add({path,title},labels);
}

// Key presses only narrow a stable order. Build each order once, on demand.
const std::vector<uint32_t>& Collection::order(bool writers) {
    auto& indices=writers ? books.authors : books.titles;
    if (indices.empty()) {
        indices.reserve(books.size());
        for (size_t i=0;i<books.size();++i) indices.push_back(i);
        std::sort(indices.begin(),indices.end(),[&](size_t left,size_t right) {
            const auto& a=books[left];
            const auto& b=books[right];
            if (writers) {
                if (a.authorKey!=b.authorKey) return a.authorKey<b.authorKey;
                if (a.author!=b.author) return a.author<b.author;
            }
            if (a.available!=b.available) return a.available;
            if (a.filingTitle()!=b.filingTitle()) return a.filingTitle()<b.filingTitle();
            return left<right;
        });
    }
    return indices;
}

void Collection::filter() {
    auto& f=filters;
    if (applied && *applied==f) return;
    bool writers=f.writers();
    // Only a complete set of individual titles can be narrowed in place.
    // Author groups and A-Z subsets omit books needed for the letter counts.
    bool narrow=applied && !writers && f.initial<0 && applied->initial<0 &&
        applied->group==f.group && applied->author==f.author && f.query.starts_with(applied->query);
    if (!narrow) {
        matches.clear();
        for (auto i:order(writers)) {
            auto b=books[i];
            if (!f.author.empty() && f.author!=b.author) continue;
            if (!b.matches(f.query)) continue;
            if (writers && !matches.empty() && books[matches.back().book].author==b.author) ++matches.back().count;
            else matches.push_back({i});
        }
    }
    f.counts={};
    std::erase_if(matches,[&](Hit hit) {
        auto b=books[hit.book];
        if (narrow && !b.matches(f.query)) return true;
        int letter=initialOf(writers ? std::string_view(b.authorKey) : b.filingTitle());
        ++f.counts[letter];
        return f.initial>=0 && f.initial!=letter;
    });
    applied=f;
}

// Prepare at most one jacket per idle pass. Never advance the reader, draw
// the shelf or keep decoding past the next six entries.
bool Library::warmCover(bool (*stop)()) {
    const auto& f=view.index;
    if (view.mode!=Mode::Shelf || !view.next || f.scanning || f.typing || f.alphabet ||
        f.writers() || root.empty() || (stop && stop())) return false;
    size_t start=view.offset+view.rows.size();
    size_t end=std::min(view.total,start+view.perPage());
    if (start+nextJacket>=end) return false;
#if FREEINK_DEVICE_EEGO_A4 && defined(ESP_PLATFORM)
    if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM)<2*1024*1024) return false;
#endif
    try {
        size_t i=start+nextJacket++;
        Row row;
        if (f.active) {
            auto id=collection.matches[i].book;
            auto label=collection.books[id];
            Catalog::Record volume;
            if (label.available && collection.books.read(id,volume) && safe(volume.path) && epub(volume.path))
                jacket(row,volume.path,label.edition,false,nullptr,stop);
        } else {
            const auto& entry=entries[i];
            Publication preview;
            if (!entry.folder && entry.path!=sample && preview.open(filename(entry.path)))
                jacket(row,entry.path,preview.edition(),false,&preview,stop);
        }
        return start+nextJacket<end;
    } catch (const std::bad_alloc&) {
        return false;
    }
}

void Library::jacket(Row& row,const std::string& path,uint32_t edition,bool solo,Publication* opened,
                     bool (*stop)()) {
    auto& jackets=collection.jackets;
    if (edition && !solo) {
        auto cached=std::find_if(jackets.begin(),jackets.end(),[&](const auto& j){return j.first==edition;});
        if (cached!=jackets.end()) {
            row.cover=cached->second;
            return;
        }
    }
    if (!Miniatures::jacket(root,edition,solo,row.cover,false)) {
        Publication preview;
        if (!opened) {
            if (!preview.open(filename(path))) {
                row.unavailable=true;
                return;
            }
            opened=&preview;
        }
        if (stop && stop()) return;
        auto source=opened->jacket();
        row.cover=Cover::read(*opened,source,solo,stop);
        // A failed decode must stay retryable. Only a genuine absence of
        // artwork is a bookplate that can be saved and reused.
        if (!row.cover && !source.empty()) return;
        Miniatures::jacket(root,edition,solo,row.cover,true);
    }
    if (edition && !solo) {
        jackets.emplace_back(edition,row.cover);
        if (jackets.size()>12) jackets.pop_front();
    }
}

void Library::results(size_t offset) {
    nextJacket=0;
    auto& c=collection;
    auto& f=c.filters;
    auto& hits=c.matches;
    if (f.group==Group::Recent || f.group==Group::Marked) {
        // History has at most sixteen paths. Preserve its order without
        // sorting or comparing every title against every saved position.
        c.applied.reset();
        hits.clear();
        for (const auto& saved:recent) {
            if (f.group==Group::Marked && saved.marks.empty()) continue;
            auto id=c.books.find(saved.path);
            if (id<c.books.size() && c.books[id].matches(f.query)) hits.push_back({id});
        }
    } else if (!offset) c.filter();
    size_t count=f.typing ? 3 : 6;
    view.index=f;
    view.icons=c.covers;
    view.mode=Mode::Shelf;
    view.rows.clear();
    view.total=hits.size();
    c.offset=view.offset=offset<view.total ? offset : 0;
    view.previous=!f.alphabet && view.offset>0;
    view.next=!f.alphabet && view.offset+count<view.total;
    if (f.alphabet) return;
    std::shared_ptr<Fonts> faces;
    for (size_t i=view.offset;i<std::min(view.total,view.offset+count);++i) {
        auto hit=hits[i];
        auto b=c.books[hit.book];
        auto& row=view.rows.emplace_back();
        if (f.writers()) {
            row.title=b.author;
            row.detail=std::to_string(hit.count)+(hit.count==1 ? " book" : " books");
        } else {
            Catalog::Record volume;
            if (!c.books.read(hit.book,volume) || !safe(volume.path) || !epub(volume.path)) {
                row.title="Rescan library";
                row.unavailable=true;
                view.error="Catalog unreadable";
                continue;
            }
            row.title=volume.title;
            row.detail=b.author;
            row.unavailable=!b.available;
            auto r=std::find_if(recent.begin(),recent.end(),[&](const Record& saved) {
                return saved.path==volume.path;
            });
            row.recent=r!=recent.end();
            if (row.recent && !r->marks.empty()) row.detail=std::to_string(r->marks.size())+" marked  ·  "+row.detail;
            if (b.available && !f.typing) jacket(row,volume.path,b.edition,view.total==1);
        }
        row.lettering=shelfTitle(row.title,faces);
    }
}

void Library::collect(Request request) {
    auto [op,arg]=request;
    auto& c=collection;
    auto& f=c.filters;
    if (op==Op::FindCard && (!f.typing || f.query.empty())) return;
    if (op==Op::Refresh || op==Op::FindCard) {
        auto query=op==Op::FindCard ? f.query : f.cardQuery;
        view.icons=c.folderIcons;
        view.offset=c.folderOffset;
        c={};
        f.query=f.cardQuery=query;
        if (op==Op::Refresh) scan();
    }
    if (op==Op::Collection && c.ready && arrivals.changed) c={};
    if (op==Op::Collection || op==Op::Refresh || op==Op::FindCard) {
        c.folderIcons=view.icons;
        c.folderOffset=view.offset;
        f.active=true;
        if (c.ready) return results(c.offset);
        if (op==Op::Collection && !arrivals.changed && c.books.load(root)) {
            c.ready=true;
            return results(0);
        }
        c.books={};
        c.books.begin(root);
        c.folders.push_back("");
        f.scanning=true;
        view.rows.clear();
        view.offset=view.total=0;
        view.previous=view.next=false;
        view.index=f;
        return;
    }
    if (op==Op::Parent) {
        if (f.alphabet) {
            f.alphabet=false;
            return results(c.offset);
        }
        if (f.typing) {
            if (!f.cardQuery.empty()) f.query=f.cardQuery;
            f.typing=false;
        } else if (!f.author.empty()) {
            f.author.clear();
            f.initial=c.authorInitial;
            c.filter();
            return results(c.authorOffset);
        } else if (f.initial>=0) f.initial=-1;
        else if (!f.query.empty() && f.cardQuery.empty()) f.query.clear();
        else {
            auto offset=c.folderOffset;
            view.icons=c.folderIcons;
            if (f.scanning || !f.cardQuery.empty()) c={};
            f.active=false;
            view.index={};
            return list(Mode::Shelf,offset);
        }
        return results(0);
    }
    if (f.scanning) {
        if (op!=Op::ScanMore) return;
        // Amortize the UI loop's sleep across cheap files. Poll for input
        // between slices, with at most one slow package past the deadline.
        using Clock=std::chrono::steady_clock;
        auto deadline=Clock::now()+std::chrono::milliseconds(4);
        for (int step=0;step<128 && (c.dir || !c.folders.empty());++step) {
            if (step && Clock::now()>=deadline) break;
            if (!c.dir) {
                c.parent=std::move(c.folders.back());
                c.folders.pop_back();
                c.dir.reset(opendir(filename(c.parent).c_str()));
                if (!c.dir) { f.partial=true; continue; }
            }
            errno=0;
            auto* item=readdir(c.dir.get());
            if (!item) {
                if (errno) f.partial=true;
                c.dir.reset();
                continue;
            }
            if (item->d_name[0]=='.') continue;
            auto path=c.parent+item->d_name;
            if (!strcasecmp(path.c_str(),"Fonts") || path.find_first_of("\\:")!=path.npos) continue;
            if (path.size()>maxPath) { f.partial=true; continue; }
            bool directory=item->d_type==DT_DIR, regular=item->d_type==DT_REG;
            if (item->d_type==DT_UNKNOWN) {
                struct stat st{};
                if (stat(filename(path).c_str(),&st)) continue;
                directory=S_ISDIR(st.st_mode);
                regular=S_ISREG(st.st_mode);
            }
            if (directory) {
                c.folders.push_back(path+"/");
            } else if (regular && safe(path)) {
                if (!c.add(path,filename(path))) {
                    f.partial=true;
                    c.dir.reset();
                    c.folders.clear();
                }
            }
        }
        view.total=c.scanned;
        if (c.dir || !c.folders.empty()) return;
        f.scanning=false;
        c.order(false);
        c.order(true);
        if (!c.books.finish(!f.partial && f.cardQuery.empty())) {
            view.icons=c.folderIcons;
            c={};
            view.index={};
            view.error="Could not save library";
            return list(Mode::Shelf);
        }
        if (!f.partial && f.cardQuery.empty()) arrivals.changed=false;
        c.ready=true;
        return results(0);
    }
    size_t count=f.typing ? 3 : 6;
    if (op==Op::Next && view.next) return results(view.offset+count);
    if (op==Op::Previous && view.previous) return results(view.offset-count);
    if (op==Op::ShelfPosition && arg<view.total) return results(arg/count*count);
    if (op==Op::ShelfView) {
        c.covers=view.icons=arg==1;
        return;
    }
    if (op==Op::Select && arg<view.rows.size()) {
        auto id=c.matches[view.offset+arg].book;
        auto b=c.books[id];
        if (f.writers()) {
            c.authorOffset=c.offset;
            c.authorInitial=f.initial;
            f.author=b.author;
            f.initial=-1;
            f.typing=false;
        } else if (view.rows[arg].unavailable) view.error="EPUB unavailable · Check the card";
        else {
            Catalog::Record record;
            if (!c.books.read(id,record) || !safe(record.path) || !epub(record.path)) {
                view.error="Rescan library";
                return;
            }
            open(record.path);
            if (view.mode==Mode::Reading) {
                f.typing=false;
                c.offset=c.offset/6*6;
            }
            return;
        }
        if (!view.error.empty()) return;
    } else if (op==Op::Group && arg<=size_t(Group::Marked)) {
        f.group=Group(arg);
        f.query.clear();
        f.initial=-1;
        f.author.clear();
        f.alphabet=f.typing=false;
    } else if (op==Op::Alphabet) {
        f.alphabet=!f.alphabet;
        return results(c.offset);
    }
    else if (op==Op::Initial && arg<=27) {
        f.initial=arg==27 ? -1 : int(arg);
        f.alphabet=false;
    } else if (op==Op::Find) {
        if (!f.cardQuery.empty() && f.typing) f.query=f.cardQuery;
        f.typing=!f.typing;
        f.alphabet=false;
    } else if (op==Op::Letter && f.typing) {
        if (!arg) f.query.clear();
        else if (arg==8 && !f.query.empty()) f.query.pop_back();
        else if (f.query.size()<32 && ((arg>='A' && arg<='Z') || (arg>='0' && arg<='9') ||
                 (arg==' ' && !f.query.empty() && f.query.back()!=' '))) f.query+=char(arg);
    } else return;
    results(0);
}

void Library::scanFonts() {
    typefaces.assign(readingFaces.begin(),readingFaces.end());
    typefaces.push_back("Publisher");
    const auto cardStart = typefaces.size();
    auto dir = root.empty() ? nullptr : opendir((root+"/Fonts").c_str());
    if (!dir) return;
    while (auto* item = readdir(dir)) {
        if (item->d_type != DT_DIR && cardFont(item->d_name)) typefaces.emplace_back(item->d_name);
        if (typefaces.size() >= 64) break;
    }
    closedir(dir);
    std::sort(typefaces.begin()+cardStart,typefaces.end());
}

static Location destination(const Chapter& chapter,size_t section,const std::string& path) {
    auto hash=path.find('#');
    if (hash!=path.npos) {
        auto anchor=chapter.anchors.find(path.substr(hash+1));
        if (anchor!=chapter.anchors.end()) return anchor->second;
    }
    return {section};
}

// A spine file can contain several linked chapters. Mark only the last
// destination reached, even when its heading is partway down the page.
size_t Library::contentsIndex(const Chapter& source,Location place) const {
    size_t current=std::string::npos;
    Location latest{};
    for (size_t i=0;i<book->contents.size();++i) {
        const auto& path=book->contents[i].path;
        size_t section=book->index(path);
        if (section>place.section) continue;
        auto at=section==place.section ? destination(source,section,path) : Location{section};
        if (at<=place && at>=latest) {
            latest=at;
            current=i;
        }
    }
    return current;
}

const std::string& Library::heading(const Chapter& source,Location place) const {
    const auto& file=book->spine[place.section];
    // Unlisted front matter has no chapter number in the book.
    if (!file.headings && !book->contents.empty() && place.section<book->index(book->contents.front().path))
        return book->title;
    // A normal page turn within a single-heading file needs no index scan.
    if (file.headings>1) {
        auto i=contentsIndex(source,place);
        if (i!=std::string::npos) return book->contents[i].label;
    }
    return file.label;
}

void Library::chapterOpenings() {
    remaining=view.total-view.rows.size();
    warming=view.next ? view.offset+view.rows.size() : 0;
    // Revisiting Contents after a jump usually returns to the same group.
    // Share the visible images with the view until paging or reflow.
    if (openings.offset==view.offset) {
        for (size_t i=0;i<view.rows.size();++i) view.rows[i].opening=openings.images[i];
        return;
    }
    openings={};
    loadOpenings(view.offset,view.rows,nullptr);
    openings.offset=view.offset;
    for (size_t i=0;i<view.rows.size();++i) openings.images[i]=view.rows[i].opening;
}

// One opening per idle pass. A foreground request always gets the next
// turn, and a partial render is never published as a finished miniature.
bool Library::warmOpening(bool (*stop)()) {
    if (!book || root.empty() || !remaining || (stop && stop()) ||
        (view.mode!=Mode::Reading && !(view.mode==Mode::Contents && view.spread==Spread::Chapters)) ||
        (!view.format.font.empty() && !faceIndex(view.format.font) && view.format.font!="Publisher")) return false;
#if FREEINK_DEVICE_EEGO_A4 && defined(ESP_PLATFORM)
    if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM)<2*1024*1024) return false;
#endif
    try {
        Row row;
        loadOpenings(warming,std::span(&row,1),stop);
        warming=(warming+1)%book->contents.size();
        --remaining;
    } catch (const std::bad_alloc&) {
        return false;
    }
    return remaining!=0;
}

void Library::loadOpenings(size_t offset,std::span<Row> rows,bool (*stop)()) {
    // Never load a preview into the active chapter or its turn cache. Group
    // consecutive anchors so a shared XHTML file is parsed and laid out once.
    auto preview=layout.nextSection();
    Miniatures store(root,*book,view.format,layout.fullPage,hits);
    for (size_t i=0;i<rows.size();) {
        auto path=[&](size_t n)->const std::string& { return book->contents[offset+n].path; };
        size_t section=book->index(path(i));
        size_t end=i+1;
        while (end<rows.size() && book->index(path(end))==section) ++end;
        try {
            bool missing=false;
            for (size_t n=i;n<end;++n) {
                auto mini=std::make_shared<MiniPage>();
                if (store.find(Miniatures::Opening,offset+n,*mini)) rows[n].opening=mini;
                else missing=true;
            }
            if (!missing) { i=end; continue; }
            Chapter temporary;
            if (section!=view.section) temporary=book->chapter(section);
            if (stop && stop()) return;
            const auto& source=section==view.section ? chapter : temporary;
            if (source.blocks.empty() || !source.error.empty()) { i=end; continue; }
            if (section!=view.section) {
                Location last{section};
                for (size_t n=i;n<end;++n) last=std::max(last,destination(source,section,path(n)));
                preview.compose(source,view.format,section,book.get(),root,0,&last);
            }
            const auto& pages=section==view.section ? layout : preview;
            size_t prior=pages.pages.size();
            for (size_t n=i;n<end && !pages.pages.empty();++n) {
                if (rows[n].opening) { prior=pages.pages.size(); continue; }
                auto page=pages.pageAt(destination(source,section,path(n)));
                if (page==prior) {
                    rows[n].opening=rows[n-1].opening;
                    if (pages.fontReady()) store.save(Miniatures::Opening,offset+n,*rows[n].opening);
                    continue;
                }
                auto found=cache.find(page);
                if (stop && stop()) return;
                auto sheet=section==view.section && found!=cache.end() ?
                    found->second.sheet : pages.render(*book,source,page,stop);
                if (!sheet) {
                    prior=pages.pages.size();
                    continue;
                }
                auto mini=std::make_shared<MiniPage>();
                mini->reduce(*sheet);
                if (pages.fontReady()) store.save(Miniatures::Opening,offset+n,*mini);
                rows[n].opening=std::move(mini);
                prior=page;
            }
        } catch (const std::bad_alloc&) {
            // The titles remain selectable even if no further images fit.
            return;
        }
        i=end;
    }
}

// Keep the reading chapter and its prepared turns intact while browsing.
// Retain only one additional composed section even for a multi-file chapter.
const Layout& Library::examine(size_t section) {
    if (section==view.section) return layout;
    if (section!=explorer.section) {
        explorer.chapter={};
        explorer.layout=layout.nextSection();
        explorer.chapter=book->chapter(section);
        explorer.layout.compose(explorer.chapter,view.format,section,book.get(),root);
        explorer.section=section;
    }
    return explorer.layout;
}

void Library::explore(size_t entry) {
    explorer={};
    explorer.entry=entry;
    auto& item=book->contents[entry];
    auto first=book->index(item.path);
    auto end=entry+1<book->contents.size() ? &book->contents[entry+1] : nullptr;
    size_t last=end ? book->index(end->path) : book->spine.size();
    if (last<first) last=first;
    for (size_t s=first;s<book->spine.size() && s<=last;++s) {
        if (s!=first && (!book->spine[s].linear || (s==last && end->path.find('#')==std::string::npos))) continue;
        auto& pages=examine(s);
        auto& source=s==view.section ? chapter : explorer.chapter;
        Location start=s==first ? destination(source,s,item.path) : Location{s};
        Location until=s==last ? destination(source,s,end->path) : Location{s+1};
        for (size_t i=pages.pageAt(start);i<pages.pages.size();++i) {
            auto at=std::max(pages.pages[i].start,start);
            if (at>=until && !explorer.leaves.empty()) break;
            explorer.leaves.push_back({at,i});
        }
    }
    if (explorer.leaves.empty()) { view.error="No pages to preview"; return; }
    // Open around the passage in hand, even deep inside a long chapter.
    auto here=std::find_if(explorer.leaves.begin(),explorer.leaves.end(),[&](auto& leaf) {
        return leaf.at.section==view.section && leaf.page==view.page;
    });
    auto group=View::contentsPerPage;
    size_t start=here==explorer.leaves.end() ? 0 : size_t(here-explorer.leaves.begin())/group*group;
    spread(Spread::Pages,start);
}

void Library::spread(Spread kind,size_t offset) {
    bool art=kind==Spread::Pictures || kind==Spread::Picture;
    view.spread=kind;
    view.rows.clear();
    view.proof.reset();
    view.sample.reset();
    view.total=art ? pictures.size() : explorer.leaves.size();
    view.offset=offset;
    view.previous=offset>0;
    view.next=offset+view.perPage()<view.total;
    view.subject=art ? "Pictures" : book->contents[explorer.entry].label;
    Miniatures store(root,*book,view.format,layout.fullPage,hits);
    for (size_t i=offset;i<std::min(offset+view.perPage(),view.total);++i) {
        auto& row=view.rows.emplace_back();
        row.title=art ? pictures[i].label : "Page "+std::to_string(i+1);
        auto leaf=art ? Explorer::Leaf{pictures[i].at,i} : explorer.leaves[i];
        auto section=leaf.at.section;
        if (!art && !view.enlarged()) {
            const auto& page=examine(section).pages[leaf.page];
            const auto& source=section==view.section ? chapter : explorer.chapter;
            for (const auto& line:page.lines) {
                if (line.block<leaf.at.block || line.first==line.end) continue;
                const auto& block=source.blocks[line.block];
                if (!block.media.empty()) continue;
                row.title=block.text.substr(line.first,line.end-line.first);
                break;
            }
        }
        row.recent=section==view.section && layout.pageAt(leaf.at)==view.page;
        auto key=art ? Miniatures::Artwork : Miniatures::Page;
        auto mini=std::make_shared<MiniPage>();
        if (!view.enlarged() && store.find(key,leaf.page,*mini,section)) {
            row.opening=mini;
            continue;
        }
        std::shared_ptr<const Sheet> image;
        if (art) image=layout.illustration(*book,pictures[i].image,Sheet::height==768 ? 84 : 132);
        else {
            auto& pages=examine(section);
            auto& source=section==view.section ? chapter : explorer.chapter;
            image=pages.render(*book,source,leaf.page);
        }
        if (view.enlarged()) {
            view.proof=image;
            if (!image) view.error="Image unavailable";
            else if (!art && layout.fullPage) {
                auto reduced=std::make_shared<PageSample>();
                reduced->page=leaf.page;
                reduced->reduce(*image);
                view.sample=std::move(reduced);
            }
        } else if (image) {
            mini->reduce(*image);
            if (art || examine(section).fontReady()) store.save(key,leaf.page,*mini,section);
            row.opening=mini;
        }
    }
}

void Library::browse(Request request) {
    auto [op,arg]=request;
    auto kind=view.spread;
    auto index=view.offset+arg;
    constexpr auto group=View::contentsPerPage;
    if (op==Op::Pictures) {
        if (kind==Spread::Pictures) return;
        if (!indexed) {
            std::vector<Place> found;
            std::set<std::string> seen;
            for (size_t s=0;s<book->spine.size();++s) {
                Chapter source;
                if (s!=view.section) source=book->chapter(s,true);
                auto& blocks=(s==view.section ? chapter : source).blocks;
                for (size_t i=0;i<blocks.size();++i) {
                    auto& block=blocks[i];
                    if (block.media.empty() || !seen.insert(block.media).second) continue;
                    auto label=block.text.empty() ? book->spine[s].label : block.text.substr(0,256);
                    if (block.media==book->cover && block.text.empty()) label="Cover";
                    found.push_back({{s,i},label,block.media});
                }
            }
            pictures=std::move(found);
            indexed=true;
        }
        explorer={};
        explorer.entry=view.offset;
        spread(Spread::Pictures,0);
    } else if (op==Op::Explore && arg<view.rows.size() && kind==Spread::Chapters) {
        explore(index);
    } else if (kind==Spread::Pages && op==Op::ReadHere && !explorer.leaves.empty()) {
        auto at=explorer.leaves.front().at;
        rememberPassage();
        move(at);
    } else if (op==Op::Up) {
        if (view.enlarged()) spread(kind==Spread::Page ? Spread::Pages : Spread::Pictures,view.offset/group*group);
        else if (kind==Spread::Pages || kind==Spread::Pictures) list(Mode::Contents,explorer.entry/group*group);
        else resume();
    } else if (op==Op::Select && arg<view.rows.size() && !view.enlarged()) {
        spread(kind==Spread::Pages ? Spread::Page : Spread::Picture,index);
    } else if ((op==Op::Previous && view.previous) || (op==Op::Next && view.next)) {
        spread(kind,op==Op::Next ? view.offset+view.perPage() : view.offset-view.perPage());
    } else if (view.enlarged() && (op==Op::ReadHere || op==Op::Keep)) {
        auto place=kind==Spread::Picture ? pictures[view.offset] :
            Place{explorer.leaves[view.offset].at,"p"+std::to_string(explorer.leaves[view.offset].page+1),{}};
        explorer={};
        if (op==Op::Keep) {
            other=place;
            view.held=place.image.empty() ? place.label : "Picture";
            move(recent.front().at);
        } else {
            rememberPassage();
            move(place.at);
        }
    }
}

void Library::swap() {
    if (view.held.empty()) return;
    auto target=other;
    other=focus.image.empty() ? Place{recent.front().at,"p"+std::to_string(view.page+1),{}} : focus;
    view.held=other.image.empty() ? other.label : "Picture";
    focus=target;
    recent.front().at=target.at;
    resume();
}

void Library::resume() {
    auto reference=focus;
    move(recent.front().at);
    if (!reference.image.empty()) {
        if (auto image=layout.illustration(*book,reference.image,84)) {
            view.sheet=image;
            view.panel.reset();
            focus=reference;
        }
    }
}

bool Library::onPage(Location at) const {
    return at.section==view.section && layout.pageAt(at)==view.page;
}

void Library::list(Mode mode, size_t offset) {
    view.spread=Spread::Chapters;
    view.proof.reset();
    view.sample.reset();
    explorer={};
    view.mode = mode;
    nextJacket=0;
    auto perPage=view.perPage();
    size_t current=mode==Mode::Contents ? contentsIndex(chapter,recent.front().at) : 0;
    if (offset==std::string::npos)
        offset=current==std::string::npos ? 0 : current/perPage*perPage;
    view.rows.clear();
    view.folder = folder;
    view.offset = offset;
    view.total = mode == Mode::Fonts ? typefaces.size() : mode == Mode::Shelf ? entries.size() :
                 mode == Mode::Marks ? recent.front().marks.size() : book->contents.size();
    Chapter borrowed;
    size_t loaded=std::string::npos;
    if (mode==Mode::Marks && view.removingMark) {
        const auto& marks=recent.front().marks;
        view.total=0;
        for (size_t i=0;i<marks.size();++i) if (onPage(marks[i])) {
            if (!view.total) firstMark=i;
            ++view.total;
        }
    }
    view.previous = offset>0;
    view.next = offset+perPage<view.total;
    std::shared_ptr<Fonts> faces;
    for (size_t i=offset; i<std::min(view.total,offset+perPage); ++i) {
        auto& row = view.rows.emplace_back();
        if (mode == Mode::Shelf) {
            auto& entry = entries[i];
            row.title = name(entry.path);
            row.bundled=entry.path==sample;
            auto record=std::find_if(recent.begin(),recent.end(),[&](const Record& r) {return r.path==entry.path;});
            row.recent=entry.recent || (!folder.empty() && record!=recent.end());
            row.folder = entry.folder;
            row.detail = "Folder";
            if (!row.folder) {
                Publication preview;
                if (preview.open(filename(entry.path))) {
                    row.title = preview.title;
                    jacket(row,entry.path,entry.path==sample ? 0 : preview.edition(),false,&preview);
                    row.detail = preview.author.empty() ? "EPUB" : preview.author;
                    if (row.recent && record!=recent.end()) {
                        auto index=record->at.section;
                        if (index<preview.spine.size() && preview.spine[index].headings==1)
                            row.detail=preview.spine[index].label;
                    } else if (std::find(arrivals.files.begin(),arrivals.files.end(),entry.path) != arrivals.files.end())
                        row.detail = "Taildrop   /   "+row.detail;
                } else row.detail = "Unable to open";
            }
            row.lettering = shelfTitle(row.title,faces);
        } else if (mode == Mode::Fonts) {
            row.title = typefaces[i].empty() ? "Source Serif" : typefaces[i];
            row.recent = typefaces[i] == view.format.font;
            constexpr const char* details[] = {"Classic serif", "Schibsted Grotesk",
                                              "Literata for books", "Atkinson Hyperlegible Next",
                                              "Fonts embedded in the book"};
            row.detail = i < std::size(details) ? details[i] : "From your card";
            if (row.recent) row.detail = "Selected   /   "+row.detail;
        } else if (mode == Mode::Contents) {
            auto& item = book->contents[i];
            row.title = item.label;
            row.recent = i==current;
            row.detail = row.recent ? "Current section" : "Chapter "+std::to_string(i+1);
        } else {
            auto place=recent.front().marks[firstMark+i];
            row.title="Unavailable";
            if (place.section>=book->spine.size()) continue;
            if (place.section!=view.section && loaded!=place.section) {
                borrowed={};
                borrowed=book->chapter(place.section);
                loaded=place.section;
            }
            const auto& text=place.section==view.section ? chapter : borrowed;
            row.title=heading(text,place);
            if (place.block<text.blocks.size()) {
                auto& block=text.blocks[place.block];
                size_t start=place.byte;
                if (start<block.text.size()) {
                    size_t end=std::min(start+160,block.text.size());
                    while (end>start && end<block.text.size() && (block.text[end]&0xc0)==0x80) --end;
                    row.detail=block.text.substr(start,end-start);
                }
                if (row.detail.empty() && !block.media.empty()) row.detail="Illustration";
            }
            if (row.detail==row.title) row.detail="Chapter opening";
            if (row.detail.empty()) row.detail="Paragraph "+std::to_string(place.block+1);
            if (view.removingMark) row.title="Remove · "+row.title;
        }
    }
    if (mode==Mode::Contents && view.chapterGrid) chapterOpenings();
}

void Library::open(const std::string& path) {
    auto candidate = std::make_unique<Publication>();
    if (!candidate->open(filename(path))) {
        view.error = candidate->error;
        return;
    }
    std::erase(arrivals.files,path);
    nearby.clear();
    illustrated = {};
    candidate->pictures.root = root;
    openings={};
    pictures.clear();
    indexed=false;
    other={};
    focus={};
    view.held.clear();
    book = std::move(candidate);
    view.title = book->title;
    view.author = book->author;
    book->measureSpine();
    view.bookLength=book->spine.back().cumulative;
    view.sections = book->spine.size();
    history.clear();
    auto record = std::find_if(recent.begin(), recent.end(), [&](auto& r) { return r.path == path; });
    if (record == recent.end()) {
        if (recent.size() == maxRecent) recent.pop_back();
        recent.insert(recent.begin(), Record{path, {}, {}});
    } else std::rotate(recent.begin(),record,record+1);
    auto at = recent.front().at;
    if (at.section >= view.sections) at = {};
    view.section = view.sections;
    move(at);
    auto entry=contentsIndex(chapter,recent.front().at);
    warming=entry==std::string::npos ? 0 : entry/View::contentsPerPage*View::contentsPerPage;
    remaining=book->contents.size();
}

size_t Library::adjacent(size_t idx,bool forward) const {
    while (forward ? ++idx < view.sections : idx-- > 0)
        if (book->spine[idx].linear) return idx;
    return view.sections;
}

bool Library::loadChapter(size_t section) {
    if (section >= view.sections) return false;
    if (view.section != section) {
        auto prepared = nearby.extract(section);
        if (view.sheet && view.section<view.sections &&
            (section==adjacent(true) || section==adjacent(false))) {
            // Preserve the displayed section for a reversal. A batched turn
            // never retains the intermediate chapters it only counted.
            auto next = layout.nextSection();
            auto& prior = nearby[view.section];
            prior = {std::move(layout),std::move(chapter),std::move(cache)};
            layout = std::move(next);
        }
        if (prepared) {
            auto& pages = prepared.mapped();
            layout = std::move(pages.layout);
            chapter = std::move(pages.chapter);
            cache = std::move(pages.cache);
            view.sheet.reset();
            view.panel.reset();
            view.section = section;
            view.fontReady = layout.fontReady();
            return true;
        }
        cache.clear();
        view.sheet.reset();
        view.panel.reset();
        chapter = {};
        chapter = book->chapter(section);
        view.section = section;
        if (!chapter.error.empty() || chapter.blocks.empty()) {
            auto message = chapter.error.empty() ? "This section contains no text." : chapter.error;
            chapter.blocks.clear();
            chapter.blocks.emplace_back().text = message;
        }
        layout.compose(chapter,view.format,section,book.get(),root);
        view.fontReady = layout.fontReady();
    }
    if (layout.pages.empty()) {
        view.error = "Empty chapter";
        return false;
    }
    return true;
}

void Library::position(View& frame,const Chapter& text,Location at) const {
    frame.sectionStart=at.section ? book->spine[at.section-1].cumulative : 0;
    frame.sectionEnd=book->spine[at.section].cumulative;
    frame.chapter=heading(text,at);
}

void Library::move(Location at) {
    if (!loadChapter(at.section)) return;
    display(layout.pageAt(at));
    if (at >= layout.pages.front().start && at.block < chapter.blocks.size()) {
        recent.front().at = at;
        position(view,chapter,at);
    }
}

bool Library::marked(size_t section,size_t page,const Layout& source) const {
    const auto& marks = recent.front().marks;
    return std::any_of(marks.begin(),marks.end(),[&](Location at) {
        return at.section == section && source.pageAt(at) == page;
    });
}

void Library::trimWindow(size_t page) {
    // Only keep the immediately preceding page and the next three linear
    // pages, even if every image lives in a separate spine item.
    size_t next = adjacent(true), previous = page ? view.sections : adjacent(false);
    size_t count = layout.pages.size()-page-1;
    for (auto it=nearby.begin();it!=nearby.end();) {
        auto& pages=it->second;
        if (it->first==previous) {
            auto last=pages.layout.pages.size()-1;
            std::erase_if(pages.cache,[&](const auto& p) { return p.first!=last; });
        } else if (it->first==next && count<lookahead) {
            std::erase_if(pages.cache,[&](const auto& p) { return count+p.first>=lookahead; });
            count+=pages.layout.pages.size();
            next=adjacent(next,true);
        } else {
            it=nearby.erase(it);
            continue;
        }
        ++it;
    }
}

bool Library::prepareAhead(size_t distance,bool (*stop)()) {
    if (!distance || distance>lookahead || view.mode!=Mode::Reading || !view.sheet) return false;
#ifdef ESP_PLATFORM
    // Leave room for a demand render, the network and decoder scratch space.
    if (heap_caps_get_free_size(MALLOC_CAP_SPIRAM)<2*1024*1024) return false;
#endif
    try {
        size_t page=view.page+distance;
        auto render=[&](Layout& target,Chapter& text,auto& sheets) {
            if (stop && stop()) return false;
            auto found=sheets.find(page);
            if (found==sheets.end()) {
                auto sheet=target.render(*book,text,page,stop);
                if (!sheet || (stop && stop())) return false;
                found=sheets.emplace(page,CachedPage{std::move(sheet),{}}).first;
            }
#if !FREEINK_DEVICE_EEGO_A4
            auto& cached=found->second;
            if (!cached.panel) cached.panel=preparePanel(cached.sheet);
#endif
            return true;
        };
        if (page<layout.pages.size()) {
#if FREEINK_DEVICE_EEGO_A4
            if (distance==1 && !stop) return bool(pageImage(page).sheet);
#endif
            return render(layout,chapter,cache);
        }
        page-=layout.pages.size();
        auto section=adjacent(true);
        while (section<view.sections) {
            auto found=nearby.find(section);
            if (found==nearby.end()) {
                // Idle passes run in order. Never parse several unseen chapters
                // at once or turn an optional read error into a visible page.
                if (page) return false;
                if (stop && stop()) return false;
                SectionPages ahead;
                ahead.chapter=book->chapter(section);
                if ((stop && stop()) || !ahead.chapter.error.empty() || ahead.chapter.blocks.empty()) return false;
                ahead.layout=layout.nextSection();
                ahead.layout.compose(ahead.chapter,view.format,section,book.get(),root);
                if (ahead.layout.pages.empty() || !ahead.layout.fontReady()) return false;
                found=nearby.emplace(section,std::move(ahead)).first;
            }
            auto& pages=found->second;
            if (page<pages.layout.pages.size()) return render(pages.layout,pages.chapter,pages.cache);
            page-=pages.layout.pages.size();
            section=adjacent(section,true);
        }
    } catch (const std::bad_alloc&) {
        nearby.clear();
    }
    return false;
}

View Library::prediction() const {
    if (view.mode!=Mode::Reading || !view.sheet) return {};
    auto next=view;
    auto* source=&layout;
    auto* text=&chapter;
    auto* images=&cache;
    if (++next.page>=next.pages) {
        next.section=adjacent(true);
        auto it=nearby.find(next.section);
        if (it==nearby.end()) return {};
        images=&it->second.cache;
        source=&it->second.layout;
        next.page=0;
        next.pages=source->pages.size();
        text=&it->second.chapter;
        next.fontReady=source->fontReady();
    }
    auto found=images->find(next.page);
    if (found==images->end()) return {};
    position(next,*text,source->pages[next.page].start);
    next.sheet=found->second.sheet;
    next.panel=found->second.panel;
    next.previous=true;
    next.next=next.page+1<next.pages || adjacent(next.section,true)<view.sections;
    next.marked=marked(next.section,next.page,*source);
    return next;
}

void Library::display(size_t page) {
    view.spread=Spread::Chapters;
    view.proof.reset();
    view.sample.reset();
    explorer={};
    focus={};
    view.mode = Mode::Reading;
    view.removingMark=false;
    firstMark=0;
    view.rows.clear();
    view.pages = layout.pages.size();
    view.page = page;
    view.previous = page || adjacent(false)<view.sections;
    view.next = page+1<view.pages || adjacent(true)<view.sections;
    view.canReturn = !history.empty();
    auto& record = recent.front();
    record.at = layout.pages[page].start;
    position(view,chapter,record.at);
    view.marked = marked(view.section,page,layout);
    trimWindow(page);
    constexpr size_t forward=lookahead;
    for (auto it=cache.begin(); it!=cache.end();) {
        if (it->first+1<page || it->first>page+forward) it = cache.erase(it);
        else ++it;
    }
    hit = cache.count(page);
    auto& cached = pageImage(page);
    if (cached.sheet && cached.sheet == illustrated.sheet) hit = true;
    if (cached.sheet && !cached.sheet->pictures.empty() && view.fontReady)
        illustrated = {view.section,page,cached.sheet};
    view.sheet = cached.sheet;
    view.panel = cached.panel;
}

Library::CachedPage& Library::pageImage(size_t page) {
    auto found = cache.find(page);
    if (found != cache.end()) return found->second;
    if (illustrated.sheet && illustrated.section == view.section && illustrated.page == page && view.fontReady) {
        for (const auto& line : layout.pages[page].lines)
            if (chapter.blocks[line.block].media == illustrated.sheet->pictures.front().target)
                return cache.emplace(page,CachedPage{illustrated.sheet,{}}).first->second;
    }
    // A failed render must not leave an empty entry that counts as a hit.
    auto sheet = layout.render(*book,chapter,page);
    return cache.emplace(page,CachedPage{std::move(sheet),{}}).first->second;
}

void Library::prepare(bool textOnly) {
    if (!textOnly && view.mode==Mode::Contents) {
        warmOpening();
        return;
    }
    if (view.mode != Mode::Reading || !view.sheet) return;
#if FREEINK_DEVICE_EEGO_A4
    if (!textOnly) {
        prepareAhead(1);
        return;
    }
#endif
    // Publish demand renders immediately. Prepare both directions and a
    // return trip in the worker's cache without mutating the visible sheet.
    auto preparePage = [&](size_t page) {
        if (textOnly) {
            // The display may finish while we work. Leave unbounded card
            // reads and illustration decoding for a genuinely idle reader.
            for (const auto& line : layout.pages[page].lines)
                if (!chapter.blocks[line.block].media.empty()) return;
        }
#if FREEINK_DEVICE_EEGO_A4
        pageImage(page);
#else
        auto& cached = pageImage(page);
        if (!cached.panel) cached.panel = preparePanel(cached.sheet);
#endif
    };
    try {
        if (view.page+1 < view.pages) preparePage(view.page+1);
        preparePage(view.page);
        if (view.page) preparePage(view.page-1);
    } catch (const std::bad_alloc&) {
        // Stop prefetching under memory pressure. Complete sheets still
        // support ordinary rotation without a prepared panel image.
    }
}

void Library::rememberPassage() {
    if (history.size()>=16) history.erase(history.begin());
    history.push_back(recent.front().at);
}

void Library::follow(const std::string& path) {
    auto idx = book->index(path);
    if (idx >= view.sections) {
        view.error = "Link outside the book";
        return;
    }
    rememberPassage();
    if (loadChapter(idx)) move(destination(chapter,idx,path));
}

void Library::typesetting() {
    view.mode = Mode::Type;
    view.previous = view.next = false;
    view.rows.clear();
    auto current = cache.find(view.page);
    if (current != cache.end()) view.sheet = current->second.sheet;
    // Crop the rendered passage at the saved line. Reflow can move the
    // anchor below a heading or plate without changing the passage.
    auto at=recent.front().at;
    view.previewTop=Layout::contentTop(layout.fullPage,view.format.verticalMargin);
    const auto& lines=layout.pages[view.page].lines;
    auto prose=std::find_if(lines.begin(),lines.end(),[&](const auto& line) {
        const auto& block=chapter.blocks[line.block];
        return block.style==Style::Body && block.media.empty() &&
               (block.align==Align::Default || block.align==Align::Left);
    });
    for (auto it=prose==lines.end() ? lines.begin() : prose;it!=lines.end();++it) {
        const auto& block=chapter.blocks[it->block];
        if (it->block<at.block || (it->block==at.block && it->end<=at.byte) ||
            !block.media.empty() || block.style==Style::Heading || block.style==Style::Subheading) continue;
        // Include preceding lines if the anchor is at the foot of a page.
        while (it!=lines.begin() && lines.back().y-it->y<3*view.format.pixels() &&
               chapter.blocks[(it-1)->block].media.empty()) --it;
        view.previewTop=std::max(view.previewTop,it->y-view.format.pixels());
        return;
    }
    view.sheet=layout.specimen(*book);
}

void Library::immersive(bool enabled) {
    if (layout.fullPage == enabled) return;
    layout.fullPage = enabled;
    if (book && view.mode != Mode::Shelf) reflow(view.format);
}

void Library::reflow(Format format) {
    openings={};
    remaining=book->contents.size();
    bool picker = view.mode == Mode::Type || view.mode == Mode::Fonts;
    view.format = std::move(format);
    nearby.clear();
    illustrated = {};
    cache.clear();
    layout.compose(chapter,view.format,view.section,book.get(),root);
    view.fontReady = layout.fontReady();
    resume();
    if (picker) typesetting();
}

// The same small stroke may fall anywhere in a five-dot cell. Integrate
// the whole cell, then dither the ink density to preserve visible lines.
void MiniPage::reduce(const Sheet& sheet) {
    static constexpr int threshold[2][2]={{3,10},{14,6}};
    ink.assign(height*stride,0);
    for (int y=0;y<height;++y) {
        for (int x=0;x<width;++x) {
            int coverage=0;
            auto p=sheet.ink.data()+5*y*Sheet::stride+5*x/8;
            int shift=5*x%8;
            for (int row=0;row<5;++row) {
                auto line=p+row*Sheet::stride;
                unsigned bits=line[0]<<8;
                if (shift>3) bits|=line[1];
                coverage+=std::popcount((bits>>(11-shift))&31u);
            }
            if (coverage>=threshold[y%2][x%2]) ink[y*stride+x/8]|=128>>(x%8);
        }
    }
}

// Preserve the page's aspect ratio and actual line breaks. Count all four
// source dots so a one-pixel shift cannot make a thin stroke disappear.
// Pictures are already halftoned, so distribute their coverage over a cell.
void PageSample::reduce(const Sheet& sheet) {
    static constexpr int dots[]={0,1,1,2};
    static constexpr int threshold[2][2]={{1,3},{4,2}};
    ink.assign(height*stride,0);
    for (int y=0;y<height;++y) {
        auto top=sheet.ink.data()+2*y*Sheet::stride;
        auto bottom=top+Sheet::stride;
        int left=width,right=0;
        for (const auto& image:sheet.pictures) {
            if (2*y>=image.bottom || 2*y+1<image.top) continue;
            left=std::min(left,image.left/2);
            right=std::max(right,(image.right+1)/2);
        }
        for (int x=0;x<width;++x) {
            int shift=6-2*(x%4);
            int coverage=dots[(top[x/4]>>shift)&3]+dots[(bottom[x/4]>>shift)&3];
            if (coverage>=(x>=left && x<right ? threshold[y%2][x%2] : 2))
                ink[y*stride+x/8]|=128>>(x%8);
        }
    }
}

View Library::act(Request request, std::span<const bool> turns) {
    hit = false;
    const auto op = request.op;
    if (op!=Op::ShelfView) view.error.clear();
    if (view.mode==Mode::Shelf && ((op==Op::Collection && view.card) ||
        (view.index.active && op!=Op::Read && op!=Op::Shelf))) {
        collect(request);
        return view;
    }
    if (view.mode==Mode::Illustration && (op==Op::Next || op==Op::Previous)) resume();
    size_t arg = request.index;
    // Inspecting a distant page must not move the bookmark or displace
    // the prepared turns on either side of the reader's actual position.
    if ((op==Op::Inspect || op==Op::Minis) && (view.mode==Mode::Reading || view.mode==Mode::Menu) &&
        arg<layout.pages.size()) {
        if (view.mode==Mode::Menu) display(view.page);
        auto sample=std::make_shared<PageSample>();
        sample->page=arg;
        sample->marked=marked(view.section,arg,layout);
        for (auto& line:layout.pages[arg].lines) {
            auto& b=chapter.blocks[line.block];
            if (!b.media.empty()) { sample->illustrated=true; continue; }
            auto& excerpt=sample->text;
            if (excerpt.size()>=1024) continue;
            if (!excerpt.empty() && (line.first==0 || b.text[line.first-1]==' ')) excerpt+=' ';
            excerpt.append(b.text,line.first,line.end-line.first);
        }
        try {
            auto render=[&](size_t index,auto& image) {
                auto found=cache.find(index);
                auto sheet=found==cache.end() ? layout.render(*book,chapter,index) : found->second.sheet;
                if (sheet) image.reduce(*sheet);
            };
            if (op==Op::Minis) {
                auto first=PageSample::first(arg);
                auto end=std::min(first+PageSample::group,layout.pages.size());
                sample->minis.resize(end-first);
                // Only one uncached full page is needed at a time.
                Miniatures store(root,*book,view.format,layout.fullPage,hits);
                for (size_t i=first;i<end;++i) {
                    auto& image=sample->minis[i-first];
                    if (store.find(Miniatures::Page,i,image,view.section)) continue;
                    render(i,image);
                    if (view.fontReady) store.save(Miniatures::Page,i,image,view.section);
                }
            } else render(arg,*sample);
        } catch (const std::bad_alloc&) {
            // The composed text still makes a usable preview under memory pressure.
            sample->minis.clear();
        }
        auto result=view;
        result.sample=std::move(sample);
        return result;
    }
    if (view.mode==Mode::Contents && (op==Op::Pictures || op==Op::Explore || op==Op::Up ||
        (view.spread!=Spread::Chapters && (op==Op::Select || op==Op::Previous || op==Op::Next ||
         op==Op::ReadHere || op==Op::Keep)))) {
        try {
            browse(request);
        } catch (const std::bad_alloc&) {
            explorer={};
            move(recent.front().at);
            view.error="Not enough memory for previews";
        }
        return view;
    }
    if (op==Op::ShelfView && view.mode==Mode::Shelf) {
        view.icons=arg==1;
    } else if (op == Op::Sample) {
        open(sample);
    } else if (op == Op::Shelf || op == Op::Parent || op == Op::Refresh) {
        if (op == Op::Shelf) {
            if (!focus.image.empty()) {
                recent.front().at=other.at;
                focus={};
            }
            if (collection.filters.active) {
                results(collection.offset);
                return view;
            }
            folder.clear();
        }
        if (op==Op::Refresh) collection={};
        if (op == Op::Parent && !folder.empty()) {
            folder.pop_back();
            folder.resize(folder.rfind('/')+1);
        }
        scan();
    } else if (op == Op::Select && arg < view.rows.size()) {
        auto i = view.offset+arg;
        if (view.mode == Mode::Shelf) {
            auto& entry = entries[i];
            if (entry.folder) {
                folder = entry.path+"/";
                scan();
            } else open(entry.path);
        } else if (view.mode == Mode::Fonts) {
            auto format = view.format;
            format.font = typefaces[i];
            if (format == view.format) typesetting();
            else reflow(format);
        } else if (view.mode == Mode::Contents) follow(book->contents[i].path);
        else if (view.mode == Mode::Marks) {
            auto& marks=recent.front().marks;
            if (view.removingMark) {
                marks.erase(marks.begin()+firstMark+i);
                resume();
                return view;
            }
            auto at=marks[i];
            if (!onPage(at)) rememberPassage();
            move(at);
        }
    } else if (view.mode == Mode::Reading && (op == Op::Next || op == Op::Previous)) {
        bool single = op == Op::Next;
        if (turns.empty()) turns = std::span<const bool>(&single,1);
        // Crossing chapters needs layout to count pages. Only the destination
        // needs a rendered sheet, even when the reader reverses direction.
        size_t page = view.page;
        size_t section = view.section;
        for (bool forward : turns) {
            if (forward && page+1 < layout.pages.size()) ++page;
            else if (!forward && page) --page;
            else {
                size_t next = adjacent(forward);
                if (next == view.sections) continue;
                if (!loadChapter(next)) return view;
                page = forward ? 0 : layout.pages.size()-1;
            }
        }
        if (section != view.section || page != view.page || !view.sheet) display(page);
    } else if ((op == Op::Next && view.next) || (op == Op::Previous && view.previous)) {
        list(view.mode,op == Op::Next ? view.offset+view.perPage() : view.offset-view.perPage());
    } else if (book) {
        if (op==Op::Swap && view.mode==Mode::Reading) swap();
        if (op==Op::Release) {
            if (!focus.image.empty()) move(other.at);
            other={};
            view.held.clear();
            if (view.mode==Mode::Menu) resume();
        }
        if (op == Op::Type) typesetting();
        if (op == Op::Fonts) {
            scanFonts();
            list(Mode::Fonts);
        }
        if (op == Op::Menu) {
            view.mode = Mode::Menu;
            view.previous = view.next = false;
        }
        if (op == Op::Illustration && view.mode == Mode::Reading && view.sheet && arg < view.sheet->pictures.size()) {
            auto image = layout.illustration(*book,view.sheet->pictures[arg].target);
            if (image) {
                view.sheet = std::move(image);
                view.mode = Mode::Illustration;
                view.previous = view.next = false;
            } else view.error = "Image unavailable";
        }
        if (op == Op::Seek && arg<layout.pages.size() &&
            (view.mode==Mode::Reading || view.mode==Mode::Menu)) {
            if (arg!=view.page) rememberPassage();
            display(arg);
        }
        if (op == Op::Read) resume();
        if (op == Op::Contents) {
            list(Mode::Contents,std::string::npos);
        }
        if (op==Op::ContentsView && view.mode==Mode::Contents) {
            if (view.spread==Spread::Pictures) view.pictureGrid=!view.pictureGrid;
            else view.chapterGrid=!view.chapterGrid;
            if (view.chapterGrid && view.spread==Spread::Chapters) chapterOpenings();
        }
        if (op == Op::Marks) list(Mode::Marks);
        if (op == Op::Follow && view.sheet && arg<view.sheet->links.size()) follow(view.sheet->links[arg].target);
        if (op == Op::Return && !history.empty()) {
            auto location = history.back();
            history.pop_back();
            move(location);
        }
        if (op == Op::ToggleMark) {
            auto& marks = recent.front().marks;
            if (view.marked) {
                auto here=[&](Location at){ return onPage(at); };
                auto first=std::find_if(marks.begin(),marks.end(),here);
                if (first==marks.end()) return view;
                if (std::any_of(first+1,marks.end(),here)) {
                    view.removingMark=true;
                    list(Mode::Marks);
                    return view;
                }
                marks.erase(first);
            } else if (marks.size()<maxMarks) {
                marks.push_back(recent.front().at);
                std::sort(marks.begin(),marks.end());
            } else {
                view.error = "All 32 bookmarks are in use";
                return view;
            }
            view.marked = !view.marked;
        }
        auto format = adjusted(view.format,request,false);
        if (format!=view.format) reflow(std::move(format));
    }
    return view;
}
}
