#include "link.h"
#include "link_state.h"
#include "esp_heap_caps.h"
#include "esp_netif_sntp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "microlink_internal.h"
#include "nvs.h"
#include <atomic>
#include <mutex>

namespace {
using namespace evener;
std::mutex guard;
pocketlink::Credentials credentials;
Status displayed;
bool storageError = false;
std::atomic<bool> synced = false;
uint32_t clockConnection = 0;
bool clockStarted = false;

// The main task owns Wire and the live tunnel. Hand the tunnel to this
// worker only for startup and teardown, with all clients marked offline.
TaskHandle_t worker = nullptr;
Tailnet session;
std::atomic<bool> changing = false;
uint32_t active = 0;
std::string selectedPeer, activePeer;

bool loadWifi() {
    nvs_handle_t handle;
    auto err = nvs_open("distraction", NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return true;
    if (err != ESP_OK) return false;
    Profile profile;
    size_t length = sizeof(profile);
    err = nvs_get_blob(handle,"wifi",&profile,&length);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return true;
    if (err != ESP_OK || length != sizeof(profile) || !profile.valid() ||
        !credentials.select(profile.ssid,profile.password,0)) return false;
    credentials.pending = false;
    return true;
}

bool saveWifi() {
    nvs_handle_t handle;
    if (nvs_open("distraction", NVS_READWRITE, &handle) != ESP_OK) return false;
    auto err = nvs_set_blob(handle,"wifi",&credentials.profile,sizeof(credentials.profile));
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err == ESP_OK;
}

bool roomForTunnel() {
    // The four pinned tasks and FreeRTOS queues live in internal memory.
    // The context, two TLS sessions and map can use external RAM on A4.
    constexpr size_t stacks = ML_TASK_NET_IO_STACK + ML_TASK_DERP_TX_STACK +
                              ML_TASK_COORD_STACK + ML_TASK_WG_MGR_STACK;
    constexpr size_t queues = ML_DERP_TX_QUEUE_DEPTH*sizeof(ml_derp_tx_item_t) +
        (ML_DISCO_RX_QUEUE_DEPTH+ML_WG_RX_QUEUE_DEPTH+ML_STUN_RX_QUEUE_DEPTH)*sizeof(ml_rx_packet_t) +
        ML_COORD_CMD_QUEUE_DEPTH*sizeof(ml_coord_cmd_t) + ML_PEER_UPDATE_QUEUE_DEPTH*sizeof(void*);
    constexpr size_t tls = CONFIG_MBEDTLS_SSL_IN_CONTENT_LEN + CONFIG_MBEDTLS_SSL_OUT_CONTENT_LEN;
#ifdef CONFIG_ML_CTRL_STREAMING_MAP_FETCH
    // The stream starts with separate 8 KiB frame and message buffers.
    constexpr size_t map = 2*8192;
#else
    constexpr size_t map = ML_H2_BUFFER_SIZE;
#endif
    constexpr size_t internal = stacks+queues+16*1024;
    constexpr unsigned caps = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    return heap_caps_get_free_size(caps) >= internal &&
           heap_caps_get_largest_free_block(caps) >= ML_TASK_DERP_TX_STACK &&
           heap_caps_get_free_size(MALLOC_CAP_8BIT) >= internal+sizeof(microlink_t)+2*tls+map &&
           heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) >= std::max(sizeof(microlink_t),map);
}

void lifecycle(void*) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        while (session.update(active,active != 0).stage == Stage::Stopping)
            vTaskDelay(pdMS_TO_TICKS(200));
        changing = false;
    }
}

void transition(uint32_t connection) {
    active = connection;
    displayed = {active ? Stage::Connecting : Stage::Stopping,{}};
    changing = true;
    xTaskNotifyGive(worker);
}

Status wifiStatus(const pocket::WifiConnectionView& wifi) {
    if (wifi.connecting || !wifi.startup_complete) return {Stage::Connecting,"Joining Wi-Fi"};
    if (!wifi.ready) return {Stage::Failed,"Wi-Fi could not start"};
    if (wifi.failure == pocket::WifiFailure::Authentication)
        return {Stage::Failed,"Check Wi-Fi password"};
    if (storageError) return {Stage::Failed,"Cannot read saved Wi-Fi"};
    return {Stage::Offline,wifi.ssid.empty() ? "Choose Wi-Fi" : "Wi-Fi disconnected"};
}
}

bool pocket::ReadApplicationWifi(std::vector<WifiNetwork>* networks, std::string*) {
    std::lock_guard lock(guard);
    networks->clear();
    const auto& profile = credentials.profile;
    if (profile.valid()) networks->push_back({profile.ssid,profile.password});
    return true;
}

namespace pocketlink {
void begin() {
    if (worker) return;
    storageError = !loadWifi();
    if (xTaskCreate(lifecycle,"link",6144,nullptr,3,&worker) != pdPASS) {
        displayed = {Stage::Failed,"Not enough RAM for Wi-Fi"};
        return;
    }
    pocket::StartWifiConnection();
}

bool join(const std::string& ssid, const std::string& password) {
    if (!worker) return false;
    Credentials requested;
    if (!requested.select(ssid,password,pocket::WifiConnectionSnapshot().connection_id)) return false;
    std::lock_guard lock(guard);
    if (!pocket::RequestWifiConnect(ssid)) return false;
    credentials = requested;
    displayed = {Stage::Connecting,"Joining Wi-Fi"};
    return true;
}

void prioritizeHub(const std::string& host) {
    selectedPeer = host;
}

void tick() {
    if (!worker || changing) return;
    auto wifi = pocket::WifiConnectionSnapshot();
    auto connection = wifi.connected && !wifi.connecting && !wifi.ip.empty() ? wifi.connection_id : 0;
    if (credentials.confirmed(wifi)) {
        storageError = !saveWifi();
        credentials.pending = false;
    }
    if (active && (active != connection || selectedPeer != activePeer)) {
        transition(0);
        return;
    }
    if (connection != clockConnection) {
        if (clockStarted) esp_netif_sntp_deinit();
        clockConnection = connection;
        clockStarted = synced = false;
        if (connection) {
            esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
            config.sync_cb = [](timeval*) { synced = true; };
            clockStarted = esp_netif_sntp_init(&config) == ESP_OK;
        }
    }
    if (!connection) displayed = wifiStatus(wifi);
    else if (!clockStarted) displayed = {Stage::Failed,"Cannot start time sync"};
    else if (!synced) displayed = {Stage::Clock,{}};
    else if (!active) {
        if (!roomForTunnel()) {
            displayed = {Stage::Failed,"Not enough RAM for Tailscale"};
            return;
        }
        activePeer = selectedPeer;
        evener::prioritizeHub(activePeer);
        transition(connection);
    } else {
        displayed = session.update(connection,true);
        if (storageError && displayed.stage == Stage::Online) displayed.detail = "Wi-Fi not saved";
    }
}

bool shutdown() {
    if (changing) return false;
    if (active) {
        transition(0);
        for (int i=0; i<500 && changing; ++i) vTaskDelay(pdMS_TO_TICKS(10));
        if (changing) return false;
    }
    if (pocket::SuspendWifiConnection(5000)) return true;
    pocket::ResumeWifiConnection();
    return false;
}

evener::Status status() { return displayed; }
bool online() { return displayed.stage == Stage::Online; }
}
