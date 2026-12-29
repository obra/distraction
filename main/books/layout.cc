#include "layout.h"
#include "type.h"
#include "typefaces.h"
#ifndef EVENER_PACKED_ASSETS
#include "generated/body/font.h"
#endif
#include "images.h"
#include <cstdlib>
#include <algorithm>
#include <array>

namespace books {
namespace {
using namespace evener;
using namespace plus_font;
#if FREEINK_DEVICE_EEGO_A4
constexpr int bottomInset = 90;
constexpr int illustrationHeight = 200;
constexpr int headingLeading = 50, spacing = 5;
#else
constexpr int bottomInset = 76;
constexpr int illustrationHeight = 255;
constexpr int headingLeading = 62, spacing = 6;
#endif
constexpr int headingGap = 14;

const Font& face(const Block& b, size_t offset, int em, bool edge = false, bool dark = false) {
#if FREEINK_DEVICE_EEGO_A4
    auto serif = edge ? (dark ? DarkSerif : EdgeSerif) : Serif;
    auto title = edge ? (dark ? DarkTitle : EdgeTitle) : Title;
    auto mono = edge ? (dark ? DarkMono : EdgeMono) : Mono;
    auto label = edge ? (dark ? DarkLabel : EdgeLabel) : Label;
#else
    (void)edge;
    (void)dark;
    auto serif = Serif;
    auto title = Title;
    auto mono = Mono;
    auto label = Label;
#endif
    if (!b.baseline.empty() && b.baseline[offset]) return label();
    const int mark = b.marks.empty() ? 0 : b.marks[offset];
    if (b.style == Style::Heading) return em > Title().spec().pixels ? serif(em,true,false) : title();
    if (mark & Code) return mono();
    return serif(em, b.style == Style::Subheading || (mark & Strong),
                 b.style == Style::Quote || b.style == Style::Caption || (mark & Emphasis));
}

size_t after(const std::string& s, size_t pos) {
    ++pos;
    while (pos < s.size() && (s[pos]&0xc0) == 0x80) ++pos;
    return pos;
}

const Font& fallback(const Font& primary) {
#ifdef EVENER_PACKED_ASSETS
    // A missing card must retain the primary face’s replacement glyph.
    const auto& other = BodyFont();
#else
    static const auto other = [] {
        Font font;
        font.Open(plus_font_data, plus_font_data_size);
        return font;
    }();
#endif
    return other.valid() ? other : primary;
}

// The chapter pass measures each ASCII glyph once per face. Layout keeps
// source offsets so a user can change type size and retain the same passage.
class Widths {
    struct Table {
        const Font* font = nullptr;
        std::array<int, 128> width{};
    };
    std::array<Table, 12> tables{};
    Table* current = nullptr;
public:
    int operator()(const Font& font, const char* text, size_t n) {
        auto c = static_cast<unsigned char>(*text);
        if (n != 1 || c >= 128) {
            auto m = MeasureText(font, text, n);
            return m.missing_glyphs ? MeasureText(fallback(font), text, n).width : m.width;
        }
        if (!current || current->font != &font) {
            for (auto& t : tables) if (!t.font || t.font == &font) {
                current = &t;
                t.font = &font;
                break;
            }
        }
        auto& w = current->width[c];
        if (!w) w = MeasureText(font, text, 1).width;
        return w;
    }
};

int drawGlyph(const Font& font, const Surface1bpp& surface, const char* text, size_t length,
              int x, int baseline) {
    plus_font::Glyph glyph;
    if (length == 1 && *text >= ' ' && *text <= '~' && font.Find(*text,&glyph)) {
        paintMask(surface.data,glyph.bitmap,x+glyph.x_offset,baseline+glyph.y_offset,glyph.width,glyph.height);
        return x+glyph.advance;
    }
    return DrawText(font,surface,text,length,x,baseline).end_x;
}

void dot(Sheet& page, int x, int y) {
    if (x<0 || y<0 || x>=Sheet::width || y>=Sheet::height) return;
    page.ink[y*Sheet::stride + x/8] |= 128 >> (x%8);
}

bool halftone(const uint8_t* image,int sourceWidth,int sourceHeight,int w,int h,bool (*stop)(),auto paint) {
    // Serpentine error diffusion preserves fine lines and gradients without
    // a periodic screen pattern. Keep all error inside the illustration.
    std::vector<int> row(w+2), next(w+2);
    for (int j=0; j<h; ++j) {
        if (stop && stop()) return false;
        int step = j%2 ? -1 : 1;
        auto* scan = image + (j*sourceHeight/h)*sourceWidth;
        for (int i=step == 1 ? 1 : w; i>=1 && i<=w; i+=step) {
            int value = std::clamp(scan[(i-1)*sourceWidth/w] + row[i]/16, 0, 255);
            if (value<128) {
                paint(i-1,j);
            }
            int error = value < 128 ? value : value-255;
            row[i+step] += 7*error;
            next[i-step] += 3*error;
            next[i] += 5*error;
            next[i+step] += error;
        }
        row.swap(next);
        std::fill(next.begin(),next.end(),0);
    }
    return true;
}

bool illustrate(Sheet& page, Publication& book, const std::string& path, int y, int width, int height,
                bool enlarge = false, bool (*stop)() = nullptr) {
#if FREEINK_DEVICE_EEGO_A4
    Picture picture;
    try {
        picture.key=book.pictureKey(path,width,height,enlarge);
        if (book.pictures.find(picture,width,height)) {
            int left=(Sheet::width-picture.width)/2, top=y+(height-picture.height)/2;
            if (top>=0 && top+picture.height<=Sheet::height) {
                page.pictures.push_back({left,top,left+picture.width,top+picture.height,path});
                auto* dst=page.ink.data()+top*Sheet::stride;
                for (auto byte:picture.ink) *dst++ |= byte;
                return true;
            }
        }
    } catch (const std::bad_alloc&) {
        picture={};
    }
#endif
    int w = width, h = height;
    std::unique_ptr<uint8_t,decltype(&free)> image(nullptr,free);
    if (stop) {
        auto data=book.member(path);
        image.reset(book_image(reinterpret_cast<const uint8_t*>(data.data()),data.size(),&w,&h,stop));
    } else image.reset(book.thumbnail(path,w,h));
    if (!image) return false;
    const int sourceWidth = w, sourceHeight = h;
    if (enlarge && w < width && h < height) {
        w = std::min(width,sourceWidth*height/sourceHeight);
        h = std::min(height,sourceHeight*width/sourceWidth);
    }
    const int left = (Sheet::width-w)/2, top = y+(height-h)/2;
    page.pictures.push_back({left,top,left+w,top+h,path});
#if FREEINK_DEVICE_EEGO_A4
    // Only collect the image dots, never text or controls on the same rows.
    if (picture.key!=Picture::Key{} && w>0 && h>0 && left>=0 && w<=Sheet::width && h<=Sheet::height) {
        try {
            picture.width=w;
            picture.height=h;
            picture.ink.assign(h*Sheet::stride,0);
        } catch (const std::bad_alloc&) {
            picture={};
        }
    }
#endif

    if (!halftone(image.get(),sourceWidth,sourceHeight,w,h,stop,[&](int i,int j) {
        int x=left+i;
        dot(page,x,top+j);
#if FREEINK_DEVICE_EEGO_A4
        if (!picture.ink.empty()) picture.ink[j*Sheet::stride+x/8] |= 128>>(x%8);
#endif
    })) return false;
#if FREEINK_DEVICE_EEGO_A4
    if (!picture.ink.empty()) book.pictures.queue(std::move(picture));
#endif
    return true;
}
}

// Prepare just the visible label on the book worker. List and Covers share
// the masks, and the large supplement can close before the shelf is displayed.
std::shared_ptr<const Lettering> shelfTitle(const std::string& title, std::shared_ptr<Fonts>& faces) {
    constexpr int em = sizes[3];
    if (!MeasureText(Sans(em,true),title.data(),title.size()).missing_glyphs) return {};
    try {
        if (!faces) faces = std::make_shared<Fonts>(Chapter{},"Grotesk",nullptr,"");
        Block label;
        label.text = title;
        label.style = Style::Subheading;
        auto letters = std::make_shared<Lettering>();
        int width = 0;
        for (size_t at=0; at<title.size() && width<Sheet::width; ) {
            size_t next = after(title,at);
            auto glyph = faces->lookup(label,at,next-at,em);
            if (!glyph) return {};
            letters->push_back(*glyph);
            width += glyph->advance;
            at = next;
        }
        return letters;
    } catch (const std::bad_alloc&) {
        return {};
    }
}

// Typeset an explicitly marked title leaf with the book renderer. Crop
// around the centered text before reducing it to the size of the jacket.
static bool titleLeaf(Publication& book,const Jacket& source,Cover& cover,bool (*stop)()) {
    Chapter leaf;
    auto line=[&](const std::string& text,Style style) {
        auto& block=leaf.blocks.emplace_back();
        block.text=text;
        block.style=style;
        block.align=Align::Center;
    };
    auto split=source.title.find(' ',source.title.size()/3);
    if (split!=std::string::npos && split && split+1<source.title.size()) {
        line(source.title.substr(0,split),Style::Subheading);
        line(source.title.substr(split+1),Style::Subheading);
    } else line(source.title,Style::Subheading);
    if (!source.author.empty()) line(source.author,Style::Caption);
    Layout layout;
    layout.compose(leaf,{.size=4,.margin=2,.justified=false,.indent=0});
    if (layout.pages.empty() || layout.pages.front().lines.empty()) return false;
    auto& lines=layout.pages.front().lines;
    int margin=Sheet::width/2;
    for (auto& row:lines) {
        margin=std::min(margin,row.x-6);
        if (leaf.blocks[row.block].style==Style::Caption) row.y+=headingLeading;
    }
    auto sheet=layout.render(book,leaf,0,stop);
    if (!sheet) return false;
    int h=cover.rows,w=cover.width;
    int stride=(w+7)/8;
    auto dot=[&](int x,int y) { cover.ink[y*stride+x/8]|=128>>(x%8); };
    int top=std::max(0,lines.front().y-headingLeading);
    int bottom=std::min(Sheet::height,lines.back().y+headingGap);
    margin=std::max(0,margin);
    int span=Sheet::width-2*margin;
    int scale=std::max((span+w-13)/(w-12),(bottom-top+h/2-1)/(h/2));
    int left=(w-span/scale)/2;
    int start=(h-(bottom-top)/scale)/2;
    for (int y=0;y<(bottom-top)/scale;++y) {
        if (stop && stop()) return false;
        for (int x=0;x<span/scale;++x) {
            int count=0;
            for (int j=top+y*scale;j<top+(y+1)*scale;++j)
                for (int i=margin+x*scale;i<margin+(x+1)*scale;++i)
                    if (sheet->ink[j*Sheet::stride+i/8]&(128>>(i%8))) ++count;
            if (4*count>=scale*scale) dot(left+x,start+y);
        }
    }
    for (int x=w/10;x<w-w/10;++x) {
        for (int y:{h/8,h/8+1,h/8+4}) {
            dot(x,y);
            dot(x,h-1-y);
        }
    }
    return true;
}

// A dark scan can lose its lettering at shelf size. Stretch only a
// narrow tonal range, ignoring isolated specks at either extreme.
static void scanContrast(uint8_t* gray,int count) {
    std::array<int,256> levels{};
    for (int i=0;i<count;++i) ++levels[gray[i]];
    int low=0, high=255;
    for (int n=count/100;levels[low]<=n;++low) n-=levels[low];
    for (int n=count/100;levels[high]<=n;--high) n-=levels[high];
    int range=high-low;
    if (range<32 || range>=128) return;
    for (int i=0;i<count;++i)
        gray[i]=std::clamp((gray[i]-low)*255/range,0,255);
}

std::shared_ptr<const Cover> Cover::read(Publication& book,const Jacket& source,bool solo,bool (*stop)()) {
    if (source.empty() || (stop && stop())) return {};
    try {
        auto cover=std::make_shared<Cover>();
        auto prepare=[&](int w,int h) {
            cover->width=w;
            cover->rows=h;
            cover->ink.assign(h*((w+7)/8),0);
        };
        int w=solo ? soloHeight*4/5 : maxWidth,h=solo ? soloHeight : height;
        if (!source.title.empty()) {
            prepare(h*2/3,h);
            if (!titleLeaf(book,source,*cover,stop)) return {};
            return cover;
        }
        bool grid=source.images.size()==4;
        if (grid) {
            prepare(h*2/3,h);
            w=(cover->width-2)/2;
            h=(h-2)/2;
        }
        for (size_t i=0;i<source.images.size();++i) {
            int iw=w,ih=h;
            std::unique_ptr<uint8_t,decltype(&free)> image(
                book.thumbnail(source.images[i],iw,ih,stop),free);
            if (!image) return {};
            if (book.cover.empty() && !book.spine.front().raster) {
                if (iw>ih || ih<72) return {};
                scanContrast(image.get(),iw*ih);
            }
            if (!grid) prepare(iw,ih);
            int left=grid ? int(i%2)*(w+2)+(w-iw)/2 : 0;
            int top=grid ? int(i/2)*(h+2)+(h-ih)/2 : 0;
            int stride=(cover->width+7)/8;
            if (!halftone(image.get(),iw,ih,iw,ih,stop,[&](int x,int y) {
                cover->ink[(top+y)*stride+(left+x)/8]|=128>>((left+x)%8);
            })) return {};
        }
        return cover;
    } catch (const std::bad_alloc&) {
        return {};
    }
}

std::shared_ptr<Sheet> Layout::illustration(Publication& book, const std::string& path,int inset) const {
    auto image = std::make_shared<Sheet>();
    if (!illustrate(*image,book,path,inset,Sheet::width-32,Sheet::height-2*inset,true)) return {};
    return image;
}

Layout Layout::nextSection() const {
    // compose() can reuse the built-in faces, but never chapter geometry.
    Layout next;
    next.fullPage=fullPage;
    next.style=style;
    next.fonts=fonts;
    return next;
}

bool Layout::fontReady() const { return fonts && fonts->ready; }

void Layout::compose(const Chapter& chapter, Format format, size_t section,
                     Publication* book, const std::string& root, int firstInset, const Location* through) {
    // Built-in faces and their glyphs belong to the chosen type settings.
    // Publisher and card fonts can change between chapters.
    const bool reuse = fonts && fonts->reusable() && style.font==format.font &&
#if FREEINK_DEVICE_EEGO_A4
                       style.darkText==format.darkText &&
#endif
                       style.smooth==format.smooth && (format.font.empty() || faceIndex(format.font));
    if (!reuse) {
        fonts.reset();
        fonts = std::make_shared<Fonts>(chapter,format.font,book,root);
        fonts->smooth = format.smooth;
#if FREEINK_DEVICE_EEGO_A4
        fonts->darkText = format.darkText;
#endif
    }
    pages.clear();
    style = format;
    Widths widths;
    const int top = contentTop(fullPage,style.verticalMargin);
    const int bottom = Sheet::height - (fullPage ? top : bottomInset);
    int y = top + firstInset;
    const int em = style.pixels(), margin = style.sideInset();
    const auto& body = bodyFace(style.font,em,true);
    const int bodyLeading = std::max<int>(body.metrics().line_height,em+spacing*(style.leading+1));
    const int gap = style.paragraph == 2 ? em/2 : style.paragraph*spacing;
    const int indent = style.indent == 2 ? em*3/2 : style.indent*em;
    auto place = [&](Line line) {
        if (pages.empty() || y == top)
            pages.push_back({{section, line.block, line.first}, {}});
        pages.back().lines.push_back(line);
    };
    // A preview needs the final line breaks through the destination page.
    // Allow the following line to pull a stranded line across the boundary.
    auto complete=[&] { return through && pages.size()>1 && pages.back().start>*through; };
    for (size_t i = 0; i < chapter.blocks.size(); ++i) {
        if (complete()) return;
        auto& b = chapter.blocks[i];
        bool heading = b.style == Style::Heading || b.style == Style::Subheading;
        if (b.newPage) y = top;
        if (!b.media.empty()) {
            int height = chapter.blocks.size() == 1 ? bottom-top : illustrationHeight;
            if (y+height > bottom) y = top;
            place({i, 0, 0, margin, y, height, 0});
            y += height+14;
            continue;
        }
        const int leading = b.style == Style::Heading ? headingLeading : bodyLeading;
        const int inset = margin + (b.style == Style::Quote ? 32 : 0);
        // Publishers often set left alignment on the entire body. Keep
        // display text and poetry positioned, but let the reader set prose.
        const bool bodyText=b.style==Style::Body && (b.align==Align::Default || b.align==Align::Left);
        const bool prose=bodyText && i && chapter.blocks[i-1].style==Style::Body &&
                         chapter.blocks[i-1].media.empty();
        if (y > top && b.style != Style::Verse)
            y += heading ? 22 : b.style == Style::Body ? gap : 6;
        if (y + (heading ? 3 : 2)*leading > bottom) y = top;
        size_t beforeHeading = 0;
        if (heading && y > top && !pages.empty() && i+1 < chapter.blocks.size()) {
            const auto& next = chapter.blocks[i+1];
            if (next.style == Style::Body && next.media.empty() && !next.newPage)
                beforeHeading = pages.back().lines.size();
        }
        for (size_t start = 0; start < b.text.size();) {
            if (complete()) return;
            // A wrapped title needs room for the same two opening lines as
            // the paragraph below it. Restart it at most once on a fresh page.
            if (beforeHeading && y+leading+headingGap+gap+2*bodyLeading > bottom) {
                pages.back().lines.resize(beforeHeading);
                beforeHeading = 0;
                start = 0;
                y = top;
            }
            if (y+leading > bottom) y = top;
            int x = inset;
            if (!start && prose) x += indent;
            if (start && b.style == Style::List) x += em;
            const int room = Sheet::width-inset-x;
            int used = 0, spaces = 0, fit = 0, fitSpaces = 0;
            bool hyphen = false, eastAsian = false, opening = false;
            size_t end = start, cut = start;
            while (end < b.text.size()) {
                auto next = after(b.text, end);
                auto token = std::string_view(b.text).substr(end,next-end);
                if (token == "\u00ad") {
                    if (style.hyphens && used) {
                        int width = widths(face(b,end,em),"-",1);
                        if (used+width<=room) {
                            cut = next;
                            fit = used+width;
                            fitSpaces = spaces;
                            hyphen = true;
                        }
                    }
                    end = next;
                    continue;
                }
                // Permit breaks between ideographs and kana, keeping opening
                // and closing punctuation attached to their neighbours.
                bool wide = token.size() == 3 && uint8_t(token.front()) >= 0xe3;
                bool closing = wide && std::string_view("、。）」』】！？：；，．･").find(token) != token.npos;
                if (token == " " || ((wide || eastAsian) && !closing && !opening)) {
                    cut = end;
                    fit = used;
                    fitSpaces = spaces;
                    hyphen = false;
                }
                opening = wide && std::string_view("（「『【").find(token) != token.npos;
                eastAsian = wide;
                if (token == " ") ++spaces;
                const auto& font = face(b,end,em);
                auto* glyph = fonts->lookup(b,end,next-end,font.spec().pixels);
                int w = glyph ? glyph->advance : widths(font,b.text.data()+end,next-end);
                if (used+w > room && end != start) break;
                used += w;
                end = next;
            }
            int extra = 0;
            if (end < b.text.size() && cut > start) {
                end = cut;
                used = fit;
                spaces = fitSpaces;
                if (style.justified && spaces && room-used <= spaces*em/3 &&
                    (bodyText || (b.align==Align::Default && b.style==Style::Quote)))
                    extra = room-used;
            }
            if (b.align == Align::Right) x += room-used;
            if (b.align == Align::Center || (b.align == Align::Default &&
                (b.style == Style::Heading || b.style == Style::Caption))) x += (room-used)/2;
            // When one line would be stranded at the top, bring a second
            // line over from the same paragraph without changing its anchor.
            if (y == top && start && end == b.text.size() && !pages.empty()) {
                auto& prior = pages.back().lines;
                if (prior.size() >= 3 && prior[prior.size()-3].block == i) {
                    auto carry = prior.back();
                    prior.pop_back();
                    carry.y = top+leading-12;
                    place(carry);
                    y += leading;
                }
            }
            place({i, start, end, x, y+leading-12, extra, spaces,
                   hyphen && end == cut && end < b.text.size()});
            y += leading;
            start = end;
            if (b.style != Style::Verse)
                while (start < b.text.size() && b.text[start] == ' ') ++start;
        }
        if (heading) y += headingGap;
    }
}

std::shared_ptr<Sheet> Layout::specimen(Publication& book) const {
    Chapter sample;
    for (auto text : {"The light on the water", "turned the rails to silver."}) {
        auto& block = sample.blocks.emplace_back();
        block.text = text;
        block.marks.assign(block.text.size(),0x10);
        block.align = Align::Center;
    }
    Layout preview;
    preview.style = style;
    preview.fonts = fonts;
    const int em = style.pixels(), leading = em+spacing*(style.leading+1);
    Page page{};
    for (size_t i=0; i<sample.blocks.size(); ++i) {
        auto& b = sample.blocks[i];
        int width = 0;
        Widths widths;
        for (size_t j=0; j<b.text.size(); ++j) {
            auto glyph = fonts->lookup(b,j,1,em);
            width += glyph ? glyph->advance : widths(face(b,j,em),b.text.data()+j,1);
        }
        page.lines.push_back({i,0,b.text.size(),std::max(0,(Sheet::width-width)/2),Sheet::height-136+int(i)*leading,0,0});
    }
    preview.pages.push_back(std::move(page));
    return preview.render(book,sample,0);
}

size_t Layout::pageAt(Location location) const {
    auto found = std::upper_bound(pages.begin(), pages.end(), location,
        [](Location l, const Page& p) { return l < p.start; });
    return found == pages.begin() ? 0 : size_t(found-pages.begin()-1);
}

std::shared_ptr<Sheet> Layout::render(Publication& book, const Chapter& chapter, size_t page,
                                      bool (*stop)()) const {
    auto sheet = std::make_shared<Sheet>();
    if (page >= pages.size()) return sheet;
    const int em = style.pixels();
    Surface1bpp surface{sheet->ink.data(), sheet->ink.size(), Sheet::width, Sheet::height, Sheet::stride, true};
#if FREEINK_DEVICE_EEGO_A4
    if (style.smooth) sheet->gray.resize(sheet->ink.size());
    Surface1bpp edges{sheet->gray.data(), sheet->gray.size(), Sheet::width, Sheet::height, Sheet::stride, true};
#endif
    for (auto& line : pages[page].lines) {
        auto& b = chapter.blocks[line.block];
        if (!b.media.empty()) continue;
        int x = line.x, spaces = 0;
        // Tight leading can leave less than an em above the first baseline.
        int top = fullPage ? std::max(line.y-em,contentTop(true,style.verticalMargin)) : line.y-em;
        if (b.style == Style::Quote)
            for (int y = top; y <= line.y+7; ++y)
                for (int j = 0; j < 3; ++j) dot(*sheet, style.sideInset()+j, y);
        for (size_t start = line.first; start < line.end;) {
            const auto& font = face(b, start, em);
            const char* text = b.text.data()+start;
            size_t end = after(b.text, start);
            if (std::string_view(text,end-start) == "\u00ad") {
                start = end;
                continue;
            }
            bool linked = !b.marks.empty() && (b.marks[start]&Reference);
            int left = x;
            int shift = b.baseline.empty() ? 0 : b.baseline[start];
            int baseline = line.y - (shift > 0 ? em/3 : shift < 0 ? -6 : 0);
            if (auto* glyph = fonts->lookup(b,start,end-start,font.spec().pixels)) {
                glyph->paint(*sheet,x,baseline);
                x += glyph->advance;
            } else {
                // Avoid unpacking the large bitmap fallback for glyphs the
                // selected FreeType face or Japanese supplement already drew.
                auto* run = &font;
                if (end > start+1 && MeasureText(font, text, end-start).missing_glyphs) run = &fallback(font);
#if FREEINK_DEVICE_EEGO_A4
                if (style.smooth && run==&font) drawGlyph(face(b,start,em,true,style.darkText),edges,text,end-start,x,baseline);
#endif
                x = drawGlyph(*run, surface, text, end-start, x, baseline);
            }
            if (*text == ' ' && line.extra) {
                x += ((spaces+1)*line.extra/line.spaces) - (spaces*line.extra/line.spaces);
                ++spaces;
            }
            if (linked) {
                for (int j = left; j < x; ++j) dot(*sheet, j, line.y+6);
                for (auto& link : chapter.links) {
                    if (link.block != line.block || start < link.first || start >= link.end) continue;
                    auto& links = sheet->links;
                    if (!links.empty() && links.back().target == link.target && links.back().bottom == line.y+12)
                        links.back().right = x;
                    else links.push_back({left, top, x, line.y+12, link.target});
                    break;
                }
            }
            start = end;
        }
        if (line.hyphen) {
            DrawText(face(b,line.end-1,em),surface,"-",1,x,line.y);
#if FREEINK_DEVICE_EEGO_A4
            if (style.smooth) DrawText(face(b,line.end-1,em,true,style.darkText),edges,"-",1,x,line.y);
#endif
        }
    }
    // Extend strokes one pixel to the right before painting illustrations.
    // This keeps the original advances and emphasis in every typeface.
    if (style.heavier) {
        for (int y=0; y<Sheet::height; ++y) {
            auto* row = sheet->ink.data()+y*Sheet::stride;
            int carry = 0;
#if FREEINK_DEVICE_EEGO_A4
            int grayCarry = 0;
#endif
            for (int i=0; i<Sheet::stride; ++i) {
                int bits = row[i];
#if FREEINK_DEVICE_EEGO_A4
                if (style.smooth) {
                    // Expand the coverage one pixel. Solid ink wins wherever
                    // a neighboring gray edge overlaps a stroke.
                    auto& gray = sheet->gray[y*Sheet::stride+i];
                    int solid = bits & ~gray;
                    int prior = gray;
                    gray = (gray | (gray>>1) | grayCarry) & ~(solid | (solid>>1) | (carry & ~grayCarry));
                    grayCarry = (prior&1)<<7;
                }
#endif
                row[i] |= (bits>>1) | carry;
                carry = (bits&1)<<7;
            }
        }
    }
    for (auto& line : pages[page].lines) {
        auto& b = chapter.blocks[line.block];
        if (b.media.empty()) continue;
        if (stop && stop()) return {};
        if (!illustrate(*sheet, book, b.media, line.y, Sheet::width-2*line.x, line.extra,false,stop)) {
            // An incomplete speculative picture cannot become a cached alt label.
            if (stop) return {};
            std::string alt = b.text.empty() ? "Illustration unavailable" : b.text;
            DrawText(Label(), surface, alt.data(), alt.size(), line.x, line.y+line.extra/2);
        }
    }
    return sheet;
}
}
