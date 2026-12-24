#include "cpu.h"
#include <stdio.h>
#include <unistd.h>

static int read_int(const char *path) {
    int value = -1;
    FILE *f = fopen(path, "r");
    if (f) {
        if (fscanf(f, "%d", &value) != 1) value = -1;
        fclose(f);
    }
    return value;
}

static int write_int(const char *path, int value) {
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    int n = fprintf(f, "%d\n", value);
    return fclose(f) == 0 && n > 0 && read_int(path) == value;
}

// Raise the ceiling first when the new floor would cross it.
static int set_range(int lo, int hi) {
    const char *min = "scaling_min_freq", *max = "scaling_max_freq";
    int old_hi = read_int(max);
    if (old_hi < 1 || lo < 1 || lo > hi) return 0;
    if (lo > old_hi) return write_int(max, hi) && write_int(min, lo);
    return write_int(min, lo) && write_int(max, hi);
}

// Called only in a single-purpose CLI process, never in the Falcon process.
int cpu_policy(const char *directory, const char *snapshot, int request) {
    if (chdir(directory)) return -1;
    int lo = read_int("scaling_min_freq"), hi = read_int("scaling_max_freq");
    if (lo <= 0 || hi < lo) return -1;
    int a = lo, b = hi;
    FILE *saved = fopen(snapshot, "r");
    if (saved) {
        int count = fscanf(saved, "%d%d", &a, &b);
        fclose(saved);
        if (count != 2 || a <= 0 || a > b) return -1;
    }
    if (request == -1) return !saved ? 0 : (lo == hi ? lo : -1);
    if (request == 0 && !saved) return 0;
    if (request != 0) {
        FILE *freq = fopen("scaling_available_frequencies", "r");
        if (!freq) return -1;
        int n, found = 0;
        while (fscanf(freq, "%d", &n) == 1) if (n == request) found = 1;
        fclose(freq);
        if (!found || request < a || request > b) return -1;
        if (!saved) {
            FILE *s = fopen(snapshot, "wx");
            if (!s) return -1;
            int count = fprintf(s, "%d %d\n", a, b);
            if (fclose(s) || count < 1) { unlink(snapshot); return -1; }
        }
    }
    if (!set_range(request ? request : a, request ? request : b)) {
        if (set_range(lo, hi) && !saved) unlink(snapshot);
        return -1;
    }
    if (!request && unlink(snapshot)) return -1;
    return request;
}
