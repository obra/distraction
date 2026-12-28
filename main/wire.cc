#include "wire.h"
#include "books/zip.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/poll.h>
#include <sodium.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <unistd.h>
#ifdef ESP_PLATFORM
#include "network.h"
#ifdef EEGO_A4_USB_TOUCH
#include "esp_log.h"
#endif
#include "lwip/netif.h"
#include "lwip/tcpip.h"
#include "psa/crypto.h"
#else
#include <CommonCrypto/CommonDigest.h>
#endif

namespace evener {
namespace {
using Clock = std::chrono::steady_clock;
#if FREEINK_DEVICE_X4
// The C3 has no external heap. Frames coexist with the decoded JSON tree,
// Wi-Fi buffers and the panel. Decline oversized replies before buffering.
constexpr size_t maxMessage = 12 * 1024;
constexpr size_t editionLimit = 12 * 1024;
#else
constexpr size_t maxMessage = 192 * 1024;
constexpr size_t editionLimit = 768 * 1024;
#endif

std::string base64(const unsigned char* bytes, size_t length) {
    constexpr int variant = sodium_base64_VARIANT_ORIGINAL;
    std::string result(sodium_base64_encoded_len(length, variant), 0);
    sodium_bin2base64(result.data(), result.size(), bytes, length, variant);
    result.pop_back();
    return result;
}

std::string expectedAccept(std::string key) {
    key += "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    unsigned char digest[20];
#ifdef ESP_PLATFORM
    size_t len = 0;
    if (psa_hash_compute(PSA_ALG_SHA_1, reinterpret_cast<const uint8_t*>(key.data()),
                         key.size(), digest, sizeof(digest), &len) != PSA_SUCCESS || len != sizeof(digest))
        return {};
#else
    CC_SHA1(key.data(), key.size(), digest);
#endif
    return base64(digest, sizeof(digest));
}

#ifdef ESP_PLATFORM
struct Binding {
    struct ifreq device{};
    sockaddr_in local{};
};

void wireGuardBinding(void* context) {
    auto& binding = *static_cast<Binding*>(context);
    struct netif* iface;
    NETIF_FOREACH(iface) {
        if (memcmp(iface->name, "wg", 2) || !netif_is_up(iface) || !netif_is_link_up(iface) ||
            netif_get_by_index(netif_get_index(iface)) != iface) continue;
        auto ip = ip4_addr_get_u32(netif_ip4_addr(iface));
        if ((ntohl(ip) & 0xffc00000u) != 0x64400000u) continue;
        snprintf(binding.device.ifr_name, sizeof(binding.device.ifr_name), "wg%u", unsigned(iface->num));
        binding.local.sin_family = AF_INET;
        binding.local.sin_addr.s_addr = ip;
        return;
    }
}
#endif

Change notification(const cJSON* event, const std::string& ref);

// Neither fragments nor stray notifications extend the current deadline.
class Socket {
    int fd = -1;
    Clock::time_point deadline;
    std::string pending;
    const std::atomic<bool>* cancel = nullptr;

    bool ready(short events) const {
        while (!cancelled()) {
            auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
            if (ms <= 0) return false;
            pollfd state{fd, events, 0};
            int count = poll(&state, 1, cancel ? std::min(50, int(ms)) : int(ms));
            if (!count && cancel) continue;
            return count == 1 && (state.revents & events) && !cancelled();
        }
        return false;
    }
    bool fill() {
        char block[1024];
        if (!ready(POLLIN)) return false;
        auto n = recv(fd, block, sizeof(block), 0);
        if (n <= 0) return false;
        pending.append(block, n);
        return true;
    }
    bool take(size_t size, std::string& data) {
        while (pending.size() < size) if (!fill()) return false;
        data.assign(pending, 0, size);
        pending.erase(0, size);
        return true;
    }

public:
    bool cancelled() const { return cancel && cancel->load(); }
    void timeout(int seconds) { deadline = Clock::now() + std::chrono::seconds(seconds); }

#if !FREEINK_DEVICE_X4
    void stopOn(const std::atomic<bool>* stop) { cancel = stop; }
#endif
    bool available() {
        timeout(3);
        pollfd state{fd, POLLIN, 0};
        return !pending.empty() || poll(&state, 1, 0) != 0;
    }

