#pragma once

#include "pocket_wifi.h"
#include "pocket_wifi_connection.h"

namespace evener {
struct Profile {
    char ssid[33]{};
    char password[65]{};

    bool valid() const;
    bool joined(const pocket::WifiConnectionView& wifi) const;
};

// The initial association can fail before the worker has a live link to
// monitor. Keep the saved target for the same bounded reconnect policy.
inline bool canRejoin(const pocket::WifiConnectionView& wifi) {
    using enum pocket::WifiFailure;
    return !wifi.connected && !wifi.connecting && !wifi.scanning && !wifi.ssid.empty() &&
           (wifi.failure == Association || wifi.failure == Timeout || wifi.failure == NoIp);
}

enum class Stage { Offline, Clock, Connecting, Login, Online, Denied, Failed, Stopping };
struct Status {
    Stage stage = Stage::Offline;
    std::string detail;
    bool operator==(const Status&) const = default;
};

// One worker owns the tunnel, including teardown after a radio change.
class Tailnet {
public:
    Status update(uint32_t connection, bool clock, bool restart = false);

private:
    uint32_t previous = 0;
    bool running = false;
    bool stopping = false;
    bool failed = false;
};

bool startTunnel();
void prioritizeHub(const std::string& host);
bool stopTunnel();
Status tunnelStatus();
bool tunnelConnected();
bool peerReady(uint32_t peer);
bool bindWireGuard(int fd, uint16_t port, std::string* address = nullptr);

enum class RouteState { Missing, LinkDown, Ready };
RouteState wireGuardRoute(uint32_t assigned, uint32_t address, const char name[2], bool up, bool linked);

class PeerHandshake {
public:
    uint32_t target(RouteState route, uint32_t peer, bool established, int64_t nowMs);

private:
    uint32_t lastPeer = 0;
    int64_t retryAt = 0;
};
}
