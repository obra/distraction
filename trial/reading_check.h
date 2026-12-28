#pragma once
#include "screen.h"

// Compiled only into a diagnostic trial. The check never pairs, sends,
// changes a reading flag or selects a boot slot. A real input takes over.
namespace evener {
class ReadingCheck {
public:
    bool atTurns() const { return phase == First; }
    void stop() { phase = Done; }
    int64_t pauseUs() const {
        if (phase == Receive) return 30000000;  // Observe the static library after rapid turns.
        return phase == Reverse && rounds <= 5 && (rounds & 1) ? 1400000 : 0;
    }
    bool tap(const Screen& screen, const Snapshot& state, Stage network, uint32_t revision, int& x, int& y) {
        if (phase == Done || last == revision) return false;
        if (phase == Start && !state.books) phase = Edition;
        if (phase >= Edition && (!state.issue || !state.issue->paired || !state.issue->error.empty())) {
            stop();
            return false;
        }
        for (const auto& button : screen.controls()) {
            auto hit = [&](Phase next) {
                x = button.x + button.width/2;
                y = button.y + button.height/2;
                last = revision;
                phase = next;
                return true;
            };
            if (phase == Start && screen.homeVisible() && button.action == Action::Books) return hit(Shelf);
            if (screen.booksVisible() && state.books) {
                using books::Op;
                auto& view = *state.books;
                auto command = button.book.op;
                if (phase == Shelf && !view.rows.empty() &&
                    (view.card ? command == Op::Sample : command == Op::Select)) return hit(Plate);
                if (phase == Plate && command == Op::Illustration) return hit(Detail);
                if (phase == Detail && view.mode == books::Mode::Illustration && command == Op::Read)
                    return hit(First);
                if (phase == First && view.sheet && view.sheet->pictures.size() && command == Op::Next)
                    return hit(rounds++ < 20 ? Reverse : Note);
                if (phase == Reverse && command == Op::Previous) return hit(First);
                if (phase == Note && command == Op::Follow) return hit(Return);
                if (phase == Note && view.sheet && view.sheet->links.empty() && command == Op::Next)
                    return hit(Note);
                if (phase == Return && view.section == 2 && command == Op::Return) return hit(Back);
                if (phase == Back && view.section == 0 && command == Op::Menu) return hit(Menu);
                if (phase == Menu && command == Op::Type) return hit(Settings);
                if (phase == Settings && command == Op::Fonts) return hit(Faces);
                if (phase == Faces && command == Op::Select && button.book.index == 1) return hit(Sans);
                if (phase == Sans && view.fontReady && view.format.font == "Grotesk" && command == Op::Read)
                    return hit(Resume);
                if (phase == Resume && command == Op::Menu) return hit(Navigate);
                if (phase == Navigate && command == Op::Contents) return hit(Contents);
                if (phase == Contents && command == Op::Explore && button.book.index == 1) return hit(Pages);
                if (phase == Pages && command == Op::ReadHere) return hit(LowWater);
                if (phase == LowWater && view.section == 1 && command == Op::Menu) return hit(Exit);
#ifdef EVENER_TRANSFER_CHECK
                if (phase == Exit && view.card) {
                    if (command == Op::Shelf) return hit(Receive);
                    continue;
                }
                if (phase == Receive && view.mode == books::Mode::Shelf && command == Op::Receive &&
                    network == Stage::Online) return hit(Saved);
                if (phase == Saved && view.mode == books::Mode::Receive && state.incoming && !state.incoming->active &&
                    command == Op::Shelf) return hit(Finished);
                if (phase == Finished && view.mode == books::Mode::Shelf && button.action == Action::Home)
                    return hit(Edition);
#endif
                if (phase == Exit && button.action == Action::Home) return hit(Edition);
            }
            if (!state.issue || state.issue->busy) continue;
            const auto& issue = *state.issue;
            if (phase == Edition && screen.homeVisible() && network == Stage::Online &&
                button.action == Action::Edition) return hit(Headline);
            if (!screen.editionVisible()) continue;
            if (phase == Headline && !issue.rows().empty() && button.news.action == News::Open &&
                button.news.row == 0) return hit(issue.rows().front().sources.empty() ? Article : Headline);
            if (phase == Article && issue.article && button.news.action == News::Back) return hit(List);
            if (phase == List && issue.grouped() && button.news.action == News::Back) return hit(List);
            if (phase == List && !issue.grouped() && !issue.article && button.action == Action::EditionMenu)
                return hit(ChooseFeeds);
            if (phase == ChooseFeeds && button.news.action == News::Feeds) return hit(Directory);
            if (phase == Directory && issue.directory && button.action == Action::Home) return hit(Done);
        }
        return false;
    }
private:
    enum Phase { Start, Shelf, Plate, Detail, First, Reverse, Note, Return, Back, Menu, Settings, Faces, Sans, Resume, Navigate, Contents, Pages, LowWater, Exit,
                 Receive, Saved, Finished, Edition, Headline, Article, List, ChooseFeeds, Directory, Done } phase = Start;
    unsigned rounds = 0;
    uint32_t last = 0;
};
}
