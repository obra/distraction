#pragma once

#include "a4_refresh.h"

#if defined(EEGO_A4_OPTICS) || defined(EEGO_A4_PREDICT)
#define EEGO_A4_STAGE 1
#include "a4_turns.h"
#endif

namespace a4 {
constexpr unsigned bytes=552*96;

// Each completed preview is a usable page. New edges start black. The
// second pass only lifts edges that have not already reached middle gray.
// The first erase and its remainder share the normal white pulse budget.
struct History {
    uint8_t *white,*middle,*erasing;
    // The single-gray overlay has consumed its LSB input before planning.
    // Reuse that storage until the controller receives the second plane.
    uint8_t* lowPlane=nullptr;
};

struct Target {
    const uint8_t *base,*edge;
};

#ifdef EEGO_A4_STAGE
// Four bits per pixel estimate recent ink exposure. Process 32 pixels
// together so publishing a confirmed turn fits inside the correction delay.
struct Pigment {
    std::array<uint32_t,bytes/4> level[4]{};
    // Gray alternating with paper never accumulates in the exposure
    // counter. Remember the last local edge for three paper updates.
    std::array<uint32_t,bytes/4> edgeAge[2]{};
    uint32_t edges(unsigned i) const { return edgeAge[0][i] | edgeAge[1][i]; }

    static uint32_t nearbyPaper(Target page,unsigned i) {
        auto paper=[&](unsigned at) {
            return word(page.base+4*at) & ~word(page.edge+4*at);
        };
        // A uniform dark block adds no local contrast. Look for paper
        // in the same eight-dot group or four scanlines to either side.
        uint32_t bits=paper(i);
        bits|=bits>>4;
        bits|=bits>>2;
        bits|=bits>>1;
        uint32_t near=(bits & 0x01010101u)*255;
        if (i>=96) near|=paper(i-96);
        if (i+96<bytes/4) near|=paper(i+96);
        return near;
    }

    uint32_t agingPaper(unsigned i) const {
        // A saturated stroke reaches twelve on its third paper turn.
        // Select one level so unchanged paper cannot be driven forever.
        return level[3][i] & level[2][i] & ~(level[1][i] | level[0][i]);
    }

    void record(Target page,bool local=false) {
        for (unsigned i=0;i<bytes/4;++i) {
            uint32_t gray=word(page.edge+4*i);
            uint32_t ink=~word(page.base+4*i) & ~gray;
            auto& a=level[0][i];
            auto& b=level[1][i];
            auto& c=level[2][i];
            auto& d=level[3][i];
            // Solid ink adds two, gray adds one, paper ages by one.
            // Saturate rather than wrapping on long runs of the same tone.
            uint32_t paper=~(ink | gray);
            uint32_t down=paper & (a | b | c | d);
            if (local && (ink | gray)) {
                uint32_t near=nearbyPaper(page,i);
                ink&=near;
                gray&=near;
            }
            if (local) {
                auto& lo=edgeAge[0][i];
                auto& hi=edgeAge[1][i];
                uint32_t age=paper & (lo | hi);
                hi=((hi ^ (age & ~lo)) & ~ink) | gray;
                lo=((lo ^ age) & ~ink) | gray;
            }
            uint32_t up=gray & ~(a & b & c & d);
            uint32_t two=ink & ~(b & c & d);
            a|=ink & b & c & d;
            uint32_t carry=(up & a) | two,borrow=down & ~a;
            a^=up | down;
            uint32_t high=carry & b,low=borrow & ~b;
            b^=carry | borrow;
            d^=(high & c) | (low & ~c);
            c^=high | low;
        }
    }
};
#endif

#ifdef EEGO_A4_STAGE
// Signed drive since the last known reference, in nominal frame times.
// Positive drives ink. Equal frame times do not prove equal physical charge.
struct BlackHistory {
    std::array<int8_t,8*bytes> frames{};
    bool record(unsigned at,uint32_t high,uint32_t low,bool finish) {
        uint32_t moving=high|low;
        while (moving) {
            unsigned i=__builtin_ctz(moving);
            unsigned slot=((high>>i)&1)*2+((low>>i)&1);
            auto& net=frames[at*8+(i^7)];
            int next=net+drive[finish][slot];
            if (next < -18 || next > 18) return false;
            net=next;
            moving&=moving-1;
        }
        return true;
    }