    ~Socket() { if (fd >= 0) close(fd); }
    bool open(const Wire& wire, const Hub& hub, int seconds, const std::atomic<bool>* stop = nullptr) {
        cancel = stop;
        if (cancelled()) return false;
        timeout(seconds);
        fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0 || fcntl(fd, F_SETFL, O_NONBLOCK) < 0) return false;
        sockaddr_in address{};
        address.sin_family = AF_INET;
#ifdef ESP_PLATFORM
        (void)wire;
        if (inet_pton(AF_INET, hub.host.c_str(), &address.sin_addr) != 1) return false;
        // Keep the bound socket and the original request deadline while the
        // manager wakes the particular destination over DERP and direct UDP.
        while (!peerReady(ntohl(address.sin_addr.s_addr))) {
            if (cancelled() || Clock::now() >= deadline || !tunnelConnected()) return false;
            usleep(50000);
        }
        if (!bindWireGuard(fd, 0)) return false;
        address.sin_port = htons(hub.port);
#else
        int yes = 1;
        if (setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof(yes))) return false;
#if defined(A4_SIMULATOR) || defined(PLUS_SIMULATOR)
        if (wire.readOnly() && hub.authority() == wire.liveEdition.authority()) {
            if (hub.token != wire.liveEdition.token || inet_pton(AF_INET, hub.host.c_str(), &address.sin_addr) != 1)
                return false;
            address.sin_port = htons(hub.port);
        } else
#endif
        {
            if (!wire.accepts(hub)) return false;
            address.sin_port = htons(wire.loopbackPort);
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        }
#endif
        if (cancelled()) return false;
        if (!connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address))) return true;
        if (errno != EINPROGRESS || !ready(POLLOUT)) return false;
        int error = 0;
        socklen_t size = sizeof(error);
        return !getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size) && !error;
    }

    bool write(std::string_view bytes) {
        while (!bytes.empty()) {
            if (!ready(POLLOUT)) return false;
            auto sent = send(fd, bytes.data(), bytes.size(), 0);
            if (sent <= 0) return false;
            bytes.remove_prefix(sent);
        }
        return true;
    }

    bool headers(int expected, std::string& value, int* status = nullptr, bool* deflate = nullptr) {
        size_t end;
        while ((end = pending.find("\r\n\r\n")) == std::string::npos)
            if (pending.size() > 8192 || !fill()) return false;
        if (end < 12 || !pending.starts_with("HTTP/1.") || pending[8] != ' ' ||
            (pending[12] != ' ' && pending[12] != '\r')) return false;
        auto code = pending.substr(9, 3);
        if (code.find_first_not_of("0123456789") != std::string::npos) return false;
        int actual = std::atoi(code.c_str());
        if (actual < 100 || actual > 599) return false;
        if (status) *status = actual;
        if (expected && actual != expected) return false;
        const std::string wanted = expected == 101 ? "sec-websocket-accept" : "content-length";
        size_t at = pending.find("\r\n");
        while (at < end) {
            auto next = pending.find("\r\n", at+2);
            auto line = pending.substr(at+2, next-at-2);
            auto name = line.substr(0, line.find(':'));
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return std::tolower(c); });
            if (deflate && name == "content-encoding") {
                if (*deflate || line.substr(name.size()) != ": deflate") return false;
                *deflate = true;
            }
            if (name == wanted && name.size() < line.size()) {
                auto start = line.find_first_not_of(" \t", name.size()+1);
                if (start != std::string::npos) value = line.substr(start);
            }
            at = next;
        }
        pending.erase(0, end+4);
        return !expected || !value.empty();
    }

    std::string post(const std::string& request, size_t limit, std::string_view body = {},
                     int* status = nullptr, int responseSeconds = 0) {
        std::string length, response;
        if (!write(request)) return {};
        // A Hub can reject a recording before it has read the entire body.
        bool sent = write(body);
        if (!sent && (!status || cancelled())) return {};
        if (sent && responseSeconds) timeout(responseSeconds);
        if (!headers(200, length, status) || !sent || length.size() > 5 ||
            length.find_first_not_of("0123456789") != std::string::npos) return {};
        size_t size = std::strtoul(length.c_str(), nullptr, 10);
        return size <= limit && take(size, response) ? response : "";
    }

    // Go streams large HTTP/1.0 responses without a length. Read until
    // the server closes the connection, within the same absolute deadline.
    Json edition(const std::string& request, int& status, bool sections) {
        Json failed(nullptr, cJSON_Delete);
        std::string length;
        bool compressed = false;
        if (!write(request) || !headers(0, length, &status, &compressed)) return failed;
#if FREEINK_DEVICE_X4
        if (compressed) return failed;
#endif
        const size_t limit = sections ? std::min(editionLimit, Wire::sectionReplyBytes) : editionLimit;
        if (!length.empty()) {
            if (length.size() > 6 || length.find_first_not_of("0123456789") != std::string::npos) return failed;
            size_t size = std::strtoul(length.c_str(), nullptr, 10);
            std::string response;
            if (size > limit || !take(size, response)) return failed;
            if (!compressed) return parse(response);
            // Edition sends a zlib stream with an explicit wire length. Keep
            // the inflater tables off the radio worker's small internal stack.
            auto state = std::make_unique<tinfl_decompressor>();
            tinfl_init(state.get());
            size_t input = size, output = sections ? limit : 64*1024;
            std::string decoded(output,0);
            auto dest = reinterpret_cast<mz_uint8*>(decoded.data());
            auto result = tinfl_decompress(state.get(),reinterpret_cast<const mz_uint8*>(response.data()),
                &input,dest,dest,&output,TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
            if (result != TINFL_STATUS_DONE || input != size) return failed;
            decoded.resize(output);
            return parse(decoded);
        }
        if (compressed) return failed;
        char block[2048];
        while (pending.size() <= limit && ready(POLLIN)) {
            auto n = recv(fd, block, sizeof(block), 0);
            if (!n) return parse(pending);
            if (n < 0) break;
            if (size_t(n)>limit-pending.size()) return failed;
            pending.append(block, n);
        }
        return failed;
    }

    bool upgrade(const Hub& hub) {
        unsigned char random[16];
        randombytes_buf(random, sizeof(random));
        std::string key = base64(random, sizeof(random)), accept;
        return write("GET /rpc HTTP/1.1\r\nHost: " + hub.authority() +
            "\r\nConnection: Upgrade\r\nUpgrade: websocket\r\nSec-WebSocket-Key: " + key +
            "\r\nSec-WebSocket-Version: 13\r\nAuthorization: Bearer " + hub.token + "\r\n\r\n") &&
            headers(101, accept) && accept == expectedAccept(key);
    }

    bool frame(std::string data, unsigned char type = 1) {
        if (data.size() > 65535) return false;
        std::string header(1, char(0x80 | type));
        if (data.size() < 126) header += char(0x80 | data.size());
        else {
            header += char(0xfe);
            header += char(data.size() >> 8);
            header += char(data.size());
        }
        unsigned char mask[4];
        randombytes_buf(mask, sizeof(mask));
        header.append(reinterpret_cast<char*>(mask), sizeof(mask));
        for (size_t i = 0; i < data.size(); ++i) data[i] ^= mask[i % 4];
        return write(header) && write(data);
    }

    std::string message(bool watching = false) {
        std::string result, bytes;
        bool continuation = false;
        for (int count = 0; count < 512; ++count) {
            if (!take(2, bytes)) return {};
            const bool final = bytes[0] & 128;
            const int type = bytes[0] & 15;
            if ((bytes[0] & 112) || (bytes[1] & 128)) return {};
            uint64_t length = bytes[1] & 127;
            if (type >= 8 && (!final || length > 125)) return {};
            if (length >= 126) {
                if (!take(length == 126 ? 2 : 8, bytes)) return {};
                length = 0;
                for (unsigned char byte : bytes) length = (length << 8) | byte;
            }
            if (length > maxMessage-result.size() || !take(length, bytes)) return {};
            if (type == 9 || type == 10) {
                if (type == 9 && !frame(bytes, 10)) return {};
                if (watching && !continuation) return "{}";
                continue;
            }
            if (type != (continuation ? 0 : 1)) return {};
            result += bytes;
            if (final) return result;
            continuation = true;
        }
        return {};
    }

    std::vector<Change> changes;
    Json response(int id, Json* error = nullptr, const std::string& ref = {}) {
        for (int i = 0; i < 32; ++i) {
            auto json = parse(message());
            if (!json) break;
            auto request = get(json.get(), "id");
            if (!request && get(json.get(), "method")) {
                // Updates can arrive after subscribing but before the page response.
                if (!ref.empty()) {
                    auto change = notification(json.get(), ref);
                    if (change != Change::None) changes.push_back(change);
                }
                continue;
            }
            if (!cJSON_IsNumber(request) || request->valuedouble != id) break;
            if (get(json.get(), "error")) {
                if (error) error->reset(cJSON_DetachItemFromObjectCaseSensitive(json.get(), "error"));
                break;
            }
            return Json(cJSON_DetachItemFromObjectCaseSensitive(json.get(), "result"), cJSON_Delete);
        }
        return {nullptr, cJSON_Delete};
    }
};

