// The moves: turns "what the cat is doing" into joint positions, blending smoothly between moves.
#pragma once
#include "maths.h"

namespace cat {

enum class Act { idle, walk, run, sit, loading, sleep, wake, leftPaw, rightPaw, bothPaws, drag, fall, purr, stretch, meow, roll, play };
inline const char *const ACTS[] = {"idle", "walk", "run", "sit", "loading", "sleep", "wake", "leftPaw", "rightPaw", "bothPaws", "drag", "fall", "purr", "stretch", "meow", "roll", "play"};
enum class EyeMode { open, happy, closed, dizzy };
/// What the character plays with when it is left alone.
enum class Plaything { none, any, yarn, mouse, feather, fish };
inline const char *const TOYS[] = {"none", "any", "yarn", "mouse", "feather", "fish"};

/// Length of one play; 0 = lasts as long as the situation does.
inline float duration(Act a) {
    switch (a) {
        case Act::leftPaw: case Act::rightPaw: return 0.42f;
        case Act::bothPaws: return 0.5f;
        case Act::fall: return 2.6f;
        case Act::purr: return 2;
        case Act::stretch: return 1.3f;
        case Act::wake: return 0.9f;
        case Act::meow: return 1.1f;
        default: return 0;
    }
}

/// Joint positions in cat space: x forward, y left, z up. Plain floats only, so the springs can walk over the memory.
struct Pose {
    V3 hip, chest, head, fl, fr, hl, hr, tailBase;
    float headYaw = 0, headPitch = 0, headRoll = 0, earBack = 0, tailUp = 0, tailCurl = 0, tailSide = 0, tailSideCurl = 0, rollX = 0, rollY = 0, lift = 0, hipR = 0, chestR = 0, eyeOpen = 0, mouth = 0, tuck = 0, squash = 0, tailWave = 0;
};
constexpr int JOINTS = 42;
static_assert(sizeof(Pose) == JOINTS * sizeof(float));
inline V3 All(float x) { return {x, x, x}; }

inline const Pose REST = {
        .hip = V3(-17, 0, 33), .chest = V3(11, 0, 34), .head = V3(23, 0, 58), .fl = V3(13, 7, 5), .fr = V3(13, -7, 5), .hl = V3(-20, 7.5f, 5), .hr = V3(-20, -7.5f, 5), .tailBase = V3(-11, 0, 7),
        .headPitch = 0.24f, .tailUp = 0.98f, .tailCurl = 0.135f, .hipR = 14.5f, .chestR = 13.5f, .eyeOpen = 1, .tailWave = 0.1f };
/// How fast each joint follows its target, and how much it swings past (1 = not at all). Loose parts swing most.
inline const Pose SPEED = {
        .hip = All(1), .chest = All(1), .head = All(0.82f), .fl = All(1.5f), .fr = All(1.5f), .hl = All(1.5f), .hr = All(1.5f), .tailBase = All(1),
        .headYaw = 0.8f, .headPitch = 0.8f, .headRoll = 0.7f, .earBack = 0.95f, .tailUp = 0.55f, .tailCurl = 0.42f, .tailSide = 0.5f, .tailSideCurl = 0.4f,
        .rollX = 0.8f, .rollY = 0.8f, .lift = 1, .hipR = 1, .chestR = 1, .eyeOpen = 2, .mouth = 1.4f, .tuck = 1.2f, .squash = 0.9f, .tailWave = 0.6f };
inline const Pose CALM = {
        .hip = All(0.68f), .chest = All(0.68f), .head = All(0.55f), .fl = All(1), .fr = All(1), .hl = All(1), .hr = All(1), .tailBase = All(1),
        .headYaw = 0.6f, .headPitch = 0.5f, .headRoll = 0.5f, .earBack = 0.35f, .tailUp = 0.75f, .tailCurl = 0.7f, .tailSide = 0.5f, .tailSideCurl = 0.55f,
        .rollX = 0.8f, .rollY = 1, .lift = 0.8f, .hipR = 0.6f, .chestR = 0.6f, .eyeOpen = 1, .mouth = 0.7f, .tuck = 1, .squash = 0.34f, .tailWave = 1 };

/// Moves `a` towards `goal` as if every joint hung on a spring.
inline void spring(Pose &a, Pose &v, const Pose &goal, float rate, float dt) {
    int steps = std::max(1, int(std::ceil(dt * 240))); float h = dt / steps;
    auto x = reinterpret_cast<float *>(&a), u = reinterpret_cast<float *>(&v);
    auto g = reinterpret_cast<const float *>(&goal), s = reinterpret_cast<const float *>(&SPEED), c = reinterpret_cast<const float *>(&CALM);
    for (int i = 0; i < JOINTS; i++) {
        float w = rate * s[i];
        for (int n = 0; n < steps; n++) { u[i] = (u[i] + w * w * h * (g[i] - x[i])) / (1 + 2 * c[i] * w * h); x[i] += u[i] * h; }
    }
}

// ---- toys

struct Spot { V3 p; float turn = 0; bool back = false; };
inline const Plaything REAL_TOYS[] = {Plaything::yarn, Plaything::mouse, Plaything::feather, Plaything::fish};
inline Plaything pick(Plaything p) { return p == Plaything::any ? REAL_TOYS[std::min(3, int(random(0, 4)))] : p == Plaything::none ? Plaything::yarn : p; }

/// One tap of the ball: from which side, how far along, and whether it flies up this time.
inline void bat(float t, float &side, float &q, bool &high) { float c = t / 0.75f; int n = (int)c; side = n % 2 == 0 ? 1 : -1; q = frac(c); high = n % 5 == 4; }

/// Where the toy is after `t` seconds of play, in cat space. The cat's pose follows the same clock.
inline Spot at(Plaything toy, float t)
{
    Spot s;
    switch (toy)
    {
        case Plaything::mouse:
        {
            float u = mod(t, 5.6f), g = 2 * PI * smooth(u / 2.8f);
            s.p = V3(48 + 7 * sin(2 * g), 22 * sin(g), 5); s.back = u < 2.8f && cos(g) < 0;
            if (u > 3.1f && u < 4.6f) { s.p.y = sin(t * 42) * 0.7f; s.turn = sin(t * 31) * 0.05f; }
            break;
        }
        case Plaything::feather:
            s.p = V3(37 + 3 * sin(t * 2.3f), 15 * sin(t * 1.9f), 47 + 9 * sin(t * 3.1f)); s.turn = 0.45f * sin(t * 1.9f + 1.2f) + 0.12f * sin(t * 9); break;
        case Plaything::fish:
        {
            float u = mod(t, 6.4f); V3 floor = V3(42, 0, 6), held = V3(-1, 0, 53);
            if (u < 2.1f) { float q = frac(u / 0.7f), hop = 4 * q * (1 - q); s.p = floor + V3(0, 0, 13 * hop); s.turn = sin(q * 2 * PI) * 0.5f; }
            else if (u < 5.4f) { float k = smooth((u - 2.1f) / 0.4f); s.p = mix(floor, held, k) + V3(0, sin(t * 15) * 0.8f * k, sin(t * 15) * 1.2f * k + 10 * sin(k * PI)); s.turn = k * (0.25f + sin(t * 15) * 0.09f); }
            else { float k = smooth((u - 5.4f) / 0.5f); s.p = mix(held, floor, k) + V3(0, 0, 10 * sin(k * PI)); s.turn = (1 - k) * 0.25f; }
            break;
        }
        default:
        {
            float a, q; bool high; bat(t, a, q, high); float e = 1 - (1 - q) * (1 - q);
            s.p = V3(42, a * 12 * (1 - 2 * e), 8.5f + (high ? 34 : 4) * 4 * q * (1 - q)); s.turn = -s.p.y / 8.5f; break;
        }
    }
    return s;
}

inline void crouch(Pose &p)
{
    p.hip = V3(-11, 0, 18); p.chest = V3(6, 0, 30); p.head = V3(17, 0, 50); p.hipR = 18; p.chestR = 14; p.headPitch = -0.22f;
    p.fl = V3(19, 7, 5); p.fr = V3(19, -7, 5); p.hl = V3(-1, 11, 5); p.hr = V3(-1, -11, 5);
}
/// The pose that goes with the toy.
inline void toyPose(Plaything toy, Pose &p, float t)
{
    float y = at(toy, t).p.y, z = at(toy, t).p.z;
    p.tailBase = V3(-13, 0, -4); p.tailUp = 0.35f; p.tailCurl = 0.1f; p.tailSide = sin(t * 5) * 0.6f; p.tailSideCurl = sin(t * 5 - 0.9f) * 0.12f;
    switch (toy)
    {
        case Plaything::mouse:
        {
            float u = mod(t, 5.6f); p.tailBase = V3(-11, 0, 5); p.tailUp = 1;
            if (u < 2.8f)           // low in front, back end wiggling
            {
                float w = u > 1.7f ? 1 : 0.3f;
                p.hip = V3(-15, sin(t * 17) * 2.6f * w, 33); p.chest = V3(9, 0, 20); p.head = V3(20, y * 0.22f, 35); p.headPitch = -0.12f; p.headYaw = y * 0.034f;
                p.fl = V3(25, 6, 5); p.fr = V3(25, -6, 5); p.tailSide = sin(t * 9) * 0.5f;
            }
            else if (u < 3.1f)      // jump
            {
                p.lift = 15 * sin((u - 2.8f) / 0.3f * PI); p.squash = 0.07f;
                p.hip = V3(-10, 0, 35); p.chest = V3(15, 0, 33); p.head = V3(28, 0, 49); p.headPitch = -0.25f; p.fl = V3(36, 6, 20); p.fr = V3(36, -6, 20);
            }
            else if (u < 4.6f)      // got it
            {
                float b = sin(t * 12) * 1.3f;
                p.hip = V3(-13, 0, 36); p.chest = V3(15, 0, 21); p.head = V3(25, 0, 38 + b); p.headPitch = -0.3f + b * 0.04f; p.headRoll = sin(t * 6) * 0.12f;
                p.fl = V3(42, 6, 7); p.fr = V3(42, -6, 7); p.squash = u < 3.25f ? -0.1f : 0; p.tailSide = sin(t * 11) * 0.5f;
            }
            else { p.hip = V3(-14, 0, 28); p.chest = V3(6, 0, 29); p.head = V3(17, 0, 51); p.headRoll = 0.2f; p.headPitch = -0.1f; p.fl = V3(24, 7, 5); p.fr = V3(20, -7, 5); }
            break;
        }
        case Plaything::feather:
        {
            float c = t / 0.7f, q = frac(c); bool jump = (int)c % 4 == 3, left = y > 0;
            p.hip = V3(-9, 0, 18); p.chest = V3(3, 0, 38); p.head = V3(9, y * 0.18f, 63); p.hipR = 18; p.chestR = 14;
            p.fl = V3(13, 6, 5); p.fr = V3(13, -6, 5); p.hl = V3(3, 11, 5); p.hr = V3(3, -11, 5); p.headYaw = y * 0.03f; p.headPitch = 0.1f + (z - 47) * 0.02f; p.headRoll = y * 0.01f;
            if (jump && q < 0.6f) { float k = sin(q / 0.6f * PI); p.lift = 9 * k; p.hip.z += 8 * k; p.squash = 0.06f * k; p.fl = V3(31, y + 5, z - 8); p.fr = V3(31, y - 5, z - 8); }
            else { auto to = q < 0.45f ? V3(30, y, z - 6 + 6 * cos(q / 0.45f * PI)) : V3(23, left ? 8 : -8, 27); if (left) p.fl = to; else p.fr = to; }
            break;
        }
        case Plaything::fish:
        {
            float u = mod(t, 6.4f);
            if (u < 2.1f)
            {
                float q = frac(u / 0.7f); bool left = (int)(u / 0.7f) % 2 == 0;
                crouch(p); p.head.z += (z - 6) * 0.35f; p.headPitch = -0.3f + (z - 6) * 0.025f;
                auto paw = q < 0.25f ? V3(38, left ? 3 : -3, 9) : V3(28, left ? 7 : -7, 5 + 14 * smooth((q - 0.6f) / 0.3f)); if (left) p.fl = paw; else p.fr = paw;
            }
            else if (u < 5.4f)      // on its back, hugging and kicking
            {
                float k = sin(t * 15) * 6;
                p.rollX = PI * 0.92f; p.lift = 2; p.hip = V3(-16, 0, 33); p.chest = V3(12, 0, 34); p.head = V3(31, 0, 33); p.headPitch = -0.6f; p.headYaw = 0.3f;
                p.fl = V3(13, 9, -4); p.fr = V3(13, -9, -4); p.hl = V3(-15 + k, 7, -2); p.hr = V3(-15 - k, -7, -2); p.tailUp = 0; p.tailCurl = 0.03f; p.tailBase = V3(-13, 0, 0);
            }
            else crouch(p);
            break;
        }
        default:
        {
            float a, q; bool high; bat(t, a, q, high);
            crouch(p); p.head.y = y * 0.3f; p.headYaw = y * 0.035f; p.headRoll = -y * 0.008f;
            if (high) { p.head.z += (z - 8) * 0.3f; p.headPitch += (z - 8) * 0.022f; }
            V3 hit = V3(36, a * (12 - 10 * min(1, q / 0.25f)), 11), wait = V3(30, -a * 13, 7 + 11 * smooth((q - 0.45f) / 0.3f));
            if (q < 0.35f) { if (a > 0) p.fl = hit; else p.fr = hit; }
            if (q > 0.45f) { if (a > 0) p.fr = wait; else p.fl = wait; }
            break;
        }
    }
}
inline bool happy(Plaything toy, float t) { return toy == Plaything::mouse ? mod(t, 5.6f) > 3.2f && mod(t, 5.6f) < 4.6f : toy == Plaything::fish && mod(t, 6.4f) > 2.6f && mod(t, 6.4f) < 5.3f; }

// ---- the animator

class Animator {
public:
    Act act = Act::idle;
    float t = 0, time = 0;
    Pose pose = REST;
    float turnRate = 0, push = 0;   // set by the follower: turning speed, and speeding up (+) or braking (-)
    float heading = -2.3f;          // ground angle; 0 = right, -pi/2 = towards the viewer
    float phase = 0;                // walk cycle
    float gait = 1.3f;              // cycles per second, set by the follower
    bool held = false;              // button still down: keep the paw on the ground
    float rollAngle = 0, rollSpeed = 5, loudness = 0.7f;
    Plaything toys = Plaything::yarn, toy = Plaything::yarn;    // what it may play with, and the toy in use
    float toyTime = 0, toyShow = 0; // it pops in, and shrinks away when play stops

