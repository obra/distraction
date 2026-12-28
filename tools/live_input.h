#pragma once
#include <SDL.h>
#include <chrono>

// While a read is running, wake on its reply instead of the idle frame timer.
// Pick up Cancel or Quit before handing the new page to the input loop.
inline SDL_Event readerInput(const auto& pending,int idleMs) {
    SDL_Event event{};
    if (!pending.valid()) SDL_WaitEventTimeout(&event,idleMs);
    else if (!SDL_PollEvent(&event)) {
        pending.wait_for(std::chrono::milliseconds(8));
        SDL_PollEvent(&event);
    }
    return event;
}
