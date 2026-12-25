#include "transfer.h"
#include "incoming.h"
#include "microlink/taildrop.h"
#include <algorithm>
#include <arpa/inet.h>
#include <charconv>
#include <chrono>
#include <memory>
#include <sys/poll.h>
#include <sys/socket.h>
#ifdef ESP_PLATFORM
#include "network.h"
#include "esp_log.h"
#endif

namespace books {
namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

uint64_t sender(uint32_t address) {
#ifdef ESP_PLATFORM
    return ml_taildrop_sender(address);
#else
    return address == INADDR_LOOPBACK;
#endif
}

constexpr size_t maximum = 128 * 1024 * 1024;
constexpr size_t chunk = 65536;

bool number(std::string_view text, size_t& value) {
    auto end = text.data()+text.size();
    auto parsed = std::from_chars(text.data(),end,value);
    return parsed.ec == std::errc{} && parsed.ptr == end;
}

struct Request {
    std::string name;
    size_t size = 0, offset = 0;
    bool put = false, expect = false;

    bool parse(std::string_view headers) {
        auto line = [&] {
            auto n = headers.find("\r\n");
            auto value = headers.substr(0,n);
            headers.remove_prefix(n == headers.npos ? headers.size() : n+2);
            return value;
        };
        auto first = line();
        put = first.starts_with("PUT ");
        if (first.size() < 4+8+9 || (!put && !first.starts_with("GET ")) ||
            !first.ends_with(" HTTP/1.1")) return false;
        first.remove_prefix(4);
        first.remove_suffix(9);
        if (!first.starts_with("/v0/put/")) return false;
        first.remove_prefix(8);
#if FREEINK_DEVICE_EEGO_A4
        bool literalInvitation = first == evener::invitationName;
#endif
        while (!first.empty()) {
            if (first.front() == '%') {
                if (first.size() < 3) return false;
                unsigned byte = 0;
                auto result = std::from_chars(first.data()+1, first.data()+3, byte, 16);
                if (result.ec != std::errc{} || result.ptr != first.data()+3) return false;
                name += char(byte);
                first.remove_prefix(3);
            } else {
                name += first.front();
                first.remove_prefix(1);
            }
        }
        if ((put || !name.empty()) && !validName(name)) return false;
        bool length = false, range = false;
        while (!headers.empty()) {
            auto row = line();
            auto colon = row.find(':');
            if (!colon || colon == row.npos || row.substr(0,colon).find_first_of(" \t") != row.npos) return false;
            std::string key(row.substr(0,colon));
            auto value = row.substr(colon+1);
            while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) value.remove_prefix(1);
            if (!strcasecmp(key.c_str(),"Content-Length")) {
                if (length || !number(value,size)) return false;
                length = true;
            } else if (!strcasecmp(key.c_str(),"Range")) {
                if (range || !value.starts_with("bytes=") || !value.ends_with("-") ||
                    !number(value.substr(6,value.size()-7),offset)) return false;
                range = true;
            } else if (!strcasecmp(key.c_str(),"Expect")) {
                if (value != "100-continue") return false;
                expect = true;
            } else if (!strcasecmp(key.c_str(),"Transfer-Encoding")) return false;
        }
#if FREEINK_DEVICE_EEGO_A4
        if (name == evener::invitationName && (!literalInvitation || offset || size > evener::invitationLimit))
            return false;
#endif
        return put ? length && size : !range && !size && !expect;
    }
};

// Keep one unfinished file while the listener is up. Only the same node
// and filename may inspect its block hashes or resume a verified prefix.
struct Partial : Incoming {
    std::string name;
    uint64_t sender = 0;
    size_t bytes = 0;
};

struct Receiver {
    const std::string& root;
    void (*publish)(const Transfer&);
    bool (*cancelled)();
    Transfer state{};
    int fd = -1;
    uint32_t address = 0;
    uint64_t peer = 0;
    Clock::time_point deadline{};
    char block[8192]{};

