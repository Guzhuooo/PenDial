#include "input.h"

#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {
using namespace pendial_input;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;

constexpr char cli[] = "/usr/bin/miniapp_cli";
constexpr char directory[] = "/userdata/PenDial";
volatile sig_atomic_t stopped = 0;
void stop(int) { stopped = 1; }

struct Flag {
    const char* marker;
    const char* state;
    int last = -2;

    int requested() const {
        if (access(marker, F_OK) == 0) return 1;
        return errno == ENOENT ? 0 : -1;
    }

    void publish(int value) {
        if (last == value && access(state, F_OK) == 0) return;
        char tmp[] = "/tmp/pendial-run/.state-XXXXXX";
        int fd = mkstemp(tmp);
        if (fd < 0) return;
        const char* s = value < 0 ? "-1" : value ? "1" : "0";
        ssize_t n = write(fd, s, std::strlen(s));
        if (close(fd) == 0 && n == ssize_t(std::strlen(s)) && rename(tmp, state) == 0)
            last = value;
        else
            unlink(tmp);
    }
};

Screen screen() {
    int fd = open("/tmp/.screen_state", O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) return Screen::unknown;
    char value[32]{};
    ssize_t n = read(fd, value, sizeof(value) - 1);
    close(fd);
    return n > 0 && n == ssize_t(std::strlen(value)) ? parse_screen(value) : Screen::unknown;
}

// Watch the parent as the firmware may replace the file via rename.
// The periodic read remains active if the kernel lacks inotify support.
int watchScreen() {
    int fd = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
    if (fd >= 0 && inotify_add_watch(fd, "/tmp", IN_CLOSE_WRITE | IN_MOVED_TO |
                                      IN_DELETE | IN_MOVED_FROM) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

bool screenChanged(int fd) {
    alignas(inotify_event) char buf[4096];
    ssize_t size = read(fd, buf, sizeof(buf));
    for (ssize_t pos = 0; pos < size;) {
        auto* ev = reinterpret_cast<const inotify_event*>(buf + pos);
        if ((ev->mask & IN_Q_OVERFLOW) || (ev->len && !std::strcmp(ev->name, ".screen_state")))
            return true;
        pos += sizeof(*ev) + ev->len;
    }
    return false;
}

// Y02: use the stable by-path names, never assume event numbering. Check
// capabilities before grabbing: the head must be the only key on led_control.
struct Key {
    const char* path;
    unsigned code;
    int fd = -1;

    void reset() {
        if (fd >= 0) close(fd); // also releases EVIOCGRAB, including on process death
        fd = -1;
    }

    bool connect() {
        if (fd >= 0) return true;
        fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
        if (fd < 0) return false;
        unsigned char bits[(KEY_CNT + 7) / 8]{};
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) >= 0 &&
            (bits[code / 8] & (1u << (code % 8)))) {
            bits[code / 8] &= ~(1u << (code % 8));
            bool other = false;
            for (auto b : bits) other |= b != 0;
            if (!other || code != 134) return true;
        }
        reset();
        return false;
    }

    bool down(bool& result) const {
        unsigned char bits[(KEY_CNT + 7) / 8]{};
        if (ioctl(fd, EVIOCGKEY(sizeof(bits)), bits) < 0) return false;
        result = bits[code / 8] & (1u << (code % 8));
        return true;
    }

    bool drain(short events) const {
        if (events & (POLLERR | POLLHUP | POLLNVAL)) return false;
        if (!(events & POLLIN)) return true;
        input_event batch[32];
        ssize_t n = read(fd, batch, sizeof(batch));
        return n > 0 || (n < 0 && (errno == EAGAIN || errno == EINTR));
    }

    bool collect(std::vector<Edge>& edges, bool& dropped) const {
        input_event events[32];
        for (;;) {
            ssize_t n = read(fd, events, sizeof(events));
            if (n < 0 && errno == EINTR) continue;
            if (n < 0 && errno == EAGAIN) return true;
            if (n <= 0) return false;
            for (size_t i = 0; i < size_t(n) / sizeof(input_event); ++i) {
                const auto& e = events[i];
                if (e.type == EV_SYN && e.code == SYN_DROPPED) dropped = true;
                if (!dropped && e.type == EV_KEY && e.code == code && (e.value == 0 || e.value == 1))
                    edges.push_back({e.time.tv_sec * 1000000LL + e.time.tv_usec, code == KEY_HOME, e.value == 1});
            }
        }
    }
};

struct Tip {
    Key head{"/dev/input/by-path/led_control", 134};
    bool grabbed = false;

    void release() {
        head.reset();
        grabbed = false;
    }

    int refresh(int enabled) {
        if (enabled != 1) { release(); return enabled; }
        auto display = screen();
        if (display == Screen::unknown) { release(); return -1; }
        if (!head.connect()) return -1;
        bool want = display == Screen::off;
        if (want != grabbed) {
            bool pressed;
            if (!head.down(pressed)) { release(); return -1; }
            if (pressed) return 1; // finish the pair on the same side of the grab
            if (ioctl(head.fd, EVIOCGRAB, int(want)) < 0) { release(); return -1; }
            grabbed = want;
        }
        return 1; // armed on a lit screen, exclusive only while dark
    }
};

// Keep polling the screen and flags while the CLI runs. All inherited input
// and lock descriptors are close-on-exec. Never pass a command to a shell.
struct Capture {
    pid_t pid = -1;
    Clock::time_point deadline{};
    char path[128]{};
    bool failed = false;

