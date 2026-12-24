#pragma once
#if !defined(EVENER_TRIAL) || !defined(EVENER_READING_CHECK) || defined(EVENER_HOME)
#error "Transfer fixture must not run on persistent firmware"
#endif
#include "books/sample.h"
#include "esp_log.h"
extern const unsigned char sansStart[] asm("_binary_Grotesk_ttf_start");
extern const unsigned char sansEnd[] asm("_binary_Grotesk_ttf_end");

namespace books::fixture {
inline bool matches(const std::string& path, const unsigned char* data, size_t size) {
    auto* file = fopen(path.c_str(), "rb");
    if (!file) return false;
    unsigned char buffer[1024];
    while (size) {
        auto n = std::min(size, sizeof(buffer));
        if (fread(buffer, 1, n, file) != n || memcmp(buffer, data, n)) break;
        data += n;
        size -= n;
    }
    bool ok = !size && fgetc(file) == EOF && !ferror(file);
    fclose(file);
    return ok;
}

// The caller must have created a new, private directory for this attempt.
// Only remove our own two fixtures. No scan, overwrite or recursive deletion.
inline void verify(const std::string& directory) {
    auto book = directory + "/railway.epub";
    auto fonts = directory + "/Fonts";
    auto font = fonts + "/Grotesk.ttf";
    bool valid = matches(book, railway, railwaySize) && matches(font, sansStart, size_t(sansEnd - sansStart));
    unlink(book.c_str());
    unlink(font.c_str());
    rmdir(fonts.c_str());
    bool removed = !rmdir(directory.c_str());
    ESP_LOGI("Evener", "transfer=%s", !removed ? "retained" : valid ? "verified" : "failed");
}
}
