#include "link_state.h"
#include <cassert>

using namespace evener;

namespace {
int starts = 0;
bool stopped = true;
}
bool evener::startTunnel() { ++starts; return true; }
bool evener::stopTunnel() { return stopped; }
Status evener::tunnelStatus() { return {Stage::Login, "https://login.tailscale.com/a/example"}; }

int main() {
    pocketlink::Credentials credentials;
    pocket::WifiConnectionView wifi;
    wifi.ssid = "Workshop";
    wifi.connection_id = 7;
    wifi.connected = true;
    wifi.ip = "192.0.2.4";
    assert(credentials.select(wifi.ssid,"workshop",7));
    // Changing the password for the currently associated SSID needs a new lease.
    assert(!credentials.confirmed(wifi));
    ++wifi.connection_id;
    wifi.connecting = true;
    assert(!credentials.confirmed(wifi));
    wifi.connecting = false;
    wifi.ssid = "Lobby";
    assert(!credentials.confirmed(wifi));
    wifi.ssid = "Workshop";
    assert(credentials.confirmed(wifi));

    assert(!credentials.select("","",8));
    assert(!credentials.select(std::string(33,'a'),"",8));
    assert(!credentials.select("Lobby",std::string("password\0more",13),8));
    assert(!credentials.select("Lobby","short",8));
    assert(!credentials.select("Lobby",std::string(64,'z'),8));
    assert(credentials.confirmed(wifi));
    assert(credentials.select("Lobby","",8));
    assert(credentials.profile.password[0] == 0);
    assert(credentials.select(std::string(32,'a'),std::string(64,'b'),8));
    assert(credentials.profile.valid());

    Tailnet tunnel;
    assert(tunnel.update(8,false).stage == Stage::Clock && starts == 0);
    auto login = tunnel.update(8,true);
    assert(login.stage == Stage::Login && !login.detail.empty());
    stopped = false;
    assert(tunnel.update(0,false).stage == Stage::Stopping);
    assert(tunnel.update(9,true).stage == Stage::Stopping && starts == 1);
    stopped = true;
    assert(tunnel.update(9,true).stage == Stage::Login && starts == 2);
}
