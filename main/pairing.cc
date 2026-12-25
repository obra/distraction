#include "hub.h"
#include "json.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <sodium.h>
#include <sys/socket.h>
#include <arpa/inet.h>

namespace evener {
bool tailnetAddress(const std::string& host) {
    in_addr address{};
    char canonical[INET_ADDRSTRLEN]{};
    return inet_pton(AF_INET, host.c_str(), &address) == 1 &&
           (ntohl(address.s_addr) & 0xffc00000u) == 0x64400000u &&
           inet_ntop(AF_INET, &address, canonical, sizeof(canonical)) && host == canonical;
}
namespace {
std::string hex(const unsigned char* bytes, size_t len) {
    std::string text(len * 2 + 1, 0);
    sodium_bin2hex(text.data(), text.size(), bytes, len);
    text.pop_back();
    return text;
}
std::vector<unsigned char> decode(const std::string& text) {
    if (text.size() > 2304 || text.size() % 2 || text.find_first_not_of("0123456789abcdef") != std::string::npos)
        return {};
    std::vector<unsigned char> bytes(text.size() / 2);
    if (bytes.empty() || sodium_hex2bin(bytes.data(), bytes.size(), text.data(), text.size(),
                                        nullptr, nullptr, nullptr)) return {};
    return bytes;
}
uint16_t number(const unsigned char* p) { return (p[0] << 8) | p[1]; }

std::vector<unsigned char> parseInvitation(const std::string& text, Hub& target) {
    constexpr std::string_view prefix = "EVENER-INVITE1:";
    if (!text.starts_with(prefix)) return {};
    auto data = decode(text.substr(prefix.size()));
    if (data.size() < 38 || memcmp(data.data(), "EVI1", 4) || data[4] != 1 ||
        data[8] != 4 || data.size() != 37u + data[7] ||
        memcmp(data.data() + data.size() - 4, "/rpc", 4)) return {};
    std::string host(reinterpret_cast<char*>(data.data()+33), data[7]);
    uint16_t port = number(data.data()+5);
    if (!port || !tailnetAddress(host)) return {};
    target = {host, port, {}};
    return data;
}
}

#if FREEINK_DEVICE_EEGO_A4
std::string readInvitationFile(const std::string& path) {
    auto file = fopen(path.c_str(), "rb");
    if (!file) return {};
    std::string text(invitationLimit+1, 0);
    size_t n = fread(text.data(), 1, text.size(), file);
    bool complete = feof(file) && !ferror(file);
    fclose(file);
    if (!complete) return {};
    text.resize(n);
    if (text.ends_with("\r\n")) text.resize(n-2);
    else if (text.ends_with("\n")) text.pop_back();
    Hub target;
    if (parseInvitation(text, target).empty()) return {};
    return text;
}

std::string consumeInvitation(const std::string& folder) {
    auto path = folder + "/" + invitationName;
    auto text = readInvitationFile(path);
    if (text.empty() || unlink(path.c_str())) return {};
    return text;
}
#endif

std::string Hub::stored() const {
    if (!valid()) return {};
    std::string record{1, char(port >> 8), char(port), char(host.size()),
                       char(token.size() >> 8), char(token.size())};
    return record + host + token;
}

Hub Hub::restore(const std::string& value) {
    const auto* p = reinterpret_cast<const unsigned char*>(value.data());
    if (value.size() < 6 || p[0] != 1 || value.size() != 6u + p[3] + number(p+4)) return {};
    Hub hub{value.substr(6, p[3]), number(p+1), value.substr(6+p[3])};
    return hub.valid() ? hub : Hub{};
}

bool Hub::valid() const {
    return port && tailnetAddress(host) && !token.empty() && token.size() <= 511 &&
           std::all_of(token.begin(), token.end(), [](unsigned char c) { return c >= 33 && c <= 126; });
}

bool Hubs::restore(const std::string& data) {
    std::vector<Hub> saved;
    for (size_t at = 0; at < data.size();) {
        if (saved.size() == limit || data.size()-at < 6) return false;
        auto p = reinterpret_cast<const unsigned char*>(data.data()+at);
        size_t size = 6u + p[3] + number(p+4);
        auto hub = Hub::restore(data.substr(at, size));
        if (!hub.valid()) return false;
        for (auto& entry : saved) if (entry.authority() == hub.authority()) return false;
        saved.push_back(std::move(hub));
        at += size;
    }
    if (saved.empty()) return false;
    entries = std::move(saved);
    return true;
}

std::string Hubs::stored() const {
    std::string data;
    for (auto& hub : entries) data += hub.stored();
    return data;
}

std::vector<std::string> Hubs::addresses() const {
    std::vector<std::string> result;
    for (auto& hub : entries) result.push_back(hub.authority());
    return result;
}

bool Hubs::select(const std::string& address) {
    auto found = std::find_if(entries.begin(), entries.end(),
                              [&](const Hub& hub){ return hub.authority() == address; });
    if (found == entries.end()) return false;
    std::rotate(entries.begin(), found, found+1);
    return true;
}

bool Hubs::pair(const Hub& hub) {
    if (!hub.valid()) return false;
    if (select(hub.authority())) entries.front() = hub;
    else if (entries.size() < limit) entries.insert(entries.begin(), hub);
    else return false;
    return true;
}

bool Hubs::forget(const std::string& address) {
    if (entries.empty() || entries.front().authority() == address) return false;
    return std::erase_if(entries, [&](const Hub& hub){ return hub.authority() == address; }) != 0;
}

Pairing::~Pairing() {
    sodium_memzero(secret.data(), secret.size());
    sodium_memzero(invitation.data(), invitation.size());
}

bool Pairing::begin(const std::string& text, Secret key) {
    secret = key;
    sodium_memzero(key.data(), key.size());
    comparison.clear();
    invitation.clear();
    target = {};
    auto data = parseInvitation(text, target);
    if (data.empty()) return false;
    invitation = hex(data.data()+9, 24);
    unsigned char pub[crypto_box_PUBLICKEYBYTES];
    crypto_scalarmult_base(pub, secret.data());
    publicKey = hex(pub, sizeof(pub));
    std::string input = "evener-pairing-v1";
    input.append(reinterpret_cast<char*>(data.data()+9), 24);
    input.append(reinterpret_cast<char*>(pub), sizeof(pub));
    unsigned char digest[crypto_hash_sha512_BYTES];
    crypto_hash_sha512(digest, reinterpret_cast<const unsigned char*>(input.data()), input.size());
    for (int i = 0; i < 16; i += 2) {
        if (i) comparison += "-";
        comparison += hex(digest+i, 2);
    }
    return true;
}

std::string Pairing::request() const {
    return R"({"client":)" + quote(pairingClient) + R"(,"invitation":")" + invitation + R"(","publicKey":")" + publicKey + R"("})";
}

Claim Pairing::receive(const std::string& response, Hub& result) const {
    if (invitation.empty() || response.size() > 4096) return Claim::Invalid;
    auto json = parse(response);
    auto state = field(json.get(), "state");
    if (state == "pending") return Claim::Pending;
    if (state == "rejected") return Claim::Rejected;
    if (state == "expired") return Claim::Expired;
    if (state != "approved") return Claim::Invalid;
    auto envelope = decode(field(json.get(), "envelope"));
    const auto* data = envelope.data();
    if (envelope.size() < 92 || memcmp(data, "EVP1", 4) || hex(data+4, 8) != invitation.substr(0, 16))
        return Claim::Invalid;
    std::vector<unsigned char> plain(envelope.size() - 68 - crypto_box_MACBYTES);
    if (crypto_box_open_easy(plain.data(), data+68, envelope.size()-68, data+44, data+12, secret.data()))
        return Claim::Invalid;
    const size_t length = number(plain.data()+6);
    auto host = target.host + "/rpc";
    bool valid = plain[0] == 1 && plain[1] == 1 && number(plain.data()+2) == target.port &&
                 plain[4] == target.host.size() && plain[5] == 4 && length+8+host.size() == plain.size() &&
                 !memcmp(plain.data()+8, host.data(), host.size());
    Hub candidate = target;
    if (valid) candidate.token.assign(reinterpret_cast<char*>(plain.data()+8+host.size()), length);
    sodium_memzero(plain.data(), plain.size());
    if (!candidate.valid()) return Claim::Invalid;
    result = std::move(candidate);
    return Claim::Approved;
}
}
