#include "taildrop.h"
#include "cJSON.h"
#ifdef EVENER_TRANSFER_CHECK
#include "esp_log.h"
#endif
#include <arpa/inet.h>
#include <sys/socket.h>
#include <cstring>
#include <map>
#include <mutex>
#include <string>

namespace {
// The coordinator and WireGuard manager use different tasks and a bounded
// queue. An address is trusted only where their current records agree.
struct Peer {
    uint32_t address;
    std::string key;
};
std::mutex guard;
bool enabled = false, advertised = false;
uint64_t owner = 0;
std::string hostname;
std::map<uint64_t, Peer> allowed;
std::map<int, Peer> installed;

auto field = cJSON_GetObjectItemCaseSensitive;
uint64_t id(const cJSON* item) {
    double n = cJSON_GetNumberValue(item);
    return n >= 1 && n < 9007199254740992.0 && n == uint64_t(n) ? uint64_t(n) : 0;
}

bool personal(const cJSON* node) {
    auto tags = field(node, "Tags");
    // The coordinator can encode an unset string slice as JSON null.
    // A nonempty list and any unexpected representation stay ineligible.
    return (!tags || cJSON_IsNull(tags) || (cJSON_IsArray(tags) && !cJSON_GetArraySize(tags))) &&
           !cJSON_IsTrue(field(node, "Expired")) && !cJSON_IsTrue(field(node, "UnsignedPeerAPIOnly"));
}

void update(const cJSON* node) {
    auto number = id(field(node, "ID"));
    allowed.erase(number);
    if (!number || !personal(node) || id(field(node, "User")) != owner) return;
    auto key = cJSON_GetStringValue(field(node, "Key"));
    if (!key || strlen(key) != 72 || strncmp(key, "nodekey:", 8)) return;
    const cJSON* entry;
    cJSON_ArrayForEach(entry, field(node, "Addresses")) {
        auto text = cJSON_GetStringValue(entry);
        if (!text || !std::string(text).ends_with("/32")) continue;
        in_addr ip{};
        if (inet_pton(AF_INET, std::string(text, strlen(text)-3).c_str(), &ip) != 1) continue;
        uint32_t address = ntohl(ip.s_addr);
        if ((address & 0xffc00000u) == 0x64400000u) allowed[number] = {address, key+8};
        return;
    }
}
}

void ml_taildrop_enable(bool on) {
    std::lock_guard lock(guard);
    enabled = on;
}

void ml_taildrop_hostinfo(cJSON* host) {
    std::lock_guard lock(guard);
    advertised = enabled;
    if (!enabled) return;
    auto services = cJSON_AddArrayToObject(host, "Services");
    auto service = cJSON_CreateObject();
    if (!cJSON_AddItemToArray(services, service)) {
        cJSON_Delete(service);
        return;
    }
    cJSON_AddStringToObject(service, "Proto", "peerapi4");
    cJSON_AddNumberToObject(service, "Port", ML_TAILDROP_PORT);
}

