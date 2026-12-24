#include "policy.h"
#include <csignal>
#include <cstdio>
#include <dirent.h>
#include <fstream>
#include <poll.h>
#include <sys/inotify.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {
constexpr auto config = "/etc/input-event-daemon.conf";
constexpr auto temp = "/tmp/pendial-run/idle.conf";
constexpr auto daemonPath = "/usr/bin/input-event-daemon";

bool same(const std::string& a, const std::string& b) {
    struct stat x{}, y{};
    return stat(a.c_str(), &x) == 0 && stat(b.c_str(), &y) == 0 && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}
int findDaemon() {
    DIR *proc = opendir("/proc");
    if (!proc) return -1;
    int pid = -1;
    while (auto e = readdir(proc)) {
        int n = atoi(e->d_name);
        if (n > 1 && same("/proc/"+std::to_string(n)+"/exe", daemonPath)) {
            if (pid > 0) { pid = -1; break; }
            pid = n;
        }
    }
    closedir(proc);
    return pid;
}
std::string readFile(const char *path) {
    std::ifstream in(path);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
bool handlesReload(int pid) {
    const auto base = "/proc/"+std::to_string(pid);
    std::ifstream in(base+"/status");
    std::string line;
    while (std::getline(in, line)) {
        unsigned long long mask = 0;
        if (sscanf(line.c_str(), "SigCgt: %llx", &mask) == 1)
            return (mask & (1ULL << (SIGUSR1-1))) && same(base+"/exe", daemonPath);
    }
    return false;
}

// Expose the replacement only during reload. The persistent config is never
// edited. Watch for a completed read rather than assuming signal delivery.
bool reload(int pid, bool overlay) {
    int fd = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
    if (fd < 0) return false;
    bool ok = inotify_add_watch(fd, overlay ? temp : config, IN_CLOSE_NOWRITE) >= 0;
    if (ok && overlay) ok = mount(temp, config, nullptr, MS_BIND, nullptr) == 0;
    if (ok) {
        pollfd p{fd, POLLIN, 0};
        ok = handlesReload(pid) && kill(pid, SIGUSR1) == 0 &&
             poll(&p, 1, 800) == 1 && (p.revents & POLLIN);
        inotify_event event{};
        ok = ok && read(fd, &event, sizeof(event)) == sizeof(event) && (event.mask & IN_CLOSE_NOWRITE);
        if (overlay && (!same(temp, config) || umount2(config, MNT_DETACH))) ok = false;
    }
    close(fd);
    return ok;
}

// The supervisor holds control.lock even if the caller dies. An interrupted
// reload cannot publish a successful request. Never detach someone else's mount.
bool supervisedReload(int pid) {
    int pipefd[2];
    if (pipe(pipefd)) return false;
    pid_t supervisor = fork();
    if (!supervisor) {
        close(pipefd[1]);
        setsid();
        pollfd p{pipefd[0], POLLIN, 0};
        char status = 0;
        if (poll(&p, 1, 2000) > 0 && read(pipefd[0], &status, 1) == 1 && status == '1' && !same(temp, config)) _exit(0);
        if (same(temp, config)) umount2(config, MNT_DETACH);
        if (!same(temp, config) && reload(pid, false)) unlink("last-idle");
        _exit(1);
    }
    close(pipefd[0]);
    if (supervisor < 0) { close(pipefd[1]); return false; }
    signal(SIGPIPE, SIG_IGN);
    const char result = reload(pid, true) ? '1' : '0';
    bool sent = write(pipefd[1], &result, 1) == 1;
    close(pipefd[1]);
    int status = 0;
    pid_t done;
    do { done = waitpid(supervisor, &status, 0); } while (done < 0 && errno == EINTR);
    if (same(temp, config)) { umount2(config, MNT_DETACH); return false; }
    return sent && result == '1' && done == supervisor && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}
}

int policy(int request) {
    int pid = findDaemon();
    if (pid < 2 || !handlesReload(pid)) return -1;
    if (same(temp, config)) {
        if (umount2(config, MNT_DETACH) || !reload(pid, false)) return -1;
        unlink("last-idle");
    }
    auto original = readFile(config);
    if (idleConfig(original, 2).empty()) return -1;
    // A firmware screen-time change or daemon restart invalidates our last request.
    auto tag = std::to_string(pid)+"\n"+original;
    if (request == -1) {
        auto state = readFile("last-idle");
        if (state == "0"+tag) return 0;
        if (state == "1"+tag) return 1;
        return 2;
    }
    auto replacement = idleConfig(original, request);
    if (replacement.empty()) return -1;
    if (request != 2) {
        std::ofstream out(temp);
        out << replacement;
        out.close();
        if (!out || readFile(temp) != replacement) return -1;
    }
    if (!(request == 2 ? reload(pid, false) : supervisedReload(pid))) return -1;
    std::ofstream state("last-idle");
    state << request << tag;
    state.close();
    if (!state) { reload(pid, false); return -1; }
    return request;
}
