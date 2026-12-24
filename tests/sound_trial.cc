#include "../trial/sound.h"
#include <cassert>
#include <climits>

int main() {
    using namespace evener;
    TrialInput input;
    for (char c : std::string_view("badpair\npartial\nprobe")) assert(input.feed(c) == TrialAction::None);
    assert(input.feed('\n') == TrialAction::Probe);
    for (char c : std::string_view("pair")) assert(input.feed(c) == TrialAction::None);
    assert(input.feed('\n') == TrialAction::Pair);
    for (char c : std::string_view("send\ndown")) assert(input.feed(c) == TrialAction::None);
    assert(input.feed('\n') == TrialAction::Down);
    for (char c : std::string_view("up")) assert(input.feed(c) == TrialAction::None);
    assert(input.feed('\n') == TrialAction::Up);
    for (char c : std::string_view("pair-too-long\n\n")) assert(input.feed(c) == TrialAction::None);

    SoundLevels levels;
    int32_t slots[] = {0, -16384, -4096, 32768, INT32_MAX, 0, INT32_MIN, 0};
    levels.add(slots, 2);
    assert(levels.frames == 2 && levels.left == 1 && levels.right == 8 && levels.clipped == 0);
    levels.add(slots+4, 2);
    assert(levels.frames == 4 && levels.left == 524288 && levels.right == 8 && levels.clipped == 2);
    auto digest = trialDigest("abc");
    assert(digest == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}
