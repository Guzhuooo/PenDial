// Linux (from project root): g++ -std=c++17 -Wall -Wextra test/input.cpp -o /tmp/test-input && /tmp/test-input
#include "../native/input.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace pendial_input;
    assert(parse_screen("screen_on=1\n") == Screen::on);
    assert(parse_screen("screen_on=0\n") == Screen::off);
    assert(parse_screen("screen_on=0") == Screen::off);
    assert(parse_screen("") == Screen::unknown);
    assert(parse_screen("screen_on=") == Screen::unknown);
    assert(parse_screen("screen_on=00") == Screen::unknown);
    assert(parse_screen("screen_on=0\nextra") == Screen::unknown);

    Chord chord;
    assert(!chord.update(true, false));
    assert(!chord.update(false, true)); // non-overlapping taps
    assert(chord.update(true, true));  // power first
    assert(!chord.update(true, true)); // autorepeat
    assert(!chord.update(true, false));
    assert(!chord.update(true, true)); // require both released
    assert(!chord.update(false, false));
    assert(!chord.update(true, false));
    assert(chord.update(true, true));  // home first

    QueuedChord keys;
    // Both keys already up by poll time; queues read home-first.
    std::vector<Edge> events{{20,true,true},{30,true,false},{10,false,true},{40,false,false}};
    assert(keys.consume(events));
    events = {{10,true,true},{20,true,false},{30,false,true},{40,false,false}};
    assert(!keys.consume(events));
    events = {{50,true,true}};
    assert(!keys.consume(events));
    events = {{70,true,false},{60,false,true}};
    assert(keys.consume(events));
    keys.sync(true, true); // lost events: don't fire on a snapshot
    events = {{80,false,false},{90,false,true}};
    assert(!keys.consume(events));
    keys.sync(false, false);
    events = {{100,false,true},{110,true,true}};
    assert(keys.consume(events));

    IdleExit idle;
    assert(!idle.update(0, 0));
    assert(!idle.update(1, 0));
    assert(!idle.update(0, 0));
    assert(!idle.update(0, 1));
    assert(!idle.update(0, 0));
    assert(!idle.update(-1, 0)); // access error isn't absence
    assert(!idle.update(0, 0));
    assert(idle.update(0, 0));
    std::puts("input: screen, chord, queued overlap, resync, idle exit OK");
}
