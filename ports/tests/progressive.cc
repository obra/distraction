#include "a4_progressive.h"
#include "board_input.h"
#include "layout.h"
#include <cassert>
#include <cstdio>
#include <memory>
#include <vector>

namespace {
using Plane=std::array<uint8_t,a4::bytes>;
struct Page {
    Plane base,edge{};
    Page() { base.fill(255); }
};

// Record the actual UC8279C transfer. Decode the two data planes in scan
// order and apply the pulses independently of the firmware's history masks.
struct Panel {
    Plane high{},low{};
    std::array<std::array<uint8_t,49>,5> lut{};
    uint8_t command=0;
    unsigned offset=0,transfers=0;
    void cmd(uint8_t c) {
        ++transfers;
        assert(c==0x10 || c==0x13);
        if (command) assert(offset==600*96);
        command=c;
        offset=0;
    }
    void cmdData(uint8_t c,const uint8_t* data,size_t n) {
        if (c==0x50) { assert(n==1 && !data[0]); return; }
        assert(c>=0x20 && c<=0x24 && n==49);
        std::copy_n(data,n,lut[c-0x20].begin());
    }
    Panel& beginTxn() { return *this; }
    void writeBytes(const uint8_t* data,size_t n) {
        assert(n<=4092 && offset+n<=600*96);
        for (size_t i=0;i<n;++i,++offset) {
            if (offset>=a4::bytes) assert(data[i]==0);
            else (command==0x10 ? high : low)[(551-offset/96)*96+offset%96]=data[i];
        }
    }
};

struct Pulse {
    unsigned black=0,white=0;
    bool operator==(const Pulse&) const = default;
};

struct Simulation {
    Panel bus;
    Plane white,middle{},owed{};
    a4::Reading reader;
    enum Pixel { White, Erasing, Ink, InkFromPaper, Gray };
    std::vector<Pixel> glass=std::vector<Pixel>(8*a4::bytes,White);
    unsigned previews=0,finished=0,carried=0,replaced=0,held=0;
    bool gray;
    explicit Simulation(bool smooth):gray(smooth) { white.fill(255); }

    void send(const Page& target,bool finish,bool success=true) {
        if (finish) assert(reader.pending);
        bool pending=reader.pending;
        reader.refining=finish;
        auto before=white,edges=middle,debt=owed;
        reader.drive(bus,{target.base.data(),gray ? target.edge.data() : nullptr},
                     {white.data(),gray ? middle.data() : nullptr,owed.data()},[&] {
            assert(bus.offset==600*96);
            assert(white==before && middle==edges && owed==debt);
            reader.confirmed=success;
        });
        reader.refining=false;
        if (!success) {
            assert(!reader.pending && white==before && middle==edges && owed==debt);
            return;
        }
        finish ? ++finished : ++previews;
        unsigned first=reader.previewFrames ? reader.previewFrames : gray ? 12 : 8;
        unsigned rest=(gray ? 24 : 12)-first;
        Pulse action[4]{};
        for (int i=0;i<5;++i) {
            auto& lut=bus.lut[i];
            assert(lut[0]==1 && lut[5]==1 && lut[6]==1);
            for (unsigned n=7;n<lut.size();++n) assert(lut[n]==0);
            unsigned frames=0;
            for (int n=1;n<=4;++n) {
                unsigned tone=lut[n]>>6,count=lut[n]&63;
                frames+=count;
                assert(tone<3 && (i || !tone));
                if (tone==1) {
                    assert(!action[i-1].white);
                    action[i-1].black+=count;
                }
                if (tone==2) action[i-1].white+=count;
            }
            assert(frames==(finish ? rest : pending ? std::max(rest,first) : first));
        }
        bool unfinished=false;
        for (unsigned i=0;i<glass.size();++i) {
            unsigned pos=i/8,bit=1<<(i%8);
            // UC8279C Gray3 codes (DTM1,DTM2) select 21,23,22,24 hex.
            // The first plane chooses the low bit of the register offset.
            unsigned selector=bool(bus.high[pos]&bit)+2*bool(bus.low[pos]&bit);
            auto& pixel=glass[i];
            bool edge=gray && (target.edge[pos]&bit);
            bool paper=!edge && (target.base[pos]&bit);
            Pulse expected;
            if (paper) {
                if (pixel==Erasing) {
                    expected.white=rest;
                    pixel=White;
                    if (!finish) ++carried;
                } else if (pixel!=White) {
                    assert(!finish);
                    expected.white=first;
                    pixel=Erasing;
                }
            } else if (edge && pixel==Gray && !reader.redrawGray) {
                ++held;
            } else if (finish) {
                assert(pixel==Ink || pixel==InkFromPaper);
                expected.black=gray ? 18-first : rest;
                if (edge) {
                    expected.white=first==18 ? reader.paperLift+unsigned(pixel!=InkFromPaper) : 5;
                    pixel=Gray;
                }
            } else {
                if (pixel==Erasing) ++replaced;
                expected.black=first;
                if (!pending && reader.solidFrames && !edge) {
                    expected.black=reader.solidFrames;
                    expected.white=reader.releaseFrames;
                }
                if (pixel==Gray && edge && !pending) expected.black-=reader.trim;
                bool paperOrigin=pixel==White || pixel==Erasing || (pixel==Gray && reader.redrawGray==2);
                pixel=first==18 && edge && paperOrigin ? InkFromPaper : Ink;
            }
            assert(action[selector]==expected);
            assert(bool(white[pos]&bit)==(pixel==Erasing || pixel==White));
            assert(bool(owed[pos]&bit)==(pixel==Erasing || pixel==InkFromPaper));
            assert(bool(middle[pos]&bit)==(pixel==Gray));
            if (finish) assert(pixel==(paper ? White : edge ? Gray : Ink));
            if (pixel==Erasing || pixel==Ink || pixel==InkFromPaper) unfinished=true;
        }
        assert(reader.pending==(!finish && unfinished));
    }
};

// For an uninterrupted turn, compare the polarity of every frame to
// the existing Gray3 bank. A new edge starts in the black register.
void checkGrayPulses() {
    auto append=[](auto& pulses,auto record) {
        for (int i=1;i<=4;++i)
            pulses.insert(pulses.end(),record[i]&63,record[i]>>6);
    };
    for (unsigned reg=1;reg<=4;++reg) {
        a4::Reading reader;
        std::vector<unsigned> expected,actual;
        append(expected,a4::transition(true,reg));
        append(actual,reader.waveform(true,reg==3 ? 2 : reg));
        reader.refining=true;
        append(actual,reader.waveform(true,reg));
        assert(actual==expected);
    }
}

std::vector<Page> pages(bool gray,bool dark=false) {
    books::Publication book;
    assert(book.open(":railway"));
    std::vector<Page> samples;
    books::Layout layout;
    for (unsigned i=0;i<book.spine.size() && samples.size()<10;++i) {
        auto chapter=book.chapter(i);
        layout.compose(chapter,books::Format{.smooth=gray,.darkText=dark},i,&book);
        for (unsigned j=0;j<layout.pages.size();++j) {
            auto sheet=layout.render(book,chapter,j);
            assert(sheet && sheet->ink.size()==a4::bytes);
            auto& page=samples.emplace_back();
            pocketboard::rotateMask(page.base.data(),sheet->ink.data(),0,0,768,true);
            if (gray && !sheet->gray.empty())
                pocketboard::rotateMask(page.edge.data(),sheet->gray.data(),0,0,768);
        }
    }
    assert(samples.size()>=4);
    return samples;
}
}

