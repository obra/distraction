#pragma once

#include "network.h"

namespace pocketlink {
// Run these and the readers' Wire calls on the application task. Poll tick
// before issuing requests and use Wire only while online() is true.
void begin();
// Accept an open network, an 8–63 byte passphrase or a 64-digit hex PSK.
// A true result queues the request. Only a confirmed new link is saved.
bool join(const std::string& ssid, const std::string& password);
void prioritizeHub(const std::string& host);
void tick();
bool shutdown();
evener::Status status();
bool online();
}
