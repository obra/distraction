#include "folio.h"
#include <cassert>
#include <fstream>

using namespace folio;
using namespace pocketboard;
static int w, h;
static std::vector<uint8_t> ink;
void pocketboard::pixel(int x, int y, bool black) {
    assert(x>=0 && y>=0 && x<w && y<h);
    auto& byte = ink[(w*y+x)/8];
    int mask = 128 >> (x%8);
    if (black) byte |= mask;
    else byte &= ~mask;
}

static void save(const char* name) {
    std::ofstream out("build-host/"+std::to_string(w)+name+".pbm",std::ios::binary);
    out << "P4\n" << w << " " << h << "\n";
    out.write(reinterpret_cast<char*>(ink.data()),ink.size());
    assert(out);
    std::fill(ink.begin(),ink.end(),0);
}

int main() {
    for (auto size : {480,552}) {
        w = size;
        h = w==480 ? 800 : 768;
        ink.assign(w*h/8,0);
        Keyboard keys;
        Canvas page(w,h);
        // A long title must end on a complete character and indicate omission.
        const auto& face = evener::Sans(26);
        std::string expected = "Café…";
        int limit = plus_font::MeasureText(face,expected.data(),expected.size()).width;
        page.text(face,20,82,expected,limit);
        auto fitted = ink;
        std::fill(ink.begin(),ink.end(),0);
        page.text(face,20,82,"Café questions and answers",limit);
        assert(ink==fitted);
        std::fill(ink.begin(),ink.end(),0);
        keys.draw(page,"Reply","Keep the first paragraph.","Done");
        save("keyboard");
        std::string draft;
        auto key = [&](Key k) { return keys.press(page,{k},draft,128); };
        assert(key(Key::Confirm)==Edit::Changed && draft=="q");
        key(Key::Down);
        key(Key::Right);
        key(Key::Confirm);
        assert(draft=="qs");
        key(Key::Up);
        key(Key::Confirm);
        assert(draft=="qsw");
        assert(key(Key::Back)==Edit::Cancel && draft=="qsw");
        for (auto hit : keys.hits) {
            if (hit.label != "Done") continue;
            assert(keys.press(page,{Key::Tap,hit.x+4,hit.y+4},draft,128)==Edit::Done);
        }
        std::string characters;
        for (int layer=0;layer<3;++layer) {
            keys.symbols=layer==2;
            keys.capitals=layer==1;
            keys.draw(page,"Wi-Fi password","","Join");
            for (auto& hit:keys.hits)
                if (hit.label.size()==1) characters+=hit.label;
        }
        for (char c=33;c<=126;++c) assert(characters.find(c)!=characters.npos);
        std::fill(ink.begin(),ink.end(),0);
        std::string text;
        for (int i=0; i<100; ++i) text += "A little further along the shore, we came upon a café with a map in the window.\n";
        size_t last = text.size();
        for (int size : {3,0,1,2,4}) {
            books::Format f{.size=size};
            auto used = page.passage("The crossing",text,f,0);
            assert(used>0 && used<last && (text[used]&0xc0)!=0x80);
            last = used;
            if (size==0) save("reading");
            std::fill(ink.begin(),ink.end(),0);
        }
        assert(page.passage("Long word",std::string(4000,'W'),{},0)>0);
        assert(page.passage("",std::string(4096,'\n'),{},0)>0);
    }
}