static void checkStaging() {
    for (unsigned first:{0,8,17,20,24}) {
        for (bool success:{true,false}) {
            Simulation sim(true);
            auto& reader=sim.reader;
            reader.previewFrames=first;
            reader.enabled=first==8;
            a4::grayFramesOverride=first>=17 ? first : 0;
            Page page;
            page.base[0]=0x7f;
            page.edge[0]=0x40;
            sim.white[0]=0xdf;
            a4::Target target{page.base.data(),page.edge.data()};
            a4::History history{sim.white.data(),sim.middle.data(),sim.owed.data()};
            reader.transfer=a4::Reading::Transfer::Loading;
            reader.drive(sim.bus,target,history,[]{ assert(false); });
            assert(reader.transfer==a4::Reading::Transfer::Ready && !reader.pending);
            Page request=page;
            a4::Target actual{request.base.data(),request.edge.data()};
            for (unsigned miss=0;miss<3;++miss) {
                auto candidate=reader;
                if (miss==0) request.base.back()^=1;
                if (miss==1) request.edge.back()^=1;
                assert(!candidate.select(actual,miss!=2));
                assert(!candidate.ready() && !candidate.select(target,true));
                request=page;
            }
            assert(reader.select(actual,true));
            assert(sim.white[0]==0xdf && !sim.middle[0] && !sim.owed[0]);
            assert(sim.bus.high[0]==(first==8 ? 0xe0 : 0xa0));
            assert(sim.bus.low[0]==(first==8 ? 0x20 : 0x60));
            assert(sim.bus.lut[0][1]==(first ? first : 24));
            if (first==20) {
                assert(sim.bus.lut[2][1]==0x50 && sim.bus.lut[2][2]==4);
                assert(sim.bus.lut[3][1]==0x50 && sim.bus.lut[3][2]==0x84);
                assert(sim.bus.lut[4][1]==0x94);
            }
            if (first==24) {
                assert(sim.bus.lut[2][1]==0x52 && sim.bus.lut[2][2]==6);
                assert(sim.bus.lut[3][1]==0x50 && sim.bus.lut[3][2]==0x84 && sim.bus.lut[3][3]==4);
                assert(sim.bus.lut[4][1]==0x98);
            }
            unsigned triggers=0;
            reader.drive(sim.bus,target,history,[&] {
                assert(sim.white[0]==0xdf && !sim.middle[0] && !sim.owed[0]);
                reader.confirmed=success;
                ++triggers;
            });
            assert(sim.bus.transfers==2 && triggers==1);
            assert(reader.transfer==a4::Reading::Transfer::Normal);
            assert(reader.pending==(success && first==8));
            assert(sim.white[0]==(success ? 0x3f : 0xdf));
            assert(sim.middle[0]==(success && first!=8 ? 0x40 : 0));
            assert(sim.owed[0]==(reader.pending ? 0x20 : 0));
        }
    }
    a4::grayFramesOverride=0;
}

static void checkPreparation() {
    for (unsigned early:{0,1,2}) {
        Simulation sim(true);
        auto& reader=sim.reader;
        reader.previewFrames=18;
        reader.paperLift=3;
        reader.redrawGray=2;
        reader.trim=4;
        Page page;
        // The first three bits test erased ink, a repeated gray and new ink.
        page.base[0]=0x9f;
        page.edge[0]=0x40;
        sim.white[0]=0x3f;
        sim.middle[0]=0x40;
        a4::Target target{page.base.data(),page.edge.data()};
        a4::History history{sim.white.data(),sim.middle.data(),sim.owed.data()};
        reader.transfer=a4::Reading::Transfer::Loading;
        reader.early=early;
        unsigned triggers=0;
        reader.drive(sim.bus,target,history,[&] {
            ++triggers;
            assert(early && sim.bus.lut[2][1]==0x40+early && sim.bus.lut[4][1]==0x80+early);
        });
        assert(triggers==bool(early) && reader.ready() && !reader.pending);
        assert(sim.white[0]==0x3f && sim.middle[0]==0x40 && !sim.owed[0]);
        assert(sim.bus.high[0]==0xa0 && sim.bus.low[0]==0xc0);
        reader.drive(sim.bus,target,history,[&] { ++triggers; });
        assert(triggers==1+bool(early) && reader.pending);
        assert(sim.bus.lut[2][1]==0x40+18-early && sim.bus.lut[4][1]==0x80+18-early);
        assert(sim.bus.lut[3][1]==0x40+14-early && sim.bus.lut[3][2]==4);
        assert(!reader.early && sim.white[0]==0x9f && sim.owed[0]==0xc0);
    }
}

