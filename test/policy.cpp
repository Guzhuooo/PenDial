#include "../native/policy.h"
#include <cassert>
int main() {
    std::string head = "#\n[Idle]\n570s = hal-screen down\n600s = len_onoff.sh off; hal-screen off; freq_adj low\n";
    std::string tail = "reset = hal-screen reset; system_post_wakeup\n\n[Extend]\n";
    auto native = head + "1200s = system_sleep_wakeup\n" + tail;
    assert(idleConfig(native, 2) == native);
    assert(idleConfig(native, 0) == head + tail);
    assert(idleConfig(native, 1) == head + "2400s = system_sleep_wakeup\n" + tail);
    assert(idleConfig(head + "300s = system_sleep_wakeup\n" + tail, 1).empty());
    assert(idleConfig(head+tail, 0).empty());
    assert(idleConfig("", 2).empty());
}
