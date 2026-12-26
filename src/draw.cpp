// What cairo draws: toys, speech bubble, Zzz, hearts, stars, tap marks, and "picture" characters. Canvas units, y up.
#include "render.h"
#include "cairo.h"
#include <charconv>
#include <cstdlib>
#include <functional>

namespace cat {

using std::vector;

void set(Style &s, const std::string &k, const std::string &v) {
    auto number = [&](float &to) { char *end; float x = std::strtof(v.c_str(), &end); if (end != v.c_str() && std::isfinite(x)) to = std::clamp(x, 0.0f, 4.0f); };
    auto index = [&](int n) { int i = 0; std::from_chars(v.data(), v.data() + v.size(), i); return i >= 0 && i < n ? i : 0; };
    static const std::map<std::string, float Style::*> numbers = {{"pupilSize", &Style::pupilSize}, {"eyeSize", &Style::eyeSize}, {"outlineWidth", &Style::outlineWidth}, {"chub", &Style::chub}, {"head", &Style::head}, {"ears", &Style::ears}, {"tail", &Style::tail}, {"fluff", &Style::fluff}};
    static const std::map<std::string, std::string Style::*> texts = {{"fur", &Style::fur}, {"fur2", &Style::fur2}, {"eye", &Style::eye}, {"pupil", &Style::pupil}, {"outline", &Style::outline}, {"inner", &Style::inner}, {"accent", &Style::accent}, {"accessoryColor", &Style::accessoryColor}, {"word", &Style::word}, {"picture", &Style::picture}};
    if (auto n = numbers.find(k); n != numbers.end()) number(s.*n->second);
    else if (auto t = texts.find(k); t != texts.end()) s.*t->second = v;
    else if (k == "animal") s.animal = Animal(index(6));
    else if (k == "pattern") s.pattern = Pattern(index(6));
    else if (k == "accessory") s.accessory = Accessory(index(4));
    else if (k == "nose") s.nose = v == "1";
}
V4 rgba(const std::string &hex, float alpha) {
    unsigned v = 0; std::from_chars(hex.data(), hex.data() + hex.size(), v, 16);
    return {(v >> 16 & 255) / 255.0f, (v >> 8 & 255) / 255.0f, (v & 255) / 255.0f, alpha};
}

// ---- cairo helpers

static const V4 WHITE = rgba("FAFAF7");
static V4 fade(V4 c, float k) { c.w *= clamp01(k); return c; }
static V4 grey(float w, float k) { return {w, w, w, clamp01(k)}; }

struct Canvas {
    cairo_surface_t *s; cairo_t *c;
    explicit Canvas(Surface &to) : s(cairo_image_surface_create_for_data(reinterpret_cast<unsigned char *>(to.px.data()), CAIRO_FORMAT_ARGB32, to.w, to.h, to.w * 4)), c(cairo_create(s)) { round(); }
    ~Canvas() { cairo_destroy(c); cairo_surface_flush(s); cairo_surface_destroy(s); }
    Canvas(const Canvas &) = delete;
    operator cairo_t *() const { return c; }
    void round() { cairo_set_line_cap(c, CAIRO_LINE_CAP_ROUND); cairo_set_line_join(c, CAIRO_LINE_JOIN_ROUND); }
    /// Makes canvas units, y up, land on the picture.
    void setup(int h, float scale, float ox = 0, float oy = 0) { cairo_translate(c, -ox * scale, h + oy * scale); cairo_scale(c, scale, -scale); }
};
static void ink(cairo_t *c, V4 k) { cairo_set_source_rgba(c, k.x, k.y, k.z, k.w); }
static void pen(cairo_t *c, V4 k, float w) { ink(c, k); cairo_set_line_width(c, w); }
static void oval(cairo_t *c, float x, float y, float rx, float ry) {
    if (rx <= 0 || ry <= 0) return;
    cairo_new_sub_path(c); cairo_save(c); cairo_translate(c, x, y); cairo_scale(c, rx, ry); cairo_arc(c, 0, 0, 1, 0, 2 * M_PI); cairo_restore(c); cairo_close_path(c);
}
static void curve(cairo_t *c, V2 a, V2 b, V2 d, V2 e) { cairo_move_to(c, a.x, a.y); cairo_curve_to(c, b.x, b.y, d.x, d.y, e.x, e.y); }
static void bend(cairo_t *c, V2 b, V2 d, V2 e) { cairo_curve_to(c, b.x, b.y, d.x, d.y, e.x, e.y); }
static void bow(cairo_t *c, V2 a, V2 b, V2 d) { bend(c, {a.x + (b.x - a.x) * 2 / 3, a.y + (b.y - a.y) * 2 / 3}, {d.x + (b.x - d.x) * 2 / 3, d.y + (b.y - d.y) * 2 / 3}, d); }
static void arc(cairo_t *c, V2 a, V2 b, V2 d) { cairo_move_to(c, a.x, a.y); bow(c, a, b, d); }

// ---- toys

using Path = std::function<void(cairo_t *)>;
static void edge(cairo_t *c, const vector<Path> &l) { pen(c, WHITE, 3.6f); for (auto &p : l) { cairo_new_path(c); p(c); cairo_stroke(c); } }
static void fill(cairo_t *c, const Path &p, const char *k) { cairo_new_path(c); p(c); ink(c, rgba(k)); cairo_fill_preserve(c); pen(c, {0, 0, 0, 0.22f}, 0.7f); cairo_stroke(c); }
static void line(cairo_t *c, const Path &p, const char *k, float w, float al = 1) { cairo_new_path(c); p(c); pen(c, rgba(k, al), w); cairo_stroke(c); }
static Path disc(float x, float y, float rx, float ry) { return [=](cairo_t *c) { oval(c, x, y, rx, ry); }; }
static Path swing(V2 a, V2 b, V2 d) { return [=](cairo_t *c) { arc(c, a, b, d); }; }
constexpr const char *YARN = "C23A54";

/// One toy around (0, 0), about 26 units wide.
static void paint(cairo_t *c, Plaything toy, float t) {
    switch (toy) {
        case Plaything::mouse: {
            float wag = sin(t * 14) * 3, w = 1.2f + abs(cos(t * 9)) * 3.4f;
            Path tail = [=](cairo_t *c) { curve(c, {-10, -2}, {-15, -5}, {-18, 5 - wag}, {-23, 1 + wag}); };
            Path body = [](cairo_t *c) { curve(c, {13, -2}, {8, 11}, {-11, 12}, {-11, -4}); bend(c, {-9, -6}, {10, -6}, {13, -2}); cairo_close_path(c); };
            Path key = [=](cairo_t *c) { cairo_move_to(c, -3, 6); cairo_line_to(c, -3, 10); oval(c, -3 - w / 2, 12.2f, w / 2, 2.2f); oval(c, -3 + w / 2, 12.2f, w / 2, 2.2f); };
            Path ear = disc(3.5f, 6, 3.6f, 3.8f);
            edge(c, {tail, body, ear, key}); line(c, tail, "E58B98", 1.8f); line(c, key, "D9A02B", 1.7f); fill(c, body, "9AA6B5"); fill(c, ear, "B9C3CF");
            fill(c, disc(3.7f, 5.8f, 2, 2.2f), "F0A9B4"); fill(c, disc(8, 1.6f, 1.2f, 1.4f), "1D1D1F"); fill(c, disc(13, -1.6f, 1.4f, 1.3f), "E58B98"); break;
        }
        case Plaything::feather: {
            float f = sin(t * 11) * 0.06f; const float turns[] = {-0.62f - f, 0.62f + f, 0}; const char *cols[] = {"37A6A0", "F0A33A", "E0567A"}; vector<Path> l;
            for (int i = 0; i < 3; i++) {
                float n = i == 2 ? 19 : 15, q = turns[i];
                l.push_back([=](cairo_t *c) { cairo_save(c); cairo_rotate(c, q); curve(c, {0, 0}, {-6.5f, -n * 0.35f}, {-4, -n * 0.9f}, {0, -n}); bend(c, {4, -n * 0.9f}, {6.5f, -n * 0.35f}, {0, 0}); cairo_close_path(c); cairo_restore(c); });
            }
            Path bead = disc(0, 0, 2.8f, 2.8f); auto all = l; all.push_back(bead); edge(c, all);
            for (int i = 0; i < 3; i++) fill(c, l[i], cols[i]);
            for (float q : turns) line(c, [=](cairo_t *c) { cairo_move_to(c, 0, 0); cairo_line_to(c, sin(q) * 11, -cos(q) * 11); }, "FFFFFF", 0.9f, 0.7f);
            fill(c, bead, "7A4B2E"); break;
        }
        case Plaything::fish: {
            float w = sin(t * 13) * 2;
            Path fin = [=](cairo_t *c) { cairo_move_to(c, -8, 0); cairo_line_to(c, -16.5f, 6.5f + w); bow(c, {-16.5f, 6.5f + w}, {-12.5f, w}, {-16.5f, -6.5f + w}); cairo_close_path(c); };
            Path body = [](cairo_t *c) { curve(c, {14, 0}, {8, 10.5f}, {-4, 9}, {-10, 0}); bend(c, {-4, -9}, {8, -10.5f}, {14, 0}); cairo_close_path(c); };
            edge(c, {fin, body}); fill(c, fin, "F08A4B"); fill(c, body, "4FA9D8");
            for (float x : {-4.5f, -0.5f, 3.5f}) line(c, swing({x, 4.6f}, {x + 2.6f, 0}, {x, -4.6f}), "FFFFFF", 1.2f, 0.75f);
            line(c, [](cairo_t *c) { cairo_move_to(c, 7.6f, 3); cairo_line_to(c, 10, 0.6f); cairo_move_to(c, 10, 3); cairo_line_to(c, 7.6f, 0.6f); }, "1D1D1F", 1.1f); break;
        }
        default: {
            Path ball = disc(0, 0, 8.5f, 8.5f), end = [](cairo_t *c) { curve(c, {6, -6}, {10, -11}, {12, -1}, {17, -5}); };
            edge(c, {ball, end}); line(c, end, YARN, 1.5f); fill(c, ball, YARN);
            cairo_save(c); cairo_new_path(c); ball(c); cairo_clip(c);
            line(c, swing({-2, -8}, {-6, -1}, {-1, 8}), "000000", 1, 0.25f); line(c, swing({2, -8}, {-1, -1}, {4, 7}), "000000", 1, 0.25f);
            line(c, swing({-8, 3}, {1, 8}, {8, 1}), "FFFFFF", 1, 0.6f); line(c, swing({-8, -1}, {1, 4}, {8, -2}), "FFFFFF", 1, 0.6f); line(c, swing({-7, -5}, {1, 0}, {7, -5}), "FFFFFF", 1, 0.6f);
            cairo_restore(c); break;
        }
    }
}
static void drawToys(cairo_t *c, const Animator &a) {
    auto s = at(a.toy, a.toyTime); float h = a.heading, k = a.toyShow;
    auto on = [&](V3 v) { return V2{ORIGIN_X + v.x * cos(h) - v.y * sin(h), ORIGIN_Y + (v.x * sin(h) + v.y * cos(h)) * CAM_S + v.z * CAM_C}; };
    V2 p = on(s.p), low = on({s.p.x, s.p.y, 0}); float far = max(0.4f, 1 - s.p.z / 90), w = a.toy == Plaything::fish ? 26 : 19;
    cairo_new_path(c); oval(c, low.x + 2, low.y - 4 + 3.25f * far, w / 2 * far, 3.25f * far); ink(c, {0, 0, 0, clamp01(0.15f * k * far)}); cairo_fill(c);
    if (a.toy == Plaything::feather) {      // the string goes up and fades
        V2 top{ORIGIN_X + (p.x - ORIGIN_X) * 0.45f, CANVAS_H - 4}; auto q = [&](float q) { return V2{p.x + (top.x - p.x) * q * q, p.y + (top.y - p.y) * q}; };
        for (int i = 0; i < 14; i++) { V2 u = q(i / 14.0f), v = q((i + 1) / 14.0f); pen(c, rgba("8A6A5A", clamp01((1 - i / 14.0f) * 0.9f * k)), 1.3f); cairo_move_to(c, u.x, u.y); cairo_line_to(c, v.x, v.y); cairo_stroke(c); }
    }
    if (k < 0.02f) return;
    cairo_save(c); cairo_translate(c, p.x, p.y); cairo_scale(c, k * (s.back ? -1 : 1), k); cairo_rotate(c, s.turn * (cos(h) <= 0 ? -1 : 1)); paint(c, a.toy, a.toyTime); cairo_restore(c);
}
void drawToy(Surface &to, Plaything toy, int px) {
    to.resize(px, px); to.clear(); Canvas c(to); c.setup(px, px / 38.0f);
    if (toy == Plaything::any) {
        for (int i = 0; i < 4; i++) { cairo_save(c); cairo_translate(c, i % 2 == 0 ? 10.3f : 27.7f, i < 2 ? 28 : 9.5f); cairo_scale(c, 0.52f, 0.52f); if (REAL_TOYS[i] == Plaything::feather) cairo_translate(c, 0, 9); paint(c, REAL_TOYS[i], 0.1f); cairo_restore(c); }
    } else if (toy == Plaything::none) {
        pen(c, {0, 0, 0, 0.35f}, 1.7f); oval(c, 19, 19, 9.1f, 9.1f); cairo_stroke(c); cairo_move_to(c, 12.6f, 12.6f); cairo_line_to(c, 25.4f, 25.4f); cairo_stroke(c);
    } else {
        cairo_translate(c, 19 + (toy == Plaything::mouse ? 3 : 0), 19 + (toy == Plaything::feather ? 9 : toy == Plaything::mouse ? -3 : 0)); cairo_scale(c, 1.05f, 1.05f); paint(c, toy, 0.1f);
    }
}
void drawYarn(Surface &to, double spin, double scale) {
    int n = int(64 * scale); to.resize(n, n); to.clear(); Canvas c(to); c.setup(n, scale); const float r = 16;
    ink(c, {0, 0, 0, 0.14f}); oval(c, 37, 16.5f, 17, 5.5f); cairo_fill(c);
    auto thread = [&] { curve(c, {38, 18}, {48, 8}, {52, 22}, {61, 15}); };
    pen(c, {1, 1, 1, 1}, 4.6f); thread(); cairo_stroke(c); oval(c, 32, 32, r + 1.8f, r + 1.8f); cairo_fill(c);
    pen(c, rgba(YARN), 2); thread(); cairo_stroke(c); oval(c, 32, 32, r, r); cairo_fill(c);
    oval(c, 32, 32, r - 0.4f, r - 0.4f); cairo_clip(c); pen(c, rgba("8E2239"), 1.1f);
    const struct { double turn; int lines; } sets[] = {{0.5, 5}, {-1.0, 4}, {2.2, 4}};
    for (auto &q : sets) {
        cairo_save(c); cairo_translate(c, 32, 32); cairo_rotate(c, q.turn - spin);
        for (int i = 0; i < q.lines; i++) { float y = 3 + i * 3.2f; curve(c, {-r, y - 5}, {-r / 3, y + 3}, {r * 0.23f, y + 3.7f}, {r * 0.7f, y - 3}); cairo_stroke(c); }
        cairo_restore(c);
    }
}

// ---- around the character

/// A hand-written font for European letters, and one that has the word's own letters for the rest.
static const char *fontFor(const std::string &s) {
    for (size_t i = 0; i + 2 < s.size(); i++) {
        unsigned char a = s[i]; if (a < 0xE2) continue;
        unsigned u = (a & 15) << 12 | (s[i + 1] & 63) << 6 | (s[i + 2] & 63);
        if (u >= 0x3040 && u < 0x3100) return "Noto Sans CJK JP";
        if (u >= 0x2E80 && u < 0xA000) return "Noto Sans CJK SC";
        if (u >= 0xAC00 && u < 0xD7B0) return "Noto Sans CJK KR";
        i += 2;
    }
    return "Comic Sans MS";
}
static void words(cairo_t *c, const std::string &s, float size) { cairo_select_font_face(c, fontFor(s), CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD); cairo_set_font_size(c, size); cairo_new_path(c); cairo_move_to(c, 0, 0); cairo_text_path(c, s.c_str()); }
static float width(cairo_t *c, const std::string &s, float size) { double x0, y0, x1, y1; words(c, s, size); cairo_path_extents(c, &x0, &y0, &x1, &y1); cairo_new_path(c); return x1 - x0; }
static void text(cairo_t *c, const std::string &s, float x, float y, float size, V4 k, bool halo, float tilt) {
    if (s.empty() || k.w <= 0) return;
    double x0, y0, x1, y1; cairo_save(c); cairo_translate(c, x, y); cairo_rotate(c, tilt); cairo_scale(c, 1, -1);
    words(c, s, size); cairo_path_extents(c, &x0, &y0, &x1, &y1); cairo_translate(c, -(x0 + x1) / 2, -(y0 + y1) / 2); words(c, s, size);
    if (halo) { pen(c, fade(WHITE, k.w * 0.9f), size * 0.2f); cairo_stroke_preserve(c); }
    ink(c, k); cairo_fill(c); cairo_restore(c);
}
static void shape(cairo_t *c, V4 k, V4 halo) { pen(c, halo, 2.4f); cairo_stroke_preserve(c); ink(c, k); cairo_fill(c); }
static void heart(cairo_t *c, float x, float y, float r, V4 k, V4 halo) {
    auto q = [&](float a, float b) { return V2{x + a * r, y + b * r}; };
    curve(c, q(0, -0.9f), q(-1.5f, 0.1f), q(-0.8f, 1.25f), q(0, 0.5f)); bend(c, q(0.8f, 1.25f), q(1.5f, 0.1f), q(0, -0.9f)); cairo_close_path(c); shape(c, k, halo);
}
static void star(cairo_t *c, float x, float y, float r, V4 k, V4 halo) {
    for (int i = 0; i < 10; i++) { float q = i / 10.0f * 2 * PI + PI / 2, n = i % 2 == 0 ? r : r * 0.48f; cairo_line_to(c, x + cos(q) * n, y + sin(q) * n); }
    cairo_close_path(c); shape(c, k, halo);
}
static void bubble(cairo_t *c, float x, float y, float rx, float ry, float w, float al) {
    oval(c, x, y, rx, ry); ink(c, {1, 1, 1, al}); cairo_fill_preserve(c); pen(c, grey(0.04f, al), w); cairo_stroke(c);
    if (rx > 15) { oval(c, x + 1.1f, y - 0.8f, rx + 0.6f, ry - 1); pen(c, grey(0.04f, al), w * 0.55f); cairo_stroke(c); }
}

static bool active(const Animator &a) {
    switch (a.act) { case Act::leftPaw: case Act::rightPaw: case Act::bothPaws: case Act::sleep: case Act::meow: case Act::purr: case Act::fall: return true; default: return a.toyShow > 0.02f; }
}
static void effects(cairo_t *c, const Animator &a, const RigFrame &f, const Style &s) {
    float t = a.t, hx = f.head.x, hy = f.head.y, top = f.earTop.y; V4 accent = rgba(s.accent);
    if (a.toyShow > 0.02f) drawToys(c, a);
    switch (a.act) {
        case Act::leftPaw: case Act::rightPaw: case Act::bothPaws: {
            float k = (t - 0.09f) / 0.3f; if (k <= 0 || k >= 1) break;
            float way = std::atan2(double(sin(a.heading) * 0.42f), double(cos(a.heading)));
            for (int i = -2; i <= 2; i++) {
                float q = way + i * 0.5f, r0 = 9 + 7 * k, r1 = r0 + 7 * (1 - k * 0.6f), ux = cos(q), uy = sin(q) * 0.75f;
                cairo_move_to(c, f.paw.x + ux * r0, f.paw.y + uy * r0); cairo_line_to(c, f.paw.x + ux * r1, f.paw.y + uy * r1);
                pen(c, fade(WHITE, 0.8f * (1 - k)), 4.1f); cairo_stroke_preserve(c); pen(c, grey(0.1f, 1 - k), 1.7f); cairo_stroke(c);
            }
            break;
        }
        case Act::sleep:
            for (int i = 0; i < 3 && t > 1.2f; i++) { float k = frac((t - 1.2f) / 2.7f + i / 3.0f); text(c, "Z", hx + 12 + 17 * k + sin(k * 7) * 2, top + 2 + 36 * k, 9 + 9 * k, grey(0.15f, min(1, k * 6) * (1 - k)), true, 0.15f); }
            break;
        case Act::meow: {
            float pop = min(1, t / 0.13f), gone = max(0, (t - 0.88f) / 0.22f), size = (0.62f + 0.5f * a.loudness) * (pop < 1 ? pop * 1.12f : 1) * (1 - gone * 0.35f), al = 1 - gone;
            if (size <= 0.05f) break;
            float left = cos(a.heading) > 0.2f ? 1 : -1, w = max(60, width(c, s.word, 23) + 28), fit = min(1, (CANVAS_W - 10) / (w * size)); size *= fit;
            float half = w / 2 * size, x = min(max(hx + left * 26, half + 4), CANVAS_W - half - 4), y = min(top + 24, CANVAS_H - 21);
            cairo_save(c); cairo_translate(c, x, y); cairo_scale(c, size, size);
            bubble(c, -left * 14, -24, 4.2f, 4.2f * 0.85f, 2, al); bubble(c, -left * 18, -32, 2.6f, 2.6f * 0.85f, 2, al);
            cairo_rotate(c, sin(t * 18) * 0.02f + 0.02f); bubble(c, 0, 0, w / 2, 17, 3, al); text(c, s.word, 0, 0, 23, grey(0.04f, al), false, 0.03f); cairo_restore(c); break;
        }
        case Act::purr: {
            for (int i = 0; i < 4; i++) { float k = t / 1.5f - i * 0.16f; if (k > 0 && k < 1) heart(c, hx + (i % 2 == 0 ? 1 : -1) * (17 + i * 4) + sin(k * 8) * 2, top - 8 + 34 * k, 5.5f + i % 3 * 1.6f, fade(accent, 1 - k * k), fade(WHITE, 1 - k * k)); }
            float v = sin(t * 45);
            for (int side : {-1, 1}) for (int i = 0; i < 2; i++) { float x = 120 + side * ((i == 0 ? 46 : 51) + v), m = x + side * 10 / 3.0f; pen(c, grey(0.45f, i == 0 ? 0.75f : 0.35f), 1.6f); curve(c, {x, 82}, {m, 89.3f}, {m, 96.7f}, {x, 104}); cairo_stroke(c); }
            break;
        }
        case Act::fall: {
            if (t <= 0.8f) break;
            float al = min(1, (t - 0.8f) * 5) * min(1, max(0, (2.6f - t) * 4));
            for (int i = 0; i < 5; i++) { float q = i / 5.0f * 2 * PI + t * 4; star(c, hx + cos(q) * 23, hy + 27 + sin(q) * 7, 4.2f - sin(q), fade(accent, al), fade(WHITE, al)); }
            break;
        }
        default: break;
    }
}

// ---- "picture" characters: an emoji or the user's own image with a sticker edge

constexpr int STICKER = 360;
static cairo_surface_t *sticker(const Style &s) {
    static std::map<std::string, cairo_surface_t *> cache;
    std::string key = s.picture + "|" + s.outline + "|" + std::to_string(s.outlineWidth);
    if (auto hit = cache.find(key); hit != cache.end()) return hit->second;
    if (cache.size() > 30) { for (auto &old : cache) cairo_surface_destroy(old.second); cache.clear(); }
    auto o = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, STICKER, STICKER); auto c = cairo_create(o); auto art = cairo_image_surface_create_from_png(s.picture.c_str());
    if (cairo_surface_status(art) == CAIRO_STATUS_SUCCESS) {
        int w = cairo_image_surface_get_width(art), h = cairo_image_surface_get_height(art); double k = std::min(300.0 / w, 300.0 / h);     // it stands on the ground
        auto fit = [&](double x, double y) { cairo_translate(c, 180 - w * k / 2 + x, 330 - h * k + y); cairo_scale(c, k, k); };
        ink(c, rgba(s.outline)); float edge = 10 * s.outlineWidth;
        if (edge > 0) for (int i = 0; i < 32; i++) { float q = i / 32.0f * 2 * PI; cairo_save(c); fit(cos(q) * edge, sin(q) * edge); cairo_mask_surface(c, art, 0, 0); cairo_restore(c); }
        cairo_save(c); fit(0, 0); cairo_set_source_surface(c, art, 0, 0); cairo_paint(c); cairo_restore(c);
    }
    cairo_surface_destroy(art); cairo_destroy(c); cairo_surface_flush(o); return cache[key] = o;
}
static void put(cairo_t *c, const Style &s, float x, float y, float w, float h) {
    cairo_save(c); cairo_translate(c, x, y + h); cairo_scale(c, w / STICKER, -h / STICKER); cairo_set_source_surface(c, sticker(s), 0, 0); cairo_paint(c); cairo_restore(c);
}
static void drawPicture(cairo_t *c, const Animator &a, const Style &s) {
    float t = a.t, T = a.time, w = a.phase * 2 * PI, left = cos(a.heading) <= 0 ? 1 : -1, x = 0, y = 0, rot = 0, sx = 1, sy = 1;
    switch (a.act) {
        case Act::walk: case Act::drag: y = abs(sin(w)) * 9; rot = sin(w) * 0.12f; sy = 1 + sin(w * 2) * 0.05f; sx = 2 - sy; break;
        case Act::run: y = abs(sin(w)) * 16; rot = left * 0.2f + sin(w) * 0.08f; sy = 1 + abs(sin(w)) * 0.1f; sx = 2 - sy; break;
        case Act::leftPaw: case Act::rightPaw: case Act::bothPaws: { float k = t < 0.07f ? t / 0.07f : max(0, 1 - (t - 0.07f) / 0.3f); sy = 1 - 0.25f * k; sx = 1 + 0.2f * k; rot = left * 0.18f * k; break; }
        case Act::fall: rot = t < 0.8f ? t / 0.8f * 4 * PI : PI * 0.5f * left * min(1, max(0, (2.6f - t) * 3)); y = t < 0.8f ? 8 : 0; break;
        case Act::purr: rot = sin(T * 12) * 0.12f; x = sin(T * 40) * 0.8f; break;
        case Act::roll: rot = a.rollAngle * left; break;
        case Act::sleep: { float k = min(1, t * 2); sy = 1 - 0.28f * k + sin(T * 1.6f) * 0.03f; sx = 1 + 0.14f * k; break; }
        case Act::meow: sy = 1 + sin(min(1, t) * PI) * 0.14f; sx = 2 - sy; break;
        case Act::stretch: case Act::wake: sx = 1 + sin(min(1, t) * PI) * 0.22f; sy = 2 - sx; break;
        case Act::loading: rot = sin(T * 3) * 0.15f; break;
        case Act::play: rot = left * 0.08f + sin(T * 8) * 0.1f; y = abs(sin(T * 4)) * 7; sy = 1 + sin(T * 8) * 0.05f; sx = 2 - sy; break;
        default: sy = 1 + sin(T * 2.4f) * 0.025f; sx = 2 - sy; break;
    }
    const float D = 78; bool spin = a.act == Act::roll || a.act == Act::fall; float foot = spin ? 0.5f : 0.08f;
    oval(c, 122 + 2 * sx, 58, 30 * sx, 8); ink(c, {0, 0, 0, 0.13f}); cairo_fill(c);
    cairo_save(c); cairo_translate(c, 120 + x, 58 + y + (spin ? D * 0.42f : 0)); cairo_rotate(c, rot); cairo_scale(c, sx, sy); put(c, s, -D / 2, -D * foot, D, D); cairo_restore(c);
}