static void checkBorder() {
    for (unsigned side:{1,2}) {
        Simulation sim(true);
        auto& reader=sim.reader;
        reader.previewFrames=18;
        reader.redrawGray=2;
        reader.paperLift=3;
        reader.trim=2;
        reader.border=side;
        Page page;
        // Old gray occupies one whole row and one byte. Check both
        // screen axes, byte boundaries, and the end of a scan line.
        constexpr unsigned start=96*257;
        std::fill_n(sim.middle.data()+start,96,255);
        sim.middle[65]=255;
        for (unsigned i=0;i<a4::bytes;++i) sim.white[i]=~sim.middle[i];
        page.edge.fill(255);
        a4::Target target{page.base.data(),page.edge.data()};
        a4::History history{sim.white.data(),sim.middle.data(),sim.owed.data()};
        reader.drive(sim.bus,target,history,[]{});
        assert(reader.pending);
        assert(sim.owed[start+10]==(side==1 ? 0 : 255));
        assert(sim.owed[start-86]==(side==1 ? 255 : 0));
        assert(sim.owed[start+106]==(side==1 ? 255 : 0));
        assert(sim.owed[65]==(side==1 ? 0 : 255));
        assert(sim.owed[64]==(side==1 ? 255 : 254));
        assert(sim.owed[66]==(side==1 ? 255 : 127));
        assert(sim.owed[96]==255);
        reader.refining=true;
        reader.drive(sim.bus,target,history,[]{});
        assert(!reader.pending);
        assert(sim.bus.lut[2][1]==0x83 && sim.bus.lut[3][1]==0x84);
        assert(sim.bus.low[start+10]==(side==1 ? 255 : 0));
    }
}

static void checkShortHistory() {
    for (unsigned count:{0,3,6,8,12,16}) {
        Simulation sim(true);
        auto& reader=sim.reader;
        reader.previewFrames=18;
        reader.redrawGray=2;
        reader.solidFrames=8;
        reader.balance.shortInk=count;
        Page page;
        auto drive=[&](bool finish) {
            reader.refining=finish;
            reader.drive(sim.bus,{page.base.data(),page.edge.data()},
                         {sim.white.data(),sim.middle.data(),sim.owed.data()},[]{});
        };
        page.base.fill(0);
        drive(false);
        drive(true);
        assert(reader.shortened==bool(count));
        page.edge.fill(255);
        drive(false);
        drive(true);
        unsigned shortLift=0;
        for (unsigned y=0;y<4;++y)
            shortLift+=__builtin_popcount(sim.bus.high[96*y]);
        assert(shortLift==2*count);
        page.edge.fill(0);
        page.edge[0]=255;
        drive(false);
        assert(reader.shortened==bool(count));
        page.edge[1]=255;
        drive(false);
        // The first byte was primed for gray. Only the second got short ink.
        assert(sim.owed[0]==0);
        assert(bool(sim.owed[1])==bool(count));
        drive(true);
        assert(!reader.shortened);
        page.edge.fill(255);
        drive(false);
        drive(true);
        assert(sim.bus.high[2]==0 && sim.bus.low[2]==255);
    }
}

static void checkCanceledLift() {
    Simulation sim(true);
    auto& reader=sim.reader;
    reader.previewFrames=18;
    reader.redrawGray=2;
    reader.paperLift=3;
    reader.solidFrames=8;
    reader.balance={1,4,4,5};
    sim.white.fill(0);
    sim.middle.fill(255);
    Page page;
    page.edge.fill(255);
    for (unsigned i=0;i<3;++i) {
        reader.drive(sim.bus,{page.base.data(),page.edge.data()},
                     {sim.white.data(),sim.middle.data(),sim.owed.data()},[]{});
        assert(reader.pending);
        // The first lift never runs. Its long-lift dots still received
        // the same black primer as every other unfinished edge.
        assert(sim.owed[0]==(i ? 0xaa : 0x55));
    }
}

static void checkGrayBalance() {
    for (bool interrupted:{false,true}) {
        Simulation sim(true);
        auto& reader=sim.reader;
        reader.previewFrames=18;
        reader.redrawGray=2;
        reader.paperLift=3;
        reader.balance={1,3,2};
        reader.pending=interrupted;
        Page page;
        page.edge.fill(255);
        // Each test strip covers four rows by one byte. An interrupted
        // gray preview is still black at its intended gray locations.
        for (unsigned y=0;y<4;++y) {
            auto i=96*y;
            sim.white[i+1]=sim.white[i+2]=0;
            sim.middle[i+1]=255;
            page.edge[i+3]=0;
            sim.owed[i+3]=255;
        }
        auto drive=[&] {
            reader.drive(sim.bus,{page.base.data(),page.edge.data()},
                         {sim.white.data(),sim.middle.data(),sim.owed.data()},[]{});
        };
        drive();
        assert(reader.pending);
        for (unsigned y=0;y<4;++y)
            assert(sim.bus.low[96*y+3]==(interrupted ? 255 : 0));
        reader.refining=true;
        drive();
        unsigned lifts[4]{};
        for (unsigned y=0;y<4;++y)
            for (unsigned x=0;x<4;++x) {
                auto i=96*y+x;
                if (x<3) assert((sim.bus.high[i]^sim.bus.low[i])==255);
                lifts[x]+=__builtin_popcount(sim.bus.low[i]);
            }
        assert(lifts[0]==2 && lifts[1]==(interrupted ? 28u : 6u));
        assert(lifts[2]==32 && lifts[3]==0);
    }
}

static void checkPigment() {
    auto pigment=std::make_unique<a4::Pigment>();
    Page sheet;
    int samples[32]{};
    for (unsigned turn=0;turn<96;++turn) {
        uint32_t white=turn<10 ? 0 : turn>=80 ? ~0u : 0x55555555u ^ (turn*2654435761u);
        uint32_t gray=turn>=10 && turn<80 ? 0x41008212u : 0;
        std::memcpy(sheet.base.data(),&white,4);
        std::memcpy(sheet.edge.data(),&gray,4);
        pigment->record({sheet.base.data(),sheet.edge.data()});
        for (unsigned bit=0;bit<32;++bit) {
            auto mask=1u<<bit;
            int change=gray & mask ? 1 : white & mask ? -1 : 2;
            samples[bit]=std::clamp(samples[bit]+change,0,15);
            int value=0;
            for (unsigned j=0;j<4;++j) if (pigment->level[j][0] & mask) value|=1<<j;
            assert(value==samples[bit]);
        }
    }

    Simulation sim(true);
    auto& reader=sim.reader;
    reader.previewFrames=18;
    reader.paperLift=3;
    reader.redrawGray=2;
    reader.pigment=pigment.get();
    reader.extraLift=4;
    reader.refining=reader.pending=true;
    Page band;
    band.edge.fill(255);
    // Two identical gray strips have different earlier exposure. The
    // last two strips start with a longer lift from the previous page.
    for (unsigned row=0;row<4;++row) {
        unsigned at=96*row;
        sim.owed[at]=sim.owed[at+1]=255;
        uint8_t older[]={255,0,255,0};
        pigment->level[3][at/4]=a4::word(older);
    }
    reader.drive(sim.bus,{band.base.data(),band.edge.data()},
                 {sim.white.data(),sim.middle.data(),sim.owed.data()},[]{});
    unsigned frames[4]{};
    for (unsigned y=0;y<4;++y) for (unsigned x=0;x<4;++x) {
        unsigned at=96*y+x;
        for (unsigned bit=1;bit<256;bit*=2) {
            bool high=sim.bus.high[at] & bit,low=sim.bus.low[at] & bit;
            frames[x]+=high ? low ? 6 : 3 : low ? 4 : 0;
        }
    }
    assert(frames[0]==104 && frames[1]==96 && frames[2]==136 && frames[3]==128);
}

