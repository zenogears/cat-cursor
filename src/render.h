// Pictures of the character: the GPU draws the body, cairo adds what is around it.
#pragma once
#include "rig.h"
#include <cstdint>
#include <memory>
#include <optional>

namespace cat {

/// A picture in memory. Premultiplied ARGB, top row first.
struct Surface {
    int w = 0, h = 0;
    std::vector<uint32_t> px;
    void resize(int nw, int nh) { w = nw; h = nh; px.resize(size_t(w) * h); }
    void clear() { std::fill(px.begin(), px.end(), 0); }
};

/// Draws the body with OpenGL, away from the screen.
class Renderer {
public:
    Renderer();                 // throws std::runtime_error when OpenGL 3.3 can't be started
    ~Renderer();
    /// Fills the surface with one frame. (ox, oy) is the canvas point at the bottom left corner.
    void draw(const RigFrame &f, Surface &to, float scale, float ox = 0, float oy = 0);
private:
    struct Impl; std::unique_ptr<Impl> p;
};

/// The character as it is right now, with its toys and effects.
void drawLive(Renderer &r, Surface &to, const Animator &a, const Style &s, float scale, float ox = 0, float oy = 0);

struct Still {
    Act act = Act::idle; float t = 0, heading = -2.3f, scale = 2;
    float x = 0, y = 0, w = CANVAS_W, h = CANVAS_H;     // the part of the canvas to show
    float shadow = 1; bool portrait = false;            // portrait: a friendly head for icons
};
void drawStill(Renderer &r, Surface &to, const Style &s, const Still &how);
/// One toy, for the tiles in the settings.
void drawToy(Surface &to, Plaything toy, int px);
/// The ball of yarn that lives on the screen: 64 x 64 units.
void drawYarn(Surface &to, double spin, double scale);
bool savePng(Surface &s, const std::string &path);

}