    // DTM selectors 00 hold, 01 gray to white, 10 ink, 11 lift.
    // White, gray and black occupy positions 0, 14 and 18. Every
    // transition is a difference between positions, even mid-turn.
    static constexpr int drive[2][4]={{0,-14,18,-18},{0,0,4,-4}};
    static std::array<uint8_t,49> waveform(bool finish,unsigned reg) {
        constexpr unsigned selectors[]={0,0,2,1,3};
        int pulse=drive[finish][selectors[reg]];
        uint8_t span=finish ? 4 : 18;
        if (!pulse) return {1,span,0,0,0,1,1};
        uint8_t duration=pulse>0 ? pulse : -pulse;
        return {1,uint8_t((pulse>0 ? 0x40 : 0x80)|duration),uint8_t(span-duration),0,0,1,1};
    }
};
#endif

struct Reading {
    bool pending=false;
    bool refining=false;
    bool confirmed=true;
    uint32_t since=0;

    unsigned delayMs=80;
    unsigned previewFrames=0;
    bool enabled=true;
    uint8_t paperLift=4;
    // For middle-to-middle transitions, hold (0), redraw like previous
    // black (1) or redraw like previous white (2).
    uint8_t redrawGray=0;
#ifdef EEGO_A4_STAGE
    Waveform mode=Waveform::Standard;
    BlackHistory* blackHistory=nullptr;
#ifdef EEGO_A4_OPTICS
    // Only used on the binary contrast chart. Match the duration of
    // each comparison so the order of the pulses is the only timing change.
    enum class Probe { Off, Reference, Tail, Solid, Lead, Short, Split, Brief };
    Probe probe=Probe::Off;
    unsigned powerOffAfterMs=0;
    std::array<uint8_t,49> probeWaveform(unsigned reg) const {
        constexpr uint8_t span=37;
        if (reg==4) {
            uint8_t erase=probe==Probe::Brief ? 14 : probe==Probe::Short || probe==Probe::Split ? 18 : 36;
            return {1,uint8_t(0x80|erase),uint8_t(span-erase),0,0,1,1};
        }
        if (reg==3 && probe==Probe::Reference) return {1,0x48,29,0,0,1,1};
        if (reg==2) switch (probe) {
            case Probe::Reference:
            case Probe::Tail: return {1,0x64,0x81,0,0,1,1};
            case Probe::Solid: return {1,0x64,1,0,0,1,1};
            case Probe::Lead: return {1,0x81,0x64,0,0,1,1};
            case Probe::Short: return {1,0x52,19,0,0,1,1};
            case Probe::Split: return {1,0x49,2,0x49,17,1,1};
            case Probe::Brief: return {1,0x4e,23,0,0,1,1};
            case Probe::Off: break;
        }
        return {1,span,0,0,0,1,1};
    }
#endif
    uint8_t edgeInk=0,edgeLift=0;
    bool fixedEdges() const { return mode>=Waveform::Steady; }
    uint8_t solidFrames=0;
    uint8_t releaseFrames=0;
    Target forecast{};
    Pigment* pigment=nullptr;
    unsigned spread=0,extraLift=0;
    enum class Onset { Normal, Fresh, Short, Release, Contours, Ease };
    Onset onset=Onset::Normal;
    bool trackEdges() const { return onset==Onset::Contours || onset==Onset::Ease; }
    uint8_t eraseFrames=0;
    // A final three-frame erase can follow a turn later on unchanged
    // paper. This plane is independent of an interrupted gray correction.
    uint8_t* delayedPaper=nullptr;
    bool splitPaper=false;
    struct Balance {
        unsigned paper=0,middle=0,unfinished=0,shortInk=0;
    } balance{};
    bool shortened=false;
    bool trackPrimer() const { return balance.shortInk || balance.unfinished; }