static void checkLocalHistory() {
    auto pigment=std::make_unique<a4::Pigment>();
    Page page;
    auto record=[&] { pigment->record({page.base.data(),page.edge.data()},true); };
    page.base[0]=0x7f;
    page.base[1]=0;
    for (unsigned i=0;i<4;++i) record();
    assert(pigment->level[3][0]==0x0000ff80);
    page.base.fill(0);
    for (unsigned i=0;i<10;++i) record();
    // The earlier ink pattern survives a succession of broad black
    // and gray pages without darkening the rest of the strip.
    page.edge.fill(255);
    for (unsigned i=0;i<10;++i) record();
    assert(pigment->level[3][0]==0x0000ff80 && !pigment->level[3][1]);
    page.edge.fill(0);
    page.base.fill(255);
    for (unsigned i=0;i<10;++i) record();
    assert(!pigment->level[3][0]);
}

static void checkAgingPaper() {
    auto pigment=std::make_unique<a4::Pigment>();
    Simulation sim(true);
    auto& reader=sim.reader;
    reader.previewFrames=18;
    reader.redrawGray=2;
    reader.paperLift=3;
    reader.pigment=pigment.get();
    reader.extraLift=4;
    Page page;
    page.base[0]=0x7f;
    page.base[1]=0;
    a4::Target target{page.base.data(),page.edge.data()};
    for (unsigned i=0;i<10;++i) pigment->record(target,true);
    page.base[0]=255;
    auto drive=[&](bool finish) {
        reader.refining=finish;
        reader.drive(sim.bus,target,{sim.white.data(),sim.middle.data(),sim.owed.data()},[]{});
    };
    sim.white[0]=0x7f;
    for (unsigned turn=1;turn<=17;++turn) {
        drive(false);
        pigment->record(target,true);
        drive(true);
        // Only the first correction completes an active erase. Two
        // turns later the short lift touches just the former stroke.
        assert(sim.bus.high[0]==(turn==1 || turn==3 ? 0x80 : 0));
        assert(sim.bus.low[0]==(turn==1 ? 0x80 : 0));
        assert(sim.bus.lut[2][1]==0x83 && sim.bus.lut[4][1]==0x86);
    }
}

static void checkEdgeMemory() {
    auto pigment=std::make_unique<a4::Pigment>();
    Page page;
    auto record=[&] { pigment->record({page.base.data(),page.edge.data()},true); };
    // The edge in an alternating line of text never exceeds level one.
    for (int i=0;i<16;++i) {
        page.edge[0]=i%2 ? 0 : 0x81;
        record();
    }
    assert(!pigment->level[3][0] && pigment->edges(0)==0x81);
    page.base[0]=0x7f;
    record();
    assert(pigment->edges(0)==1);
    for (auto mode:{a4::Reading::Onset::Contours,a4::Reading::Onset::Ease}) {
        Simulation sim(true);
        auto& reader=sim.reader;
        reader.onset=mode;
        reader.pigment=pigment.get();
        reader.previewFrames=18;
        reader.paperLift=3;
        reader.redrawGray=2;
        reader.extraLift=8;
        bool ease=mode==a4::Reading::Onset::Ease;
        reader.solidFrames=ease ? 8 : 0;
        reader.spread=ease ? 0 : 2;
        Page target;
        if (ease) target.base[0]=0xfc;
        else target.edge[0]=3;
        reader.drive(sim.bus,{target.base.data(),target.edge.data()},
                     {sim.white.data(),sim.middle.data(),sim.owed.data()},[]{});
        assert(sim.bus.low[0]==1 && sim.bus.high[0]==2);
        auto& pulse=sim.bus.lut[3];
        assert(pulse[1]==(ease ? 0x48 : 0x82));
        assert(pulse[2]==(ease ? 0x81 : 0x50));
        if (!ease) assert(sim.owed[0]==2);
    }
    record();
    assert(!pigment->edges(0));
    page.edge.fill(255);
    record();
    assert(!pigment->edges(0));
}

static void checkReaderSettings() {
    using a4::Waveform;
    a4::Turns options;
    assert(options.due(9,10,true) && !options.due(8,10,true));
    assert(!options.due(0,0,true) && !options.due(500,0,false));
    assert(options.due(0,1,false));
    options.manual=true;
    assert(!options.due(500,10,true) && options.due(9,10,false));

    Simulation sim(true);
    auto& reader=sim.reader;
    auto memory=std::make_unique<a4::Pigment>();
    Page page;
    page.base[0]=0x7f;
    auto target=a4::Target{page.base.data(),page.edge.data()};
    auto drive=[&] {
        reader.drive(sim.bus,target,{sim.white.data(),sim.middle.data(),sim.owed.data()},[]{});
    };
    reader.configure(Waveform::ShortInk,memory.get());
    for (int i=0;i<4;++i) reader.presented(target,i==0);
    assert(memory->level[3][0]==0x80);
    reader.transfer=a4::Reading::Transfer::Loading;
    drive();
    assert(reader.ready() && !memory->level[1][0]);
    drive();
    assert(sim.bus.low[0]==0x80 && sim.bus.lut[3][1]==0x4a);
    reader.presented(target,false);
    assert(memory->level[1][0]==0x80);
    reader.refining=true;
    drive();
    reader.refining=false;
    assert(memory->level[1][0]==0x80);
    reader.presented(target,true);
    assert(!memory->level[3][0] && memory->level[1][0]==0x80);
    reader.confirmed=false;
    reader.presented(target,false);
    assert(!memory->level[1][0] && !memory->level[2][0]);
    reader.confirmed=true;

    reader.configure(Waveform::GrayEdges,memory.get());
    page.edge[0]=0x40;
    reader.presented(target,true);
    reader.transfer=a4::Reading::Transfer::Loading;
    drive();
    assert((sim.bus.low[0]&0x40) && sim.bus.lut[3][1]==0x82 && sim.bus.lut[3][2]==0x50);
    reader.configure(Waveform::WideStart,memory.get());
    assert(!reader.ready());
    page.edge[0]=0;
    drive();
    assert((sim.bus.low[0]&0x40) && sim.bus.lut[3][1]==0x43 && sim.bus.lut[3][2]==0x8f);
    reader.configure(Waveform::Standard,nullptr);
    assert(!reader.pigment && reader.trim==2 && reader.border==1 && !reader.pending);
    assert(reader.waveform(true,3)[1]==0x50);
}

