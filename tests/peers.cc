#include "microlink/taildrop.h"
#include "cJSON.h"
#include <cassert>
#include <cstring>
#include <string>

static void update(const std::string& json) {
    auto* response = cJSON_Parse(json.c_str());
    assert(response);
    ml_taildrop_map(response);
    cJSON_Delete(response);
}

int main() {
    constexpr uint32_t address = 0x64400002;
    unsigned char key[32] = {1};
    auto host = cJSON_CreateObject();
    ml_taildrop_hostinfo(host);
    assert(!cJSON_HasObjectItem(host, "Services"));
    ml_taildrop_enable(true);
    assert(ml_taildrop_changed());
    ml_taildrop_hostinfo(host);
    assert(!ml_taildrop_changed());
    auto service = cJSON_GetArrayItem(cJSON_GetObjectItem(host,"Services"), 0);
    assert(service && !strcmp(cJSON_GetStringValue(cJSON_GetObjectItem(service,"Proto")),"peerapi4"));
    assert(cJSON_GetNumberValue(cJSON_GetObjectItem(service,"Port")) == ML_TAILDROP_PORT);
    cJSON_Delete(host);

    const std::string self = R"("Node":{"User":6000000000000001,"CapMap":{"https://tailscale.com/cap/file-sharing":[]}})";
    const std::string peer = R"("ID":73,"Addresses":["100.64.0.2/32"],"Key":"nodekey:01)" + std::string(62,'0') + "\"";
    const std::string mine = peer + R"(,"User":6000000000000001)";
    const auto full = "{" + self + ",\"Peers\":[{" + mine + "}]}";
    update(R"({"Node":{"Name":"reader-3.example.invalid.","User":6000000000000001,"CapMap":{"https://tailscale.com/cap/file-sharing":[]}}})");
    char name[64]{};
    ml_taildrop_name(name,sizeof(name));
    assert(!strcmp(name,"reader-3"));
    update(full);
    assert(!ml_taildrop_sender(address));
    ml_taildrop_installed(0, address, key);
    assert(ml_taildrop_sender(address) == 73 && !ml_taildrop_sender(address+1));
    const std::string nullable = R"({"Node":{"Tags":null,"User":6000000000000001,"CapMap":{"https://tailscale.com/cap/file-sharing":[]}},"Peers":[{)" + mine + R"(,"Tags":null}]})";
    update(nullable);
    assert(ml_taildrop_sender(address) == 73);
    update(R"({"Peers":null,"PeersChangedPatch":[{"NodeID":73,"Online":true}]})");
    assert(ml_taildrop_sender(address) == 73);
    for (auto extra : {R"(,"Tags":false)", R"(,"Tags":["tag:shared"])",R"(,"UnsignedPeerAPIOnly":true)",R"(,"Expired":true)"}) {
        update("{\"PeersChanged\":[{" + mine + extra + "}]}");
        assert(!ml_taildrop_sender(address));
        update(full);
    }
    update("{\"PeersChanged\":[{" + peer + ",\"User\":6000000000000002}]}");
    assert(!ml_taildrop_sender(address));
    for (auto delta : {R"({"PeersRemoved":[73]})", R"({"Peers":[]})", R"({"Node":{"User":6000000000000001}})",
                       R"({"PeersChangedPatch":[{"NodeID":73,"Key":"nodekey:bad"}]})"}) {
        update(full);
        assert(ml_taildrop_sender(address));
        update(delta);
        assert(!ml_taildrop_sender(address));
    }
    update(full);
    key[1] = 2;
    ml_taildrop_installed(1, address, key);
    assert(!ml_taildrop_sender(address));
    ml_taildrop_installed(0, 0, nullptr);
    assert(!ml_taildrop_sender(address));
    key[1] = 0;
    ml_taildrop_installed(1, address, key);
    assert(ml_taildrop_sender(address));
    ml_taildrop_map(nullptr);
    assert(!ml_taildrop_sender(address));
    update(full);
    ml_taildrop_enable(false);
    assert(ml_taildrop_changed());
    assert(!ml_taildrop_sender(address));
}