    // The Bayer ordering spreads a fractional change in lift over each
    // 4x4 area without adding a new transition or a third refresh.
    static uint32_t dots(unsigned count,unsigned at) {
        static constexpr auto patterns=[] {
            constexpr unsigned ranks[][4]={
                {0,8,2,10}, {12,4,14,6}, {3,11,1,9}, {15,7,13,5}
            };
            std::array<std::array<uint32_t,4>,17> masks{};
            for (unsigned n=1;n<masks.size();++n)
                for (unsigned y=0;y<4;++y)
                    for (unsigned x=0;x<4;++x)
                        if (ranks[y][x]<n) masks[n][y]|=0x88888888u>>x;
            return masks;
        }();
        return patterns[count][at/96%4];
    }
    uint8_t trim=0;
    uint8_t border=0;
    // Bits are MSB-first in controller rows. Do not wrap a neighbor
    // across a scan line or count padding as an old gray pixel.
    static uint8_t neighbors(auto sample,unsigned at) {
        uint8_t b=sample(at);
        uint8_t bits=(b<<1) | (b>>1);
        if (at%96) bits|=sample(at-1)<<7;
        if (at%96!=95) bits|=sample(at+1)>>7;
        if (at>=96) bits|=sample(at-96);
        if (at+96<bytes) bits|=sample(at+96);
        return bits;
    }
    static uint8_t adjacent(const uint8_t* plane,unsigned at) {
        return neighbors([&](unsigned i) { return plane[i]; },at);
    }
    uint32_t nearInk(Target page,unsigned at) const {
        auto ink=[&](unsigned i) {
            return uint8_t(onset==Onset::Fresh ? ~page.base[i] | page.edge[i] :
                           ~(page.base[i] | page.edge[i]));
        };
        uint8_t mask[4];
        for (unsigned i=0;i<4;++i) mask[i]=neighbors(ink,at+i);
        return word(mask);
    }
    // The previous paper/gray boundary can survive as a narrow dark line
    // even when both interiors match. Mark one side for the longer lift
    // only inside a new gray area. Leave isolated letter edges alone.
    void markBorders(Target page,History history) const {
        auto other=border==1 ? history.white : history.middle;
        auto side=border==1 ? history.middle : history.white;
        for (unsigned at=0;at<bytes;++at) {
            uint8_t edge=page.edge[at] & side[at];
            history.erasing[at]=edge ? edge & adjacent(other,at) & adjacent(page.edge,at) : 0;
        }
    }
    uint8_t early=0;
    bool waking=false;
    enum class Transfer { Normal, Loading, Ready };
    Transfer transfer=Transfer::Normal;
    bool loading() const { return transfer==Transfer::Loading; }
    bool ready() const { return transfer==Transfer::Ready; }
    bool handlesGray() const { return enabled || transfer!=Transfer::Normal; }

    // The driver retains its own copies of the base and edge planes. A
    // direction hint alone cannot validate a staged turn after a redraw.
    Target staged{};
    // Settings are changed off the reading page. A staged upload must
    // never survive a change of waveform, even if its pixels still match.
    void configure(Waveform mode,Pigment* memory,BlackHistory* history=nullptr) {
        *this=Reading{.confirmed=confirmed,.previewFrames=18,.paperLift=3,.redrawGray=2,.trim=2,.border=1};
        if (mode==Waveform::DirectBlack) {
            if (!history) return;
            this->mode=mode;
            blackHistory=history;
            history->frames.fill(0);
            delayMs=trim=border=0;
            return;
        }
        if (mode==Waveform::Standard || !memory) return;
        pigment=memory;
        this->mode=mode;
        trim=0;
        if (fixedEdges()) {
            delayMs=0;
            if (deepInk(mode)) previewFrames=19;
            extraLift=4;
            // Cover broad gray with the two calibrated lifts. A thin
            // antialiasing edge has its own waveform in the first pass.
            balance={8,5,0,0};
            edgeInk=mode==Waveform::Steady ? 6 : mode==Waveform::SoftStart ? 4 : 3;
            edgeLift=mode==Waveform::Steady ? 2 : mode==Waveform::SoftStart ? 1 : 0;
            return;
        }
        balance={4,4,3,0};
        if (mode==Waveform::ShortInk) {
            onset=Onset::Short;
            solidFrames=10;
            extraLift=2;
        } else if (mode==Waveform::GrayEdges) {
            onset=Onset::Contours;
            spread=2;
        } else if (mode==Waveform::WideStart) {
            spread=3;
            extraLift=5;
        }
    }

