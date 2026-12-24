#pragma once

#include <algorithm>
#include <cstring>
#include <vector>

// Run in the foreground in a dedicated process. SIGINT/SIGTERM stop the loop.
int input_loop();

namespace pendial_input {
struct IdleExit {
    bool idle = false;
    bool update(int tip, int shot) {
        const bool previous = idle;
        idle = tip == 0 && shot == 0;
        return previous && idle;
    }
};

enum class Screen { unknown, on, off };

inline Screen parse_screen(const char* text) {
    if (!std::strcmp(text, "screen_on=0") || !std::strcmp(text, "screen_on=0\n"))
        return Screen::off;
    if (!std::strcmp(text, "screen_on=1") || !std::strcmp(text, "screen_on=1\n"))
        return Screen::on;
    return Screen::unknown;
}

// Require release of both keys before accepting another chord.
struct Chord {
    bool fired = false;
    bool update(bool home, bool power) {
        if (!home && !power) fired = false;
        if (!home || !power || fired) return false;
        fired = true;
        return true;
    }
};

struct Edge {
    long long micros;
    bool home, down;
};

struct QueuedChord {
    Chord chord;
    bool home = false, power = false;

    void sync(bool h, bool p) {
        home = h;
        power = p;
        chord.fired = h && p;
    }

    bool consume(std::vector<Edge>& edges) {
        std::stable_sort(edges.begin(), edges.end(), [](const Edge& a, const Edge& b) {
            return a.micros < b.micros;
        });
        bool trigger = false;
        for (auto e : edges) {
            (e.home ? home : power) = e.down;
            trigger |= chord.update(home, power);
        }
        return trigger;
    }
};
} // namespace pendial_input
