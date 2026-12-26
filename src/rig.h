// The bones: places every part of the character on the canvas, ready for the shader.
// Canvas: 240 x 220 units, ground point of the cat at (120, 58), y up.
#pragma once
#include "animation.h"
#include "style.h"
#include <vector>

namespace cat {

constexpr float CANVAS_W = 240, CANVAS_H = 220, ORIGIN_X = 120, ORIGIN_Y = 58;
constexpr float CAM_S = 0.42f, CAM_C = 0.9075f;     // the camera looks down about 25 degrees
constexpr int MAX_PRIMS = 100;

struct Prim {           // one rounded bone, already projected to the screen
    V4 a, b;            // x, y, depth, radius
    V4 sh;              // shadow end points on the ground
    V4 up;              // "back of the cat" direction in view space, w = blend softness
    V4 info;            // part, t0, t1, which ear (1 or -1)
};
struct Uniforms {
    V4 view, headC, headF, headL, headU, fur, fur2, eye, pupil, outline, line, inner, acc;
    V4 p1;              // pattern, outline width, eye mode, eye open
    V4 p2;              // mouth, spinner (-1 = none), nose, eye size
    V4 p3;              // shadow alpha, pupil size, animal, unused
};
enum class Part { body, neck, head, foreleg, forelow, hindleg, hindlow, paw, ear, tail, acc, white, muzzle };

struct RigFrame { std::vector<Prim> prims; Uniforms u; V2 head, earTop, paw; };
inline V2 projectGround(float x, float y) { return {x, y * CAM_S}; }

class Rig {
public:
    static RigFrame build(const Pose &pose, const Style &s, float heading, EyeMode eyes, float spinner, float time, float shadow = 1) { return Rig(pose, heading).Run(s, eyes, spinner, time, shadow); }

private:
    RigFrame o;
    const Pose pose; const float ch, sh, cx, sx, cy, sy; const bool rolling;
    V3 F, L, U; float hs = 1;

    Rig(const Pose &p, float heading)
        : pose(p), ch(cos(heading)), sh(sin(heading)), cx(cos(p.rollX)), sx(sin(p.rollX)), cy(cos(p.rollY)), sy(sin(p.rollY)), rolling(abs(p.rollX) > 0.01f || abs(p.rollY) > 0.01f) {}
    V3 Rot(V3 v) { if (!rolling) return v; auto a = V3(v.x * cy + v.z * sy, v.y, -v.x * sy + v.z * cy); return V3(a.x, a.y * cx - a.z * sx, a.y * sx + a.z * cx); }
    V3 World(V3 q)
    {
        const float pivot = 23;
        q.z -= pivot; q = Rot(q); q.z += pivot;
        q.x *= 1 - pose.squash * 0.5f; q.y *= 1 - pose.squash * 0.5f; q.z = q.z * (1 + pose.squash) + pose.lift;
        return V3(q.x * ch - q.y * sh, q.x * sh + q.y * ch, q.z);
    }
    V3 ViewDir(V3 d) { auto q = Rot(d); auto w = V3(q.x * ch - q.y * sh, q.x * sh + q.y * ch, q.z); return V3(w.x, w.y * CAM_S + w.z * CAM_C, -w.y * CAM_C + w.z * CAM_S); }
    static V3 Proj(V3 w) { return V3(w.x + ORIGIN_X, w.y * CAM_S + w.z * CAM_C + ORIGIN_Y, -w.y * CAM_C + w.z * CAM_S); }
    static V2 Ground(V3 w) { return V2(w.x + w.z * 0.24f + ORIGIN_X, (w.y - w.z * 0.02f) * CAM_S + ORIGIN_Y - 1); }
    V2 Flat(V3 p) { auto q = Proj(World(p)); return V2(q.x, q.y); }
    V3 H(float f, float l, float u) { return pose.head + (F * f + L * l + U * u) * hs; }

    void Add(V3 a, float ra, V3 b, float rb, Part part, float k, V3 up = {0, 0, 1}, float t0 = 0, float t1 = 1, float side = 0)
    {
        V3 wa = World(a), wb = World(b); V2 ga = Ground(wa), gb = Ground(wb);
        o.prims.push_back({V4(Proj(wa), ra), V4(Proj(wb), rb), V4(ga.x, ga.y, gb.x, gb.y), V4(ViewDir(up), k), V4((float)part, t0, t1, side)});
    }
    void Leg(V3 root, V3 paw, bool front)
    {
        auto knee = mix(root, paw, 0.52f) + V3(front ? -2 : 4, 0, 0); auto foot = paw + V3(3.2f, 0, 0);
        Add(root, front ? 8 : 9.4f, knee, 6.7f, front ? Part::foreleg : Part::hindleg, 6, {0, 0, 1}, 0, 0.5f);
        Add(knee, 6.7f, paw, 6, front ? Part::forelow : Part::hindlow, 4, {0, 0, 1}, 0.5f);
        Add(paw, 6.2f, foot, 6, Part::paw, 2);
    }