    // Only the foreground presentation publishes the actual rendered
    // page. A clear, a new reading session or lost BUSY starts fresh.
    void presented(Target page,bool reset) {
        if (blackHistory && (reset || !confirmed)) blackHistory->frames.fill(0);
        if (!pigment) return;
        if (reset || !confirmed) {
            for (auto& plane:pigment->level) plane.fill(0);
            for (auto& plane:pigment->edgeAge) plane.fill(0);
        }
        if (confirmed && page.edge) pigment->record(page,true);
    }

    bool select(Target page,bool eligible) {
        if (ready() && eligible && staged.base && staged.edge && page.base && page.edge &&
            !std::memcmp(staged.base,page.base,bytes) && !std::memcmp(staged.edge,page.edge,bytes))
            return true;
        transfer=Transfer::Normal;
        return false;
    }
#else
    bool loading() const { return false; }
    bool handlesGray() const { return enabled; }
#endif

    bool due(uint32_t now) const {
        // Give a fresh gesture a chance to preempt refinement, including
        // its debounce. Keep the two passes inside the 500 ms idle window.
        return pending && now-since>=delayMs;
    }

#ifdef EEGO_A4_STAGE
    // A solid gray field contains 2x2 squares. Keep the field and
    // its boundary together even when the square crosses a byte seam.
    static uint32_t grayField(const uint8_t* edges,unsigned at) {
        uint32_t current=word(edges+at);
        auto pairs=[&](unsigned other) {
            uint32_t shared=current & word(edges+other);
            if (!shared) return uint32_t(0);
            // Bytes are little-endian, pixels within a byte are MSB first.
            // Adjacent bits across a byte boundary are 15 positions apart.
            uint32_t beside=((shared<<1)&0xfefefefeu) | ((shared>>1)&0x7f7f7f7fu);
            beside|=((shared<<15)&0x80808080u) | ((shared>>15)&0x01010101u);
            if (at%96) beside|=uint32_t(edges[at-1] & edges[other-1] & 1)<<7;
            if (at%96!=92) beside|=uint32_t(edges[at+4] & edges[other+4] & 128)<<17;
            return shared & beside;
        };
        uint32_t field=at>=96 ? pairs(at-96) : 0;
        if (at+96<bytes) field|=pairs(at+96);
        return field;
    }

    // Stop the initial drive of an isolated edge early. Solid ink and
    // erased paper continue uninterrupted at the normal drive strength.
    std::array<uint8_t,49> textWaveform() const {
        uint8_t ink=0x40|edgeInk;
        uint8_t hold=previewFrames-edgeInk-edgeLift;
        if (!edgeLift) return {1,ink,hold,0,0,1,1};
        return {1,ink,uint8_t(0x80|edgeLift),hold,0,1,1};
    }
#endif

