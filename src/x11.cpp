#include "x11.h"
#include <X11/Xatom.h>
#include <X11/Xcursor/Xcursor.h>
#include <X11/Xutil.h>
#include <X11/extensions/XInput2.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/Xrandr.h>
#include <X11/extensions/shape.h>
#include <X11/keysym.h>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <unistd.h>

namespace cat {

// ---- windows

Layer::Layer(Display *d, bool composited, bool clickable) : d(d), clickable(clickable) {
    int screen = DefaultScreen(d); XVisualInfo v;
    argb = composited && XMatchVisualInfo(d, screen, 32, TrueColor, &v);
    if (!argb && !XMatchVisualInfo(d, screen, 24, TrueColor, &v)) throw std::runtime_error("The screen needs 24-bit colour");
    visual = v.visual; depth = v.depth; colours = XCreateColormap(d, RootWindow(d, screen), visual, AllocNone);
    XSetWindowAttributes a{}; a.override_redirect = True; a.colormap = colours; a.border_pixel = 0; a.background_pixmap = None; a.bit_gravity = NorthWestGravity; a.save_under = !argb;
    a.event_mask = VisibilityChangeMask | (clickable ? ButtonPressMask : 0);
    win = XCreateWindow(d, RootWindow(d, screen), 0, 0, 1, 1, 0, depth, InputOutput, visual, CWOverrideRedirect | CWColormap | CWBorderPixel | CWBackPixmap | CWBitGravity | CWSaveUnder | CWEventMask, &a);
    XStoreName(d, win, "Cat Cursor layer"); XClassHint hint{const_cast<char *>("cat-cursor-layer"), const_cast<char *>("Cat-cursor")}; XSetClassHint(d, win, &hint);
    if (!clickable) { XserverRegion none = XFixesCreateRegion(d, nullptr, 0); XFixesSetWindowShapeRegion(d, win, ShapeInput, 0, 0, none); XFixesDestroyRegion(d, none); }     // clicks go through
    gc = XCreateGC(d, win, 0, nullptr);
}
Layer::~Layer() { XFreeGC(d, gc); XDestroyWindow(d, win); XFreeColormap(d, colours); }
void Layer::hide() { if (shown) { XUnmapWindow(d, win); shown = false; } }

void Layer::present(Surface &s, int nx, int ny, double alpha) {
    if (alpha < (argb ? 0.01 : 0.5) || s.w < 1 || s.h < 1) { hide(); return; }
    if (argb && alpha < 0.999) {
        int k = int(alpha * 256);
        for (auto &p : s.px) p = ((p & 0xFF00FF) * k >> 8 & 0xFF00FF) | ((p >> 8 & 0xFF00FF) * k & 0xFF00FF00);
    }
    std::vector<XRectangle> rows;
    if (!argb || clickable) {       // the solid part, as one strip per run of pixels
        for (int y = 0; y < s.h; y++) for (int x = 0; x < s.w;) {
            auto solid = [&](int i) { return s.px[size_t(y) * s.w + i] >> 24 >= 128; };
            if (!solid(x)) { x++; continue; }
            int from = x; while (x < s.w && solid(x)) x++;
            rows.push_back({short(from), short(y), (unsigned short)(x - from), 1});
        }
        if (rows.empty()) { hide(); return; }
    }
    if (!argb) for (auto &p : s.px) {       // edges keep their own colour instead of fading to black
        unsigned a = p >> 24; if (a < 128 || a == 255) continue;
        auto full = [&](int shift) { return std::min(255u, (p >> shift & 255) * 255 / a) << shift; }; p = full(16) | full(8) | full(0);
    }
    if (s.w != w || s.h != h) { XMoveResizeWindow(d, win, nx, ny, s.w, s.h); w = s.w; h = s.h; x = nx; y = ny; }
    else if (nx != x || ny != y) { XMoveWindow(d, win, nx, ny); x = nx; y = ny; }
    auto same = [&] { return rows.size() == cut.size() && !std::memcmp(rows.data(), cut.data(), rows.size() * sizeof(XRectangle)); };
    if (!rows.empty() && !same()) {
        XShapeCombineRectangles(d, win, argb ? ShapeInput : ShapeBounding, 0, 0, rows.data(), rows.size(), ShapeSet, YXBanded); cut = std::move(rows);
    }
    if (!shown) { XMapRaised(d, win); shown = true; }
    XImage *i = XCreateImage(d, visual, depth, ZPixmap, 0, reinterpret_cast<char *>(s.px.data()), s.w, s.h, 32, s.w * 4);
    if (i) { i->byte_order = LSBFirst; XPutImage(d, win, gc, i, 0, 0, 0, 0, s.w, s.h); i->data = nullptr; XDestroyImage(i); }
}

// ---- the pointer

static size_t fingerprint(int w, int h, int hx, int hy, auto pixel) {
    size_t f = 1469598103934665603u; auto add = [&](size_t v) { f = (f ^ v) * 1099511628211u; };
    add(w); add(h); add(hx); add(hy); for (int i = 0; i < w * h; i++) add(pixel(i) & 0xFFFFFFFF); return f;
}
static bool among(const char *name, std::initializer_list<const char *> l) { for (auto n : l) if (!std::strcmp(n, name)) return true; return false; }

Pointer::Pointer(Display *d) : d(d) {
    for (const char *n : {"left_ptr", "default", "arrow", "top_left_arrow"})
        for (int size : {XcursorGetDefaultSize(d), 16, 24, 32, 48})
            if (XcursorImage *i = XcursorLibraryLoadImage(n, XcursorGetTheme(d), size)) { arrows.insert(fingerprint(i->width, i->height, i->xhot, i->yhot, [&](int k) { return i->pixels[k]; })); XcursorImageDestroy(i); }
    changed();
}
void Pointer::changed() {
    XFixesCursorImage *i = XFixesGetCursorImage(d); if (!i) return;
    const char *n = i->name ? i->name : ""; auto f = fingerprint(i->width, i->height, i->xhot, i->yhot, [&](int k) { return i->pixels[k]; });
    isBusy = among(n, {"watch", "wait", "progress", "left_ptr_watch", "half-busy", "08e8e1c95fe2fc01f976f1e063a24ccd", "3ecb610c1bf2410f44200f48c40d3599"});
    bool named = among(n, {"left_ptr", "default", "arrow", "top_left_arrow"}); if (named && arrows.size() < 200) arrows.insert(f);
    isArrow = named || isBusy || (!*n && arrows.count(f)); XFree(i);
}
void Pointer::hide(bool on) {
    if (on == hidden) return;
    if (on) XFixesHideCursor(d, DefaultRootWindow(d)); else XFixesShowCursor(d, DefaultRootWindow(d));
    hidden = on;
}

// ---- the desktop

static int ignore(Display *, XErrorEvent *) { return 0; }      // windows of other programs come and go while we look at them

Desktop::Desktop() {
    d = XOpenDisplay(nullptr); if (!d) throw std::runtime_error("There is no X11 screen");
    XSetErrorHandler(ignore); XSetIOErrorHandler([](Display *) -> int { _exit(1); }); root = DefaultRootWindow(d);     // the session ended: the graphics driver must not get to wait for it
    int event, error, major = 2, minor = 2;
    if (!XQueryExtension(d, "XInputExtension", &xi, &event, &error) || XIQueryVersion(d, &major, &minor) != Success) throw std::runtime_error("The XInput 2 extension is missing");
    if (!XFixesQueryExtension(d, &cursorEvent, &error)) throw std::runtime_error("The XFixes extension is missing");
    int fMajor = 4, fMinor = 0; XFixesQueryVersion(d, &fMajor, &fMinor);
    unsigned char bits[XIMaskLen(XI_RawMotion)] = {}; XISetMask(bits, XI_RawButtonPress); XISetMask(bits, XI_RawKeyPress);
    XIEventMask m{XIAllMasterDevices, sizeof bits, bits}; XISelectEvents(d, root, &m, 1);
    XFixesSelectCursorInput(d, root, XFixesDisplayCursorNotifyMask); XSelectInput(d, root, SubstructureNotifyMask);
    if (const char *dpi = XGetDefault(d, "Xft", "dpi")) { double v = std::atof(dpi) / 96; if (v >= 0.5 && v <= 4) scale = v; }
    auto atom = [&](const char *n) { return XInternAtom(d, n, False); };
    type = atom("_NET_WM_WINDOW_TYPE"); popup = atom("_NET_WM_WINDOW_TYPE_POPUP_MENU"); dropdown = atom("_NET_WM_WINDOW_TYPE_DROPDOWN_MENU"); active = atom("_NET_ACTIVE_WINDOW"); state = atom("_NET_WM_STATE"); full = atom("_NET_WM_STATE_FULLSCREEN");
    composite = atom(("_NET_WM_CM_S" + std::to_string(DefaultScreen(d))).c_str());
    static bool taken; taken = false; XSync(d, False); XSetErrorHandler([](Display *, XErrorEvent *) { taken = true; return 0; });
    int c = XKeysymToKeycode(d, XK_c); for (unsigned lock : {0u, unsigned(LockMask), unsigned(Mod2Mask), unsigned(LockMask | Mod2Mask)}) XGrabKey(d, c, ControlMask | Mod1Mask | ShiftMask | lock, root, False, GrabModeAsync, GrabModeAsync);
    XSync(d, False); hotkey = !taken; XSetErrorHandler(ignore);
}
Desktop::~Desktop() { XCloseDisplay(d); }
bool Desktop::composited() const { return XGetSelectionOwner(d, composite) != None; }

static std::vector<Atom> read(Display *d, Window w, Atom name, Atom kind) {
    Atom got; int format; unsigned long n = 0, left; unsigned char *data = nullptr; std::vector<Atom> l;
    if (XGetWindowProperty(d, w, name, 0, 32, False, kind, &got, &format, &n, &left, &data) == Success && data) { if (format == 32) l.assign(reinterpret_cast<unsigned long *>(data), reinterpret_cast<unsigned long *>(data) + n); XFree(data); }
    return l;
}
bool Desktop::fullscreen() const {
    auto w = read(d, root, active, XA_WINDOW); if (w.empty() || !w[0]) return false;
    auto l = read(d, w[0], state, XA_ATOM); return std::find(l.begin(), l.end(), full) != l.end();
}
void Desktop::windowEvent(const XEvent &e) {
    if (e.type == MapNotify && e.xmap.override_redirect) { auto l = read(d, e.xmap.window, type, XA_ATOM); if (std::find_if(l.begin(), l.end(), [&](Atom a) { return a == popup || a == dropdown; }) != l.end()) menus.insert(e.xmap.window); }
    else if (e.type == UnmapNotify) menus.erase(e.xunmap.window);
    else if (e.type == DestroyNotify) menus.erase(e.xdestroywindow.window);
}
Mouse Desktop::mouse() const {
    Window a, b; int x, y; unsigned m = 0; Mouse o; XQueryPointer(d, root, &a, &b, &o.x, &o.y, &x, &y, &m);
    o.left = m & Button1Mask; o.right = m & Button3Mask; o.other = m & Button2Mask; return o;
}
XRectangle Desktop::screenAt(int x, int y) const {
    int n = 0; XRectangle r{0, 0, (unsigned short)DisplayWidth(d, DefaultScreen(d)), (unsigned short)DisplayHeight(d, DefaultScreen(d))};
    if (XRRMonitorInfo *m = XRRGetMonitors(d, root, True, &n)) { for (int i = 0; i < n; i++) if (x >= m[i].x && y >= m[i].y && x < m[i].x + m[i].width && y < m[i].y + m[i].height) r = {short(m[i].x), short(m[i].y), (unsigned short)m[i].width, (unsigned short)m[i].height}; XRRFreeMonitors(m); }
    return r;
}
double Desktop::refreshRate() const {
    double hz = 60; if (auto c = XRRGetScreenInfo(d, root)) { hz = XRRConfigCurrentRate(c); XRRFreeScreenConfigInfo(c); }
    return std::clamp(hz, 50.0, 144.0);
}

}
