// Everything that talks to X11: the see-through windows, the mouse, the pointer's shape and the desktop.
#pragma once
#include "render.h"
#include <X11/Xlib.h>
#include <set>
#include <string>
#include <unordered_set>

namespace cat {

/// A window without a frame that stays above the others. With a compositor it is truly see-through;
/// without one (plain awesome, i3, openbox) its outline is cut to the shape of the picture.
class Layer {
public:
    Layer(Display *d, bool composited, bool clickable);
    ~Layer();
    Layer(const Layer &) = delete;
    void present(Surface &s, int x, int y, double alpha);
    void hide();
    void raise() { XRaiseWindow(d, win); covered = false; }
    Window id() const { return win; }
    bool covered = false;
private:
    Display *d; bool argb, clickable, shown = false; Visual *visual; int depth; Colormap colours = 0; Window win; GC gc;
    int w = 1, h = 1, x = 0, y = 0; std::vector<XRectangle> cut;
};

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
    Display *d; bool hidden = false, isArrow = true, isBusy = false; std::unordered_set<size_t> arrows;    // many programs send pointers without a name: known by their pixels
};

struct Mouse { int x = 0, y = 0; bool left = false, right = false, other = false; };

class Desktop {
public:
    Desktop();
    ~Desktop();
    Display *d; Window root; double scale = 1;
    int cursorEvent = 0, xi = 0;
    bool hotkey = false;                        // Ctrl + Alt + Shift + C is ours
    bool composited() const;
    bool fullscreen() const;                    // the active window covers its whole screen
    Mouse mouse() const;
    XRectangle screenAt(int x, int y) const;
    double refreshRate() const;
    bool menuOpen() const { return !menus.empty(); }
    void windowEvent(const XEvent &e);          // keeps track of open menus
private:
    std::set<Window> menus; Atom type, popup, dropdown, active, state, full, composite;
};

}