    // Interval 0 selects 0x22 for DTM1 alone (black) and 0x23 for
    // DTM2 alone (gray). In a preview the gray slot can finish an erase.
    std::array<uint8_t,49> waveform(bool gray,unsigned reg) const {
#ifdef EEGO_A4_OPTICS
        if (probe!=Probe::Off) return probeWaveform(reg);
        if (!enabled) return transition(true,reg);
#endif
        uint8_t preview=previewFrames ? previewFrames : gray ? 12 : 8;
        uint8_t rest=(gray ? 24 : monoFrames)-preview;
#ifdef EEGO_A4_OPTICS
        // An erase can stop early only on paper headed for solid ink.
        // All other erases finish their 24 frames during the next pass.
        if (eraseFrames) {
            rest=24-eraseFrames;
            if (reg==4 && !refining)
                return {1,uint8_t(0x80|eraseFrames),uint8_t(preview-eraseFrames),0,0,1,1};
        }
#endif
#ifdef EEGO_A4_STAGE
        if (gray && blackHistory) return BlackHistory::waveform(refining,reg);
        // Split the 18 black frames around one neutral frame. The erase
        // still runs for 24 frames, with five left for the finishing pass.
        if (gray && deepInk(mode) && !refining && reg==2) return {1,0x49,1,0x49,0,1,1};
        if (gray && fixedEdges() && !refining && reg==3) return textWaveform();
        // Give stubborn dots under incoming gray a short white impulse
        // before priming them. Never borrow the unfinished erase slot.
        if (reg==3 && (onset==Onset::Release || onset==Onset::Contours) && !pending && !refining)
            return {1,uint8_t(0x80|spread),uint8_t(0x40|(preview-spread)),0,0,1,1};
        // Only fresh paper next to a stroke gets this brief pulse. Remove
        // it in the same preview, even if the later gray lift is canceled.
        if (reg==3 && spread && !pending && !refining)
            return {1,uint8_t(0x40|spread),uint8_t(0x80|(preview-spread)),0,0,1,1};
        // Widening occupies the spare selector. The central stroke and
        // its gray primer share a single shorter black pulse in that case.
        if (reg==2 && spread && solidFrames && !pending && !refining)
            return {1,uint8_t(0x40|solidFrames),uint8_t(preview-solidFrames),0,0,1,1};
        // Test how a stroke's last impulse affects the following erase.
        // Only an uninterrupted turn has a spare selector for solid ink.
        if (reg==3 && solidFrames && !pending && !refining) {
            uint8_t ink=0x40|solidFrames;
            uint8_t length=onset==Onset::Ease ? 1 : releaseFrames;
            uint8_t release=length ? 0x80|length : 0;
            uint8_t hold=preview-solidFrames-length;
            return {1,ink,release,hold,0,1,1};
        }
        // A probe splits the preview once. Its pulses come out of the
        // subsequent turn, including the erase and repeated gray pixels.
        if (early) preview=loading() ? early : preview-early;
        // With no outstanding erase the low-only code is free. Use a
        // shorter black pulse on gray that already has ink underneath.
        if (reg==3 && !refining && !pending && trim && !(loading() && early))
            return {1,uint8_t(0x40|(preview-trim)),trim,0,0,1,1};
#endif
        // A replacement may owe more white frames than its new ink needs.
        // Pad the other records with hold so the erase still finishes.
        uint8_t span=refining ? rest : pending && rest>preview ? rest : preview;
        uint8_t first=span,second=0,last=0;
        // A complete black preview frees both ink selectors for the lift.
        // Ink over paper needs less white than a stroke over earlier ink.
        if (gray && (preview==18 || preview==19) && refining && (reg==2 || reg==3)) {
            uint8_t lift=paperLift+(reg==3);
            return {1,uint8_t(0x80|lift),uint8_t(rest-lift),0,0,1,1};
        }
        if (reg==4 || (reg==3 && !refining)) {
            uint8_t erase=reg==3 || refining ? rest : preview;
            if (reg!=3 || pending) {
                first=0x80|erase;
                second=span-erase;
            }
        } else if (reg==2 || reg==3) {
            uint8_t ink=refining ? (gray ? 18-preview : rest) : preview;
            first=0x40|ink;
            second=span-ink;
            if (reg==3 && gray) {
                second=0x80|5;
                last=1;
            }
        }
        return {1,first,second,last,0,1,1};
    }

