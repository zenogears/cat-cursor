// KDE Plasma on Wayland. Wayland itself tells a program nothing about the mouse outside its own windows, so app/plasma asks KWin
// and passes the answers on as lines of input: see told(). The same helper hides the arrow when this file says "arrow 1".
//
// On each screen where something shows there is one see-through surface of the layer shell that covers it and lets every click
// through. The cat, the dot and the yarn are subsurfaces of it: they can be moved without the desktop being laid out again.
#include "desktop.h"
#include "cursor-shape.h"
#include "layer-shell.h"
#include "viewporter.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <linux/input-event-codes.h>
#include <map>
#include <poll.h>
#include <sstream>
#include <stdexcept>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

// The protocols mention these two, but nothing here ever makes one.
extern "C" { extern const wl_interface xdg_popup_interface, zwp_tablet_tool_v2_interface; const wl_interface xdg_popup_interface{"xdg_popup", 1, 0, nullptr, 0, nullptr}, zwp_tablet_tool_v2_interface{"zwp_tablet_tool_v2", 1, 0, nullptr, 0, nullptr}; }

namespace cat {
namespace {

struct Screen { std::string name; Box box; double scale = 1; };
struct Output { uint32_t id; wl_output *o; std::string name; double hz = 0; };

/// Memory shared with the compositor, for one picture.
struct Buffer {
    wl_shm_pool *pool = nullptr; wl_buffer *b = nullptr; void *data = nullptr; size_t size = 0; int w = 0, h = 0; bool busy = false;
    Buffer() = default;
    Buffer(const Buffer &) = delete;
    ~Buffer() { drop(); }
    void drop() { if (b) wl_buffer_destroy(b); if (pool) wl_shm_pool_destroy(pool); if (data) munmap(data, size); b = nullptr; pool = nullptr; data = nullptr; size = 0; w = h = 0; busy = false; }
    bool fit(wl_shm *shm, int nw, int nh) {
        if (nw == w && nh == h) return true;
        size_t need = size_t(nw) * nh * 4;
        if (need > size) {
            drop(); need += need / 4; int f = memfd_create("cat-cursor", MFD_CLOEXEC); if (f < 0) return false;
            void *m = ftruncate(f, need) ? MAP_FAILED : mmap(nullptr, need, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0);
            if (m == MAP_FAILED) { ::close(f); return false; }
            data = m; size = need; pool = wl_shm_create_pool(shm, f, need); ::close(f);
        }
        if (b) wl_buffer_destroy(b);
        w = nw; h = nh; b = wl_shm_pool_create_buffer(pool, 0, w, h, w * 4, WL_SHM_FORMAT_ARGB8888);
        static const wl_buffer_listener released{[](void *me, wl_buffer *) { static_cast<Buffer *>(me)->busy = false; }}; wl_buffer_add_listener(b, &released, this); return true;
    }
};

class Wayland;
struct Host;
class WLayer : public Layer {
public:
    WLayer(Wayland &k, Rank rank) : k(k), rank(rank) {}
    ~WLayer() override { hide(); }
    void present(Surface &s, int x, int y, double alpha, double ratio) override;
    void hide() override;
    Wayland &k; Rank rank; wl_surface *surface = nullptr; wl_subsurface *sub = nullptr;
private:
    void settle(std::shared_ptr<Host> on);
    wp_viewport *view = nullptr; std::shared_ptr<Host> host, next; Buffer buffers[3];
};

/// The see-through surface that covers one screen.
struct Host {
    Host(Wayland &k, wl_output *o);
    ~Host();
    wl_surface *surface; zwlr_layer_surface_v1 *shell; wp_viewport *view; Buffer clear; Wayland &k; bool ready = false, dead = false; std::vector<WLayer *> on;
};

class Wayland : public Desktop {
public:
    Wayland() {
        d = wl_display_connect(nullptr); if (!d) throw std::runtime_error("There is no Wayland screen");
        static const wl_registry_listener l{
            [](void *me, wl_registry *r, uint32_t id, const char *what, uint32_t v) { static_cast<Wayland *>(me)->found(r, id, what, v); },
            [](void *me, wl_registry *, uint32_t id) { auto &o = static_cast<Wayland *>(me)->outputs; std::erase_if(o, [&](auto &i) { if (i->id != id) return false; wl_output_destroy(i->o); return true; }); }};
        registry = wl_display_get_registry(d); wl_registry_add_listener(registry, &l, this);
        for (int i = 0; i < 3; i++) if (wl_display_roundtrip(d) < 0) throw std::runtime_error("The Wayland screen does not answer");
        if (!compositor || !subs || !shm || !viewporter || !shell) throw std::runtime_error("This desktop lacks a part of Wayland that the cat needs (layer shell, viewporter)");
        hotkey = true;
    }
    std::unique_ptr<Layer> layer(Layer::Rank r) override { return std::make_unique<WLayer>(*this, r); }

