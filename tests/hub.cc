#include "hub.h"
#include <cassert>
#include <cJSON.h>
#include <sodium.h>
#include <fstream>
#include <iostream>

using namespace evener;

static void officialPairingVector() {
    std::ifstream file("tests/tailnet.json");
    std::string bytes(std::istreambuf_iterator<char>(file), {});
    auto data = cJSON_Parse(bytes.c_str());
    assert(data);
    auto field = [&](const char* name) {
        return std::string(cJSON_GetStringValue(cJSON_GetObjectItem(data, name)));
    };
    auto client = cJSON_GetObjectItem(data, "client");
    Pairing::Secret key;
    auto seed = cJSON_GetStringValue(cJSON_GetObjectItem(client, "secret_key"));
    assert(!sodium_hex2bin(key.data(), key.size(), seed, 64, nullptr, nullptr, nullptr));
    Pairing pair;
    auto text = field("qr");
    assert(pair.begin(text, key));
    assert(pair.code() == field("comparison"));
    assert(pair.destination().authority() == "100.64.1.2:9180");
    auto request = cJSON_Parse(pair.request().c_str());
    assert(cJSON_GetStringValue(cJSON_GetObjectItem(request, "invitation")) == field("invitation"));
    assert(std::string(cJSON_GetStringValue(cJSON_GetObjectItem(request, "publicKey"))) ==
           cJSON_GetStringValue(cJSON_GetObjectItem(client, "public_key")));
    cJSON_Delete(request);
    Hub saved{"100.99.1.2", 9130, "test"};
    assert(pair.receive(field("pending_reply"), saved) == Claim::Pending);
    assert(pair.receive(field("rejected_reply"), saved) == Claim::Rejected);
    assert(pair.receive(R"({"state":"expired"})", saved) == Claim::Expired);
    for (auto name : {"envelope_for_rival", "envelope_foreign_host", "envelope_foreign_flags",
                      "envelope_foreign_port", "envelope_foreign_scheme", "envelope_spaced_credential",
                      "envelope_oversized_credential"}) {
        auto reply = R"({"state":"approved","envelope":")" + field(name) + R"("})";
        assert(pair.receive(reply, saved) == Claim::Invalid);
        assert(saved.token == "test" && saved.port == 9130);
    }
    assert(pair.receive(field("approved_reply"), saved) == Claim::Approved);
    assert(saved.valid() && saved.token == field("token") && saved.host == "100.64.1.2");
    auto record = saved.stored();
    auto restored = Hub::restore(record);
    assert(restored.valid() && restored.token == saved.token && restored.authority() == saved.authority());
    assert(!Hub::restore(record.substr(0, 8)).valid());
    assert(!Hub::restore(record.substr(0, record.size()-1)).valid());
    assert(!Hub::restore(record + "x").valid());
    assert(!Hub::restore("100.64.1.2:0\nbad").valid());
    assert(!Hub::restore("192.0.2.8:9180\ntest").valid());
    assert(!pair.begin(text + "00", key));
    assert(!pair.begin(text.substr(1), key));
    assert(!pair.begin(text.substr(0, 23) + "00" + text.substr(25), key));
    assert(!pair.begin(text.substr(0, 23) + "03" + text.substr(25), key));
    assert(!pair.begin(text.substr(0, 81) + "3139322e302e322e3130" + text.substr(101), key));
    cJSON_Delete(data);
}

static void pairedHubs() {
    Hub a{"100.64.0.1", 9180, "first"}, b{"100.64.0.2", 9180, "second"};
    Hubs list;
    assert(list.restore(a.stored()));
    assert(list.current().token == "first" && list.stored() == a.stored());
    assert(list.pair(b) && list.current().token == "second");
    assert(list.addresses() == std::vector<std::string>({b.authority(), a.authority()}));
    assert(!list.forget(b.authority()) && !list.select("unknown"));
    assert(list.select(a.authority()) && list.current().token == "first");
    auto saved = list.stored();
    Hubs reboot;
    assert(reboot.restore(saved) && reboot.current().authority() == a.authority());
    assert(!reboot.restore(saved + "bad") && !reboot.restore(saved + a.stored()));
    assert(reboot.stored() == saved);
    assert(reboot.pair({"100.64.0.3", 9180, "third"}));
    assert(reboot.pair({"100.64.0.4", 9180, "fourth"}));
    assert(!reboot.pair({"100.64.0.5", 9180, "fifth"}));
    assert(!reboot.pair({"192.0.2.4", 9180, "not-tailnet"}));
    b.token = "renewed";
    assert(reboot.pair(b) && reboot.current().token == "renewed");
    assert(reboot.addresses().size() == 4 && reboot.forget(a.authority()));
    assert(!reboot.select(a.authority()) && reboot.stored().find("first") == std::string::npos);
}

int main() {
    pairedHubs();
    assert(sodium_init() >= 0);
    officialPairingVector();
    std::cout << "Hub checks passed\n";
}
