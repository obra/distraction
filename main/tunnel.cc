#include "network.h"
#include "microlink/taildrop.h"
#ifndef POCKETLINK_DEVICE_NAME
#include "plus_hal.h"
#endif
#include "microlink_internal.h"
#include "esp_timer.h"
#include "lwip/netif.h"
#include "lwip/tcpip.h"
#include "nvs.h"
#include "esp_log.h"

// WireGuard owns netif->state. ESP-IDF's status callback must use its own slot.
static_assert(LWIP_ESP_NETIF_DATA, "Enable CONFIG_ESP_NETIF_BRIDGE_EN to isolate ESP-NETIF from WireGuard");

namespace evener {
namespace {
microlink_t* tunnel = nullptr;
uint32_t hubPeer = 0;
PeerHandshake handshake;

// MicroLink permits ephemeral operation on storage failure. Enrollment of a
// handheld should survive reboot, so check the stored lengths before starting.
bool identitySaved() {
    nvs_handle_t handle;
    if (nvs_open("microlink", NVS_READONLY, &handle) != ESP_OK) return false;
    bool saved = true;
    for (auto key : {"machine_pri", "machine_pub", "wg_private", "wg_public", "disco_pri", "disco_pub"}) {
        size_t size = 0;
        if (nvs_get_blob(handle, key, nullptr, &size) != ESP_OK || size != 32) saved = false;
    }
    nvs_close(handle);
    return saved;
}

struct Route {
    uint32_t assigned;
    RouteState state = RouteState::Missing;
    char address[16]{};
};

// Only the TCP/IP thread may walk the list while MicroLink replaces its netif.
void findRoute(void* context) {
    auto& route = *static_cast<Route*>(context);
    struct netif* iface;
    NETIF_FOREACH(iface) {
        const auto* ip = netif_ip4_addr(iface);
        auto state = wireGuardRoute(route.assigned, lwip_ntohl(ip4_addr_get_u32(ip)), iface->name,
                                    netif_is_up(iface), netif_is_link_up(iface));
        if (state == RouteState::Missing) continue;
        route.state = state;
        if (state == RouteState::Ready) {
            ip4addr_ntoa_r(ip, route.address, sizeof(route.address));
            return;
        }
    }
}
}

void prioritizeHub(const std::string& host) {
    hubPeer = host.empty() ? 0 : microlink_parse_ip(host.c_str());
}

bool startTunnel() {
    handshake = {};
    microlink_config_t config{};
    config.priority_peer_ip = hubPeer;
#ifdef POCKETLINK_DEVICE_NAME
    config.device_name = POCKETLINK_DEVICE_NAME;
#else
    config.device_name = "evener-metalio";
    if (!plus_hal::PauseForFlash(10000)) return false;
#endif
    config.enable_derp = config.enable_stun = config.enable_disco = true;
    tunnel = microlink_init(&config);
    bool saved = tunnel && identitySaved();
#ifndef POCKETLINK_DEVICE_NAME
    plus_hal::ResumeAfterFlash();
#endif
    if (!saved) ESP_LOGE("Evener", "No persistent Tailscale identity");
    if (saved && microlink_start(tunnel) == ESP_OK) return true;
    if (tunnel) microlink_destroy(tunnel);
    tunnel = nullptr;
    return false;
}

bool stopTunnel() {
    ml_taildrop_map(nullptr);
    if (microlink_stop(tunnel) != ESP_OK) return false;
    ml_taildrop_map(nullptr);
    ml_taildrop_installed(-1, 0, nullptr);
    microlink_destroy(tunnel);
    tunnel = nullptr;
    return true;
}

bool tunnelConnected() {
    return tunnel && microlink_get_state(tunnel) == ML_STATE_CONNECTED;
}

// A linked netif only establishes that *some* peer is up. MicroLink
// publishes per-peer session state for callers outside its manager task.
static bool establish(RouteState route, uint32_t peer) {
    bool ready = ml_wg_mgr_peer_is_up(tunnel, peer);
    if (handshake.target(route, peer, ready, esp_timer_get_time() / 1000)) {
        auto err = ml_wg_mgr_post_request(tunnel, ml_peer_update_t::ML_PEER_REQ_HANDSHAKE, peer);
        if (err != ESP_OK) ESP_LOGW("Evener", "Handshake queue: %s", esp_err_to_name(err));
    }
    return ready;
}

bool peerReady(uint32_t peer) {
    return tunnelConnected() && establish(RouteState::Ready, peer);
}

Status tunnelStatus() {
    switch (microlink_get_state(tunnel)) {
        case ML_STATE_NEEDS_LOGIN: {
            char url[MICROLINK_AUTH_URL_MAX]{};
            if (microlink_get_auth_url(tunnel, url, sizeof(url)) == ESP_OK)
                return {Stage::Login, url};
            break;
        }
        case ML_STATE_CONNECTED: {
            Route route{microlink_get_vpn_ip(tunnel)};
            if (tcpip_callback_wait(findRoute, &route) != ERR_OK) break;
            if (route.address[0]) return {Stage::Online, route.address};
            // WireGuard drops link when no sessions remain. Ask the peer worker
            // to start one before the reader can open its route-bound socket.
            auto peer = hubPeer;
#ifdef EDITION_HOST
            if (!peer) peer = microlink_parse_ip(EDITION_HOST);
#endif
            establish(route.state, peer);
            break;
        }
        case ML_STATE_AUTH_FAILED: return {Stage::Denied, {}};
        case ML_STATE_ERROR: return {Stage::Failed, {}};
        default: break;
    }
    return {Stage::Connecting, {}};
}
}

#ifndef POCKETLINK_DEVICE_NAME
// The pinned peer cache calls nvs_commit after a successful set. Commit here
// too so the complete write is covered by the board's flash exclusion window.
extern "C" esp_err_t evener_cache_peers(nvs_handle_t handle, const char* key,
                                        const void* data, size_t size) {
    if (!plus_hal::PauseForFlash(10000)) return ESP_ERR_TIMEOUT;
    auto result = nvs_set_blob(handle, key, data, size);
    if (result == ESP_OK) result = nvs_commit(handle);
    plus_hal::ResumeAfterFlash();
    return result;
}
#endif