    /// mouse <x> <y>  |  mouse off  |  screens <count> then for each: <name> <x> <y> <w> <h> <scale>  |  fullscreen 0|1  |  menu 0|1
    void told(const std::string &what, std::string rest) override {
        std::istringstream r(rest); r.imbue(std::locale::classic());
        if (what == "mouse") { int x, y; if (r >> x >> y) { at.x = x; at.y = y; known = true; } else known = false; }
        else if (what == "fullscreen") full = rest == "1";
        else if (what == "menu") menu = rest == "1";
        else if (what == "screens") { int n = 0; r >> n; std::vector<Screen> l; while (n-- > 0) { Screen s; if (r >> s.name >> s.box.x >> s.box.y >> s.box.w >> s.box.h >> s.scale && s.scale > 0) l.push_back(s); } screens = l; }
    }
    void read(Events &e) override {
        events = {}; while (wl_display_prepare_read(d)) wl_display_dispatch_pending(d);
        flush(); pollfd p{wl_display_get_fd(d), POLLIN, 0};
        if (poll(&p, 1, 0) > 0) wl_display_read_events(d); else wl_display_cancel_read(d);
        wl_display_dispatch_pending(d); if (wl_display_get_error(d)) gone();
        if (!inside) at.left = at.right = false;        // while a button is held, KWin leaves the yarn for the surface behind it and comes straight back: that is not letting go
        e = events;
    }
    int fd() const override { return wl_display_get_fd(d); }
    void flush() override { if (wl_display_flush(d) < 0 && errno != EAGAIN) gone(); }
    bool ready() const override { return known && !screens.empty(); }
    Mouse mouse() const override { return at; }
    const Screen *screen(int x, int y) const {      // the nearest one
        const Screen *best = nullptr; double near = 1e18;
        for (auto &s : screens) { double dx = std::max({s.box.x - x, 0, x - (s.box.x + s.box.w - 1)}), dy = std::max({s.box.y - y, 0, y - (s.box.y + s.box.h - 1)}), n = dx * dx + dy * dy; if (n < near) { near = n; best = &s; } }
        return best;
    }
    double ratio(int x, int y) const override { auto s = screen(x, y); return s ? s->scale : 1; }
    Box screenAt(int x, int y) const override { auto s = screen(x, y); return s ? s->box : Box{0, 0, 1920, 1080}; }
    double refreshRate() const override { double hz = 0; for (auto &o : outputs) hz = std::max(hz, o->hz); return std::clamp(hz ? hz : 60, 50.0, 144.0); }
    bool fullscreen() const override { return full; }
    bool menuOpen() const override { return menu; }
    void hideArrow(bool on) override { if (on != hidden) { hidden = on; say(on ? "arrow 1" : "arrow 0"); } }
    void close() override { hideArrow(false); flush(); }

    std::shared_ptr<Host> hostOf(const std::string &name) {
        auto &w = hosts[name]; auto h = w.lock(); if (h && !h->dead) return h;
        for (auto &o : outputs) if (o->name == name) { h = std::make_shared<Host>(*this, o->o); w = h; return h; }
        return nullptr;
    }

    wl_display *d; wl_registry *registry; wl_compositor *compositor = nullptr; wl_subcompositor *subs = nullptr; wl_shm *shm = nullptr; wp_viewporter *viewporter = nullptr; zwlr_layer_shell_v1 *shell = nullptr;
    wp_cursor_shape_manager_v1 *shapes = nullptr; wl_seat *seat = nullptr; wl_pointer *pointer = nullptr; std::vector<std::unique_ptr<Output>> outputs; std::map<std::string, std::weak_ptr<Host>> hosts;
    std::vector<Screen> screens;
private:
    Events events; Mouse at; bool known = false, full = false, menu = false, hidden = false, inside = false;

