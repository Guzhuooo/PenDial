#include "cpu.h"
#include "input.h"
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#if __has_include("policy.h")
#include "policy.h"
#else
static int policy(int) { return -1; }
#endif

static bool target() {
    char name[64]{};
    FILE *f = fopen("/proc/device-tree/compatible", "rb");
    if (!f) return false;
    size_t n = fread(name, 1, sizeof(name)-1, f);
    fclose(f);
    return n && !strcmp(name, "rockchip,rk3562-y02-v10");
}

int main(int argc, char **argv) {
    umask(077);
    struct stat st{};
    if (!target() || lstat("/tmp/pendial-run", &st) || !S_ISDIR(st.st_mode) ||
        st.st_uid != geteuid() || (st.st_mode & 0777) != 0700 || chdir("/tmp/pendial-run")) return 2;
    if (argc == 2 && !strcmp(argv[1], "watch")) return input_loop();
    if (argc != 3) return 2;
    int fd = open("control.lock", O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (fd < 0 || flock(fd, LOCK_EX | LOCK_NB)) return 2;
    int result = -1;
    if (!strcmp(argv[1], "cpu")) {
        const int options[] = {-1, 0, 408, 600, 816, 1008, 1200, 1416};
        for (int mhz : options) {
            char label[12];
            snprintf(label, sizeof(label), "%d", mhz);
            if (!strcmp(label, argv[2])) {
                result = cpu_policy("/sys/devices/system/cpu/cpufreq/policy0",
                                    "/tmp/pendial-run/original", mhz < 0 ? -1 : mhz * 1000);
                if (result > 0) result /= 1000;
            }
        }
    } else if (!strcmp(argv[1], "radio")) {
        if (!strcmp(argv[2], "-1")) result = policy(-1);
        if (!strcmp(argv[2], "1")) result = policy(1);
        if (!strcmp(argv[2], "0")) result = policy(0);
    }
    if (result < 0) return 1;
    printf("%d\n", result);
    return 0;
}