Change notification(const cJSON* event, const std::string& ref) {
    auto method = field(event, "method");
    if (method == "evener/auth/updated") return Change::ProviderChange;
    if (method == "evener/settings/speech/changed")
        return cJSON_IsTrue(get(get(event, "params"), "available")) ? Change::SpeechEnabled : Change::SpeechDisabled;
    if (ref.empty()) return method == "evener/navigation/invalidated" ? Change::Sessions : Change::None;
    auto params = get(event, "params");
    if (field(params, "ref") != ref) return Change::None;
    if (method == "thread/status/changed")
        return field(get(params, "status"), "type") == "active" ? Change::Active : Change::Idle;
    if (method == "history/updated" || method == "evener/thread/resync" || method == "overlay/upserted")
        return Change::Content;
    return Change::None;
}
}

#ifdef ESP_PLATFORM
bool bindWireGuard(int fd, uint16_t port, std::string* address) {
    Binding binding;
    if (tcpip_callback_wait(wireGuardBinding, &binding) != ERR_OK || !binding.device.ifr_name[0]) return false;
    binding.local.sin_port = htons(port);
    if (setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, &binding.device, sizeof(binding.device)) ||
        bind(fd, reinterpret_cast<sockaddr*>(&binding.local), sizeof(binding.local))) return false;
    if (address) {
        char ip[INET_ADDRSTRLEN];
        if (!inet_ntop(AF_INET, &binding.local.sin_addr, ip, sizeof(ip))) return false;
        *address = ip;
    }
    return true;
}
#endif

