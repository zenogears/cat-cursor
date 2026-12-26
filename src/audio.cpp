#include "audio.h"
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <spawn.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char **environ;

namespace cat {

static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static const char *const VOICES[] = {"voice-cat", "voice-fox", "voice-bunny", "voice-bear", "voice-dog", "voice-picture"};
static std::string soundOf(Act a, Animal n) {
    switch (a) {
        case Act::leftPaw: case Act::bothPaws: return "tap";
        case Act::rightPaw: return "tap2";
        case Act::roll: return "roll";
        case Act::purr: return "purr";
        case Act::fall: return "fall";
        case Act::meow: return VOICES[int(n)];
        default: return "";
    }
}

void Audio::play(Act a, Animal animal, double volume) {
    auto n = soundOf(a, animal); if (n.empty()) return;
    double t = now(); auto last = began.find(n);
    if (last != began.end() && t - last->second < (n.starts_with("tap") ? 0.04 : 0.45)) return;     // holding a volume key must not stutter
    began[n] = t;
    std::string file = folder + "/" + n + ".wav", pa = "--volume=" + std::to_string(int(volume * 65536)), pw = "--volume=" + std::to_string(volume);
    const char *const paplay[] = {"paplay", "--client-name=Cat Cursor", pa.c_str(), file.c_str(), nullptr}, *const pwplay[] = {"pw-play", pw.c_str(), file.c_str(), nullptr}, *const aplay[] = {"aplay", "-q", file.c_str(), nullptr};
    posix_spawn_file_actions_t quiet; posix_spawn_file_actions_init(&quiet);
    posix_spawn_file_actions_addopen(&quiet, 0, "/dev/null", O_RDONLY, 0); posix_spawn_file_actions_addopen(&quiet, 1, "/dev/null", O_WRONLY, 0); posix_spawn_file_actions_addopen(&quiet, 2, "/dev/null", O_WRONLY, 0);
    pid_t pid; for (auto cmd : {paplay, pwplay, aplay}) if (posix_spawnp(&pid, cmd[0], &quiet, nullptr, const_cast<char *const *>(cmd), environ) == 0) break;
    posix_spawn_file_actions_destroy(&quiet);
}

/// Runs a command and hands over each line it prints. The command ends with us.
static void run(std::initializer_list<const char *> cmd, auto line) {
    int p[2]; if (pipe2(p, O_CLOEXEC)) return;
    std::vector<const char *> a(cmd); a.push_back(nullptr); pid_t parent = getpid(), pid = fork();
    if (pid == 0) {
        prctl(PR_SET_PDEATHSIG, SIGTERM); if (getppid() != parent) _exit(1);
        dup2(p[1], 1); int nul = open("/dev/null", O_RDWR); dup2(nul, 0); dup2(nul, 2); setenv("LC_ALL", "C", 1); execvp(a[0], const_cast<char *const *>(a.data())); _exit(127);
    }
    close(p[1]); if (pid < 0) { close(p[0]); return; }
    if (FILE *f = fdopen(p[0], "r")) { char b[512]; while (fgets(b, sizeof b, f)) line(b); fclose(f); }
    waitpid(pid, nullptr, 0);
}
void Audio::listen() {
    std::thread([this] {
        auto ask = [this] {
            float v = -1; bool mute = false;
            run({"pactl", "get-sink-volume", "@DEFAULT_SINK@"}, [&](const char *l) { if (const char *p = std::strchr(l, '%'); p && v < 0) { while (p > l && (p[-1] >= '0' && p[-1] <= '9')) p--; v = std::atof(p) / 100; } });
            run({"pactl", "get-sink-mute", "@DEFAULT_SINK@"}, [&](const char *l) { if (std::strstr(l, "yes")) mute = true; });
            if (v >= 0) level = mute ? 0 : std::min(1.0f, v);
        };
        for (;;) { ask(); run({"pactl", "subscribe"}, [&](const char *l) { if (std::strstr(l, "'change' on sink #")) ask(); }); std::this_thread::sleep_for(std::chrono::seconds(20)); }     // the sound server restarted, or there is none
    }).detach();
}
std::optional<float> Audio::changed() {
    float v = level; if (v < 0 || std::fabs(v - told) < 0.004f) return {};
    bool first = told < 0; told = v; if (first) return {}; return v;
}

}
