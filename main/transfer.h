#pragma once
#include <cstdint>
#include <string>

namespace books {
struct Transfer {
    std::string device, address, file, error;
    unsigned saved = 0, percent = 0;
    uint16_t port = 0;
    bool active = false;
};

void taildrop(const std::string& root, void (*publish)(const Transfer&), bool (*cancelled)());
}
