#pragma once
#include <SDL.h>
#include <chrono>

// Let a decoder yield to a queued tap or key without consuming it.
inline bool readerInputPending() {
    static Uint64 next=0;
    auto now=SDL_GetTicks64();
    if (now<next) return false;
    next=now+8;
    SDL_PumpEvents();
    return SDL_HasEvent(SDL_QUIT) || SDL_HasEvent(SDL_MOUSEBUTTONDOWN) ||
           SDL_HasEvent(SDL_MOUSEWHEEL) || SDL_HasEvent(SDL_KEYDOWN);
}

// While a read is running, wake on its reply instead of the idle frame timer.
// Pick up Cancel or Quit before handing the new page to the input loop.
inline SDL_Event readerInput(const auto& pending,int idleMs) {
    SDL_Event event{};
    if (!pending.valid()) {
        if (!SDL_WaitEventTimeout(&event,idleMs)) return {};
    } else if (!SDL_PollEvent(&event)) {
        pending.wait_for(std::chrono::milliseconds(8));
        SDL_PollEvent(&event);
    }
    return event;
}
