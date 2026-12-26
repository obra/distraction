#include "layout.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>

using namespace books;
namespace fs = std::filesystem;

static void same(const Sheet& a,const Sheet& b) {
    assert(a.ink==b.ink && a.gray==b.gray && a.pictures.size()==1 && b.pictures.size()==1);
    auto& x=a.pictures.front();
    auto& y=b.pictures.front();
    assert(x.left==y.left && x.top==y.top && x.right==y.right && x.bottom==y.bottom && x.target==y.target);
}

int main() {
    fs::path dir="build-host/illustrations", card=dir/"sd";
    fs::remove_all(card);
    fs::create_directories(card);
    auto path=card/"plates.epub";
    fs::copy_file(dir/"plates0.epub",path);
    auto render=[&](const fs::path& root,bool hit,int margin=1) {
        Publication book;
        assert(book.open(path));
        book.pictures.root=root;
        auto chapter=book.chapter(0);
        Layout l;
        l.fullPage=true;
        l.compose(chapter,Format{.margin=margin,.smooth=true},0,&book);
        auto sheet=l.render(book,chapter,0);
        assert(sheet && sheet->pictures.size()==1 && book.pictures.hits==unsigned(hit));
        while (book.pictures.flushOne()) {}
        return sheet;
    };
    auto original=render({},false);
    same(*original,*render(card,false));
    same(*original,*render(card,true));
    auto different=render(card,false,2);
    assert(different->ink!=original->ink);
    same(*different,*render(card,true,2));
    for (auto& file:fs::recursive_directory_iterator(card/".distraction")) {
        if (!file.is_regular_file()) continue;
        std::fstream damage(file.path(),std::ios::binary|std::ios::out|std::ios::in);
        damage.seekg(-1,std::ios::end);
        char last;
        damage.get(last);
        damage.seekp(-1,std::ios::end);
        damage.put(last^1);
        assert(damage);
    }
    same(*different,*render(card,false,2));
    same(*different,*render(card,true,2));
    fs::copy_file(dir/"plates1.epub",path,fs::copy_options::overwrite_existing);
    auto replaced=render(card,false);
    assert(replaced->ink!=original->ink);
    same(*replaced,*render(card,true));
    same(*replaced,*render(path,false));
    for (auto& file:fs::recursive_directory_iterator(card/".distraction"))
        if (file.is_regular_file()) fs::resize_file(file.path(),17);
    same(*replaced,*render(card,false));
    same(*replaced,*render(card,true));
    std::puts("Verified persistent masks, placement, size keys, replaced EPUB, damaged cache and unavailable card");
}