    void start() {
        if (pid > 0) return;
        std::snprintf(path, sizeof(path), "%s/shot-%lld-XXXXXX.png", directory,
                      static_cast<long long>(time(nullptr)));
        int fd = mkstemps(path, 4);
        if (fd < 0) { failed = true; return; }
        close(fd);
        deadline = Clock::now() + 5s;
        pid = fork();
        if (pid == 0) {
            execl(cli, cli, "capture", path, static_cast<char*>(nullptr));
            _exit(127);
        }
        if (pid < 0) { unlink(path); failed = true; }
    }

    void reap(bool cancel) {
        if (pid <= 0) return;
        int status = 0;
        bool timeout = Clock::now() >= deadline;
        if (cancel || timeout) kill(pid, SIGKILL);
        pid_t result;
        do {
            result = waitpid(pid, &status, cancel || timeout ? 0 : WNOHANG);
        } while (result < 0 && errno == EINTR);
        if (!result) return;
        struct stat st{};
        failed = result < 0 || timeout || !WIFEXITED(status) || WEXITSTATUS(status) != 0 ||
                 stat(path, &st) != 0 || st.st_size <= 0;
        if (failed) unlink(path);
        pid = -1;
    }
};

struct Shots {
    Key home{"/dev/input/by-path/gpio-keys", KEY_HOME};
    Key power{"/dev/input/by-path/rk805-pwrkey", KEY_POWER};
    QueuedChord chord;
    Capture capture;

    void disconnect() {
        home.reset();
        power.reset();
        chord = {};
    }

    bool connect() {
        if (home.fd >= 0 && power.fd >= 0) return true;
        int clock = CLOCK_MONOTONIC;
        bool h, p;
        if (!home.connect() || !power.connect() ||
            ioctl(home.fd, EVIOCSCLOCKID, &clock) < 0 || ioctl(power.fd, EVIOCSCLOCKID, &clock) < 0 ||
            !home.down(h) || !power.down(p)) return false;
        chord.sync(h, p);
        return true;
    }

    int refresh(int enabled) {
        capture.reap(enabled != 1);
        if (enabled != 1) {
            disconnect();
            capture.failed = false;
            return enabled;
        }
        if (!connect() || access(cli, X_OK) != 0 ||
            (mkdir(directory, 0700) != 0 && errno != EEXIST) || access(directory, W_OK | X_OK) != 0) {
            disconnect();
            return -1;
        }
        return capture.failed ? -1 : 1;
    }

    bool observe(short h, short p) {
        if (!h && !p) return true;
        std::vector<Edge> edges;
        bool dropped = false;
        if (((h | p) & (POLLERR | POLLHUP | POLLNVAL)) ||
            !home.collect(edges, dropped) || !power.collect(edges, dropped)) {
            disconnect();
            return false;
        }
        // Discard both queues on overflow, including a possibly incomplete
        // SYN_REPORT frame. Reopen and seed from EVIOCGKEY without firing.
        if (dropped) {
            disconnect();
            if (!connect()) { disconnect(); return false; }
        } else if (chord.consume(edges)) capture.start();
        return true;
    }
};
} // namespace

int input_loop() {
    int lock = open("/tmp/pendial-run/input.lock", O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (lock < 0) return 1;
    // This is the background watch process, never the UI caller. Give a
    // retiring watcher a bounded window to finish cleanup and drop its lock.
    for (int tries = 0; flock(lock, LOCK_EX | LOCK_NB) != 0; ++tries) {
        if (errno == EWOULDBLOCK && tries < 10) { poll(nullptr, 0, 25); continue; }
        int rc = errno == EWOULDBLOCK ? 0 : 1;
        close(lock);
        return rc;
    }
    stopped = 0;
    signal(SIGTERM, stop);
    signal(SIGINT, stop);
    signal(SIGCHLD, SIG_DFL);
    if (ftruncate(lock, 0) != 0 || dprintf(lock, "%ld\n", long(getpid())) < 0) {
        close(lock);
        return 1;
    }
    Flag tipFlag{"/tmp/pendial-run/tip", "/tmp/pendial-run/tip-state"};
    Flag shotFlag{"/tmp/pendial-run/shot", "/tmp/pendial-run/shot-state"};
    Tip tip;
    Shots shots;
    IdleExit idle;
    int notify = watchScreen();
    int rc = 0;
    auto next = Clock::now();
    while (!stopped) {
        auto now = Clock::now();
        if (now >= next) {
            next = now + 200ms;
            int t = tipFlag.requested(), s = shotFlag.requested();
            tipFlag.publish(tip.refresh(t));
            shotFlag.publish(shots.refresh(s));
            if (idle.update(t, s)) break;
        }
        pollfd fds[] = {{tip.head.fd, POLLIN, 0}, {shots.home.fd, POLLIN, 0},
                        {shots.power.fd, POLLIN, 0}, {notify, POLLIN, 0}};
        auto timeout = std::chrono::ceil<std::chrono::milliseconds>(next - Clock::now()).count();
        if (timeout <= 0) continue;
        if (poll(fds, 4, int(timeout)) < 0) {
            if (errno == EINTR) continue;
            rc = 1;
            break;
        }
        if (stopped) break;
        bool changed = (fds[3].revents & POLLIN) && screenChanged(notify);
        if (!tip.head.drain(fds[0].revents)) {
            tip.release();
            tipFlag.publish(-1);
        } else if (changed || fds[0].revents) tipFlag.publish(tip.refresh(tipFlag.requested()));
        if (!shots.observe(fds[1].revents, fds[2].revents)) shotFlag.publish(-1);
    }
    if (notify >= 0) close(notify);
    tip.release();
    shots.refresh(0);
    tipFlag.publish(0);
    shotFlag.publish(0);
    if (ftruncate(lock, 0) != 0) rc = 1;
    close(lock);
    return rc;
}