Json Wire::edition(const Hub& server, const std::string& path, const std::string& body, int& status,
                   const std::atomic<bool>* cancel) const {
    status = 0;
#if defined(A4_SIMULATOR) || defined(PLUS_SIMULATOR)
    if (readOnly() && !fetch(server, path, body)) return {nullptr, cJSON_Delete};
#endif
    const bool auth = path == "/api/auth/device/start" || path == "/api/auth/device/token";
    Socket socket;
    if (!server.port || !tailnetAddress(server.host) || (!auth && !server.valid()) ||
        !path.starts_with("/api/") || path.find_first_of(" \r\n") != std::string::npos ||
        !socket.open(*this, server, editionSeconds, cancel)) return {nullptr, cJSON_Delete};
    auto request = (body.empty() ? "GET " : "POST ") + path + " HTTP/1.0\r\nHost: " +
        server.authority() + "\r\nConnection: close\r\nAccept: application/json\r\n";
#if !FREEINK_DEVICE_X4
    if (path.starts_with("/api/offline/")) request += "Accept-Encoding: deflate\r\n";
#endif
    if (!auth) request += "Authorization: Bearer " + server.token + "\r\n";
    if (!body.empty())
        request += "Content-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) + "\r\n";
    return socket.edition(request + "\r\n" + body, status, path == "/api/offline/topics");
}

std::string Wire::claim(const Pairing& pair) const {
    if (readOnly()) return {};
    Socket socket;
    if (pair.code().empty() || !socket.open(*this, pair.destination(), 5)) return {};
    const auto& hub = pair.destination();
    const auto body = pair.request();
#ifdef EEGO_A4_USB_TOUCH
    // Bind the USB observation to this invitation, client, public key and
    // displayed comparison without disclosing any of those fields.
    unsigned char digest[crypto_hash_sha256_BYTES];
    char proof[2*sizeof(digest)+1];
    crypto_hash_sha256_state hash;
    crypto_hash_sha256_init(&hash);
    for (const auto* part : {&body, &pair.code()})
        crypto_hash_sha256_update(&hash,reinterpret_cast<const unsigned char*>(part->data()),part->size());
    crypto_hash_sha256_final(&hash,digest);
    ESP_LOGI("Distraction","claim=%s",sodium_bin2hex(proof,sizeof(proof),digest,sizeof(digest)));
#endif
    auto request = "POST /api/device-pairing HTTP/1.0\r\nHost: " + hub.authority() +
            "\r\nContent-Type: application/json\r\nContent-Length: " + std::to_string(body.size()) +
            "\r\nConnection: close\r\n\r\n" + body;
    return socket.post(request, 4096);
}

