#include "../native/screenshot.h"
#include <cassert>
#include <cstring>
#include <cstdlib>
int main() {
    using namespace pendial_input;
    setenv("TZ", "UTC-8", 1);
    tzset();
    char path[128];
    assert(!strcmp(directory, "/userdisk/Pictures"));
    assert(reserveShot(".", path, sizeof(path), 0));
    assert(!strcmp(path, "./shot_19700101_080000_001.png"));
    FILE *f = fopen(path, "w"); assert(f); fputs("old", f); fclose(f);
    assert(reserveShot(".", path, sizeof(path), 0));
    assert(!strcmp(path, "./shot_19700101_080000_002.png"));
    f = fopen("shot_19700101_080000_001.png", "r"); assert(f && fgetc(f)=='o'); fclose(f);
    assert(reserveShot(".", path, sizeof(path), 1));
    assert(!strcmp(path, "./shot_19700101_080001_001.png"));
    assert(!reserveShot(".", path, 4, 0));
    puts("screenshot: local time, collision and sequence reset OK");
}
