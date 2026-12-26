// cat-engine: draws the cat. The settings app (app/cat-cursor) starts it and talks to it over its standard input, one line per message:
//   style <field> <value>   the next style, field by field, then   apply
//   set <name> <value>      size, opacity, volume, toy, and the switches: enabled, hidePointer, showDot, hideTyping, naps, sounds, hideFullscreen
//   yarn                    throws the ball of yarn, or puts it away
//   sound <move>            plays the sound of a move
// It answers with "ready", "toggle" (the shortcut was pressed), "yarn 0|1" and "hotkey 0|1". It ends when its input ends.
// With --studio it draws pictures for the settings window instead: see studio() below.
#include "audio.h"
#include "follower.h"
#include "x11.h"
#include <X11/extensions/XInput2.h>
#include <X11/extensions/Xfixes.h>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sstream>
#include <unistd.h>

using namespace cat;

static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static void say(const std::string &s) { std::string l = s + "\n"; if (write(1, l.data(), l.size()) < 0) {} }
template <size_t N> static int indexOf(const char *const (&l)[N], const std::string &s, int other) { for (size_t i = 0; i < N; i++) if (s == l[i]) return i; return other; }

/// Splits what arrives on the standard input into lines, without waiting.
struct Input {
    std::string rest; bool over = false;
    template <class F> void read(int wait, F line) {
        pollfd p{0, POLLIN, 0};
        while (!over && poll(&p, 1, wait) > 0) {
            char b[8192]; ssize_t n = ::read(0, b, sizeof b);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) { over = true; break; }
            rest.append(b, n); wait = 0;
        }
        size_t at; while ((at = rest.find('\n')) != std::string::npos) { std::string l = rest.substr(0, at); rest.erase(0, at + 1); line(l); }
    }
};
static std::string word(std::string &l) { size_t n = l.find(' '); std::string w = l.substr(0, n); l = n == std::string::npos ? "" : l.substr(n + 1); return w; }

// ---- a ball of yarn that lives on the screen. Drag it, throw it, or let the cat bump into it. Screen pixels, y down.

struct Yarn {
    std::unique_ptr<Layer> win; Surface pic; double x = 0, y = 0, vx = 0, vy = 0, spin = 0, lx = 0, ly = 0, S = 1; bool grabbed = false, painted = false;
    static constexpr double R = 17;
    bool present() const { return bool(win); }
    bool moving() const { return win && (grabbed || cat::hypot(vx, vy) > 3); }
    void toss(Desktop &k, bool composited) {
        auto m = k.mouse(); S = k.scale; win = std::make_unique<Layer>(k.d, composited, true); painted = false;
        x = lx = m.x; y = ly = m.y; vx = cat::random(380, 620) * (cat::random(0, 1) < 0.5 ? 1 : -1) * S; vy = cat::random(-300, 300) * S;
    }
    void remove() { win.reset(); grabbed = false; }
    void step(double dt, const Mouse &p, const Desktop &k) {
        if (!win) return;
        double px = (p.x - lx) / dt, py = (p.y - ly) / dt, r = R * S; lx = p.x; ly = p.y; bool was = moving();
        if (grabbed) {
            if (p.left) { vx += (px - vx) * 0.35; vy += (py - vy) * 0.35; spin += (p.x - x) / r; x = p.x; y = p.y; }
            else { grabbed = false; double s = cat::hypot(vx, vy), top = 1600 * S; if (s > top) { vx *= top / s; vy *= top / s; } }
        } else {
            double ox = x - p.x, oy = y - p.y, d = cat::hypot(ox, oy), sp = cat::hypot(px, py);
            if (!p.left && d < r + 4 && sp > 420 * S) { double n = std::max(d, 1.0), push = std::min(700 * S, sp * 0.45); vx = ox / n * push * 0.4 + px / sp * push; vy = oy / n * push * 0.4 + py / sp * push; }
            x += vx * dt; y += vy * dt; spin += vx * dt / r; double f = std::exp(-1.5 * dt); vx *= f; vy *= f;
            if (cat::hypot(vx, vy) < 3) vx = vy = 0;
            if (was) {
                auto b = k.screenAt(int(x), int(y)); double r0 = b.x + r, r1 = b.x + b.width - r, t0 = b.y + r, t1 = b.y + b.height - r;
                if (x < r0) { x = r0; vx = std::fabs(vx) * 0.7; } if (x > r1) { x = r1; vx = -std::fabs(vx) * 0.7; }
                if (y < t0) { y = t0; vy = std::fabs(vy) * 0.7; } if (y > t1) { y = t1; vy = -std::fabs(vy) * 0.7; }
            }
        }
        if (moving() || was || !painted) { drawYarn(pic, spin, S); win->present(pic, int(x - pic.w / 2.0), int(y - pic.h / 2.0), 1); painted = true; }
    }
};