static Json speech(Socket& socket, const Hub& endpoint, std::string_view pcm, const char* path,
                   int* status = nullptr, int responseSeconds = 0) {
    std::string request = std::string("POST ") + path;
    request += " HTTP/1.0\r\nHost: " + endpoint.authority() + "\r\nAuthorization: Bearer " + endpoint.token +
        "\r\nContent-Type: application/octet-stream\r\nContent-Length: " + std::to_string(pcm.size()) +
        "\r\nConnection: close\r\n\r\n";
    // JSON can encode a single byte of an 8,000-byte draft as a six-byte escape.
    auto result = parse(socket.post(request, 6*8000 + 1024, pcm, status, responseSeconds));
    if (socket.cancelled() || !cJSON_IsString(get(result.get(), "text"))) result.reset();
    return result;
}

Json Wire::transcribe(const Hub& hub, std::string_view pcm, int* status, const std::atomic<bool>* cancel) const {
    if (status) *status = 0;
    if (readOnly()) return {nullptr, cJSON_Delete};
    if (pcm.empty() || pcm.size() > 960000 || pcm.size()%2) return {nullptr, cJSON_Delete};
    Socket socket;
    if (!hub.valid() || !socket.open(*this, hub, 12, cancel)) return {nullptr, cJSON_Delete};
    // The Hub allows 30s to read the audio and 25s to transcribe it.
    // Allow another 5s for its timeout response to reach us through a relay.
    socket.timeout(30);
    return speech(socket, hub, pcm, "/api/speech/transcribe", status, 25 + 5);
}

#ifndef ESP_PLATFORM
Json Wire::dictate(const Hub& hub, const std::string& pcm, bool final) const {
    if (readOnly()) return {nullptr, cJSON_Delete};
    Socket socket;
    if (!hub.valid() || !socket.open(*this, hub, 35)) return {nullptr, cJSON_Delete};
    return speech(socket, hub, pcm, final ? "/final" : "/partial");
}
#endif

struct Subscription {
    Socket socket;
#if !FREEINK_DEVICE_X4
    Hub owner;
#ifndef ESP_PLATFORM
    uint16_t port = 0;
#endif
    bool speech = false;
    int sequence = 1;
#endif
};

Change receive(Subscription& subscription, const std::string& ref) {
    auto& socket = subscription.socket;
    if (!socket.changes.empty()) {
        auto change = socket.changes.front();
        socket.changes.erase(socket.changes.begin());
        return change;
    }
    if (!socket.available()) return Change::None;
    auto event = parse(socket.message(true));
    if (!event) return Change::Closed;
    return notification(event.get(), ref);
}

std::string threadHeader(const std::string& ref) {
    return R"({"ref":)" + quote(ref) +
        R"(,"includeTurns":false,"includeConversation":false,"includeThinking":false,"includeToolCalls":false)"
        R"(,"includeToolCallIntents":false,"includeSystemMessages":false,"includeDiagnostics":false)";
}

Json latestTurns(Subscription& subscription, const std::string& ref, const std::string& params, Json* error) {
    auto& socket = subscription.socket;
#if !FREEINK_DEVICE_X4
    const int id=++subscription.sequence;
#else
    constexpr int id=3;
#endif
    if (!socket.frame(R"({"id":)" + std::to_string(id) + R"(,"method":"thread/turns/list","params":)" + params + "}"))
        return {nullptr, cJSON_Delete};
    auto turns = socket.response(id,error,ref);
#if !FREEINK_DEVICE_X4
    socket.stopOn(nullptr);
#endif
    return turns;
}