    bool valid() const {
        return !cancelled() && Clock::now() < deadline && peer && sender(address) == peer;
    }

    ssize_t readBlock(size_t limit) {
        auto end = Clock::now() + 20s;
        while (valid() && Clock::now() < end) {
            pollfd p{fd, POLLIN, 0};
            int n = poll(&p, 1, 100);
            if (n) return n > 0 && (p.revents & POLLIN) ? recv(fd, block, limit, 0) : -1;
        }
        return -1;
    }

    bool writeAll(std::string_view bytes) {
        while (!bytes.empty() && valid()) {
            auto n = send(fd, bytes.data(), bytes.size(), 0);
            if (n <= 0) return false;
            bytes.remove_prefix(n);
        }
        return bytes.empty();
    }

    std::unique_ptr<Partial> partial{};

    void respond(const char* status, std::string body = {}) {
        writeAll(std::string("HTTP/1.1 ") + status + "\r\nConnection: close\r\nContent-Length: " +
                 std::to_string(body.size()) + "\r\n\r\n" + body);
    }

    void hashes() {
        if (lseek(partial->fd,0,SEEK_SET) < 0) return respond("500 Card error");
        if (!writeAll("HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n")) return;
        // Only complete 64 KiB blocks can be reused without consuming the
        // entire source on the sender's preflight request.
        for (size_t n = 0; n < partial->bytes/chunk; ++n) {
            crypto_hash_sha256_state hash;
            crypto_hash_sha256_init(&hash);
            for (size_t pos = 0; pos < chunk; pos += sizeof(block)) {
                if (!valid() || read(partial->fd,block,sizeof(block)) != sizeof(block)) return;
                crypto_hash_sha256_update(&hash,reinterpret_cast<unsigned char*>(block),sizeof(block));
            }
            unsigned char digest[32];
            char hex[65];
            crypto_hash_sha256_final(&hash,digest);
            sodium_bin2hex(hex,sizeof(hex),digest,sizeof(digest));
            if (!writeAll(std::string("{\"size\":65536,\"algo\":\"sha256\",\"checksum\":\"")+hex+"\"}\n")) return;
        }
    }

    void upload(const Request& request, size_t pending) {
        if (request.expect && !writeAll("HTTP/1.1 100 Continue\r\n\r\n")) return;
        state.active = true;
        state.file = request.name;
        state.error.clear();
        state.percent = 0;
        publish(state);
        size_t total = request.offset + request.size;
        while (partial->bytes < total) {
            if (!pending) {
                auto n = readBlock(std::min(sizeof(block), total-partial->bytes));
                if (n <= 0) {
                    state.error = "Send again to resume.";
                    return;
                }
                pending = size_t(n);
            }
            if (!valid() || write(partial->fd,block,pending) != ssize_t(pending)) {
                partial.reset();
                return respond("500 Card error");
            }
            partial->bytes += pending;
            pending = 0;
            auto percent = unsigned(4 * partial->bytes / total) * 25;
            if (percent < 100 && percent != state.percent && total >= 1024*1024) {
                state.percent = percent;
                publish(state);
            }
        }
        if (!valid()) return;
        auto status = partial->commit();
        partial.reset();
        if (status == 'E') return respond("409 Already exists");
#if FREEINK_DEVICE_EEGO_A4
        if (status == 'I') return respond("400 Invalid invitation");
#endif
        if (status != 'Y') return respond("500 Card error");
        ++state.saved;
        state.percent = 100;
        respond("200 OK","{}\n");
    }