    bool finished() const { float d = duration(act); return d > 0 && t >= d; }

    void play(Act a, bool restart = false)
    {
        if (a == act && !restart) return;
        // A kick of squash and stretch sells the change of move.
        if ((act == Act::run && (a == Act::idle || a == Act::walk)) || act == Act::roll) motion.squash -= 2.6f;
        else if (a == Act::run) motion.squash -= 1.6f;
        else if (a == Act::sit || a == Act::sleep) motion.squash -= 1.4f;
        else if (a == Act::meow || a == Act::purr) motion.squash += 1.8f;
        else if (a == Act::bothPaws) motion.squash += 2.4f;
        else if (a == Act::stretch || a == Act::wake) motion.squash += 1;
        act = a; t = 0;
        if (a == Act::roll) rollAngle = 0;
        if (a == Act::play) toy = pick(toys);
    }
    void seek(float x) { t = x; toyTime = x; toyShow = act == Act::play ? 1 : 0; time = x; phase = x * gait; rollAngle = x * rollSpeed; pose = target(); motion = {}; }

    void step(float dt)
    {
        time += dt;
        // While the button is held, freeze the tap at the moment of contact.
        if (held && (act == Act::leftPaw || act == Act::rightPaw || act == Act::bothPaws) && t > 0.16f) t = 0.16f; else t += dt;
        if (float d = duration(act); d > 0 && t > d) t = d;
        if (act == Act::play) toyTime = t;
        toyShow += ((act == Act::play ? 1 : 0) - toyShow) * (1 - (float)std::exp(-(act == Act::play ? 9 : 16) * dt));
        phase = frac(phase + gait * dt);
        if (act == Act::roll) rollAngle += rollSpeed * dt;
        if (time > blinkAt + 0.16f) blinkAt = time + (float)random(1.8, 4.5);
        if (time > twitchAt + 0.25f) twitchAt = time + (float)random(2.5, 6);
        float rate = 19;
        switch (act)
        {
            case Act::leftPaw: case Act::rightPaw: case Act::bothPaws: rate = 46; break;
            case Act::walk: case Act::run: case Act::drag: case Act::roll: rate = 34; break;
            case Act::sleep: case Act::sit: case Act::loading: rate = 11; break;
            case Act::play: rate = 24; break;
            default: break;
        }
        // Whole-body rotations wrap, so unwind them before blending back.
        if (act != Act::roll && abs(pose.rollY) > PI) { pose.rollY = wrapAngle(pose.rollY); motion.rollY = 0; }
        auto goal = target();
        spring(pose, motion, goal, rate, min(dt, 0.05f));
        if (act == Act::roll) { pose.rollY = goal.rollY; motion.rollY = 0; }
        pose.squash = clamp(pose.squash, -0.22f, 0.2f); pose.eyeOpen = clamp01(pose.eyeOpen); pose.mouth = max(0, pose.mouth); pose.tuck = clamp01(pose.tuck);
        pose.earBack = clamp(pose.earBack, -0.15f, 1);
        if (act != Act::roll) { pose.tailUp = max(-0.35f, pose.tailUp); pose.tailCurl = max(-0.12f, pose.tailCurl); }
    }

