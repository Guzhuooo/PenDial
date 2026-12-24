#pragma once
#include <string>

// Y02 idle rules count from the last input, not from the screen-off event.
inline std::string idleConfig(const std::string& config, int mode) {
    const auto begin = config.find("\n[Idle]\n");
    if (begin == std::string::npos || config.size() > 8192) return {};
    const auto end = config.find("\n[", begin + 8);
    const std::string off = "s = len_onoff.sh off; hal-screen off; freq_adj low\n";
    const std::string sleep = "s = system_sleep_wakeup\n";
    auto a = config.find(off, begin), b = config.find(sleep, begin);
    if (a >= b || b >= end || a + off.size() >= b || config.find(sleep, b+1) != std::string::npos) return {};
    auto number = [&](size_t start, size_t stop) {
        if (stop <= start || stop - start > 5) return -1;
        int n = 0;
        for (; start < stop; ++start) {
            char ch = config[start];
            if (ch < '0' || ch > '9') return -1;
            n = n*10 + ch-'0';
        }
        return n;
    };
    int seconds = number(config.rfind('\n', a)+1, a);
    auto first = a + off.size();
    if (seconds < 1 || seconds > 86400 || number(first, b) != seconds+600) return {};
    if (mode == 2) return config;
    if (mode != 0 && mode != 1) return {};
    return config.substr(0, first) + (mode ? std::to_string(seconds+1800)+sleep : "") + config.substr(b+sleep.size());
}
int policy(int request);