static void drawDot(Surface &s, double scale) {
    int n = int(std::ceil(11 * scale)) | 1; s.resize(n, n); double m = (n - 1) / 2.0, r = 4.5 * scale, q = r - 1.5 * scale;
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        double d = cat::hypot(x - m, y - m), out = std::clamp(r - d + 0.5, 0.0, 1.0), in = std::clamp(q - d + 0.5, 0.0, 1.0); uint32_t a = out * 255, g = (255 * (1 - in) + 64 * in) * out;
        s.px[size_t(y) * n + x] = a << 24 | g << 16 | g << 8 | g;
    }
}

// ---- the cat on the screen

struct Settings { double size = 72, opacity = 1, volume = 0.5; Plaything toy = Plaything::yarn; bool enabled = false, hidePointer = true, showDot = true, hideTyping = true, naps = true, sounds = true, hideFullscreen = true; };

static int overlay(const std::string &data) {
    Desktop desk; Renderer gpu; Pointer pointer(desk.d); Audio audio(data + "/Sounds"); audio.listen();
    Settings set; Style style, next; Follower f; Yarn yarn; Input in; Surface pic, dot; drawDot(dot, desk.scale);
    const double S = desk.scale; bool composited = desk.composited(), yarnAsked = false;
    auto cat = std::make_unique<Layer>(desk.d, composited, false), spot = std::make_unique<Layer>(desk.d, composited, false);
    auto at = desk.mouse(); f.jump({at.x / S + 60, -at.y / S + 30});
    double before = now(), slow = 1, fade = 0, frame = 1 / desk.refreshRate(), sinceRaise = 0; bool typing = false, away = false, was = false;
    say("ready"); say(std::string("hotkey ") + (desk.hotkey ? "1" : "0"));

    auto listen = [&](std::string l) {
        std::string what = word(l);
        if (what == "style") { std::string k = word(l); cat::set(next, k, l); }
        else if (what == "apply") { style = next; next = Style(); }
        else if (what == "yarn") yarnAsked = true;
        else if (what == "sound") audio.play(Act(indexOf(ACTS, l, 0)), style.animal, set.volume);
        else if (what == "set") {
            std::string k = word(l); double v = std::strtod(l.c_str(), nullptr); bool on = l == "1";
            if (k == "size") set.size = std::clamp(v, 36.0, 150.0); else if (k == "opacity") set.opacity = std::clamp(v, 0.3, 1.0); else if (k == "volume") set.volume = std::clamp(v, 0.0, 1.0);
            else if (k == "toy") set.toy = Plaything(indexOf(TOYS, l, 2)); else if (k == "enabled") set.enabled = on; else if (k == "hidePointer") set.hidePointer = on; else if (k == "showDot") set.showDot = on;
            else if (k == "hideTyping") set.hideTyping = on; else if (k == "naps") set.naps = on; else if (k == "sounds") set.sounds = on; else if (k == "hideFullscreen") set.hideFullscreen = on;
        }
    };

    while (true) {
        in.read(0, listen); if (in.over) break;
        MouseSample m; int keys = 0;
        while (XPending(desk.d)) {
            XEvent e; XNextEvent(desk.d, &e);
            if (e.type == GenericEvent && e.xcookie.extension == desk.xi && XGetEventData(desk.d, &e.xcookie)) {
                if (e.xcookie.evtype == XI_RawKeyPress) keys++;         // only that a key went down: which one is never looked at
                else if (e.xcookie.evtype == XI_RawButtonPress) switch (static_cast<XIRawEvent *>(e.xcookie.data)->detail) { case 1: m.leftClicks++; break; case 2: m.otherClicks++; break; case 3: m.rightClicks++; break; case 4: m.scroll += 6; break; case 5: m.scroll -= 6; break; default: break; }
                XFreeEventData(desk.d, &e.xcookie);
            }
            else if (e.type == desk.cursorEvent + XFixesCursorNotify) pointer.changed();
            else if (e.type == KeyPress) say("toggle");                 // the only key this window ever gets is the shortcut
            else if (e.type == ButtonPress && yarn.present() && e.xbutton.window == yarn.win->id()) { if (e.xbutton.button == 3) yarn.remove(); else if (e.xbutton.button == 1) { yarn.grabbed = true; yarn.vx = yarn.vy = 0; } }
            else if (e.type == VisibilityNotify && e.xvisibility.state != VisibilityUnobscured) { for (Layer *l : {cat.get(), spot.get(), yarn.win.get()}) if (l && l->id() == e.xvisibility.window) l->covered = true; }
            else desk.windowEvent(e);
        }
        double t = now(), dt = std::clamp(t - before, 0.001, 0.05); before = t; slow += dt; sinceRaise += dt; at = desk.mouse();
        if (slow > 0.2) {       // things that only need checking a few times a second
            slow = 0; away = set.hideFullscreen && desk.fullscreen();
            if (desk.composited() != composited) { composited = !composited; bool ball = yarn.present(); cat = std::make_unique<Layer>(desk.d, composited, false); spot = std::make_unique<Layer>(desk.d, composited, false); if (ball) { yarn.win = std::make_unique<Layer>(desk.d, composited, true); yarn.painted = false; } }
        }
        if (sinceRaise > 0.25 && (cat->covered || spot->covered || (yarn.present() && yarn.win->covered))) { cat->raise(); if (yarn.present()) yarn.win->raise(); spot->raise(); sinceRaise = 0; }
        if (yarnAsked && set.enabled) { if (yarn.present()) yarn.remove(); else yarn.toss(desk, composited); }
        yarnAsked = false; if (!set.enabled) yarn.remove();
        if (yarn.present() != was) { was = yarn.present(); say(std::string("yarn ") + (was ? "1" : "0")); }

        auto volume = audio.changed();
        if (!set.enabled) {
            pointer.hide(false); cat->hide(); spot->hide(); fade = 0; typing = false; f.jump({at.x / S + 60, -at.y / S + 30}); XFlush(desk.d);
            pollfd p[2] = {{0, POLLIN, 0}, {ConnectionNumber(desk.d), POLLIN, 0}}; if (!XPending(desk.d)) poll(p, 2, 1000); continue;
        }
        m.p = {at.x / S, -at.y / S}; m.left = at.left; m.right = at.right; m.other = at.other; m.volume = volume; m.busy = pointer.busy(); m.small = desk.menuOpen(); m.typed = keys > 0;
        if (m.typed && set.hideTyping && f.idle > 0.3) typing = true;
        double k = set.size / 100; f.size = k; f.allowSleep = set.naps; f.toy = set.toy; P2 old = f.pos; f.step(dt, m);
        if (f.cue && set.sounds && !away) audio.play(*f.cue, style.animal, set.volume);
        if (f.idle < 0.05 || (f.calm > 30 && f.anim.act == Act::play)) typing = false;      // long over: come back and play

        bool swap = set.hidePointer && !away && pointer.arrow(); pointer.hide(swap);
        if (swap && set.showDot && !typing) { Surface copy = dot; spot->present(copy, at.x - dot.w / 2, at.y - dot.h / 2, 1); } else spot->hide();

        fade += ((typing || away ? 0 : 1) - fade) * (1 - std::exp(-10 * dt));
        if (fade > 0.01) {
            double z = S * k * f.shrink, x0 = f.pos.x * S - ORIGIN_X * z, y0 = -f.pos.y * S + ORIGIN_Y * z; int left = int(std::floor(x0)), bottom = int(std::ceil(y0));
            pic.resize(int(std::ceil(CANVAS_W * z)) + 1, int(std::ceil(CANVAS_H * z)) + 1);
            drawLive(gpu, pic, f.anim, style, z, (left - x0) / z, (y0 - bottom) / z);
            cat->present(pic, left, bottom - pic.h, composited ? fade * set.opacity : fade);
        } else cat->hide();
        yarn.step(dt, at, desk); XFlush(desk.d);

        // Napping costs next to nothing: drop the frame rate when little is happening.
        bool quiet = f.idle > 1.5 && cat::hypot(f.pos.x - old.x, f.pos.y - old.y) < 0.05 && !yarn.moving() && f.anim.act != Act::play;
        double pause = (f.anim.act == Act::sleep && f.idle > 45) || fade < 0.01 ? 0.055 : quiet ? 0.026 : frame;
        pause = std::max(pause, 2 * (now() - before));          // without a graphics card, never take more than half a processor
        double left = before + pause - now(); if (left > 0) usleep(left * 1e6);
    }
    pointer.hide(false); XSync(desk.d, False); _exit(0);       // graphics drivers can hang when they are taken down with threads still running
}