    EyeMode eyes() const {
        switch (act) {
            case Act::sleep: return t > 0.8f ? EyeMode::closed : EyeMode::open;
            case Act::purr: case Act::meow: return EyeMode::happy;
            case Act::fall: return EyeMode::dizzy;
            case Act::play: return happy(toy, t) ? EyeMode::happy : EyeMode::open;
            case Act::wake: return t < 0.55f ? EyeMode::closed : EyeMode::open;
            case Act::stretch: return t > 0.35f && t < 0.95f ? EyeMode::closed : EyeMode::open;
            default: return EyeMode::open;
        }
    }
    /// Extra turn on top of the heading (spinning, turning while purring).
    float spin() const { return act == Act::purr ? smooth(t / 2) * 2 * PI : act == Act::fall ? smooth(t / 0.8f) * 4 * PI : 0; }

private:
    Pose motion;                    // how fast every joint is moving
    float blinkAt = 2, twitchAt = 3;
    float viewSide() const { return cos(heading) <= 0 ? 1 : -1; }

    V3 foot(float p, float amp, float lift) {
        p = frac(p);
        if (p < 0.55f) { return V3(amp * (1 - 2 * p / 0.55f), 0, 0); }
        float q = (p - 0.55f) / 0.45f;
        return V3(amp * (-1 + 2 * smooth(q)), 0, lift * sin(PI * q));
    }

