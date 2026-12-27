#include "type.h"
#include FT_SYNTHESIS_H
#include <algorithm>

namespace books {
Fonts::Fonts(const Chapter& chapter, const std::string& choice, Publication* book, const std::string& root)
    : publisher(choice == "Publisher") {
    if (FT_Init_FreeType(&engine)) return;
#ifndef EVENER_PACKED_ASSETS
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
#ifdef EVENER_PACKED_ASSETS
            using namespace evener::assets;
            static const Packed* const files[] = {&Grotesk, &Literata, &Atkinson};
            static_assert(std::size(files)+1 == readingFaces.size());
            const auto& file = *files[id-1];
            selectedData = file.unpack();
            if (selectedData) FT_New_Memory_Face(engine,selectedData.get(),file.size,0,&slot.face);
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
    // Publish a glyph only when all masks are complete. A failed speculative
    // render must leave the next page free to retry under less memory pressure.
    Glyph glyph;
    FT_Face face = index == faces.size() ? nullptr : faces[index].face;
    if (!face || !FT_Get_Char_Index(face,cp)) {
        if (cp < 0x2460) return nullptr;
#ifdef EVENER_PACKED_ASSETS
        // Keep the large fallback out of chapters covered by the selected font.
        if (!triedJapanese && engine) {
            triedJapanese = true;
            const auto& file = evener::assets::Japanese;
            japaneseData = file.unpack();
            if (japaneseData) FT_New_Memory_Face(engine,japaneseData.get(),file.size,0,&japanese);
        }
#endif
        face = japanese;
    }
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
#if FREEINK_DEVICE_EEGO_A4
    if (smooth) glyph.gray.resize(glyph.mask.size());
#endif
    for (unsigned y=0; y<bitmap.rows; ++y)
        for (unsigned x=0; x<bitmap.width; ++x) {
            unsigned bit = y*bitmap.width+x;
            auto coverage = bitmap.buffer[y*bitmap.pitch+x];
            if (coverage>=110) glyph.mask[bit/8] |= 128>>(bit%8);
#if FREEINK_DEVICE_EEGO_A4
            if (smooth && coverage>=48 && coverage<176) glyph.gray[bit/8] |= 128>>(bit%8);
#endif
        }
    if (cache.size() >= 768) return &(overflow = std::move(glyph));
    return &cache.emplace(key,std::move(glyph)).first->second;
}

void paintMask(uint8_t* plane, const uint8_t* mask, int left, int top, int width, int height) {
    const int first = std::max(0,left), right = std::min(Sheet::width,left+width);
    const int bottom = std::min(Sheet::height,top+height);
    if (first >= right) return;
    // A 24-bit row plus up to seven bits of the next row fits in one word.
    // Read only the bytes needed, even at the end of the glyph.
    if (width <= 24 && left >= 0 && left+width <= Sheet::width && top >= 0) {
        const int span = left%8 + width;
        const uint32_t keep = (1u << width)-1;
        uint32_t bits = 0;
        int available = 0;
        for (int y=top; y<bottom; ++y) {
            while (available < width) {
                bits = (bits << 8) | *mask++;
                available += 8;
            }
            available -= width;
            const uint32_t row = ((bits >> available) & keep) << (32-span);
            auto* dst = plane + y*Sheet::stride + left/8;
            dst[0] |= row >> 24;
            if (span > 8) dst[1] |= row >> 16;
            if (span > 16) dst[2] |= row >> 8;
            if (span > 24) dst[3] |= row;
        }
        return;
    }
    for (int y=std::max(0,top); y<bottom; ++y) {
        // Glyph rows are packed continuously. Align the next source bits
        // to each sheet byte without reading past the final partial byte.
        unsigned bit = unsigned(y-top)*width + (first-left);
        auto* dst = plane + y*Sheet::stride + first/8;
        for (int x=first; x<right;) {
            const int pad = x%8, count = std::min(8-pad,right-x);
            const auto* src = mask + bit/8;
            const int shift = bit%8;
            uint8_t bits = src[0] << shift;
            if (shift+count > 8) bits |= src[1] >> (8-shift);
            *dst++ |= (bits & (0xff << (8-count))) >> pad;
            bit += count;
            x += count;
        }
    }
}

void Glyph::paint(Sheet& page, int x, int baseline) const {
    paintMask(page.ink.data(),mask.data(),x+left,baseline-top,width,height);
#if FREEINK_DEVICE_EEGO_A4
    if (!gray.empty()) paintMask(page.gray.data(),gray.data(),x+left,baseline-top,width,height);
#endif
}
}