void ml_taildrop_map(const cJSON* map) {
    std::lock_guard lock(guard);
    if (!map) {
#ifdef EVENER_TRANSFER_CHECK
        ESP_LOGW("Evener","drop_reset");
#endif
        allowed.clear();
        owner = 0;
        hostname.clear();
        return;
    }
    if (auto self = field(map, "Node")) {
        if (auto name = cJSON_GetStringValue(field(self,"Name")))
            hostname.assign(name,strcspn(name,"."));
        auto user = personal(self) && field(field(self, "CapMap"), "https://tailscale.com/cap/file-sharing")
            ? id(field(self, "User")) : 0;
        if (owner != user) allowed.clear();
        owner = user;
    }
#ifdef EVENER_TRANSFER_CHECK
    if (auto self = field(map, "Node")) {
        auto caps = field(self,"CapMap");
        auto list = field(self,"Capabilities");
        const cJSON* cap;
        bool share = false;
        cJSON_ArrayForEach(cap,list)
            if (cJSON_IsString(cap) && !strcmp(cap->valuestring,"https://tailscale.com/cap/file-sharing")) share = true;
        auto peer = cJSON_GetArrayItem(field(map, "Peers"),0);
        auto rawUser = field(self,"User");
        auto rawCaps = cJSON_GetObjectItem(self,"CapMap");
        ESP_LOGW("Evener","drop_fields=%d%d%d%d%d%d%d%d",!!rawUser,!!cJSON_IsNumber(rawUser),
                 !!cJSON_IsString(rawUser),!!cJSON_IsNull(field(self,"Tags")),!!rawCaps,!!list,
                 !!field(rawCaps,"https://tailscale.com/cap/file-sharing"),!!field(self,"Key"));
        auto addr = cJSON_GetStringValue(cJSON_GetArrayItem(field(peer,"Addresses"),0));
        auto key = cJSON_GetStringValue(field(peer,"Key"));
        ESP_LOGW("Evener","drop_fields=%d%d%d%d%d%d%d%d", !!caps, share, !!id(field(peer,"ID")),
                 !!id(field(peer,"User")), personal(peer), key && strlen(key)==72,
                 addr && !!strstr(addr,"/32"), owner && id(field(peer,"User")) == owner);
    }
#endif
    const cJSON* item;
    auto peers = field(map, "Peers");
    if (peers && !cJSON_IsNull(peers)) allowed.clear();
    if (owner) cJSON_ArrayForEach(item, peers) update(item);
    if (owner) cJSON_ArrayForEach(item, field(map, "PeersChanged")) update(item);
    cJSON_ArrayForEach(item, field(map, "PeersRemoved")) {
        if (auto number = id(item)) allowed.erase(number);
        else allowed.clear();
    }
    cJSON_ArrayForEach(item, field(map, "PeersChangedPatch")) {
        // A rotated key requires a fresh full peer record before accepting uploads.
        if (field(item, "Key") || field(item, "User") || field(item, "Tags") ||
            field(item, "Addresses") || field(item, "Expired") || field(item, "UnsignedPeerAPIOnly"))
            allowed.erase(id(field(item, "NodeID")));
    }
#ifdef EVENER_TRANSFER_CHECK
    auto self = field(map, "Node");
    if (self || field(map,"Peers"))
        ESP_LOGW("Evener","drop_map=%d%d%d%d peers=%d eligible=%u installed=%u",
                 !!self, !!id(field(self,"User")), personal(self), !!owner,
                 cJSON_GetArraySize(field(map,"Peers")), unsigned(allowed.size()), unsigned(installed.size()));
#endif
}

void ml_taildrop_installed(int slot, uint32_t ip, const uint8_t* key) {
    std::lock_guard lock(guard);
    if (slot < 0) installed.clear();
    else if (!key) installed.erase(slot);
    else {
        constexpr char hex[] = "0123456789abcdef";
        std::string encoded;
        for (int i = 0; i < 32; ++i) {
            encoded += hex[key[i] >> 4];
            encoded += hex[key[i] & 15];
        }
        installed[slot] = {ip, encoded};
    }
}

bool ml_taildrop_changed() {
    std::lock_guard lock(guard);
    return enabled != advertised;
}

void ml_taildrop_name(char* name, size_t size) {
    std::lock_guard lock(guard);
    if (size) name[hostname.copy(name,size-1)] = '\0';
}

bool ml_taildrop_authorized() {
    std::lock_guard lock(guard);
    return enabled && owner && !allowed.empty();
}

uint64_t ml_taildrop_sender(uint32_t ip) {
    std::lock_guard lock(guard);
#ifdef EVENER_TRANSFER_CHECK
    bool live = false, routed = false;
    for (const auto& [index,p] : allowed) live |= p.address == ip;
    for (const auto& [index,p] : installed) routed |= p.address == ip;
    if (!live || !routed) ESP_LOGW("Evener","drop_peer=%d%d%d%d",int(enabled), !!owner, int(live), int(routed));
#endif
    if (!enabled || !owner) return 0;
    const Peer* match = nullptr;
    for (const auto& [slot, peer] : installed) {
        if (peer.address != ip) continue;
        if (match) return 0;
        match = &peer;
    }
    if (match)
        for (const auto& [number, peer] : allowed)
            if (peer.address == ip && peer.key == match->key) return number;
    return 0;
}
