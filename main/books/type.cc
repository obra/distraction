#include "type.h"
#include FT_SYNTHESIS_H
#include <algorithm>

#ifdef ESP_PLATFORM
extern const unsigned char jpStart[] asm("_binary_Japanese_ttf_start");
extern const unsigned char jpEnd[] asm("_binary_Japanese_ttf_end");
extern const unsigned char sansStart[] asm("_binary_Grotesk_ttf_start");
extern const unsigned char sansEnd[] asm("_binary_Grotesk_ttf_end");
extern const unsigned char literataStart[] asm("_binary_Literata_ttf_start");
extern const unsigned char literataEnd[] asm("_binary_Literata_ttf_end");
extern const unsigned char atkinsonStart[] asm("_binary_Atkinson_ttf_start");
extern const unsigned char atkinsonEnd[] asm("_binary_Atkinson_ttf_end");
#endif

namespace books {
Fonts::Fonts(const Chapter& chapter, const std::string& choice, Publication* book, const std::string& root)
    : publisher(choice == "Publisher") {
    if (FT_Init_FreeType(&engine)) return;
#ifdef ESP_PLATFORM
    FT_New_Memory_Face(engine,jpStart,jpEnd-jpStart,0,&japanese);
#else
    FT_New_Face(engine,"fonts/Japanese.ttf",0,&japanese);
#endif
    if (choice.empty()) {
        ready = true;
        return;
    }
    if (publisher && book) {
        // Keep the memory backing each face stationary until FT_Done_Face.
        faces.reserve(chapter.fonts.size());
        size_t budget = 3584*1024;
        for (auto& request : chapter.fonts) {
            auto& slot = faces.emplace_back();
            slot.data = book->member(request.path,std::min<size_t>(budget,2560*1024));
            if (slot.data.empty() || FT_New_Memory_Face(engine,
                reinterpret_cast<const FT_Byte*>(slot.data.data()),slot.data.size(),0,&slot.face)) {
                faces.pop_back();
                continue;
            }
            budget -= slot.data.size();
            slot.style = request.style;
            slot.family = std::find_if(chapter.fonts.begin(),chapter.fonts.end(),[&](const auto& other) {
                return request.family == other.family;
            })-chapter.fonts.begin()+1;
            if (faces.size() == 8) break;
        }
    } else if (!publisher) {
        auto& slot = faces.emplace_back();
        if (auto id = faceIndex(choice)) {
#ifdef ESP_PLATFORM
            static const struct { const unsigned char* start; const unsigned char* end; } files[] = {
                {sansStart,sansEnd}, {literataStart,literataEnd}, {atkinsonStart,atkinsonEnd}
            };
            static_assert(std::size(files)+1 == readingFaces.size());
            auto file = files[id-1];
            FT_New_Memory_Face(engine,file.start,file.end-file.start,0,&slot.face);
#else
            FT_New_Face(engine,("fonts/"+std::string(readingFaces[id])+".ttf").c_str(),0,&slot.face);
#endif
        } else if (!root.empty() && choice.front() != '.' && choice.find_first_of("/\\:") == choice.npos) {
            FT_New_Face(engine,(root+"/Fonts/"+choice).c_str(),0,&slot.face);
        }
        if (!slot.face) faces.clear();
    }
    ready = !faces.empty();
}

Fonts::~Fonts() {
    cache.clear();
    for (auto& slot : faces) FT_Done_Face(slot.face);
    if (japanese) FT_Done_Face(japanese);
    if (engine) FT_Done_FreeType(engine);
}

const Glyph* Fonts::lookup(const Block& b, size_t offset, size_t length, int pixels) {
    unsigned marks = b.marks.empty() ? 0 : uint8_t(b.marks[offset]);
    const unsigned family = marks>>4;
    if (length == 1 && faces.empty()) return nullptr;
    unsigned cp = uint8_t(b.text[offset]);
    if (length > 1) {
        if (length > 4) return nullptr;
        cp &= 127 >> length;
        for (size_t i=1; i<length; ++i) cp = (cp<<6) | (b.text[offset+i]&63);
    }
    if (b.style == Style::Heading || b.style == Style::Subheading) marks |= Strong;
    if (b.style == Style::Quote || b.style == Style::Caption) marks |= Emphasis;
    unsigned style = marks & (Strong|Emphasis);
    size_t index = faces.size();
    if (!(marks & Code) || (publisher && family)) {
        for (size_t i=0; i<faces.size(); ++i) {
            auto& face = faces[i];
            if (publisher && family != face.family) continue;
            if (index == faces.size() || !face.style) index = i;
            if (face.style == style) { index = i; break; }
        }
    }
    if (index == faces.size() && cp < 0x2460) return nullptr;
    const uint64_t key = (uint64_t(index)<<40) | (uint64_t(style)<<32) | (pixels<<24) | cp;
    auto it = cache.find(key);
    if (it != cache.end()) return it->second.advance ? &it->second : nullptr;
    if (cache.size() >= 768) cache.clear();
    auto& glyph = cache[key];
    FT_Face face = index == faces.size() ? nullptr : faces[index].face;
    if (!face || !FT_Get_Char_Index(face,cp)) face = cp >= 0x2460 ? japanese : nullptr;
    if (!face || !FT_Get_Char_Index(face,cp) || FT_Set_Pixel_Sizes(face,0,pixels) ||
        FT_Load_Char(face,cp,FT_LOAD_NO_BITMAP|FT_LOAD_NO_HINTING)) return nullptr;
    auto slot = face->glyph;
    if (style & Strong && !(face->style_flags & FT_STYLE_FLAG_BOLD)) FT_GlyphSlot_Embolden(slot);
    if (style & Emphasis && !(face->style_flags & FT_STYLE_FLAG_ITALIC)) FT_GlyphSlot_Oblique(slot);
    if (slot->advance.x <= 0 || slot->advance.x > 2*pixels*64 ||
        slot->metrics.width > 3*pixels*64 || slot->metrics.height > 3*pixels*64 ||
        FT_Render_Glyph(slot,FT_RENDER_MODE_NORMAL)) return nullptr;
    const auto& bitmap = slot->bitmap;
    if (bitmap.pixel_mode != FT_PIXEL_MODE_GRAY || bitmap.width > 144 || bitmap.rows > 144) return nullptr;
    glyph.advance = (slot->advance.x+32)/64;
    glyph.left = slot->bitmap_left;
    glyph.top = slot->bitmap_top;
    glyph.width = bitmap.width;
    glyph.height = bitmap.rows;
    glyph.mask.resize((bitmap.width*bitmap.rows+7)/8);
    for (unsigned y=0; y<bitmap.rows; ++y)
        for (unsigned x=0; x<bitmap.width; ++x) {
            unsigned bit = y*bitmap.width+x;
            if (bitmap.buffer[y*bitmap.pitch+x]>=110) glyph.mask[bit/8] |= 128>>(bit%8);
        }
    return &glyph;
}

void Glyph::paint(Sheet& page, int x, int baseline) const {
    for (int row=0; row<height; ++row) {
        int y = baseline-top+row;
        if (y<0 || y>=Sheet::height) continue;
        for (int col=0; col<width; ++col) {
            int dx = x+left+col, bit = row*width+col;
            if (dx>=0 && dx<Sheet::width && (mask[bit/8] & (128>>(bit%8))))
                page.ink[y*Sheet::stride+dx/8] |= 128>>(dx%8);
        }
    }
}
}
