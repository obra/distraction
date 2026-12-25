#pragma once
#if FREEINK_DEVICE_EEGO_A4
#include "hub.h"
#endif
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sodium.h>
#include <string>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

namespace books {
namespace {
struct Descriptor {
    int fd;
    ~Descriptor() { if (fd >= 0) close(fd); }
};

// Validate UTF-8 before handing a single path component to FatFs. Reject controls,
// separators, overlong encodings, surrogate code points and out-of-range scalars.
bool validName(const std::string& name) {
    if (name.size() < 5 || name.size() > 120 || name[0] == '.' || name[0] == ' ' ||
        name.find_first_of("\\/:*?\"<>|") != name.npos) return false;
    for (size_t i = 0; i < name.size();) {
        unsigned char c = name[i++];
        if (c < 32 || c == 127) return false;
        if (c < 128) continue;
        if (c < 0xc2 || c > 0xf4) return false;
        unsigned count = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
        if (count > name.size()-i) return false;
        unsigned char first = name[i];
        if ((c == 0xe0 && first < 0xa0) || (c == 0xed && first >= 0xa0) ||
            (c == 0xf0 && first < 0x90) || (c == 0xf4 && first >= 0x90)) return false;
        while (count--) if ((name[i++] & 0xc0) != 0x80) return false;
    }
    return true;
}

struct Incoming {
    std::string temporary, target;
    int fd = -1;
#if FREEINK_DEVICE_EEGO_A4
    bool invitation = false;
#endif
    ~Incoming() {
        if (fd >= 0) close(fd);
        if (!temporary.empty()) unlink(temporary.c_str());
    }

    char create(std::string folder, const std::string& name) {
        if (!validName(name)) return 'N';
        auto ext = strrchr(name.c_str(), '.');
        if (!ext) return 'N';
        if (!strcasecmp(ext, ".ttf") || !strcasecmp(ext, ".otf") || !strcasecmp(ext, ".ttc")) {
            folder += "/Fonts";
            if (mkdir(folder.c_str(), 0700) && errno != EEXIST) return 'N';
#ifndef ESP_PLATFORM
            // The simulator can have symbolic links. The FAT card cannot.
            struct stat info{};
            if (lstat(folder.c_str(), &info) || !S_ISDIR(info.st_mode)) return 'N';
#endif
        } else if (strcasecmp(ext, ".epub")) {
#if FREEINK_DEVICE_EEGO_A4
            if (name != evener::invitationName) return 'N';
            invitation = true;
#else
            return 'N';
#endif
        }
        target = folder + "/" + name;
        struct stat info{};
        if (!stat(target.c_str(), &info)) return 'E';
        if (errno != ENOENT) return 'N';
        auto path = folder + "/.books-" + std::to_string(randombytes_random()) + ".part";
        fd = open(path.c_str(), O_RDWR | O_CREAT | O_EXCL, 0600);
        if (fd < 0) return 'N';
        temporary = std::move(path);
        return 'Y';
    }

    char commit() {
        if (fsync(fd)) return 'N';
        int result = close(fd);
        fd = -1;
        if (result) return 'N';
#if FREEINK_DEVICE_EEGO_A4
        if (invitation && evener::readInvitationFile(temporary).empty()) return 'I';
#endif
#ifdef ESP_PLATFORM
        // FatFs f_rename refuses to replace a destination, including case aliases.
        if (!rename(temporary.c_str(), target.c_str())) {
            temporary.clear();
            return 'Y';
        }
#else
        if (!link(temporary.c_str(), target.c_str())) return 'Y';
#endif
        return errno == EEXIST ? 'E' : 'N';
    }
};

}
}