    // White includes partially cleared pixels. The scratch plane distinguishes
    // them until the rest of their erase runs or new ink covers them.
    struct Plan {
        uint32_t high,low,white,middle,erasing;
#ifdef EEGO_A4_OPTICS
        uint32_t later=0;
#endif
    };
    Plan plan(Target page,History history,unsigned at) const {
        uint32_t base=word(page.base+at);
        uint32_t edge=page.edge ? word(page.edge+at) : 0;
#ifdef EEGO_A4_OPTICS
        if (!enabled) {
            auto bits=grayTransition(base,edge,word(history.white+at),word(history.middle+at));
            return {bits.high,bits.low,bits.white,edge,0};
        }
#endif
        uint32_t white=base & ~edge;
        uint32_t middle=page.edge ? edge & word(history.middle+at) : 0;
#ifdef EEGO_A4_STAGE
        // The unfinished preview still holds black at intended gray dots.
        uint32_t previousEdges=middle;
        if (pending && trackPrimer()) middle=0;
#endif
        uint32_t held=redrawGray ? 0 : middle;
        uint32_t wasWhite=word(history.white+at);
        uint32_t scratch=pending ? word(history.erasing+at) : 0;
        uint32_t owed=white & wasWhite & scratch;
        uint32_t black=~(white | edge);
#ifdef EEGO_A4_STAGE
#ifdef EEGO_A4_OPTICS
        if (probe!=Probe::Off) {
            uint32_t erase=white & ~wasWhite;
            return {(black & wasWhite) | erase,(black & ~wasWhite) | erase,white,0,0};
        }
#endif
        if (page.edge && blackHistory) {
            // Publish only positions reached by this pass. An interruption
            // can immediately plan from those positions without replaying
            // an old pulse. Both solid backgrounds are truly differential.
            uint32_t oldGray=word(history.middle+at);
            if (refining) {
                uint32_t lift=edge & ~oldGray;
                return {(oldGray & black) | lift,lift,white,edge,0};
            }
            uint32_t erase=white & ~(wasWhite | oldGray);
            uint32_t brighten=white & oldGray;
            uint32_t darken=wasWhite & ~white;
            uint32_t heldGray=oldGray & ~white;
            return {darken | erase,brighten | erase,white,heldGray,heldGray ^ edge};
        }
        if (page.edge && fixedEdges()) {
            if (refining) {
                // Only unfinished gray needs a lift. On paper the same
                // scratch bit carries an erase across interrupted turns.
                uint32_t lift=edge & ~middle;
                return {(lift & scratch) | owed,(lift & ~scratch) | owed,white,edge,0};
            }
            uint32_t erase=white & ~wasWhite;
            uint32_t field=edge ? grayField(page.edge,at) : 0;
            uint32_t stroke=edge & ~field;
            uint32_t settled=stroke;
            // A retained black dot already received both pulses. This also
            // covers an interrupted field primer that has yet to lift.
            if (deepInk(mode)) black&=wasWhite | word(history.middle+at);
            if (mode==Waveform::DirectGray || darkText(mode) || deepInk(mode)) {
                // Hold an unchanged edge. Old black under an incoming
                // edge needs white only, available in the finishing pass.
                settled&=wasWhite | middle;
                stroke&=wasWhite;
            }
            uint32_t brief=field & ((wasWhite & ~dots(balance.paper,at)) |
                                   (middle & ~dots(balance.middle,at)));
            // Recent antialiased edges can persist through intervening
            // paper. Add at most one white frame on a fraction of them.
            // Never shorten the field lift based on accumulated ink.
            if (field && extraLift) brief&=~(pigment->edges(at/4) & ~dots(16-extraLift,at));
            // Keep the full lift on the most heavily inked strokes.
            uint32_t overInk=edge & ~field & ~settled;
            if (overInk) brief|=overInk & ~pigment->level[3][at/4] & dots(2,at);
            return {black | field | erase,stroke | erase,white,settled,erase | owed | brief};
        }
#endif
        if (refining && previewFrames==18) {
            uint32_t lift=edge & ~held;
#ifdef EEGO_A4_STAGE
            if (pigment && extraLift && !trackEdges()) {
                // Promote a fraction of heavily inked gray from three to
                // four white frames, or from four to six at half density.
                uint32_t dark=lift & pigment->level[3][at/4];
                uint32_t longer=dark & scratch & ~dots(16-extraLift,at);
                uint32_t longest=dark & ~scratch & ~dots(16-(extraLift+1)/2,at);
                // Use the existing short lift on lingering paper. An
                // active erase already pays its own white remainder.
                uint32_t paper=white & ~owed & pigment->agingPaper(at/4);
                return {(lift & scratch & ~longer) | longest | owed | paper,
                        (lift & ~scratch) | longer | owed,white,edge,0};
            }
#ifdef EEGO_A4_OPTICS
            if (delayedPaper) {
                // Keep the full erase before gray. For other destinations,
                // use the short gray lift on paper too. Recheck the actual
                // next target before paying the last three frames.
                uint32_t later=splitPaper ? owed & ~word(forecast.edge+at) : 0;
                uint32_t finish=word(delayedPaper+at) & white;
                return {(lift & scratch) | owed | finish,(lift & ~scratch) | (owed & ~later),white,edge,0,later};
            }
#endif
#endif
            return {(lift & scratch) | owed,(lift & ~scratch) | owed,white,edge,0};
        }
        if (refining) return {black | owed,(edge & ~held) | owed,white,edge,0};
        uint32_t erased=white & ~wasWhite;
        uint32_t finish=erased;
        // The scratch bit describes erase debt on paper and origin on
        // a new gray edge. A replacement uses the confirmed white mask
        // to prevent an origin bit from shortening a fresh erase.
        uint32_t fromPaper=previewFrames==18 ? edge & wasWhite : 0;
        if (redrawGray==2) fromPaper|=middle;
        uint32_t shorter=0;
#ifdef EEGO_A4_STAGE
        if (trim && !pending) shorter=middle;
        if (!pending && onset!=Onset::Normal) {
            uint32_t dark=pigment->level[3][at/4];
            // Repeated black already at high exposure needs no drive.
            // Keep this separate from held gray in the published masks.
            uint32_t retained=black & dark & ~wasWhite & ~word(history.middle+at);
            black&=~retained;
            if (trackEdges()) {
                uint32_t old=pigment->edges(at/4);
                // Assign extra white only to earlier edges. Save this
                // before the new page contributes its own gray dots.
                fromPaper&=~(old & ~dots(16-extraLift,at));
                shorter=(onset==Onset::Ease ? black : edge) & (dark | old);
            } else if (onset==Onset::Fresh) {
                uint32_t fresh=white & wasWhite & ~dark;
                if (fresh) shorter=nearInk(page,at) & fresh;
            } else if (onset==Onset::Short) shorter=black & dark;
            else shorter=edge & dark;
        } else if (!pending) {
            if (solidFrames && !spread) shorter=black;
            if (spread && (white & wasWhite)) shorter=nearInk(page,at) & white & wasWhite;
        }
#ifdef EEGO_A4_OPTICS
        if (forecast.base) {
            uint32_t next=word(forecast.base+at);
            uint32_t gray=word(forecast.edge+at);
            if (solidFrames && !spread) shorter&=next & ~gray;
            // Every old stroke gets the initial erase. Save the remaining
            // debt for paper and gray, including a future gray over ink.
            if (eraseFrames) finish&=next | gray;
        }
        if (balance.shortInk && shortened)
            fromPaper|=edge & ~wasWhite & ~previousEdges & dots(balance.shortInk,at);
#endif
        if (balance.paper) fromPaper&=~(wasWhite & dots(balance.paper,at));
        if (!pending && balance.middle) fromPaper&=~(middle & dots(balance.middle,at));
        // The scratch bit selects a future lift. When a turn cancels
        // that lift, only the primer has actually reached the glass.
        if (pending && balance.unfinished)
            fromPaper|=previousEdges & dots(balance.unfinished,at);
#endif
        return {((black | edge) & ~(held | shorter)) | erased,erased | owed | shorter,white,held,finish | fromPaper};
    }

