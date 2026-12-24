#pragma once

#include "network.h"
#include "pocket_wifi_connection_model.h"
#include <cstring>

namespace pocketlink {
struct Credentials {
    evener::Profile profile;
    uint32_t attemptedOn = 0;
    bool pending = false;

    bool select(const std::string& ssid, const std::string& password, uint32_t connection) {
        if (!pocket::wifi_detail::ValidRawSsid(ssid) ||
            password.find('\0') != password.npos || password.size() > 64 ||
            (!password.empty() && password.size() < 8)) return false;
        if (password.size() == 64 &&
            password.find_first_not_of("0123456789abcdefABCDEF") != password.npos) return false;
        profile = {};
        std::memcpy(profile.ssid,ssid.data(),ssid.size());
        std::memcpy(profile.password,password.data(),password.size());
        attemptedOn = connection;
        pending = true;
        return true;
    }

    bool confirmed(const pocket::WifiConnectionView& wifi) const {
        return pending && wifi.connection_id != attemptedOn && profile.joined(wifi);
    }
};
}