    void serve() {
        std::string headers;
        size_t end;
        do {
            auto n = readBlock(4096 - headers.size());
            if (n <= 0) return;
            headers.append(block,n);
            end = headers.find("\r\n\r\n");
            if (end == headers.npos && headers.size() == 4096) return respond("431 Headers too large");
        } while (end == headers.npos);
        Request request;
        if (headers.find('\0') < end || !request.parse(std::string_view(headers).substr(0,end)))
            return respond("400 Invalid request");
        bool match = partial && partial->sender == peer && partial->name == request.name;
        if (!request.put) {
            // A partial belongs to its sender. validName excludes quotes,
            // backslashes and control characters from the single path component.
            if (request.name.empty() && partial && partial->sender == peer)
                return respond("200 OK", "[\""+partial->name+"\"]\n");
            if (match) return hashes();
            return respond("200 OK", request.name.empty() ? "[]\n" : "");
        }
#ifdef EVENER_TRANSFER_CHECK
        if (request.name != "railway.epub" && request.name != "Grotesk.ttf") return respond("403 Fixture only");
#endif
        if (request.size > maximum || request.offset > maximum-request.size) return respond("413 File too large");
        size_t pending = headers.size()-end-4;
        if (pending > request.size) return respond("400 Invalid length");
        if (request.offset) {
            if (!match || request.offset % chunk || request.offset > partial->bytes) return respond("409 Invalid range");
            if (ftruncate(partial->fd, request.offset) || lseek(partial->fd,request.offset,SEEK_SET) < 0)
                return respond("500 Card error");
            partial->bytes = request.offset;
        } else {
            auto file = std::make_unique<Partial>();
            auto status = file->create(root,request.name);
            if (status == 'E') return respond("409 Already exists");
            if (status != 'Y') return respond("400 Unsupported file or card error");
            file->name = request.name;
            file->sender = peer;
            partial = std::move(file);
        }
        memcpy(block,headers.data()+end+4,pending);
        unsigned before = state.saved;
        upload(request,pending);
#if FREEINK_DEVICE_EEGO_A4
        // An invitation is smaller than one resumable block. Discard interrupted copies.
        if (partial && partial->invitation) partial.reset();
#endif
        state.active = false;
        if (before == state.saved && state.error.empty()) state.error = "Transfer interrupted.";
        publish(state);
    }

    void run() {
        Descriptor server{socket(AF_INET, SOCK_STREAM, 0)};
        int yes = 1;
        if (server.fd < 0 || setsockopt(server.fd, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes))) return;
#ifdef ESP_PLATFORM
        char device[64]{};
        ml_taildrop_name(device,sizeof(device));
        state.device = device;
        state.port = ML_TAILDROP_PORT;
        if (!evener::bindWireGuard(server.fd, state.port, &state.address)) return;
#else
        sockaddr_in local{};
        local.sin_family = AF_INET;
        local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        socklen_t length = sizeof(local);
        if (bind(server.fd, reinterpret_cast<sockaddr*>(&local), length) ||
            getsockname(server.fd, reinterpret_cast<sockaddr*>(&local), &length)) return;
        state.port = ntohs(local.sin_port);
#endif
        if (listen(server.fd, 4) || fcntl(server.fd, F_SETFL, O_NONBLOCK)) return;
        publish(state);
        while (!cancelled()) {
            pollfd p{server.fd, POLLIN, 0};
            int n = poll(&p, 1, 250);
            if (!n) continue;
            if (n < 0 || !(p.revents & POLLIN)) break;
            sockaddr_in remote{};
            socklen_t size = sizeof(remote);
            Descriptor client{accept(server.fd, reinterpret_cast<sockaddr*>(&remote), &size)};
            if (client.fd < 0) continue;
            fd = client.fd;
            address = ntohl(remote.sin_addr.s_addr);
            peer = sender(address);
#ifdef EVENER_TRANSFER_CHECK
            ESP_LOGI("Evener","transfer=%s",peer ? "accepted" : "denied");
#endif
            if (!peer) continue;
            timeval timeout{2,0};
            if (setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout))) continue;
            deadline = Clock::now() + 15min;
            serve();
        }
    }
};
}

void taildrop(const std::string& root, void (*publish)(const Transfer&), bool (*cancelled)()) {
    Receiver receiver{root, publish, cancelled};
    receiver.run();
}
}
