#include "network.h"
#include <cstring>

namespace evener {
bool Profile::valid() const {
    return ssid[0] && ssid[32] == 0 && password[64] == 0;
}

bool Profile::joined(const pocket::WifiConnectionView& wifi) const {
    return valid() && wifi.connected && !wifi.connecting && !wifi.ip.empty() && wifi.ssid == ssid;
}

Status Tailnet::update(uint32_t connection, bool clock, bool restart) {
    const bool wifi = connection != 0;
    restart = restart || previous != connection;
    previous = connection;
    if (!wifi || restart) failed = false;
    if (running && (stopping || !wifi || !clock || restart)) {
        // A timed-out stop still owns its workers. Finish it even if Wi-Fi came back.
        stopping = !stopTunnel();
        if (stopping) return {Stage::Stopping, {}};
        running = false;
    }
    if (!wifi) return {};
    if (!clock) return {Stage::Clock, {}};
    if (!running && !failed) {
        running = startTunnel();
        failed = !running;
    }
    if (!running) return {Stage::Failed, {}};
    return tunnelStatus();
}

static bool tailnetAddress(uint32_t ip) {
    return (ip & 0xffc00000u) == 0x64400000u;
}

RouteState wireGuardRoute(uint32_t assigned, uint32_t address, const char name[2], bool up, bool linked) {
    if (!tailnetAddress(assigned) || assigned != address ||
        std::memcmp(name, "wg", 2) != 0 || !up) return RouteState::Missing;
    return linked ? RouteState::Ready : RouteState::LinkDown;
}

uint32_t PeerHandshake::target(RouteState route, uint32_t peer, bool established, int64_t nowMs) {
    if (route == RouteState::Missing || established || !tailnetAddress(peer)) return 0;
    if (peer == lastPeer && nowMs < retryAt) return 0;
    // Match MicroLink's TCP handshake interval, including when its queue is full.
    lastPeer = peer;
    retryAt = nowMs + 5000;
    return peer;
}
}
