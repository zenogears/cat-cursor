// Everything that talks to X11: the see-through windows, the mouse, the pointer's shape and the desktop.
#include "desktop.h"
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xcursor/Xcursor.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/extensions/XInput2.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/Xrandr.h>
#include <X11/extensions/shape.h>
#include <X11/keysym.h>
#include <cstdlib>
#include <cstring>
#include <set>
#include <stdexcept>
#include <unistd.h>
#include <unordered_set>

namespace cat {

// ---- windows

/// With a compositor it is truly see-through; without one (plain awesome, i3, openbox) its outline is cut to the shape of the picture.
class XLayer : public Layer {
public:
    XLayer(Display *d, bool composited, bool clickable);
    ~XLayer() override;
    void present(Surface &s, int x, int y, double alpha, double ratio) override;
    void hide() override;
    Window win;
private:
    Display *d; bool argb, clickable, shown = false; Visual *visual; int depth; Colormap colours = 0; GC gc;
    int w = 1, h = 1, x = 0, y = 0; std::vector<XRectangle> cut;
};

XLayer::XLayer(Display *d, bool composited, bool clickable) : d(d), clickable(clickable) {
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
XLayer::~XLayer() { XFreeGC(d, gc); XDestroyWindow(d, win); XFreeColormap(d, colours); }
void XLayer::hide() { if (shown) { XUnmapWindow(d, win); shown = false; } }

void XLayer::present(Surface &s, int nx, int ny, double alpha, double) {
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

/// Hides the arrow, and only the arrow: the text, hand and resize pointers carry meaning and stay.
/// The X server itself brings the arrow back when this program ends, however it ends.
class Pointer {
public:
    explicit Pointer(Display *d);
    void changed();                             // another shape is showing
    void hide(bool on);
    bool arrow() const { return isArrow; }
    bool busy() const { return isBusy; }
private:
    Display *d; bool hidden = false, isArrow = true, isBusy = false; std::unordered_set<size_t> arrows, plainArrows, plainWatches;    // many programs send pointers without a name: known by their pixels
};

static size_t fingerprint(int w, int h, int hx, int hy, auto pixel) {
    size_t f = 1469598103934665603u; auto add = [&](size_t v) { f = (f ^ v) * 1099511628211u; };
    add(w); add(h); add(hx); add(hy); for (int i = 0; i < w * h; i++) add(pixel(i) & 0xFFFFFFFF); return f;
}
static bool among(const char *name, std::initializer_list<const char *> l) { for (auto n : l) if (!std::strcmp(n, name)) return true; return false; }

/// The outline of a pointer from the X server's own old font. Window managers and programs without a cursor theme show these, and they have no name.
static size_t builtIn(Display *d, unsigned shape) {
    static XFontStruct *font = XLoadQueryFont(d, "cursor"); if (!font) return 0;
    unsigned c = shape + 1;         // each shape is followed by its mask
    if (!font->per_char || font->min_byte1 || c < font->min_char_or_byte2 || c > font->max_char_or_byte2) return 0;
    auto m = font->per_char[c - font->min_char_or_byte2]; int w = m.rbearing - m.lbearing, h = m.ascent + m.descent; if (w < 1 || h < 1) return 0;
    Pixmap p = XCreatePixmap(d, DefaultRootWindow(d), w, h, 1); XGCValues v{}; v.font = font->fid; GC g = XCreateGC(d, p, GCFont, &v); char text = char(c);
    XSetForeground(d, g, 0); XFillRectangle(d, p, g, 0, 0, w, h); XSetForeground(d, g, 1); XDrawString(d, p, g, -m.lbearing, m.ascent, &text, 1);
    size_t f = 0; if (XImage *i = XGetImage(d, p, 0, 0, w, h, 1, XYPixmap)) { f = fingerprint(w, h, -m.lbearing, m.ascent, [&](int k) { return XGetPixel(i, k % w, k / w); }); XDestroyImage(i); }
    XFreeGC(d, g); XFreePixmap(d, p); return f;
}

Pointer::Pointer(Display *d) : d(d) {
    for (unsigned n : {XC_left_ptr, XC_top_left_arrow}) if (auto f = builtIn(d, n)) plainArrows.insert(f);
    if (auto f = builtIn(d, XC_watch)) plainWatches.insert(f);
    for (const char *n : {"left_ptr", "default", "arrow", "top_left_arrow"})
        for (int size : {XcursorGetDefaultSize(d), 16, 24, 32, 48})
            if (XcursorImage *i = XcursorLibraryLoadImage(n, XcursorGetTheme(d), size)) { arrows.insert(fingerprint(i->width, i->height, i->xhot, i->yhot, [&](int k) { return i->pixels[k]; })); XcursorImageDestroy(i); }
    changed();
}
void Pointer::changed() {
    XFixesCursorImage *i = XFixesGetCursorImage(d); if (!i) return;
    const char *n = i->name ? i->name : ""; auto f = fingerprint(i->width, i->height, i->xhot, i->yhot, [&](int k) { return i->pixels[k]; }), outline = *n ? 0 : fingerprint(i->width, i->height, i->xhot, i->yhot, [&](int k) { return i->pixels[k] >> 24 & 1; });
    isBusy = plainWatches.count(outline) || among(n, {"watch", "wait", "progress", "left_ptr_watch", "half-busy", "08e8e1c95fe2fc01f976f1e063a24ccd", "3ecb610c1bf2410f44200f48c40d3599"});
    bool named = among(n, {"left_ptr", "default", "arrow", "top_left_arrow"}); if (named && arrows.size() < 200) arrows.insert(f);
    isArrow = named || isBusy || (!*n && (arrows.count(f) || plainArrows.count(outline))); XFree(i);
}
void Pointer::hide(bool on) {
    if (on == hidden) return;
    if (on) XFixesHideCursor(d, DefaultRootWindow(d)); else XFixesShowCursor(d, DefaultRootWindow(d));
    hidden = on;
}

// ---- the desktop

class X11 : public Desktop {
public:
    X11();
    std::unique_ptr<Layer> layer(Layer::Rank r) override { auto l = std::make_unique<XLayer>(d, composited(), r == Layer::yarn); if (r == Layer::yarn) ball = l->win; return l; }
    void read(Events &e) override;
    int fd() const override { return ConnectionNumber(d); }
    bool pending() const override { return XPending(d); }
    void flush() override { XFlush(d); }
    Mouse mouse() const override;
    Box screenAt(int x, int y) const override;
    double refreshRate() const override;
    bool composited() const override;
    bool fullscreen() const override;
    bool menuOpen() const override { return !menus.empty(); }
    void raise(std::initializer_list<Layer *> l) override;
    bool arrow() const override { return pointer->arrow(); }
    bool busy() const override { return pointer->busy(); }
    void hideArrow(bool on) override { pointer->hide(on); }
    void close() override { pointer->hide(false); XSync(d, False); }
private:
    Display *d; Window root, ball = 0; int cursorEvent = 0, xi = 0; std::unique_ptr<Pointer> pointer; std::set<Window> menus, covered; Atom type, popup, dropdown, active, state, full, composite;
    void windowEvent(const XEvent &e);          // keeps track of open menus
};

static int ignore(Display *, XErrorEvent *) { return 0; }      // windows of other programs come and go while we look at them

X11::X11() {
    d = XOpenDisplay(nullptr); if (!d) throw std::runtime_error("There is no X11 screen");
    XSetErrorHandler(ignore); XSetIOErrorHandler([](Display *) -> int { _exit(1); }); root = DefaultRootWindow(d);     // the session ended: the graphics driver must not get to wait for it
    int event, error, major = 2, minor = 2;
    if (!XQueryExtension(d, "XInputExtension", &xi, &event, &error) || XIQueryVersion(d, &major, &minor) != Success) throw std::runtime_error("The XInput 2 extension is missing");
    if (!XFixesQueryExtension(d, &cursorEvent, &error)) throw std::runtime_error("The XFixes extension is missing");
    int fMajor = 4, fMinor = 0; XFixesQueryVersion(d, &fMajor, &fMinor);
    unsigned char bits[XIMaskLen(XI_RawMotion)] = {}; XISetMask(bits, XI_RawButtonPress); XISetMask(bits, XI_RawKeyPress);
    XIEventMask m{XIAllMasterDevices, sizeof bits, bits}; XISelectEvents(d, root, &m, 1);
    XFixesSelectCursorInput(d, root, XFixesDisplayCursorNotifyMask); XSelectInput(d, root, SubstructureNotifyMask);
    if (const char *dpi = XGetDefault(d, "Xft", "dpi")) { double v = std::atof(dpi) / 96; if (v >= 0.5 && v <= 4) unit = v; }
    auto atom = [&](const char *n) { return XInternAtom(d, n, False); };
    type = atom("_NET_WM_WINDOW_TYPE"); popup = atom("_NET_WM_WINDOW_TYPE_POPUP_MENU"); dropdown = atom("_NET_WM_WINDOW_TYPE_DROPDOWN_MENU"); active = atom("_NET_ACTIVE_WINDOW"); state = atom("_NET_WM_STATE"); full = atom("_NET_WM_STATE_FULLSCREEN");
    composite = atom(("_NET_WM_CM_S" + std::to_string(DefaultScreen(d))).c_str());
    static bool taken; taken = false; XSync(d, False); XSetErrorHandler([](Display *, XErrorEvent *) { taken = true; return 0; });
    int c = XKeysymToKeycode(d, XK_c); for (unsigned lock : {0u, unsigned(LockMask), unsigned(Mod2Mask), unsigned(LockMask | Mod2Mask)}) XGrabKey(d, c, ControlMask | Mod1Mask | ShiftMask | lock, root, False, GrabModeAsync, GrabModeAsync);
    XSync(d, False); hotkey = !taken; XSetErrorHandler(ignore); pointer = std::make_unique<Pointer>(d);
}
bool X11::composited() const { return XGetSelectionOwner(d, composite) != None; }

static std::vector<Atom> property(Display *d, Window w, Atom name, Atom kind) {
    Atom got; int format; unsigned long n = 0, left; unsigned char *data = nullptr; std::vector<Atom> l;
    if (XGetWindowProperty(d, w, name, 0, 32, False, kind, &got, &format, &n, &left, &data) == Success && data) { if (format == 32) l.assign(reinterpret_cast<unsigned long *>(data), reinterpret_cast<unsigned long *>(data) + n); XFree(data); }
    return l;
}
bool X11::fullscreen() const {
    auto w = property(d, root, active, XA_WINDOW); if (w.empty() || !w[0]) return false;
    auto l = property(d, w[0], state, XA_ATOM); return std::find(l.begin(), l.end(), full) != l.end();
}
void X11::read(Events &o) {
    MouseSample &m = o.m;
    while (XPending(d)) {
        XEvent e; XNextEvent(d, &e);
        if (e.type == GenericEvent && e.xcookie.extension == xi && XGetEventData(d, &e.xcookie)) {
            if (e.xcookie.evtype == XI_RawKeyPress) m.typed = true;     // only that a key went down: which one is never looked at
            else if (e.xcookie.evtype == XI_RawButtonPress) switch (static_cast<XIRawEvent *>(e.xcookie.data)->detail) { case 1: m.leftClicks++; break; case 2: m.otherClicks++; break; case 3: m.rightClicks++; break; case 4: m.scroll += 6; break; case 5: m.scroll -= 6; break; default: break; }
            XFreeEventData(d, &e.xcookie);
        }
        else if (e.type == cursorEvent + XFixesCursorNotify) pointer->changed();
        else if (e.type == KeyPress) say("toggle");                     // the only key this window ever gets is the shortcut
        else if (e.type == ButtonPress && e.xbutton.window == ball) { if (e.xbutton.button == 3) o.away = true; else if (e.xbutton.button == 1) o.grab = true; }
        else if (e.type == VisibilityNotify) { if (e.xvisibility.state != VisibilityUnobscured) covered.insert(e.xvisibility.window); }
        else windowEvent(e);
    }
}
void X11::raise(std::initializer_list<Layer *> l) {
    bool any = false; for (Layer *i : l) any |= i && covered.count(static_cast<XLayer *>(i)->win); covered.clear();
    if (any) for (Layer *i : l) if (i) XRaiseWindow(d, static_cast<XLayer *>(i)->win);
}
void X11::windowEvent(const XEvent &e) {
    if (e.type == MapNotify && e.xmap.override_redirect) { auto l = property(d, e.xmap.window, type, XA_ATOM); if (std::find_if(l.begin(), l.end(), [&](Atom a) { return a == popup || a == dropdown; }) != l.end()) menus.insert(e.xmap.window); }
    else if (e.type == UnmapNotify) menus.erase(e.xunmap.window);
    else if (e.type == DestroyNotify) menus.erase(e.xdestroywindow.window);
}
Mouse X11::mouse() const {
    Window a, b; int x, y; unsigned m = 0; Mouse o; XQueryPointer(d, root, &a, &b, &o.x, &o.y, &x, &y, &m);
    o.left = m & Button1Mask; o.right = m & Button3Mask; o.other = m & Button2Mask; return o;
}
Box X11::screenAt(int x, int y) const {
    int n = 0; Box r{0, 0, DisplayWidth(d, DefaultScreen(d)), DisplayHeight(d, DefaultScreen(d))};
    if (XRRMonitorInfo *m = XRRGetMonitors(d, root, True, &n)) { for (int i = 0; i < n; i++) { Box b{m[i].x, m[i].y, m[i].width, m[i].height}; if (b.has(x, y)) r = b; } XRRFreeMonitors(m); }
    return r;
}
double X11::refreshRate() const {
    double hz = 60; if (auto c = XRRGetScreenInfo(d, root)) { hz = XRRConfigCurrentRate(c); XRRFreeScreenConfigInfo(c); }
    return std::clamp(hz, 50.0, 144.0);
}

std::unique_ptr<Desktop> openX11() { return std::make_unique<X11>(); }

}