static void checkTextPulses() {
    using a4::Waveform;
    for (auto mode:{Waveform::Steady,Waveform::SoftStart,Waveform::DirectGray,
                   Waveform::DarkText,Waveform::DeepInk,Waveform::DarkDeep}) {
        bool deep=mode==Waveform::DeepInk || mode==Waveform::DarkDeep;
        bool direct=mode>=Waveform::DirectGray;
        Simulation sim(true);
        auto& r=sim.reader;
        auto memory=std::make_unique<a4::Pigment>();
        r.configure(mode,memory.get());
        Page page;
        // Black, erased stroke, held paper, then gray over paper, old
        // ink, old gray and paper with high accumulated exposure.
        sim.white[0]=0xb3;
        sim.middle[0]=0x04;
        memory->level[3][0]=0x02;
        page.base[0]=0x7f;
        page.edge[0]=0x1e;
        auto drive=[&] {
            r.drive(sim.bus,{page.base.data(),page.edge.data()},
                    {sim.white.data(),sim.middle.data(),sim.owed.data()},[]{});
        };
        auto pulse=[&](unsigned bit) {
            auto& bus=sim.bus;
            auto& lut=bus.lut[1+bool(bus.high[0]&bit)+2*bool(bus.low[0]&bit)];
            Pulse total;
            for (int n=1;n<=4;++n) {
                if (lut[n]>>6==1) total.black+=lut[n]&63;
                if (lut[n]>>6==2) total.white+=lut[n]&63;
            }
            return total;
        };
        r.transfer=a4::Reading::Transfer::Loading;
        drive();
        assert(r.ready() && sim.white[0]==0xb3);
        drive();
        assert(r.due(r.since) && sim.middle[0]==(direct ? 0x16 : 0x1e) && pulse(32)==Pulse{});
        auto erase=pulse(64);
        assert((pulse(128)==Pulse{18,0} && erase==Pulse{0,deep ? 19u : 18u}));
        if (deep) {
            auto ink=sim.bus.lut[2];
            assert(ink[1]==0x49 && ink[2]==1 && ink[3]==0x49);
        }
        if (direct) {
            assert((pulse(16)==Pulse{3,0} && pulse(8)==Pulse{}));
            assert((pulse(4)==Pulse{} && pulse(2)==Pulse{3,0}));
            assert(sim.owed[0]&8);
            memory->level[3][0]|=8;
        } else {
            Pulse expected=mode==Waveform::Steady ? Pulse{6,2} : Pulse{4,1};
            assert(pulse(16)==expected && pulse(8)==expected);
        }
        // A second turn before the correction must not drive white
        // paper twice or discard the remainder of the erase.
        drive();
        assert(pulse(64)==Pulse{} && (sim.owed[0]&64));
        if (deep) assert(pulse(128)==Pulse{});
        r.refining=true;
        drive();
        assert(!r.pending && !sim.owed[0]);
        assert(pulse(128)==Pulse{} && erase.white+pulse(64).white==24);
        assert(pulse(32)==Pulse{} && pulse(16)==Pulse{});
        assert(pulse(8).white==(direct ? 4u : 0u));
        assert(sim.middle[0]==0x1e);
        // Gray becoming black must receive ink even when the new page
        // has no gray at this spot. A neighboring held black stays idle.
        if (deep) {
            r.refining=false;
            page.edge[0]=0;
            page.base[0]=0x61;
            drive();
            assert((pulse(16)==Pulse{18,0} && pulse(128)==Pulse{}));
            r.refining=true;
            drive();
        }
        page.edge[3]=page.edge[99]=1;
        page.edge[4]=page.edge[100]=128;
        page.edge[95]=page.edge[191]=1;
        page.edge[96]=page.edge[192]=128;
        assert(a4::Reading::grayField(page.edge.data(),0)==0x01000000);
        assert(a4::Reading::grayField(page.edge.data(),4)==128);
        assert(!a4::Reading::grayField(page.edge.data(),92));
        assert(a4::Reading::grayField(page.edge.data(),96)==0x01000000);
        r.refining=false;
        auto target=a4::Target{page.base.data(),page.edge.data()};
        auto history=a4::History{sim.white.data(),sim.middle.data(),sim.owed.data()};
        page.edge[2]=page.edge[98]=0xc0;
        auto lifts=r.plan(target,history,0).erasing;
        assert(!(lifts & 0x800000));
        memory->level[3][0]=0xffffffff;
        assert(r.plan(target,history,0).erasing==lifts);
        constexpr unsigned row=3*96;
        page.edge[row]=page.edge[row+96]=0xc0;
        assert(r.plan(target,history,row).erasing & 0x80);
        memory->edgeAge[0][row/4]=0x80;
        assert(!(r.plan(target,history,row).erasing & 0x80));
        assert(r.plan(target,history,row).high & 0x80);
    }
}