// ---- pictures for the settings window. Each request is a line; each answer is width and height as two 32-bit numbers, then the pixels.
//   still <move> <t> <heading> <x> <y> <w> <h> <scale> <portrait>      a still picture of the style sent before
//   toy <name> <pixels>
//   play <move> <toy>       starts a move of the live character (no answer)
//   turn <radians>          (no answer)
//   live <dt> <scale>       the next frame of the live character

static bool send(const Surface &s) {
    int32_t size[2] = {s.w, s.h}; auto all = [](const void *p, size_t n) { auto b = static_cast<const char *>(p); while (n) { ssize_t k = write(1, b, n); if (k <= 0) return false; b += k; n -= k; } return true; };
    return all(size, sizeof size) && all(s.px.data(), s.px.size() * 4);
}
static int studio() {
    Renderer gpu; Style style, next; Animator a; Surface pic; Input in; bool ok = true;
    while (!in.over && ok) in.read(-1, [&](std::string l) {
        std::string what = word(l); std::istringstream r(l); r.imbue(std::locale::classic());
        if (what == "style") { std::string k = word(l); cat::set(next, k, l); }
        else if (what == "apply") { style = next; next = Style(); }
        else if (what == "still") { Still h; std::string act; int portrait = 0; r >> act >> h.t >> h.heading >> h.x >> h.y >> h.w >> h.h >> h.scale >> portrait; h.act = Act(indexOf(ACTS, act, 0)); h.portrait = portrait; if (h.portrait) h.shadow = 0; if (h.w * h.scale > 4096 || h.h * h.scale > 4096) h.scale = 1; drawStill(gpu, pic, style, h); ok = send(pic); }
        else if (what == "toy") { std::string n; int px = 64; r >> n >> px; drawToy(pic, Plaything(indexOf(TOYS, n, 2)), std::clamp(px, 8, 1024)); ok = send(pic); }
        else if (what == "play") { std::string act, toy; r >> act >> toy; a.toys = Plaything(indexOf(TOYS, toy, 2)); if (a.toys == Plaything::none) a.toys = Plaything::yarn; a.play(Act(indexOf(ACTS, act, 0)), true); }
        else if (what == "turn") { float by = 0; r >> by; a.heading = wrapAngle(a.heading + by); }
        else if (what == "live") {
            float dt = 0, scale = 1; r >> dt >> scale; scale = std::clamp(scale, 0.1f, 8.0f); a.gait = a.act == Act::run ? 2.7f : 1.5f; a.step(std::clamp(dt, 0.001f, 0.05f)); if (a.finished()) a.play(Act::idle);
            pic.resize(int(CANVAS_W * scale), int(CANVAS_H * scale)); drawLive(gpu, pic, a, style, scale); ok = send(pic);
        }
    });
    _exit(0);
}