std::shared_ptr<Subscription> Wire::initialize(const Hub& hub, bool* canTranscribe,
                                               const std::atomic<bool>* cancel) const {
    if (canTranscribe) *canTranscribe = false;
#if defined(A4_SIMULATOR) || defined(PLUS_SIMULATOR)
    if (!accepts(hub)) return {};
#endif
    auto connection = std::make_shared<Subscription>();
    auto& socket = connection->socket;
    if (!hub.valid() || !socket.open(*this, hub, 12, cancel) || !socket.upgrade(hub) ||
        !socket.frame(R"({"id":1,"method":"initialize","params":{"protocolVersion":"evener-appwire-v7","clientInfo":{"name":)" + quote(wireClient) + R"(,"version":"0.1.0"},"capabilities":{"experimentalApi":false}}})"))
        return {};
    auto hello = socket.response(1);
    if (field(hello.get(), "protocolVersion") != "evener-appwire-v7") return {};
    if (!socket.frame(R"({"method":"initialized","params":{}})")) return {};
    if (canTranscribe)
        *canTranscribe = cJSON_IsTrue(get(get(hello.get(), "features"), "speechTranscriptionV1"));
    return connection;
}

Json Wire::call(const Hub& hub, const std::string& method, const std::string& params,
                std::shared_ptr<Subscription>* watch, Json* error, bool* canTranscribe,
                const std::atomic<bool>* cancel) const {
#if defined(A4_SIMULATOR) || defined(PLUS_SIMULATOR)
    if (readOnly() && (!browse(method) || !accepts(hub) || (cancel && *cancel))) return {nullptr, cJSON_Delete};
#endif
#if !FREEINK_DEVICE_X4
    // A window request can borrow an initialized channel. Never lend a
    // subscribed connection to another operation or across credentials.
    bool reuse = watch && (method=="thread/turns/list" || method=="thread/read");
    auto connection = reuse ? std::move(*watch) : nullptr;
    if (connection && (connection->owner.authority()!=hub.authority() || connection->owner.token!=hub.token ||
#ifndef ESP_PLATFORM
                       connection->port!=loopbackPort ||
#endif
                       !connection->socket.changes.empty() || connection->socket.available())) connection.reset();
    if (!connection) {
        connection = initialize(hub, canTranscribe, cancel);
        if (!connection) return {nullptr, cJSON_Delete};
        connection->speech = canTranscribe && *canTranscribe;
    } else if (canTranscribe) *canTranscribe = connection->speech;
    if (reuse) {
        connection->owner = hub;
#ifndef ESP_PLATFORM
        connection->port = loopbackPort;
#endif
        connection->socket.stopOn(cancel);
        connection->socket.timeout(12);
    }
    int id = ++connection->sequence;
#else
    auto connection = initialize(hub, canTranscribe, cancel);
    if (!connection) return {nullptr, cJSON_Delete};
    constexpr int id = 2;
#endif
    auto& socket = connection->socket;
    if (!socket.frame(R"({"id":)" + std::to_string(id) + R"(,"method":)" + quote(method) + R"(,"params":)" + params + "}"))
        return {nullptr, cJSON_Delete};
#if defined(A4_SIMULATOR) || defined(PLUS_SIMULATOR)
    // Service error messages can include private text. Only classify failed
    // read-only requests, without printing identifiers, parameters or replies.
    Json diagnostic(nullptr, cJSON_Delete);
    if (readOnly() && !error) error = &diagnostic;
    auto sent = Clock::now();
#endif
    // Authentication is local to the Hub. A transcript can then cross a
    // second connection. Give that response its own bounded, cancellable
    // lifetime without resending the request or extending it on notifications.
    if (cancel && method == "thread/turns/list") socket.timeout(conversationSeconds);
    auto result = socket.response(id, error);
#if !FREEINK_DEVICE_X4
    if (reuse) {
        if (socket.cancelled()) return {nullptr, cJSON_Delete};
        if (method!="thread/read") socket.stopOn(nullptr);
    }
#endif
#if defined(A4_SIMULATOR) || defined(PLUS_SIMULATOR)
    if (readOnly() && !result && !socket.cancelled()) {
        auto code = get(error->get(), "code");
        if (cJSON_IsNumber(code)) std::fprintf(stderr, "%s: Hub error %d\n", method.c_str(), code->valueint);
        else {
            auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-sent);
            std::fprintf(stderr,"%s: no complete response after %lld ms (%s connection)\n",method.c_str(),
                         static_cast<long long>(elapsed.count()),id==2 ? "new" : "reused");
        }
    }
#endif
    if (result && watch) *watch = std::move(connection);
    return result;
}
}
