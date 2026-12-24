#pragma once
#include <cerrno>
#include <cstdio>
#include <ctime>
#include <fcntl.h>
#include <unistd.h>

namespace pendial_input {
constexpr char directory[] = "/userdisk/Pictures";

// Reserve the name atomically: the system screenshot tool shares this folder.
inline bool reserveShot(const char *folder, char *path, size_t capacity, time_t now) {
    struct tm local{};
    char stamp[16];
    if (!localtime_r(&now, &local) || !strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", &local)) return false;
    for (int i = 1; i <= 999; ++i) {
        int n = snprintf(path, capacity, "%s/shot_%s_%03d.png", folder, stamp, i);
        if (n < 0 || size_t(n) >= capacity) return false;
        int fd = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
        if (fd >= 0) { close(fd); return true; }
        if (errno != EEXIST) return false;
    }
    return false;
}
}
