#include "books/layout.h"
#include "reading_margins.h"
#include "../trial/japanese.h"
#include "books/zip.h"
#include "screen.h"
#include "typefaces.h"
#include "books/images.h"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <cassert>
#include <chrono>
#include <iostream>

using namespace books;
using Clock = std::chrono::steady_clock;

void checkHeadings() {
    Layout layout;
    for (size_t n=1; n<=30; ++n) {
        Chapter chapter;
        for (size_t i=0; i<n; ++i) {
            auto& verse = chapter.blocks.emplace_back();
            verse.style = Style::Verse;
            verse.text = "The train ran on.";
        }
        auto& title = chapter.blocks.emplace_back();
        title.style = Style::Heading;
        title.text = "The station on the far side of the water";
        chapter.blocks.emplace_back().text = "It was low tide.";
        for (int size : {3,1,4}) {
            layout.compose(chapter,{.size=size,.paragraph=2});
            assert(layout.pageAt({0,n,0}) == layout.pageAt({0,n+1,0}));
        }
    }
}

void checkSizes(Publication& book) {
    Chapter chapter;
    auto& block = chapter.blocks.emplace_back();
    for (int i=0; i<100; ++i) block.text += "One wave follows another. ";
    block.marks.assign(block.text.size(),Reference);
    chapter.links.push_back({0,0,block.text.size(),"#waves"});
    Layout layout;
    size_t previous = 0;
    for (int size : {3,0,1,2,4}) {
        layout.compose(chapter,{.size=size,.leading=2,.margin=2,.heavier=true});
        assert(layout.pages.size() > previous);
        previous = layout.pages.size();
        Location bookmark{0,0,1000};
        const auto& lines = layout.pages[layout.pageAt(bookmark)].lines;
        assert(lines.front().first <= bookmark.byte && lines.back().end >= bookmark.byte);
        auto page = layout.render(book,chapter,0);
        assert(!page->links.empty());
        for (auto& link : page->links)
            assert(link.left >= 64 && link.right <= Sheet::width-64 && link.bottom <= Sheet::height);
    }
}

void checkParagraphs(Publication& book) {
    Chapter prose;
    prose.blocks.emplace_back().text = "The light on the water";
    prose.blocks.emplace_back().text = "turned the rails to silver.";
    Layout layout;
    layout.compose(prose,{});
    auto normal = layout.render(book,prose,0);
    auto lines = layout.pages.front().lines;
    assert(lines[1].x-lines[0].x == 35);
    layout.compose(prose,{.paragraph=0,.indent=0});
    auto tight = layout.pages.front().lines;
    assert(tight[1].x == tight[0].x && tight[1].y < lines[1].y);
    layout.compose(prose,{.paragraph=2,.indent=2});
    auto loose = layout.pages.front().lines;
    assert(loose[1].x-loose[0].x == 35*3/2 && loose[1].y > lines[1].y);
    layout.compose(prose,{.heavier=true});
    auto dark = layout.render(book,prose,0);
    assert(dark->ink != normal->ink);
    for (size_t i=0; i<dark->ink.size(); ++i)
        assert((dark->ink[i] & normal->ink[i]) == normal->ink[i]);
    prose.blocks.back().align=Align::Left;
    for (int i=0;i<12;++i) prose.blocks.back().text+=" along the quiet bay";
    layout.compose(prose,{.indent=2});
    auto& body=layout.pages.front().lines;
    assert(body[1].x-body[0].x==35*3/2);
    assert(std::any_of(body.begin(),body.end(),[](auto& line){ return line.extra>0; }));
    layout.compose(prose,{.justified=false});
    for (auto& line:layout.pages.front().lines) assert(line.extra==0);
    for (auto& block : prose.blocks) block.style = Style::Verse;
    layout.compose(prose,{.paragraph=2,.indent=2});
    auto verse = layout.render(book,prose,0);
    layout.compose(prose,{.paragraph=0,.indent=0});
    assert(verse->ink == layout.render(book,prose,0)->ink);
}

void checkImage(const char* path, std::vector<uint8_t> expected) {
    std::ifstream png(path,std::ios::binary);
    std::vector<uint8_t> pixels(std::istreambuf_iterator<char>(png), {});
    int w = expected.size(), h = 1;
    auto* gray = book_image(pixels.data(),pixels.size(),&w,&h,nullptr);
    assert(gray && w == int(expected.size()) && h == 1);
    assert(std::equal(expected.begin(),expected.end(),gray));
    free(gray);
    assert(!book_image(pixels.data(),pixels.size()-8,&w,&h,nullptr));
    pixels[20] ^= 1;
    assert(!book_image(pixels.data(),pixels.size(),&w,&h,nullptr));
}