static void checkDayReading() {
    using a4::Waveform;
    for (auto mode:{Waveform::DirectGray,Waveform::DarkText,Waveform::DeepInk,Waveform::DarkDeep}) {
        auto source=pages(true,a4::darkText(mode));
        auto memory=std::make_unique<a4::Pigment>();
        auto sim=std::make_unique<Simulation>(true);
        auto& reader=sim->reader;
        reader.configure(mode,memory.get());
        a4::History history{sim->white.data(),sim->middle.data(),sim->owed.data()};
        for (unsigned n=0;n<100;++n) {
            auto& page=source[n%source.size()];
            a4::Target target{page.base.data(),page.edge.data()};
            if (!reader.pending && n%2==0) {
                reader.transfer=a4::Reading::Transfer::Loading;
                auto& predicted=source[(n+(n%4==0))%source.size()];
                reader.drive(sim->bus,{predicted.base.data(),predicted.edge.data()},history,[]{ assert(false); });
                assert(reader.select(target,true)==(n%4!=0));
            }
            auto white=std::make_unique<Plane>(sim->white);
            auto middle=std::make_unique<Plane>(sim->middle);
            auto drive=[&](bool finish) {
                reader.refining=finish;
                reader.drive(sim->bus,target,history,[]{});
                for (auto& lut:sim->bus.lut) {
                    unsigned span=0;
                    for (unsigned i=1;i<=4;++i) span+=lut[i]&63;
                    assert(span==(finish ? 24-reader.previewFrames : reader.previewFrames));
                }
                reader.refining=false;
            };
            drive(false);
            reader.presented(target,false);
            for (unsigned i=0;i<a4::bytes;++i) {
                uint8_t black=~(page.base[i] | page.edge[i]);
                uint8_t paper=page.base[i] & ~page.edge[i];
                uint8_t fresh=a4::deepInk(mode) ? black & ((*white)[i] | (*middle)[i]) : black;
                assert((sim->bus.high[i]&black)==fresh && !(sim->bus.low[i]&black));
                assert((sim->bus.high[i]&sim->bus.low[i]&paper)==(paper & ~(*white)[i]));
            }
            if (n%3==1) continue;
            drive(true);
            assert(!reader.pending && sim->middle==page.edge && std::all_of(sim->owed.begin(),sim->owed.end(),[](auto byte){return !byte;}));
            for (unsigned i=0;i<a4::bytes;++i) {
                assert(sim->white[i]==(page.base[i] & ~page.edge[i]));
                assert(!((sim->bus.high[i] | sim->bus.low[i]) & ~(page.base[i] | page.edge[i])));
            }
        }
    }
    std::puts("Day reading: 100 turns per mode with prediction hits, misses and interrupted lifts");
}

static void checkOnset() {
    using Onset=a4::Reading::Onset;
    for (auto mode:{Onset::Fresh,Onset::Short,Onset::Release}) {
        Simulation sim(true);
        auto& reader=sim.reader;
        auto pigment=std::make_unique<a4::Pigment>();
        reader.pigment=pigment.get();
        reader.previewFrames=18;
        reader.paperLift=3;
        reader.redrawGray=2;
        reader.onset=mode;
        reader.spread=mode==Onset::Short ? 0 : 2;
        reader.solidFrames=mode==Onset::Short ? 10 : 0;
        // Saturated retained black, departing black, old paper beside
        // two gray pixels of different histories, new and repeated ink.
        Page page;
        page.base[0]=0x7c;
        page.edge[0]=0x18;
        sim.white[0]=0x3f;
        pigment->level[3][0]=0xf1;
        auto drive=[&] {
            reader.drive(sim.bus,{page.base.data(),page.edge.data()},
                         {sim.white.data(),sim.middle.data(),sim.owed.data()},[]{});
        };
        reader.transfer=a4::Reading::Transfer::Loading;
        drive();
        assert(reader.ready() && sim.white[0]==0x3f && !reader.pending);
        drive();
        assert(reader.pending && sim.white[0]==0x64 && sim.owed[0]==0x58);
        auto& lut=sim.bus.lut[3];
        if (mode==Onset::Fresh) {
            assert(sim.bus.high[0]==0x5b && sim.bus.low[0]==0x44);
            assert(lut[1]==0x42 && lut[2]==0x90);
        } else if (mode==Onset::Short) {
            assert(sim.bus.high[0]==0x5a && sim.bus.low[0]==0x41);
            assert(lut[1]==0x4a && !lut[2] && lut[3]==8);
        } else {
            assert(sim.bus.high[0]==0x4b && sim.bus.low[0]==0x50);
            assert(lut[1]==0x82 && lut[2]==0x50);
        }
        // Interrupt before the lift. An outstanding erase always owns
        // the fourth transition, even if the pixel is still saturated.
        drive();
        assert(lut[1]==0x86 && sim.bus.low[0]==0x40);
        assert(sim.bus.high[0]==0x9b && !sim.owed[0]);
    }
}

static void checkLeadingStroke() {
    for (unsigned duration:{1,2,3,4}) for (unsigned center:{0,8,12,14}) {
        Simulation sim(true);
        auto& reader=sim.reader;
        reader.previewFrames=18;
        reader.spread=duration;
        reader.solidFrames=center;
        Page page;
        page.base[0]=0x7e;
        page.base[95]=0xfe;
        sim.white[96]=0x7f;
        auto drive=[&] {
            reader.drive(sim.bus,{page.base.data(),page.edge.data()},
                         {sim.white.data(),sim.middle.data(),sim.owed.data()},[]{});
        };
        drive();
        // The transient ink crosses byte boundaries but never wraps a
        // row. A neighbor being erased still gets the full white drive.
        assert(sim.bus.high[0]==0x81 && sim.bus.low[0]==0x42);
        assert(sim.bus.low[1]==0x80 && sim.bus.low[95]==0x02);
        assert(sim.bus.high[96]==0x80 && sim.bus.low[96]==0x81);
        assert(sim.white[0]==0x7e && !sim.owed[0]);
        assert(sim.bus.lut[2][1]==(0x40|(center ? center : 18)));
        assert(sim.bus.lut[3][1]==(0x40|duration) && sim.bus.lut[3][2]==(0x80|(18-duration)));
        drive();
        assert(!sim.bus.low[0] && !sim.bus.low[1]);
        assert(sim.bus.lut[3][1]==0x86);
    }
}

static void checkDelayedPaper() {
    Simulation sim(true);
    auto& reader=sim.reader;
    reader.previewFrames=18;
    reader.paperLift=3;
    reader.redrawGray=2;
    reader.splitPaper=true;
    Page next,page;
    std::vector<uint8_t> later(a4::bytes);
    reader.delayedPaper=later.data();
    reader.forecast={next.base.data(),next.edge.data()};
    auto drive=[&](bool finish) {
        reader.refining=finish;
        reader.drive(sim.bus,{page.base.data(),page.edge.data()},
                     {sim.white.data(),sim.middle.data(),sim.owed.data()},[]{});
    };
    // Erase four dots. Keep the full lift before gray. A forecast of
    // more paper can be wrong, so cancel the tail under new black.
    sim.white[0]=0x0f;
    next.edge[0]=0x10;
    next.base[0]=0xdf;
    page.base[1]=0;
    drive(false);
    assert(sim.bus.lut[4][1]==0x92 && sim.bus.low[0]==0xf0);
    drive(true);
    assert(sim.bus.lut[2][1]==0x83 && sim.bus.lut[4][1]==0x86);
    assert(sim.bus.high[0]==0xf0 && sim.bus.low[0]==0x10 && later[0]==0xe0);
    page.base[0]=0xbf;
    drive(false);
    assert(later[0]==0xa0);
    // Interrupt before the agreed lifts. Carry the tail across this
    // preview and pay it exactly once on surviving paper.
    page.base[0]=0x9f;
    drive(false);
    assert(later[0]==0x80);
    drive(true);
    assert(sim.bus.high[0]==0x80 && !sim.bus.low[0] && !later[0]);
    drive(false);
    drive(true);
    assert(!sim.bus.high[0] && !sim.bus.low[0]);
}