    [[noreturn]] static void gone() { static const char why[] = "cat-engine: the connection to the desktop broke\n"; if (write(2, why, sizeof why - 1)) {} _exit(1); }
    void found(wl_registry *r, uint32_t id, const char *what, uint32_t v) {
        auto take = [&](auto *&to, const wl_interface &i, uint32_t most) { if (std::strcmp(what, i.name)) return false; to = static_cast<std::remove_reference_t<decltype(to)>>(wl_registry_bind(r, id, &i, std::min(v, most))); return true; };
        wl_output *o = nullptr;
        if (take(compositor, wl_compositor_interface, 4) || take(subs, wl_subcompositor_interface, 1) || take(shm, wl_shm_interface, 1) || take(viewporter, wp_viewporter_interface, 1) || take(shell, zwlr_layer_shell_v1_interface, 3) || take(shapes, wp_cursor_shape_manager_v1_interface, 1)) return;
        if (take(o, wl_output_interface, 4)) {
            outputs.push_back(std::make_unique<Output>(id, o));
            static const wl_output_listener l{
                [](void *, wl_output *, int32_t, int32_t, int32_t, int32_t, int32_t, const char *, const char *, int32_t) {},
                [](void *me, wl_output *, uint32_t flags, int32_t, int32_t, int32_t rate) { if (flags & WL_OUTPUT_MODE_CURRENT) static_cast<Output *>(me)->hz = rate / 1000.0; },
                [](void *, wl_output *) {}, [](void *, wl_output *, int32_t) {}, [](void *me, wl_output *, const char *n) { static_cast<Output *>(me)->name = n; }, [](void *, wl_output *, const char *) {}};
            wl_output_add_listener(o, &l, outputs.back().get());
        }
        else if (!seat && take(seat, wl_seat_interface, 1)) {
            static const wl_seat_listener l{[](void *me, wl_seat *s, uint32_t can) { auto k = static_cast<Wayland *>(me); if (can & WL_SEAT_CAPABILITY_POINTER && !k->pointer) { k->pointer = wl_seat_get_pointer(s); wl_pointer_add_listener(k->pointer, &mice, k); } }, [](void *, wl_seat *, const char *) {}};
            wl_seat_add_listener(seat, &l, this);
        }
    }
    // Only the yarn gets the mouse: everything else lets it through.
    static constexpr wl_pointer_listener mice = [] {
        wl_pointer_listener l{};        // version 1 of the mouse sends only these; newer headers know more
        l.enter = [](void *me, wl_pointer *p, uint32_t serial, wl_surface *, wl_fixed_t, wl_fixed_t) {
            auto k = static_cast<Wayland *>(me); k->inside = true; if (!k->shapes) return;
            auto s = wp_cursor_shape_manager_v1_get_pointer(k->shapes, p); wp_cursor_shape_device_v1_set_shape(s, serial, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT); wp_cursor_shape_device_v1_destroy(s);
        };
        l.leave = [](void *me, wl_pointer *, uint32_t, wl_surface *) { static_cast<Wayland *>(me)->inside = false; };
        l.motion = [](void *, wl_pointer *, uint32_t, wl_fixed_t, wl_fixed_t) {};
        l.button = [](void *me, wl_pointer *, uint32_t, uint32_t, uint32_t button, uint32_t down) {
            auto k = static_cast<Wayland *>(me);
            if (button == BTN_LEFT) { k->at.left = down; if (down) { k->events.grab = true; k->events.m.leftClicks++; } } else if (button == BTN_RIGHT) { k->at.right = down; if (down) { k->events.away = true; k->events.m.rightClicks++; } }
        };
        l.axis = [](void *, wl_pointer *, uint32_t, uint32_t, wl_fixed_t) {};
        return l;
    }();
};

Host::Host(Wayland &k, wl_output *o) : k(k) {
    surface = wl_compositor_create_surface(k.compositor); view = wp_viewporter_get_viewport(k.viewporter, surface);
    wl_region *none = wl_compositor_create_region(k.compositor); wl_surface_set_input_region(surface, none); wl_region_destroy(none);        // clicks go through
    shell = zwlr_layer_shell_v1_get_layer_surface(k.shell, surface, o, ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "cat-cursor");
    zwlr_layer_surface_v1_set_anchor(shell, 15); zwlr_layer_surface_v1_set_exclusive_zone(shell, -1); zwlr_layer_surface_v1_set_size(shell, 0, 0);
    static const zwlr_layer_surface_v1_listener l{
        [](void *me, zwlr_layer_surface_v1 *s, uint32_t serial, uint32_t w, uint32_t h) {
            auto i = static_cast<Host *>(me); zwlr_layer_surface_v1_ack_configure(s, serial); if (!w || !h || !i->clear.fit(i->k.shm, 1, 1)) return;
            wl_surface_attach(i->surface, i->clear.b, 0, 0); wl_surface_damage_buffer(i->surface, 0, 0, 1, 1); wp_viewport_set_destination(i->view, w, h); wl_surface_commit(i->surface); i->ready = true;
        },
        [](void *me, zwlr_layer_surface_v1 *) { static_cast<Host *>(me)->dead = true; }};       // its screen is gone
    zwlr_layer_surface_v1_add_listener(shell, &l, this); wl_surface_commit(surface);
}
Host::~Host() { zwlr_layer_surface_v1_destroy(shell); wp_viewport_destroy(view); wl_surface_destroy(surface); }

void WLayer::hide() {
    next.reset(); if (!host) return;
    std::erase(host->on, this); wp_viewport_destroy(view); wl_subsurface_destroy(sub); wl_surface_destroy(surface); surface = nullptr; sub = nullptr; view = nullptr;
    if (host->ready && !host->dead) wl_surface_commit(host->surface);
    host.reset(); for (auto &b : buffers) b.drop();
}
void WLayer::settle(std::shared_ptr<Host> on) {
    hide(); host = on; surface = wl_compositor_create_surface(k.compositor); sub = wl_subcompositor_get_subsurface(k.subs, surface, host->surface); view = wp_viewporter_get_viewport(k.viewporter, surface);
    WLayer *above = nullptr; for (WLayer *l : host->on) if (l->rank > rank && (!above || l->rank < above->rank)) above = l;
    if (above) wl_subsurface_place_below(sub, above->surface);
    host->on.push_back(this); if (rank != yarn) { wl_region *none = wl_compositor_create_region(k.compositor); wl_surface_set_input_region(surface, none); wl_region_destroy(none); }
}

void WLayer::present(Surface &s, int x, int y, double alpha, double ratio) {
    if (alpha < 0.01 || s.w < 1 || s.h < 1) return hide();
    int w = std::max(1, int(std::lround(s.w / ratio))), h = std::max(1, int(std::lround(s.h / ratio)));
    if (host && host->dead) hide();
    auto here = k.screen(x + w / 2, y + h / 2); if (!here) return hide();
    auto want = k.hostOf(here->name); if (want && want->ready && want != host) settle(want);
    next = want;                                                // keeps a new one alive until it is ready
    if (!host) return;
    Buffer *b = nullptr; for (auto &i : buffers) if (!i.busy) { b = &i; break; }
    if (!b || !b->fit(k.shm, s.w, s.h)) return;                 // the screen is off or slow: skip this picture
    auto to = static_cast<uint32_t *>(b->data);
    if (alpha < 0.999) { int f = int(alpha * 256); for (size_t i = 0; i < s.px.size(); i++) { uint32_t p = s.px[i]; to[i] = ((p & 0xFF00FF) * f >> 8 & 0xFF00FF) | ((p >> 8 & 0xFF00FF) * f & 0xFF00FF00); } }
    else std::memcpy(to, s.px.data(), s.px.size() * 4);
    if (rank == yarn) {     // the solid part takes clicks
        wl_region *r = wl_compositor_create_region(k.compositor);
        for (int j = 0; j < h; j++) { auto row = s.px.data() + size_t(std::min(s.h - 1, int((j + 0.5) * ratio))) * s.w; int a = 0, z = s.w; while (a < z && row[a] >> 24 < 128) a++; while (z > a && row[z - 1] >> 24 < 128) z--; if (z > a) wl_region_add(r, int(a / ratio), j, std::max(1, int((z - a) / ratio)), 1); }
        wl_surface_set_input_region(surface, r); wl_region_destroy(r);
    }
    Box base{}; for (auto &i : k.screens) if (k.hosts[i.name].lock() == host) base = i.box;
    b->busy = true; wl_surface_attach(surface, b->b, 0, 0); wl_surface_damage_buffer(surface, 0, 0, s.w, s.h); wp_viewport_set_destination(view, w, h); wl_subsurface_set_position(sub, x - base.x, y - base.y);
    wl_surface_commit(surface); wl_surface_commit(host->surface);       // both take effect together
}

}

std::unique_ptr<Desktop> openWayland() { return std::make_unique<Wayland>(); }

}
