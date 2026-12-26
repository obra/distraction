#pragma once
#include "wire.h"
#include <iostream>

inline bool liveServices(evener::Wire& wire) {
    auto& hub=wire.liveHub;
    auto& site=wire.liveEdition;
    site.port=8080;
    if (!(std::cin>>hub.host>>hub.port>>hub.token>>site.host>>site.token) ||
        !hub.valid() || !site.valid() || hub.host==site.host || hub.token==site.token) return false;
    wire.loopbackPort=hub.port;
    return true;
}