static void checkLargePictures() {
    Publication book;
    assert(book.open("build-host/pictures.epub"));
    int w=1001, h=805;
    auto* gray=book.thumbnail("art.jpg",w,h,[] { return false; });
    assert(gray && w==1001 && h==805);
    for (int y=0;y<h;++y) {
        assert(gray[y*w]<5 && gray[y*w+500]<5);
        assert(gray[y*w+501]>250 && gray[y*w+1000]>250);
    }
    free(gray);
    w=125; h=125;
    assert(!book.thumbnail("cut.jpg",w,h));
    static int calls=0;
    assert(!book.thumbnail("art.jpg",w,h,[] { return ++calls==5; }));
    assert(calls==5);
    auto jacket=Cover::read(book,book.jacket(),false,[] { return false; });
    assert(jacket && jacket->ink.front()==255 && jacket->ink.back()==0);

    w=2; h=1;
    assert(!book.thumbnail("cut.png",w,h));
    assert(!book.thumbnail("scan.png",w,h,[] { return true; }));
    gray=book.thumbnail("scan.png",w,h,[] { return false; });
    assert(gray && gray[0]==128 && gray[1]==166);
    free(gray);
}

static void checkOpeningPages() {
    Publication book;
    for (auto name:{"scan","svg"}) {
        assert(book.open(std::string("build-host/")+name+".epub"));
        assert(book.cover.empty());
        auto page=Cover::read(book,book.jacket());
        assert(page && page->width==96 && page->rows==144);
        assert(page->ink.front()==255 && page->ink.back()==0);
    }
    for (auto name:{"chapter","outside"}) {
        assert(book.open(std::string("build-host/")+name+".epub"));
        assert(!Cover::read(book,book.jacket()));
    }
    assert(book.open("build-host/dim.epub"));
    auto dim=Cover::read(book,book.jacket());
    assert(dim && std::count(dim->ink.begin(),dim->ink.end(),0)>int(dim->ink.size()/3));
    int w=96,h=144;
    auto* page=book.thumbnail("dark.png",w,h);
    assert(page && page[0]==12 && page[95]==62);
    free(page);
    assert(book.open("build-host/title.epub"));
    auto title=Cover::read(book,book.jacket());
    assert(title && std::count_if(title->ink.begin(),title->ink.end(),[](auto b){return b!=0;})>50);
    assert(book.open("build-host/collection.epub"));
    auto grid=Cover::read(book,book.jacket());
    assert(grid && grid->rows==Cover::height);
    for (int y:{grid->rows/4,3*grid->rows/4}) {
        for (int i=0;i<8;++i) {
            int x=grid->width*(2*i+1)/16;
            bool ink=grid->ink[y*((grid->width+7)/8)+x/8] & (128>>(x%8));
            assert(ink==(i%4<2));
        }
    }
}