// ---- checks that need neither a screen nor a mouse

static int logic() {
    int bad = 0; auto check = [&](const char *what, bool ok) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) bad++; };
    const double dt = 1 / 60.0; Follower f; MouseSample m; P2 p{400, 400}; auto run = [&](double seconds, auto each) { for (int i = 0; i < seconds / dt; i++) { m = MouseSample(); each(i); m.p = p; f.step(dt, m); } };
    f.jump(p); run(1, [](int) {}); check("rests when the mouse rests", f.anim.act == Act::idle);
    run(1.5, [&](int) { p.x += 14; }); check("runs after a fast mouse", f.anim.act == Act::run); run(1.5, [](int) {});
    check("stops beside the pointer", cat::hypot(f.pos.x - p.x, f.pos.y - p.y) < 45);
    run(0.05, [&](int i) { m.leftClicks = i == 0; }); check("taps on a click", f.anim.act == Act::leftPaw && !f.anim.finished()); run(1, [](int) {});
    run(0.05, [&](int i) { m.rightClicks = i == 0; }); check("other paw on a right click", f.anim.act == Act::rightPaw); run(1, [](int) {});
    run(0.5, [&](int i) { m.left = true; m.leftClicks = i == 0; p.x += 3; }); check("pulls while dragging", f.anim.act == Act::drag); run(1, [](int) {});
    run(0.2, [&](int) { m.scroll = 6; }); check("rolls while scrolling", f.anim.act == Act::roll); run(1, [](int) {});
    run(0.05, [&](int i) { if (i == 0) m.volume = 0.5f; }); check("talks when the volume changes", f.anim.act == Act::meow); run(2, [](int) {});
    run(1.2, [&](int i) { p.x += i / 6 % 2 ? 8 : -8; }); check("purrs on a gentle shake", f.anim.act == Act::purr); run(6, [](int) {});
    run(0.6, [&](int i) { p.x += i / 4 % 2 ? 40 : -40; }); check("gets dizzy on a hard shake", f.anim.act == Act::fall); run(4, [](int) {});
    f.toy = Plaything::yarn; bool played = false; run(20, [&](int) { played |= f.anim.act == Act::play; }); check("plays when left alone", played);
    run(90, [](int) {}); check("falls asleep", f.anim.act == Act::sleep); run(0.3, [&](int) { p.x += 4; }); check("wakes up", f.anim.act != Act::sleep);
    f.toy = Plaything::none; f.allowSleep = false; run(60, [](int) {}); check("never naps when told not to", f.anim.act != Act::sleep);
    bool sane = true; for (int a = 0; a <= int(Act::play); a++) for (Plaything t : REAL_TOYS) { Animator n; n.toys = t; n.play(Act(a)); for (int i = 0; i < 400; i++) { n.step(dt); auto g = Rig::build(n.pose, Style(), n.heading + n.spin(), n.eyes(), -1, n.time); sane &= g.prims.size() <= MAX_PRIMS; for (auto &q : g.prims) sane &= std::isfinite(q.a.x + q.a.y + q.a.w + q.b.x + q.b.y + q.b.w) && q.a.x > -60 && q.a.x < 300 && q.a.y > -60 && q.a.y < 280; } } check("every move stays on the canvas", sane);
    Style s; cat::set(s, "animal", "99"); cat::set(s, "ears", "nan"); cat::set(s, "size", "1"); check("ignores broken values", s.animal == Animal::cat && s.ears == 1);
    std::printf(bad ? "%d failed\n" : "all passed\n", bad); return bad ? 1 : 0;
}

int main(int argc, char **argv) {
    auto has = [&](const char *f) { for (int i = 1; i < argc; i++) if (!std::strcmp(argv[i], f)) return i; return 0; };
    try {
        if (has("--test")) return logic();
        signal(SIGPIPE, SIG_IGN);
        if (has("--studio")) return studio();
        int d = has("--data"); struct sigaction child{}; child.sa_handler = SIG_DFL; child.sa_flags = SA_NOCLDWAIT; sigaction(SIGCHLD, &child, nullptr);     // finished sounds leave nothing behind
        return overlay(d && d + 1 < argc ? argv[d + 1] : DATA_DIR);
    } catch (const std::exception &e) { std::fprintf(stderr, "cat-engine: %s\n", e.what()); return 2; }
}