// ---- whole pictures

void drawLive(Renderer &r, Surface &to, const Animator &a, const Style &s, float scale, float ox, float oy) {
    bool pic = s.animal == Animal::picture;
    auto f = Rig::build(a.pose, s, a.heading + a.spin(), a.eyes(), a.act == Act::loading ? frac(a.time * 1.1f) : -1, a.time);
    if (pic) to.clear(); else r.draw(f, to, scale, ox, oy);
    if (!pic && !active(a)) return;
    Canvas c(to); c.setup(to.h, scale, ox, oy); if (pic) drawPicture(c, a, s); effects(c, a, f, s);
}
void drawStill(Renderer &r, Surface &to, const Style &s, const Still &how) {
    to.resize(std::max(1, int(how.w * how.scale + 0.01f)), std::max(1, int(how.h * how.scale + 0.01f)));
    if (s.animal == Animal::picture) { to.clear(); Canvas c(to); c.setup(to.h, how.scale, how.x, how.y); put(c, s, 60, 46, 120, 120); return; }
    Animator a; a.heading = how.heading; if (how.act == Act::walk) a.gait = 1.6f; else if (how.act == Act::run) a.gait = 2.6f;
    a.play(how.act); a.seek(how.t); Pose p = a.pose;
    if (how.portrait) { p.headPitch = 0.3f; p.headRoll = 0.1f; p.eyeOpen = 1; p.earBack = 0; p.tailSide = p.tailUp = 0; }
    auto f = Rig::build(p, s, how.heading + a.spin(), a.eyes(), how.act == Act::loading ? frac(how.t) : -1, how.t, how.shadow);
    r.draw(f, to, how.scale, how.x, how.y); Canvas c(to); c.setup(to.h, how.scale, how.x, how.y); effects(c, a, f, s);
}
bool savePng(Surface &s, const std::string &path) {
    auto i = cairo_image_surface_create_for_data(reinterpret_cast<unsigned char *>(s.px.data()), CAIRO_FORMAT_ARGB32, s.w, s.h, s.w * 4);
    bool ok = cairo_surface_write_to_png(i, path.c_str()) == CAIRO_STATUS_SUCCESS; cairo_surface_destroy(i); return ok;
}

}
