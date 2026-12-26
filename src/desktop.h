// What the cat needs from the desktop. x11.cpp and wayland.cpp each provide it.
#pragma once
#include "follower.h"
#include "render.h"
#include <memory>
#include <string>

namespace cat {

void say(const std::string &line);              // to the program that started the engine

struct Mouse { int x = 0, y = 0; bool left = false, right = false, other = false; };
struct Box { int x = 0, y = 0, w = 0, h = 0; bool has(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; } };

/// What happened since the last frame.
struct Events { MouseSample m; bool grab = false, away = false; };      // grab, away: a left or right click on the ball of yarn

/// A window without a frame that stays above the others.
class Layer {
public:
    enum Rank { cat, yarn, spot };              // from the back to the front; only the yarn can be clicked
    virtual ~Layer() = default;
    /// Shows the picture with its top left corner at (x, y). The picture has `ratio` pixels for each unit of position. It may be changed.
    virtual void present(Surface &s, int x, int y, double alpha, double ratio) = 0;
    virtual void hide() = 0;
};

/// Positions are in the desktop's own units: pixels on X11, logical pixels on Wayland.
class Desktop {
public:
    double unit = 1;                            // units of position for one point of the cat's own measure
    bool hotkey = false;                        // Ctrl + Alt + Shift + C is ours
    virtual ~Desktop() = default;
    virtual std::unique_ptr<Layer> layer(Layer::Rank rank) = 0;
    virtual void read(Events &e) = 0;           // never waits
    virtual void told(const std::string &what, std::string rest) { (void)what; (void)rest; }     // a line of input that is not the engine's own
    virtual int fd() const = 0;
    virtual bool pending() const { return false; }
    virtual void flush() = 0;
    virtual bool ready() const { return true; } // the mouse's place is known
    virtual Mouse mouse() const = 0;
    virtual double ratio(int x, int y) const { (void)x; (void)y; return 1; }        // pixels per unit there
    virtual Box screenAt(int x, int y) const = 0;
    virtual double refreshRate() const = 0;
    virtual bool composited() const { return true; }
    virtual bool fullscreen() const = 0;        // the active window covers its whole screen
    virtual bool menuOpen() const { return false; }
    virtual void raise(std::initializer_list<Layer *> l) { (void)l; }
    virtual bool arrow() const { return true; } // the plain arrow is showing, not a text or hand pointer
    virtual bool busy() const { return false; }
    virtual void hideArrow(bool on) = 0;
    virtual void close() = 0;                   // leaves the pointer as it was
};

std::unique_ptr<Desktop> openX11();
std::unique_ptr<Desktop> openWayland();         // KDE Plasma: app/plasma tells it where the mouse is

}