    void upload(auto& bus,Target page,History history) {
        for (bool low:{false,true}) {
            bus.cmd(low ? 0x13 : 0x10);
            auto&& txn=bus.beginTxn();
            Rows rows;
            uint8_t line[96];
            for (int y=551;y>=0;--y) {
                if (low && history.lowPlane) {
                    rows.write(txn,history.lowPlane+96*y,96);
                    continue;
                }
                for (unsigned x=0;x<96;x+=4) {
                    auto bits=plan(page,history,96*y+x);
                    if (history.lowPlane) std::memcpy(history.lowPlane+96*y+x,&bits.low,4);
                    std::memcpy(line+x,low ? &bits.low : &bits.high,4);
                }
                rows.write(txn,line,96);
            }
            std::memset(line,0,96);
            for (unsigned i=0;i<48;++i) rows.write(txn,line,96);
            rows.finish(txn);
        }
        const uint8_t interval=0;
        bus.cmdData(0x50,&interval,1);
        for (unsigned i=0;i<5;++i) {
            auto record=waveform(page.edge!=nullptr,i);
            bus.cmdData(0x20+i,record.data(),record.size());
        }
    }

    // The controller retains RAM across idle power-off. Only a confirmed
    // refresh may publish the new history, even when both planes are ready.
    void drive(auto& bus,Target page,History history,auto refresh) {
#ifdef EEGO_A4_STAGE
        if (!ready()) upload(bus,page,history);
        if (loading()) {
            if (early) {
                refresh();
                if (!confirmed) {
                    transfer=Transfer::Normal;
                    early=0;
                    return;
                }
            }
            staged=page;
            transfer=Transfer::Ready;
            // A refresh may change controller RAM. Replay both planes
            // from the original history with the remaining pulse budget.
            if (early) upload(bus,page,history);
            return;
        }
        transfer=Transfer::Normal;
        early=0;
#else
        upload(bus,page,history);
#endif
        refresh();
        if (!confirmed) {
            pending=false;
            return;
        }
#ifdef EEGO_A4_STAGE
        // A confirmed Direct Gray lift leaves exactly the target edges.
        // Its preview already published the target white mask. Avoid
        // planning all 423,936 pixels again after the panel is ready.
        if (refining && mode==Waveform::DirectGray && page.edge) {
            std::memcpy(history.middle,page.edge,bytes);
            std::memset(history.erasing,0,bytes);
            pending=false;
            return;
        }
        // Only a settled preview has a free scratch plane. Read both
        // neighboring masks before publishing any changes to history.
        bool correct=border && page.edge && !refining && !pending;
        if (correct) markBorders(page,history);
#endif
        uint32_t remaining=0;
        for (unsigned at=0;at<bytes;at+=4) {
            auto bits=plan(page,history,at);
#ifdef EEGO_A4_STAGE
            if (correct) bits.erasing&=~word(history.erasing+at);
#endif
#ifdef EEGO_A4_STAGE
            if (blackHistory && page.edge) {
                if (!blackHistory->record(at,bits.high,bits.low,refining)) {
                    confirmed=pending=false;
                    return;
                }
                remaining|=bits.erasing;
            } else
#endif
            remaining|=bits.erasing | (~bits.white & ~bits.middle);
#ifdef EEGO_A4_STAGE
#ifdef EEGO_A4_OPTICS
            if (delayedPaper) {
                uint32_t next=refining ? bits.later : word(delayedPaper+at) & bits.white;
                std::memcpy(delayedPaper+at,&next,4);
                remaining|=next;
            }
#endif
            // Remember which dots were given the full gray primer even
            // if this page is replaced before the gray lift can run.
            if (!refining && trackPrimer() && page.edge)
                bits.middle=word(page.edge+at);
#endif
            std::memcpy(history.white+at,&bits.white,4);
            if (page.edge) std::memcpy(history.middle+at,&bits.middle,4);
            std::memcpy(history.erasing+at,&bits.erasing,4);
        }
#ifdef EEGO_A4_OPTICS
        if (!refining) shortened=balance.shortInk && solidFrames && !pending;
#endif
        pending=enabled && !refining && remaining;
#ifdef EEGO_A4_OPTICS
        if (probe!=Probe::Off) pending=false;
#endif
    }
};

// The board owns one panel. Only the foreground display call and its
// synchronous driver use this state. Key sampling never touches it.
#ifdef EEGO_A4_PREDICT
inline Reading reading{.previewFrames=18,.paperLift=3,.redrawGray=2,.trim=2,.border=1};
#else
inline Reading reading;
#endif
}