    RigFrame Run(const Style &s, EyeMode eyes, float spinner, float time, float shadow)
    {
        // Torso
        auto axis = (pose.chest - pose.hip).unit();
        auto dorsal = (V3(-axis.z, 0, axis.x) + V3(0, 0, 0.001f)).unit();
        float hr = pose.hipR * s.chub, cr = pose.chestR * s.chub;
        Add(pose.hip, hr, pose.chest, cr, Part::body, 0, dorsal);

        // Head frame
        float cyaw = cos(pose.headYaw), syaw = sin(pose.headYaw), cp = cos(pose.headPitch), sp = sin(pose.headPitch), cr2 = cos(pose.headRoll), sr = sin(pose.headRoll);
        F = V3(cyaw * cp, syaw * cp, sp); V3 L0 = V3(-syaw, cyaw, 0), U0 = cross(F, L0);
        L = L0 * cr2 + U0 * sr; U = U0 * cr2 - L0 * sr; hs = s.head * 1.1f;
        auto neckEnd = mix(pose.chest, pose.head, 0.6f);
        Add(pose.chest, cr * 0.92f, neckEnd, 13 * hs, Part::neck, 9, dorsal);
        float R = 19 * hs;
        Add(H(-1.5f, 0, 2), 18 * hs, H(3, 0, -3), 16 * hs, Part::head, 8, U);
        bool fox = s.animal == Animal::fox;
        if (fox || s.animal == Animal::dog) Add(H(8, 0, -6), 10 * hs, H(fox ? 23 : 19, 0, -7), (fox ? 3.2f : 7) * hs, Part::muzzle, 5, U);
        if (s.animal == Animal::bear) Add(H(8, 0, -6), 9 * hs, H(15, 0, -6), 7 * hs, Part::muzzle, 3, U);

        // Ears
        float e = s.ears, back = pose.earBack;
        for (float side : {1.0f, -1.0f})
        {
            if (s.animal == Animal::bunny)
            {
                float flop = 0.12f + back * 0.7f;
                V3 mid = H(-3 - 18 * flop, side * 9, 12 + 22 * e), tip = H(-4 - 46 * flop, side * (11 + 6 * flop), 10 + 46 * e * (1 - flop * 0.5f));
                Add(H(-1, side * 7, 11), 6, mid, 7.2f, Part::ear, 5, F, 0, 0.5f, side);
                Add(mid, 7.2f, tip, 3.6f, Part::ear, 3, F, 0.5f, 1, side);
            }
            else if (s.animal == Animal::bear) Add(H(-2, side * 12, 12), 7 * e, H(-3 - 4 * back, side * 14, 17), 7 * e, Part::ear, 2, F, 0, 1, side);
            else if (s.animal == Animal::dog)
            {
                Add(H(-2, side * 13, 12), 6, H(-3 - 6 * back, side * 20, 6), 7.5f * e, Part::ear, 3, F, 0, 0.5f, side);
                Add(H(-3 - 6 * back, side * 20, 6), 7.5f * e, H(-2 - 12 * back, side * 21, 6 - 15 * e), 6 * e, Part::ear, 2, F, 0.5f, 1, side);
            }
            else
            {   // Two bones, wide in the middle, for a leaf shape instead of a spike.
                float tall = (24 - 6 * back) * e * (1 - pose.tuck * 0.55f);
                V3 mid = H(-2.5f - 4 * back, side * (11 + 2 * back), 9 + tall * 0.5f), tip = H(-4 - 11 * back, side * (13 + 6 * back), 9 + tall);
                Add(H(-2, side * 9, 7), 10.5f, mid, 6.9f, Part::ear, 6, F, 0, 0.5f, side);
                Add(mid, 6.9f, tip, 1.5f + pose.tuck * 3, Part::ear, 5, F, 0.5f, 1, side);
            }
        }

        Leg(pose.chest + V3(0, 6, -3), pose.fl, true); Leg(pose.chest + V3(0, -6, -3), pose.fr, true);
        Leg(pose.hip + V3(-1, 7, -3), pose.hl, false); Leg(pose.hip + V3(-1, -7, -3), pose.hr, false);

        // Tail
        auto tp = pose.hip + pose.tailBase; float el = pose.tailUp, sd = pose.tailSide;
        if (s.animal == Animal::bunny || s.animal == Animal::bear)
        {
            auto n = pose.hip + V3(-hr * 0.95f, 0, 4);
            Add(n, 7 * s.tail, n + V3(-1, 0, 1), 7 * s.tail, s.animal == Animal::bunny ? Part::white : Part::tail, 1);
        }
        else
        {
            const int n = 18; float seg = 60 * s.tail * (1 - pose.tuck * 0.55f) / n;
            auto Rad = [&](float t) { return 5.2f - 2.2f * t + (s.fluff - 1) * 4.2f * sin(PI * min(1, 0.12f + t * 0.86f)) + (t == 0 ? 0.8f : 0); };
            for (int i = 0; i < n; i++)
            {
                auto q = tp + V3(-cos(el) * cos(sd), cos(el) * sin(sd), sin(el)) * seg;
                if (!rolling) q.z = max(q.z, 4.5f);
                float t0 = (float)i / n, t1 = (float)(i + 1) / n;
                Add(tp, Rad(t0), q, Rad(t1), Part::tail, i == 0 ? 7 : 1.5f, V3(-1, 0, 0), t0, t1);
                tp = q;
                // Curls more towards the tip, with a slow wave running down it.
                float w = (float)i / (n - 1), share = 7.0f / n * (0.55f + 0.9f * w);
                el += pose.tailCurl * 1.16f * share; sd += (pose.tailSideCurl + pose.tailWave * sin(time * 3.2f - w * 3.4f)) * share;
            }
        }

        // Accessories
        if (s.accessory == Accessory::collar || s.accessory == Accessory::bow)
        {
            V3 n = mix(pose.chest, pose.head, 0.42f), f = (pose.head - pose.chest).unit(), fw = (V3(f.z, 0, -f.x) + V3(0.001f, 0, 0)).unit();
            float r = 12.6f * max(s.chub, hs); auto prev = n + fw * (r * 0.9f);
            for (int i = 1; i <= 10; i++) { float a = i / 10.0f * 2 * PI; auto q = n + (fw * (cos(a) * 0.9f) + V3(0, 1, 0) * sin(a)) * r; Add(prev, 2.6f, q, 2.6f, Part::acc, 0); prev = q; }
            auto c = n + fw * (r + 2.5f) - f;
            if (s.accessory == Accessory::collar) Add(c - f * 2.5f, 4, c - f * 3, 4, Part::white, 0);
            else
            {
                for (float y : {1.0f, -1.0f}) Add(c + V3(0, y, 0), 1.6f, c + V3(0, y * 8.5f, 0) + f * 0.5f, 5, Part::acc, 0);
                Add(c + fw * 2, 2.6f, c + fw * 2, 2.5f, Part::white, 0);
            }
        }
        else if (s.accessory == Accessory::santa)
        {
            float tilt = sin(time * 2) * 2; auto prev = H(1, 12.5f, 14.5f);
            for (int i = 1; i <= 10; i++) { float a = i / 10.0f * 2 * PI; auto q = H(1 + 10 * -sin(a), 12.5f * cos(a), 14.5f); Add(prev, 3.6f, q, 3.6f, Part::white, 0); prev = q; }
            Add(H(0, 0, 17), 11.5f, H(-5, 4, 33), 5.5f, Part::acc, 0);
            Add(H(-5, 4, 33), 5.5f, H(-12, 14 + tilt, 34), 2.6f, Part::acc, 1);
            Add(H(-13, 18 + tilt, 30), 4.8f, H(-13, 18 + tilt, 30.1f), 4.8f, Part::white, 0);
        }

        // Face frame, colours and switches for the shader
        auto hc = Proj(World(H(1.2f, 0, 0))); auto fur = rgba(s.fur); float lum = fur.x * 0.3f + fur.y * 0.59f + fur.z * 0.11f;
        auto Line = [&](float x) { return lum < 0.25f ? x + (1 - x) * 0.26f : x * 0.72f; };
        o.u.headC = V4(hc, R); o.u.headF = V4(ViewDir(F), 0); o.u.headL = V4(ViewDir(L), 0); o.u.headU = V4(ViewDir(U), 0);
        o.u.fur = fur; o.u.fur2 = rgba(s.fur2); o.u.eye = rgba(s.eye); o.u.pupil = rgba(s.pupil);
        o.u.outline = rgba(s.outline); o.u.inner = rgba(s.inner); o.u.acc = rgba(s.accessoryColor);
        o.u.line = V4(Line(fur.x), Line(fur.y), Line(fur.z), 1);
        o.u.p1 = V4((int)s.pattern, 3.4f * s.outlineWidth, (int)eyes, pose.eyeOpen);
        o.u.p2 = V4(pose.mouth, spinner, s.nose ? 1 : 0, s.eyeSize);
        o.u.p3 = V4(0.17f * shadow, s.pupilSize, (int)s.animal, 0);
        o.u.view.z = o.prims.size(); o.u.view.w = time;
        o.head = V2(hc.x, hc.y); o.earTop = V2(hc.x, max(Flat(H(-4, 13, 38)).y, Flat(H(-4, -13, 38)).y));
        o.paw = Flat(mix(pose.fl, pose.fr, clamp01((pose.fr.x - pose.fl.x) / 12 + 0.5f)) + V3(5, 0, -4));
        return o;
    }
};

}
