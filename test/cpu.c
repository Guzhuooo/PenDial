#include "../native/cpu.h"
#include <assert.h>
#include <stdio.h>
#include <unistd.h>
static void put(const char *name, const char *text) {
    FILE *f = fopen(name, "w"); assert(f); fputs(text, f); fclose(f);
}
static int cpu(int n) { return cpu_policy(".", "saved", n); }
int main(void) {
    put("scaling_available_frequencies", "408000 600000 816000 1416000");
    put("scaling_min_freq", "408000"); put("scaling_max_freq", "1416000");
    assert(cpu(-1) == 0 && cpu(123) == -1 && cpu(0) == 0);
    assert(cpu(600000) == 600000 && cpu(-1) == 600000);
    assert(cpu(1416000) == 1416000 && cpu(408000) == 408000);
    assert(cpu(0) == 0 && access("saved", F_OK) != 0);
    assert(cpu(816000) == 816000 && cpu(0) == 0);
    put("saved", "bad"); assert(cpu(0) == -1);
}