int main(int argc, char** argv) {
    checkOpeningPages();
    checkLargePictures();
    assert(argc >= 2);
    assert(resolve("OPS/Text/ch1.xhtml", "../Parts/two%20words.xhtml#ref") == "OPS/Parts/two words.xhtml#ref");
    assert(resolve("OPS/ch1.xhtml", "#n") == "OPS/ch1.xhtml#n");
    assert(resolve("OPS/ch1.xhtml", "../../escape").empty());
    assert(resolve("OPS/ch1.xhtml", "https://example.org").empty());
    checkImage("build-host/alpha.png",{128,166});
    checkImage("build-host/mono.png",{128,191,64,64,191});
    checkImage("build-host/clear.png",{255,255,255,255,255});
    Publication book;
    assert(book.open(argv[1]));
    assert(book.title == "The Tidal Railway" && !book.author.empty());
    assert(book.spine.size() == 3 && book.contents.size() == 3);
    auto first = book.chapter(0);
    assert(!first.blocks.empty() && first.anchors.count("clock"));
    assert(first.links.size() == 1 && first.links[0].target == "Book/notes.xhtml#tide");
    assert(book.index(first.links[0].target) == 2);
    bool bold = false, italic = false, picture = false;
    for (const auto& block : first.blocks) {
        assert(block.marks.empty() || block.marks.size() == block.text.size());
        for (auto mark : block.marks) {
            bold |= mark & Strong;
            italic |= mark & Emphasis;
        }
        if (!block.media.empty()) {
            auto data = book.member(block.media);
            assert(data.size() > 30);
            picture = true;
        }
        assert(block.text.find("never show") == std::string::npos);
    }
    assert(bold && italic && picture);
    Layout layout;
    layout.compose(first, {});
    assert(layout.pages.size() >= 2);
    auto picturePage = layout.render(book, first, 0);
    assert(picturePage->pictures.size() == 1);
    std::ofstream out("build-host/illustration.pbm", std::ios::binary);
    out << "P4\n684 1216\n";
    out.write(reinterpret_cast<const char*>(picturePage->ink.data()), picturePage->ink.size());
    assert(!layout.render(book, first, layout.pages.size()-1)->links.empty());
    auto location = layout.pages[1].start;
    assert(layout.pageAt(location) == 1);
    layout.compose(first, {.size=2});
    assert(layout.pageAt(location) >= 1);
    assert(!book.open("build-host/no-book.epub"));
    assert(!book.open("build-host/broken.epub"));
    assert(book.open("build-host/poems.epub"));
    assert(!book.cover.empty() && book.member(book.cover).empty());
    auto jacket=Cover::read(book,book.jacket());
    assert(jacket && jacket->width==16 && jacket->rows==8);
    for (int row=0; row<8; ++row)
        assert(jacket->ink[row*2]==255 && jacket->ink[row*2+1]==0);
    assert(book.contents.size() == 2 && book.contents.front().label == "Midnight");
    assert(!book.spine[1].linear && book.index(book.contents.back().path) == 2);
    assert(book.member("oversize").empty());
    auto poem = book.chapter(0);
    assert(poem.blocks.size() == 4);
    assert(poem.fonts.size() == 1 && poem.fonts[0].path == "faces/Book.ttf");
    layout.compose(poem,{});
    auto serif = layout.render(book,poem,0);
    layout.compose(poem,{.font="Publisher"},0,&book);
    assert(layout.fontReady());
    auto publisher = layout.render(book,poem,0);
    assert(serif->ink != publisher->ink);
    layout.compose(poem,{.font="Grotesk"});
    assert(layout.fontReady() && layout.render(book,poem,0)->ink == publisher->ink);
    for (auto name : {"Literata","Atkinson"}) {
        layout.compose(poem,{.font=name});
        assert(layout.fontReady());
        auto page = layout.render(book,poem,0);
        assert(page->ink != serif->ink && page->ink != publisher->ink);
    }
    Chapter accents;
    accents.blocks.emplace_back().text = "g";
    accents.blocks.emplace_back().text = "Å";
    layout.compose(accents,{.size=4,.leading=0,.font="Grotesk",.paragraph=0,.indent=0});
    const auto& rows = layout.pages.front().lines;
    assert(rows.size()==2 && rows[1].y-rows[0].y >= evener::Sans(49,true).metrics().line_height);
    auto sample = evener::japanesePage();
    assert(sample);
    std::vector<uint8_t> native(evener::Screen::nativeBytes);
    assert(evener::Screen::rotate(sample->ink.data(),native.data()));
    auto crc = mz_crc32(0,native.data(),native.size());
    std::cout << "Japanese panel CRC " << std::hex << crc << std::dec << std::endl;
    std::ofstream proof("build-host/japanese.pbm",std::ios::binary);
    proof << "P4\n684 1216\n";
    proof.write(reinterpret_cast<const char*>(sample->ink.data()),sample->ink.size());
    std::shared_ptr<Fonts> faces;
    assert(!shelfTitle("Book of Poems",faces) && !faces);
    auto label = shelfTitle("ID日本",faces);
    assert(label && label->size()==4);
    assert(!label->at(2).mask.empty() && label->at(2).mask!=label->at(3).mask);
    Chapter japanese;
    japanese.blocks.emplace_back().text = "日本語の本";
    layout.compose(japanese,{});
    auto kana = layout.render(book,japanese,0);
    japanese.blocks[0].text = "?????";
    layout.compose(japanese,{});
    assert(layout.render(book,japanese,0)->ink != kana->ink);
    assert(poem.blocks[1].text == "A & B—C" && poem.blocks[1].align == Align::Right);
    assert(poem.blocks[1].marks.front() & Emphasis);
    assert(poem.blocks[2].align == Align::Center && (poem.blocks[2].marks.back() & Strong));
    assert(poem.links.size() == 1 && poem.links[0].target == "notes.xhtml#n");
    auto final = book.chapter(2);
    assert(final.blocks[0].text == "We\u00a0wait.");
    assert(final.blocks[1].text == "8. The sun is up." && final.blocks[3].text == "12. Two");
    layout.compose(final,{});
    assert(layout.pages.size() == 2 && layout.pages[1].start.block == 5);
    assert(final.blocks[5].baseline.at(6) == -1 && final.blocks[5].baseline.at(8) == 1);
    assert(final.blocks[6].text == "a  b" && final.blocks[7].text == "    c");
    auto art = book.chapter(3);
    layout.compose(art,{});
    auto plate = layout.render(book,art,0);
    assert(plate->pictures.size() == 1);
    layout.compose(art,{.heavier=true});
    assert(layout.render(book,art,0)->ink == plate->ink);
    checkParagraphs(book);
    checkSizes(book);
    checkMargins(book);
    checkHeadings();

    Chapter paragraph;
    auto& words = paragraph.blocks.emplace_back().text;
    words = "Night\u00adfall";
    layout.compose(paragraph,{});
    auto joined = layout.render(book,paragraph,0);
    words = "Nightfall";
    layout.compose(paragraph,{});
    assert(joined->ink == layout.render(book,paragraph,0)->ink);
    for (auto name : readingFaces) {
        Format f{.font=name};
        layout.compose(paragraph,f);
        auto mono = layout.render(book,paragraph,0);
        assert(mono->gray.empty());
        f.smooth = true;
        layout.compose(paragraph,f);
        auto smooth = layout.render(book,paragraph,0);
        assert(smooth->ink == mono->ink);
        assert(smooth->gray.size() == mono->ink.size());
        bool inside = false, outside = false;
        for (size_t i=0; i<smooth->gray.size(); ++i) {
            inside |= bool(smooth->ink[i] & smooth->gray[i]);
            outside |= bool(~smooth->ink[i] & smooth->gray[i]);
        }
        assert(inside && outside);
        f.heavier = true;
        layout.compose(paragraph,f);
        auto heavy = layout.render(book,paragraph,0);
        for (size_t i=0; i<smooth->gray.size(); ++i)
            assert(!(smooth->ink[i] & ~smooth->gray[i] & heavy->gray[i]));
    }
    words = "aaaaaaaaaaaaaaaaaaaaaa\u00adbbbbbbbbbbbbbbbbbbbb";
    layout.compose(paragraph,{});
    assert(layout.pages.front().lines.front().hyphen);
    layout.compose(paragraph,{.hyphens=false});
    auto noHyphens = layout.render(book,paragraph,0);
    assert(!layout.pages.front().lines.front().hyphen);
    words.erase(words.find("\u00ad"),2);
    layout.compose(paragraph,{});
    assert(noHyphens->ink == layout.render(book,paragraph,0)->ink);
    Format reading;
    if (auto* choice = std::getenv("METALIO_CHECK_FONT")) {
        reading.font = choice;
        assert(reading.font == "Grotesk" || reading.font == "Publisher" ||
               reading.font == "Literata" || reading.font == "Atkinson");
        std::cout << "Reading with " << reading.font << std::endl;
    }
    for (int i = 2; i < argc; ++i) {
        auto start = Clock::now();
        if (!book.open(argv[i])) {
            std::cerr << "Sample " << i << " failed: " << book.error << std::endl;
            return 1;
        }
        bool embedded = false;
        size_t blocks = 0, text = 0, images = 0, pages = 0, plates = 0;
        for (size_t n = 0; n < book.spine.size(); ++n) {
            auto chapter = book.chapter(n);
            assert(chapter.error.empty());
            if (!embedded && !chapter.fonts.empty()) {
                layout.compose(chapter,{.font="Publisher"},n,&book);
                embedded = layout.fontReady();
                if (embedded) {
                    assert(layout.render(book,chapter,0));
                    std::cout << "Publisher face loaded in sample " << i << std::endl;
                }
            }
            layout.compose(chapter,reading,n,&book);
            if (!reading.font.empty() && reading.font != "Publisher") assert(layout.fontReady());
            for (size_t p = 0; p < layout.pages.size(); ++p) {
                assert(layout.pageAt(layout.pages[p].start) == p);
                auto frame = layout.render(book,chapter,p);
                assert(frame && frame->ink.size() == 104576);
                ++pages;
                if (!frame->pictures.empty()) {
                    std::ofstream plate("build-host/"+reading.font+"plate-"+std::to_string(i)+"-"+std::to_string(plates)+".pbm",std::ios::binary);
                    plate << "P4\n684 1216\n";
                    plate.write(reinterpret_cast<const char*>(frame->ink.data()), frame->ink.size());
                }
                plates += frame->pictures.size();
                for (auto& hit : frame->links)
                    assert(hit.left >= 0 && hit.right <= Sheet::width && hit.bottom < Sheet::height);
                for (auto& line : layout.pages[p].lines) {
                    const auto& b = chapter.blocks.at(line.block);
                    assert(line.y >= 48 && line.y < 1160);
                    if (b.media.empty()) {
                        assert(line.first < line.end && line.end <= b.text.size());
                        assert((b.text[line.first]&0xc0) != 0x80);
                    }
                }
            }
            blocks += chapter.blocks.size();
            for (auto& block : chapter.blocks) {
                text += block.text.size();
                images += !block.media.empty();
            }
        }
        assert(!book.contents.empty() && !book.title.empty() && blocks && text);
        assert(images == plates);
        std::cout << "Sample " << i << " spine=" << book.spine.size() << " toc=" << book.contents.size()
                  << " blocks=" << blocks << " text=" << text << " images=" << images
                  << " rendered=" << pages << " plates=" << plates << " total_ms=" << std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-start).count() << std::endl;
    }
}
