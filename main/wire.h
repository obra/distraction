#pragma once
#include "hub.h"
#include "json.h"
#include <atomic>
#include <string_view>

namespace evener {
struct Subscription;
enum class Change { None, Closed, Sessions, Content, Active, Idle, ProviderChange, SpeechEnabled, SpeechDisabled };
Change receive(Subscription& subscription, const std::string& ref);

// A windowed thread/read also includes unrelated daemon diagnostics.
std::string threadHeader(const std::string& ref);
Json latestTurns(Subscription& subscription, const std::string& ref, const std::string& params, Json* error);

struct Wire {
    static constexpr int editionSeconds = 20;
    // A remote Hub can take three 15-second SSH keepalives to detect a lost
    // peer. Only a foreground read with a working Cancel control can wait for it.
    static constexpr int conversationSeconds = 45;
    // The Plus can decode several complete section pages together in PSRAM.
#if FREEINK_DEVICE_X4 || FREEINK_DEVICE_EEGO_A4
    static constexpr size_t sectionReplyBytes = 64 * 1024;
#else
    static constexpr size_t sectionReplyBytes = 256 * 1024;
#endif
#ifndef ESP_PLATFORM
    // The desktop Hub transport always connects to loopback. For a live Hub,
    // also require the invitation to identify this Mac's advertised endpoint.
    uint16_t loopbackPort = 0;
    std::string expectedAuthority{};
#endif
#if defined(A4_SIMULATOR) || defined(PLUS_SIMULATOR)
    Hub liveHub{}, liveEdition{};
    bool readOnly() const { return !liveHub.host.empty() || !liveEdition.host.empty(); }
    bool browse(std::string_view method) const {
        return method == "evener/navigation/read" || method == "thread/read" || method == "thread/turns/list";
    }
    bool fetch(const Hub& server, std::string_view path, std::string_view body) const {
        if (server.authority() != liveEdition.authority() || server.token != liveEdition.token) return false;
        // Only the two batch lookups need a POST body. No read receipts or edits.
        if (!body.empty()) return path == "/api/offline/topics" || path == "/api/offline/revalidate";
        return path == "/api/offline/paper" || path == "/api/feeds" || path.starts_with("/api/stream?") ||
               path.starts_with("/api/articles/") || path.starts_with("/api/offline/topics/") ||
               path.starts_with("/api/offline/articles/") || path.starts_with("/api/offline/images/") ||
               path.starts_with("/api/greader.php/reader/api/0/subscription/list?") ||
               path.starts_with("/api/greader.php/reader/api/0/stream/items/ids?");
    }
#else
    static constexpr bool readOnly() { return false; }
#endif
#ifndef ESP_PLATFORM
    bool accepts(const Hub& hub) const {
#if defined(A4_SIMULATOR) || defined(PLUS_SIMULATOR)
        if (readOnly()) return hub.authority() == liveHub.authority() && hub.token == liveHub.token;
#endif
        return expectedAuthority.empty() || hub.authority() == expectedAuthority;
    }
    Json dictate(const Hub& hub, const std::string& pcm, bool final) const;
#endif
    // Status is zero until HTTP headers arrive. A cancelled or invalid draft
    // returns null even when the Hub has already replied with HTTP 200.
    Json transcribe(const Hub& hub, std::string_view pcm, int* status = nullptr,
                    const std::atomic<bool>* cancel = nullptr) const;
    Json edition(const Hub& server, const std::string& path, const std::string& body, int& status,
                 const std::atomic<bool>* cancel = nullptr) const;
    std::string claim(const Pairing& pairing) const;
    std::shared_ptr<Subscription> initialize(const Hub& hub, bool* canTranscribe,
                                             const std::atomic<bool>* cancel = nullptr) const;
    Json call(const Hub& hub, const std::string& method, const std::string& params,
              std::shared_ptr<Subscription>* watch = nullptr, Json* error = nullptr,
              bool* canTranscribe = nullptr, const std::atomic<bool>* cancel = nullptr) const;
};
}
