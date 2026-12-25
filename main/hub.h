#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace evener {
#ifdef POCKETLINK_DEVICE_NAME
inline constexpr char editionClient[] = POCKETLINK_DEVICE_NAME;
inline constexpr char pairingClient[] = POCKETLINK_DEVICE_NAME;
inline constexpr char wireClient[] = POCKETLINK_DEVICE_NAME;
#else
inline constexpr char editionClient[] = "Metalio Plus";
inline constexpr char pairingClient[] = "Evener Metalio";
inline constexpr char wireClient[] = "metalio";
#endif

struct ProjectTarget {
    std::string source, cwd;
    std::string provider{}, model{};
    std::string key() const { return source + '\0' + cwd + '\0' + provider + '\0' + model; }
    bool sameFolder(const ProjectTarget& other) const {
        return source == other.source && cwd == other.cwd;
    }
    bool validFor(const std::string& instance) const {
        return !source.empty() && !cwd.empty() && provider.empty() == model.empty() && key() == instance;
    }
    bool operator==(const ProjectTarget&) const = default;
};

bool tailnetAddress(const std::string& host);

#if FREEINK_DEVICE_EEGO_A4
inline constexpr char invitationName[] = "evener.invite";
// Text prefix, hex-encoded EVI1 record with a full IPv4 address, optional CRLF.
inline constexpr size_t invitationLimit = 15 + 2 * (37 + 15) + 2;
std::string readInvitationFile(const std::string& path);
std::string consumeInvitation(const std::string& folder);
#endif

struct Hub {
    std::string host;
    uint16_t port = 0;
    std::string token;
    std::string authority() const { return host + ":" + std::to_string(port); }
    bool valid() const;
    std::string stored() const;
    static Hub restore(const std::string& value);
};

// The first record is active. Keep the complete set in one NVS blob so
// losing power cannot separate the selected address from its credential.
class Hubs {
public:
    static constexpr size_t limit = 4;
    bool restore(const std::string& data);
    std::string stored() const;
    std::vector<std::string> addresses() const;
    Hub current() const { return entries.empty() ? Hub{} : entries.front(); }
    bool pair(const Hub& hub);
    bool select(const std::string& address);
    bool forget(const std::string& address);
private:
    std::vector<Hub> entries;
};

enum class Claim { Pending, Approved, Rejected, Expired, Invalid };

class Pairing {
public:
    using Secret = std::array<unsigned char, 32>;
    Pairing() = default;
    Pairing(const Pairing&) = delete;
    Pairing& operator=(const Pairing&) = delete;
    ~Pairing();
    bool begin(const std::string& invitation, Secret key);
    const Hub& destination() const { return target; }
    const std::string& code() const { return comparison; }
    std::string request() const;
    Claim receive(const std::string& response, Hub& result) const;
private:
    Hub target;
    Secret secret{};
    std::string invitation, publicKey, comparison;
};
}