static void checkPredictedDepth() {
    for (unsigned light:{8,12,18}) {
        Simulation sim(true);
        auto& reader=sim.reader;
        reader.previewFrames=18;
        reader.redrawGray=2;
        reader.paperLift=3;
        reader.solidFrames=8;
        reader.eraseFrames=light;
        Page next,page;
        // Three black dots and three erases head for paper, black and
        // gray respectively. The last two dots stay paper or turn gray.
        sim.white[0]=0xe3;
        page.base[0]=0x1f;
        page.edge[0]=0x01;
        next.base[0]=0x93;
        next.edge[0]=0x24;
        reader.forecast={next.base.data(),next.edge.data()};
        auto drive=[&](bool finish) {
            reader.refining=finish;
            reader.drive(sim.bus,{page.base.data(),page.edge.data()},
                         {sim.white.data(),sim.middle.data(),sim.owed.data()},[]{});
        };
        drive(false);
        assert(sim.bus.high[0]==0x7d && sim.bus.low[0]==0x9c);
        assert(sim.bus.lut[2][1]==0x52 && sim.bus.lut[3][1]==0x48);
        assert(sim.bus.lut[4][1]==(0x80|light) && sim.bus.lut[4][2]==18-light);
        assert(sim.white[0]==0x1e && (sim.owed[0]&0x1c)==0x14);
        drive(true);
        assert(sim.bus.high[0]==0x15 && sim.bus.low[0]==0x14);
        assert(sim.bus.lut[4][1]==(0x80|(24-light)));
        assert(!reader.pending && !sim.owed[0]);
    }
}

void checkContrastChart() {
    using Probe=a4::Reading::Probe;
    Plane white{},middle{},scratch{};
    Panel panel;
    Page chart;
    chart.base.fill(0x33);
    for (unsigned n=1;n<=unsigned(Probe::Brief);++n) {
        a4::Reading reader;
        reader.probe=Probe(n);
        white.fill(0x55);
        reader.drive(panel,{chart.base.data(),chart.edge.data()},
                     {white.data(),middle.data(),scratch.data()},[]{});
        assert(!reader.pending && white==chart.base);
        assert(panel.high[0]==0x66 && panel.low[0]==0xaa);
        for (const auto& record:panel.lut) {
            unsigned frames=0;
            for (int k=1;k<=4;++k) frames+=record[k]&63;
            assert(frames==37);
        }
        assert(panel.lut[3][1]==(n==1 ? 0x48 : 37));
        constexpr unsigned ink[]={0,36,36,36,36,18,18,14};
        unsigned black=0,lift=0;
        for (int i=1;i<=4;++i) {
            auto step=panel.lut[2][i];
            if ((step>>6)==1) black+=step&63;
            if ((step>>6)==2) lift+=step&63;
        }
        assert(black==ink[n] && lift==(n<=2 || n==4));
        assert((panel.lut[2][1]==0x81)==(reader.probe==Probe::Lead));
        assert(panel.lut[4][1]==(0x80|ink[n]));
    }
}

void checkDirectBlack() {
    auto source=pages(true);
    for (auto& page:source)
        for (auto& bits:page.base) bits=~bits;
    auto meter=std::make_unique<a4::BlackHistory>();
    a4::Reading reader;
    reader.configure(a4::Waveform::DirectBlack,nullptr,meter.get());
    Panel panel;
    Plane white{},gray{},scratch{};
    a4::History history{white.data(),gray.data(),scratch.data()};
    auto target=[](const Page& page) { return a4::Target{page.base.data(),page.edge.data()}; };
    std::vector<int> actual(8*a4::bytes,18);
    unsigned passes=0,interrupts=0;
    auto send=[&](const Page& page,bool finish) {
        if (finish) assert(reader.pending);
        else if (reader.pending) ++interrupts;
        reader.refining=finish;
        reader.drive(panel,target(page),history,[&] { assert(panel.offset==600*96); });
        reader.refining=false;
        assert(reader.confirmed);
        ++passes;
        int impulses[4]{};
        for (unsigned selector=0;selector<4;++selector) {
            auto& record=panel.lut[selector==1 ? 3 : selector==2 ? 2 : selector+1];
            unsigned span=0;
            for (int i=1;i<=4;++i) {
                int frames=record[i]&63,dir=record[i]>>6;
                assert(dir<=2);
                impulses[selector]+=dir==1 ? frames : dir==2 ? -frames : 0;
                span+=frames;
            }
            assert(span==(finish ? 4 : 18) && panel.lut[0][1]==span);
        }
        bool unfinished=false;
        for (unsigned i=0;i<actual.size();++i) {
            unsigned b=i/8,bit=128>>(i%8);
            unsigned code=(panel.high[b]&bit ? 2 : 0)+(panel.low[b]&bit ? 1 : 0);
            int wanted=page.edge[b]&bit ? 14 : page.base[b]&bit ? 0 : 18;
            if (actual[i]==wanted) assert(code==0);
            actual[i]+=impulses[code];
            assert(actual[i]==(white[b]&bit ? 0 : gray[b]&bit ? 14 : 18));
            assert(meter->frames[i]==actual[i]-18);
            if (actual[i]!=wanted) {
                assert(!finish && std::abs(actual[i]-wanted)==4);
                unfinished=true;
            }
        }
        assert(reader.pending==unfinished);
    };
    Page field;
    field.base.fill(0);
    for (int i=0;i<100;++i) send(field,false);
    for (unsigned i=0;i<72;++i) {
        auto& page=source[i%source.size()];
        if (i%6==0 && !reader.pending) {
            reader.transfer=a4::Reading::Transfer::Loading;
            reader.drive(panel,target(page),history,[]{ assert(false); });
            bool hit=i%12==0;
            assert(reader.select(target(hit ? page : field),true)==hit);
        }
        send(page,false);
        if (i%3 && reader.pending) send(page,true);
    }
    assert(interrupts);
    send(field,false);
    if (reader.pending) send(field,true);
    assert(std::all_of(meter->frames.begin(),meter->frames.end(),[](int n){ return n==0; }));
    reader.drive(panel,target(source[0]),history,[&]{ reader.confirmed=false; });
    assert(!reader.pending && !reader.confirmed && white==Plane{} && gray==Plane{});
    assert(std::all_of(meter->frames.begin(),meter->frames.end(),[](int n){ return n==0; }));
    printf("Direct black: %u verified passes, %u interrupted edges, 100 held black pages, zero net on return\n",passes,interrupts);
}