    Pose target() {
        auto p = REST;
        float breathe = sin(time * 2.4f);
        switch (act) {
        case Act::idle: case Act::purr: case Act::meow: case Act::leftPaw: case Act::rightPaw: case Act::bothPaws:{ 
            p.head.z += breathe * 0.7f; p.chest.z += breathe * 0.4f;
            p.tailUp += sin(time * 1.7f) * 0.14f; p.tailCurl += sin(time * 1.7f - 0.9f) * 0.1f; p.tailSide = sin(time * 1.1f) * 0.3f;
        } break; case Act::walk: { walk(p);
        } break; case Act::run: { run(p);
        } break; case Act::sit: { sit(p);
        } break; case Act::play: { toyPose(toy, p, t);
        } break; case Act::loading:{ 
            sit(p);
            p.headRoll = sin(time * 2.6f) * 0.2f; p.head.y = -sin(time * 2.6f) * 2.5f;
        } break; case Act::sleep:{ 
            if (t < 0.45f) { sit(p); } else { loaf(p); }
        } break; case Act::wake:{ 
            if (t < 0.12f) { loaf(p); } else if (t < 0.65f) { bow(p); }
        } break; case Act::stretch: { if (t < 1.1f) { bow(p); p.tailUp += sin(time * 6) * 0.1f; }
        } break; case Act::drag:{ 
            walk(p);
            V3 hl = p.hl, hr = p.hr;
            bow(p);
            p.hl = hl; p.hr = hr;
            p.hip = V3(-13, 0, 35); p.chest = V3(15, 0, 24); p.head = V3(25, 0, 41);
            p.fl = V3(32, 5, 7); p.fr = V3(32, -5, 7);
        } break; case Act::roll:{ 
            p.hip = V3(-6, 0, 21); p.chest = V3(6, 0, 23); p.head = V3(9, 0, 27); p.hipR = 18.5f; p.chestR = 18;
            p.fl = V3(12, 5, 11); p.fr = V3(12, -5, 11); p.hl = V3(3, 7, 7); p.hr = V3(3, -7, 7);
            p.headPitch = -0.7f; p.earBack = 0.8f; p.tuck = 1; p.tailBase = V3(-13, 0, -4); p.tailUp = -1.2f; p.tailCurl = 0.62f; p.tailWave = 0;
            p.rollY = rollAngle;
        } break; case Act::fall:{ 
            p.tailUp = 0.5f;
            if (t < 0.8f) {
                run(p); p.head.z += 4;
            } else if (t < 2.15f) {
                float k = sin(time * 9) * 1.5f;
                p.rollX = PI * 0.9f; p.lift = 2;
                p.hip = V3(-16, 0, 33); p.chest = V3(12, 0, 34); p.head = V3(34, 0, 37); p.headPitch = -0.85f; p.headYaw = 0.35f * viewSide();
                p.fl = V3(14 + k, 8, 1); p.fr = V3(10 - k, -8, 1); p.hl = V3(-20 - k, 8, 1); p.hr = V3(-16 + k, -8, 1);
                p.tailUp = 0; p.tailCurl = 0.02f;
            } else { loaf(p); p.head.z += 8; }
        } break; default: break;
        }

        switch (act) {
        case Act::leftPaw: case Act::rightPaw: case Act::bothPaws:{ 
            bool both = act == Act::bothPaws; float hit = 0.07f;
            if (t < hit) {   // lift the paw
                auto up = V3(25, 0, 32);
                p.squash = 0.07f;
                if (both) { p.lift = 9; p.fl = up + V3(4, 6, -6); p.fr = up + V3(4, -6, -6); p.chest.z += 6; p.head += V3(0, 0, 5); }
                else {
                    p.chest += V3(0, 0, 4); p.head += V3(-2, 0, 4);
                    if (act == Act::leftPaw) { p.fl = up + V3(0, 7, 0); } else { p.fr = up + V3(0, -7, 0); }
                }
            } else if (t < 0.3f) {   // and slap it down on the pointer
                p.chest = V3(16, 0, 26); p.head = V3(28, 0, 45); p.headPitch = 0.05f;
                if (both || act == Act::leftPaw) { p.fl = V3(32, 4, 5); }
                if (both || act == Act::rightPaw) { p.fr = V3(32, -4, 5); }
                p.tailUp = 1.5f; p.squash = both ? -0.12f : -0.07f;
            }
        } break; case Act::meow:{ 
            float k = smooth(t / 0.12f) * (1 - smooth((t - 0.8f) / 0.25f));
            p.squash = 0.07f * k; p.headPitch = 0.24f + 0.3f * k; p.head.z += 3 * k; p.mouth = k; p.earBack = 0.35f * k;
        } break; case Act::purr:{ 
            p.head.y = sin(time * 40) * 0.5f; p.hip.y = -sin(time * 40) * 0.5f; p.headPitch = 0.22f;
            float f = phase * 1;
            p.fl += foot(f, 3, 4); p.hr += foot(f, 3, 4); p.fr += foot(f + 0.5f, 3, 4); p.hl += foot(f + 0.5f, 3, 4);
        } break; default: break;
        }

        // At rest, look towards the person at the screen, and keep the resting tail on the visible side.
        float look = wrapAngle(-PI / 2 - heading);
        switch (act) {
        case Act::sit: case Act::loading: case Act::sleep: { p.headYaw = max(-0.5f, min(0.5f, look)); p.tailSide *= viewSide(); p.tailSideCurl *= viewSide();
        } break; case Act::idle: { p.headYaw = max(-0.25f, min(0.25f, look));
        } break; default: break;
        }
        if (act == Act::idle || act == Act::walk || act == Act::run) {
            float lean = push * 6, bend = max(-1, min(1, turnRate * 0.09f));
            p.chest.x -= lean * 0.4f; p.head.x -= lean; p.head.z -= abs(lean) * 0.3f; p.hip.z -= max(0, -lean) * 0.6f; p.earBack += max(0, push) * 0.5f;
            p.tailUp -= push * 0.12f; p.tailSide -= bend * 0.8f; p.tailSideCurl -= bend * 0.05f;
            p.headYaw += bend * 0.35f; p.headRoll -= bend * 0.16f; p.head.y += bend * 3; p.hip.y -= bend * 2;
        }
        if (act == Act::idle || act == Act::sit || act == Act::walk || act == Act::loading || act == Act::play) {
            if (time > blinkAt) { p.eyeOpen = 0; }
            if (time > twitchAt) { p.earBack += 0.3f; }
        }
        return p;
    }

