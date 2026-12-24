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
        if (display == Screen::on && grabbed) release();
        if (!head.connect()) return -1;
        if (display == Screen::off && !grabbed) {
            if (ioctl(head.fd, EVIOCGRAB, 1) < 0) { release(); return -1; }
            grabbed = true;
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
    Chord chord;
    Capture capture;

    void disconnect() {
        home.reset();
        power.reset();
        chord = {};
    }

    int refresh(int enabled) {
        capture.reap(enabled != 1);
        if (enabled != 1) {
            disconnect();
            capture.failed = false;
            return enabled;
        }
        if (!home.connect() || !power.connect() || access(cli, X_OK) != 0 ||
            (mkdir(directory, 0700) != 0 && errno != EEXIST) || access(directory, W_OK | X_OK) != 0) {
            disconnect();
            return -1;
        }
        return capture.failed ? -1 : 1;
    }

    bool observe(short h, short p) {
        if (!h && !p) return true;
        bool a, b;
        // Poll wakes on either key. Query both actual states rather than
        // ordering queued events across devices or retaining dropped releases.
        if (!home.drain(h) || !power.drain(p) || !home.down(a) || !power.down(b)) {
            disconnect();
            return false;
        }
        if (chord.update(a, b)) capture.start();
        return true;
    }
};
} // namespace

int input_loop() {
    int lock = open("/tmp/pendial-run/input.lock", O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (lock < 0) return 1;
    if (flock(lock, LOCK_EX | LOCK_NB) != 0) {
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
                        {shots.power.fd, POLLIN, 0}};
        auto timeout = std::chrono::ceil<std::chrono::milliseconds>(next - Clock::now()).count();
        if (timeout <= 0) continue;
        if (poll(fds, 3, int(timeout)) < 0) {
            if (errno == EINTR) continue;
            rc = 1;
            break;
        }
        if (stopped) break;
        if (!tip.head.drain(fds[0].revents)) {
            tip.release();
            tipFlag.publish(-1);
        }
        if (!shots.observe(fds[1].revents, fds[2].revents)) shotFlag.publish(-1);
    }
    tip.release();
    shots.refresh(0);
    tipFlag.publish(0);
    shotFlag.publish(0);
    if (ftruncate(lock, 0) != 0) rc = 1;
    close(lock);
    return rc;
}