// Check 2x2 membership independently of packing. Each column includes
// byte and word boundaries, with no neighbors across a scanline break.
void checkGraySquares() {
    Plane mask{};
    unsigned seed=73;
    for (auto& value:mask) {
        seed=seed*1664525u+1013904223u;
        value=seed>>24;
    }
    Plane expected{};
    auto bit=[](int x){ return 128u>>(x%8); };
    auto set=[&](int y,int x){ return mask[96*y+x/8] & bit(x); };
    for (int y=0;y<551;++y) {
        for (int x=0;x<767;++x) {
            if (set(y,x) && set(y,x+1) && set(y+1,x) && set(y+1,x+1))
                for (int row:{y,y+1})
                    for (int col:{x,x+1}) expected[96*row+col/8]|=bit(col);
        }
    }
    for (unsigned at=0;at<a4::bytes;at+=4)
        assert(a4::Reading::grayField(mask.data(),at)==a4::word(expected.data()+at));
}

void checkUploadPlanes() {
    auto pigment=std::make_unique<a4::Pigment>();
    a4::Reading reader;
    reader.configure(a4::Waveform::DirectGray,pigment.get());
    Plane white{},middle{},erasing{},scratch{};
    Page page;
    for (unsigned i=0;i<a4::bytes;++i) {
        page.base[i]=i*13;
        page.edge[i]=i*37;
        white[i]=i*29;
        middle[i]=i*47 & ~white[i];
        erasing[i]=i*61;
    }
    a4::Target target{page.base.data(),page.edge.data()};
    a4::History state{white.data(),middle.data(),erasing.data()};
    for (bool pending:{false,true}) for (bool finish:{false,true}) {
        reader.pending=pending;
        reader.refining=finish;
        auto ordinary=std::make_unique<Panel>();
        auto cached=std::make_unique<Panel>();
        reader.upload(*ordinary,target,state);
        auto buffered=state;
        buffered.lowPlane=scratch.data();
        reader.upload(*cached,target,buffered);
        assert(cached->high==ordinary->high && cached->low==ordinary->low && cached->lut==ordinary->lut);
    }
}

int main() {
    checkGraySquares();
    checkUploadPlanes();
    checkContrastChart();
    checkDirectBlack();
    checkPigment();
    checkEdgeMemory();
    checkReaderSettings();
    checkTextPulses();
    checkDayReading();
    checkOnset();
    checkLeadingStroke();
    checkLocalHistory();
    checkAgingPaper();
    checkDelayedPaper();
    checkPredictedDepth();
    checkShortHistory();
    checkCanceledLift();
    checkGrayBalance();
    checkBorder();
    checkPreparation();
    checkStaging();
    checkGrayPulses();
    for (bool gray:{false,true}) {
        auto samples=pages(gray);
        if (gray) for (unsigned lift:{3,4}) for (unsigned redraw:{0,1,2}) {
            Simulation sim(true);
            sim.reader.previewFrames=18;
            sim.reader.paperLift=lift;
            sim.reader.redrawGray=redraw;
            sim.send(samples[0],false);
            sim.send(samples[0],true);
            sim.send(samples[0],false);
            sim.send(samples[0],true);
            assert(bool(sim.held)==(redraw==0));
            sim.send(samples[1],false);
            sim.send(samples[2],false);
            sim.send(samples[2],true);
        }
        if (gray) for (unsigned ink:{8,12,16,17}) for (unsigned release:{0,1}) {
            Simulation sim(true);
            sim.reader.previewFrames=18;
            sim.reader.redrawGray=2;
            sim.reader.paperLift=3;
            sim.reader.solidFrames=ink;
            sim.reader.releaseFrames=release;
            sim.send(samples[0],false);
            sim.send(samples[0],true);
            sim.send(samples[1],false);
            sim.send(samples[2],false);
            sim.send(samples[2],true);
            assert(sim.carried && sim.replaced);
        }
        if (gray) for (unsigned trim:{1,2,3,4,5,6,7,8}) {
            Simulation sim(true);
            sim.reader.previewFrames=18;
            sim.reader.redrawGray=2;
            sim.reader.paperLift=3;
            sim.reader.trim=trim;
            sim.send(samples[0],false);
            sim.send(samples[0],true);
            sim.send(samples[0],false);
            sim.send(samples[1],false);
            sim.send(samples[1],true);
        }
        for (auto frames:gray ? std::vector{8,10,12,14,18} : std::vector{6,8,10}) {
            Simulation split(gray);
            split.reader.previewFrames=frames;
            for (unsigned i=0;i<15;++i) {
                const auto& page=samples[i%samples.size()];
                split.send(page,false);
                if (i%3==2) split.send(page,true);
            }
            assert(split.carried && split.replaced);
        }
        Simulation sim(gray);
        for (unsigned i=0;i<360;++i) {
            auto at=i%(2*samples.size());
            auto& page=samples[at<samples.size() ? at : 2*samples.size()-1-at];
            sim.send(page,false);
            sim.reader.since=UINT32_MAX-39;
            assert(!sim.reader.due(39) && sim.reader.due(40));
            if (i<120 || (i>=240 && i%3==2)) {
                sim.send(page,true);
                assert(!sim.reader.due(999));
            }
        }
        assert(sim.carried && sim.replaced && (!gray || sim.held));
        // An all-white turn can owe a final erase even without foreground ink.
        Page blank;
        sim.send(blank,false);
        assert(sim.reader.pending);
        sim.send(blank,false);
        assert(!sim.reader.pending);
        sim.send(samples[1],false);
        sim.send(samples[1],true,false);
        sim.send(samples[0],false,false);
        printf("%s: %zu source pages, %u previews, %u refinements, %u carried erases, %u overwritten erases, %u retained edges\n",
               gray ? "Gray3" : "Mono",samples.size(),sim.previews,sim.finished,sim.carried,sim.replaced,sim.held);
    }
}