    void walk(Pose &p) {
        float a = 11, w = phase * 2 * PI;
        p.fl += foot(phase, a, 8); p.hr += foot(phase + 0.08f, a, 7); p.fr += foot(phase + 0.5f, a, 8); p.hl += foot(phase + 0.58f, a, 7);
        float bob = sin(w * 2) * 1.6f;
        p.hip.z += bob; p.chest.z -= bob * 0.6f; p.head.z -= bob * 0.5f; p.head.x += sin(w * 2 + 0.6f) * 0.9f;
        p.hip.y = sin(w) * 1.2f; p.chest.y = -sin(w) * 1;
        p.tailUp = 0.95f + sin(w * 2) * 0.07f; p.tailSide = sin(w) * 0.32f; p.tailCurl = 0.15f; p.tailWave = 0.14f; p.squash = sin(w * 2 + 0.5f) * 0.022f; p.headRoll = sin(w) * 0.045f;
    }
    void run(Pose &p) {
        float w = phase * 2 * PI, s = sin(w), c = cos(w);
        p.hip = V3(-18 - s * 4, 0, 29 + c * 4); p.chest = V3(12 + s * 4, 0, 30 - c * 3); p.head = V3(27 + s * 3, 0, 50 - c * 2.5f);
        p.lift = max(0, s) * 7;
        p.fl = V3(14 + s * 20, 6, 5 + max(0, c) * 9); p.fr = V3(14 + sin(w - 0.5f) * 20, -6, 5 + max(0, cos(w - 0.5f)) * 9);
        p.hl = V3(-17 - s * 19, 6.5f, 5 + max(0, -c) * 7); p.hr = V3(-17 - sin(w - 0.4f) * 19, -6.5f, 5 + max(0, -cos(w - 0.4f)) * 7);
        p.squash = s * 0.05f; p.tailUp = 0.6f + c * 0.2f; p.tailCurl = 0.07f + s * 0.05f; p.tailWave = 0.16f; p.earBack = 0.35f; p.hipR = 13.5f; p.chestR = 12.5f;
    }
    void sit(Pose &p) {
        float b = sin(time * 2.1f);
        p.hip = V3(-8, 0, 17); p.chest = V3(4, 0, 38 + b * 0.5f); p.head = V3(9, 0, 63 + b * 0.8f); p.hipR = 18.5f + b * 0.2f; p.chestR = 14.5f;
        p.fl = V3(12, 5, 5); p.fr = V3(12, -5, 5); p.hl = V3(5, 11, 5); p.hr = V3(5, -11, 5);
        p.tailBase = V3(-13, 0, -10); p.tailUp = -0.1f; p.tailCurl = 0.07f + max(0, sin(time * 1.3f)) * 0.09f;
        p.tailSide = 0.85f + sin(time * 0.9f) * 0.12f; p.tailSideCurl = 0.25f + sin(time * 0.9f - 0.8f) * 0.07f; p.tailWave = 0;
    }
    void loaf(Pose &p) {
        float b = sin(time * 1.6f);
        p.hip = V3(-12, 0, 15 + b * 0.5f); p.chest = V3(6, 0, 14); p.head = V3(17, 3, 20 + b * 0.5f); p.hipR = 16 + b * 0.5f; p.chestR = 14;
        p.fl = V3(14, 7, 5); p.fr = V3(14, -7, 5); p.hl = V3(-6, 11, 5); p.hr = V3(-6, -11, 5);
        p.headPitch = 0.1f; p.headRoll = 0.13f; p.tailBase = V3(-13, 0, -9); p.tailUp = 0; p.tailCurl = 0; p.tailSide = 1; p.tailSideCurl = 0.42f; p.tailWave = 0;
    }
    void bow(Pose &p) {
        p.hip = V3(-14, 0, 37); p.chest = V3(15, 0, 19); p.head = V3(24, 0, 34); p.headPitch = 0.2f;
        p.fl = V3(35, 6, 5); p.fr = V3(35, -6, 5); p.tailUp = 1.2f; p.tailCurl = 0.1f;
    }
};

}
