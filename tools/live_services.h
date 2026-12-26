#pragma once
#include "wire.h"
#include <iostream>
#include <algorithm>
#include <SDL.h>

inline bool liveServices(evener::Wire& wire) {
    auto& hub=wire.liveHub;
    auto& site=wire.liveEdition;
    site.port=8080;
    if (!(std::cin>>hub.host>>hub.port>>hub.token>>site.host>>site.token) ||
        !hub.valid() || !site.valid() || hub.host==site.host || hub.token==site.token) return false;
    wire.loopbackPort=hub.port;
    return true;
}


// Reserve the left side for A4 and the right for Plus when comparing them.
inline void positionReader(SDL_Window* window, bool left) {
    SDL_Rect bounds;
    if (SDL_GetDisplayUsableBounds(0,&bounds)) return;
    int width,height;
    SDL_GetWindowSize(window,&width,&height);
    if (bounds.w < 1050) return;
    int middle=bounds.x+bounds.w/2+48;
    SDL_SetWindowPosition(window,left ? middle-width-12 : middle+12,
                          bounds.y+std::max(30,(bounds.h-height)/2));
}
