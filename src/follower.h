// Decides what the cat does and where it stands. The position is the cat's feet, y points up.
#pragma once
#include "rig.h"
#include <optional>

namespace cat {

struct P2 { double x = 0, y = 0; };

/// One frame of mouse state. The live app reads it from X11; the self-test feeds a script.
struct MouseSample {
    P2 p;
    bool left = false, right = false, other = false;            // currently held
    int leftClicks = 0, rightClicks = 0, otherClicks = 0;       // new presses since last frame
    double scroll = 0;
    std::optional<float> volume;                                // set when the volume just changed
    bool busy = false, small = false, typed = false;
};

class Follower {
public:
    Animator anim;
    P2 pos{400, 400};
    double size = 1;                        // points per rig unit
    bool allowSleep = true;
    Plaything toy = Plaything::none;        // what it plays with when nothing happens
    double calm = 0;                        // time without mouse and keyboard
    double shrink = 1, idle = 0, gap = 0;
    std::optional<Act> cue;                 // set for the one frame where a move with a sound begins

    void step(double dt, const MouseSample &m)
    {
        clock += dt; cooldown -= dt; cue.reset();
        auto from = last.value_or(m.p); last = m.p;
        double dx = m.p.x - from.x, moved = hypot(dx, m.p.y - from.y), wasIdle = idle;
        if (moved > 0.5 || m.leftClicks + m.rightClicks + m.otherClicks > 0 || m.scroll != 0) idle = 0; else idle += dt;
        if (idle < wasIdle) nextStretch = random(12, 17);
        if (idle == 0 || m.typed) { if (calm > 0) { playFrom = random(11, 14); playFor = random(14, 20); } calm = 0; } else calm += dt;
        shrink += ((m.small ? 0.62 : 1) - shrink) * (1 - std::exp(-12 * dt));
        double k = size * shrink; auto act = anim.act;

        // Shake: several quick left-right reversals. Speed tells petting from shaking.
        if (dx != 0)
        {
            if (dx * dirX < 0)
            {
                if (std::fabs(runX) > 14 && clock - runStart < 0.6) reversals.push_back({clock, std::fabs(runX) / std::max<double>(0.01, clock - runStart)});
                runX = 0; runStart = clock;
            }
            if (runX == 0) runStart = clock - dt;
            runX += dx; dirX = dx;
        }
        std::erase_if(reversals, [&](auto &r) { return clock - r.at > 1.3; });
        std::optional<Act> shake;
        if (reversals.size() >= 5 && cooldown <= 0 && !m.left) { shake = averageSpeed() > 1100 ? Act::fall : Act::purr; reversals.clear(); cooldown = 3; }

        // Where to look and stand: paws just behind the pointer.
        P2 to = P2(m.p.x - pos.x, m.p.y - pos.y); double dist = hypot(to.x, to.y);
        auto tail = trail.value_or(m.p); double px = m.p.x - tail.x, py = m.p.y - tail.y, leash = hypot(px, py), reachLeash = 12 * k;
        trail = tail;
        if (leash > reachLeash)
        {
            trail = P2(m.p.x - px / leash * reachLeash, m.p.y - py / leash * reachLeash);
            wanted = (float)std::atan2(py / 0.62, px);
        }
        // Settle facing the viewer, so the body never hides what the pointer is on for long.
        else if (idle > 0.35 && !m.left && act != Act::fall && act != Act::purr) wanted = cos(wanted) <= 0 ? -2.35f : -0.8f;
        bool locked = (act == Act::fall || act == Act::purr) && !anim.finished();
        if (!locked)
        {
            float turn = wrapAngle(wanted - anim.heading);
            // Turn around through the front, so the face stays in view.
            if (abs(turn) > 2.2f && sin(wanted) < 0.4f && sin(anim.heading + turn / 2) > 0.1f) turn -= turn > 0 ? 2 * PI : -2 * PI;
            float maxTurn = (float)dt * 15, now = clamp(turn * (float)(1 - std::exp(-18 * dt)), -maxTurn, maxTurn);
            anim.heading = wrapAngle(anim.heading + now);
            anim.turnRate += (now / (float)dt - anim.turnRate) * (float)(1 - std::exp(-20 * dt));
        }
        else anim.turnRate = 0;
        auto g = projectGround(cos(anim.heading) * 33, sin(anim.heading) * 33);
        double ex = m.p.x - g.x * k - pos.x, ey = m.p.y - (g.y * k - 1) - pos.y, err = hypot(ex, ey), speed = 0;
        gap = dist;
        // Busy spinning or purring: stay put, but glide along if the pointer leaves.
        double pullIn = locked ? std::max<double>(0, 1 - 90 / std::max<double>(err, 1)) : 1;
        if (pullIn > 0)
        {
            double f = (1 - std::exp(-(m.left ? 22.0 : 11.0) * dt)) * pullIn;
            pos.x += ex * f; pos.y += ey * f; speed = err * f / dt;
        }
        double unit = speed / k;        // rig units per second
        double push = (unit - velocity) * (1 - std::exp(-9 * dt)); velocity += push;
        anim.push = clamp((float)(push / dt) / 2200, -1, 1);

        // Pick the move, most urgent first.
        anim.held = m.left || m.right || m.other;
        if (m.leftClicks > 0) downAt = m.p;
        if (!m.left) { downAt.reset(); dragging = false; } else if (downAt && hypot(m.p.x - downAt->x, m.p.y - downAt->y) > 6) dragging = true;
        scrollIdle = m.scroll != 0 ? 0 : scrollIdle + dt;
        bool moving = unit > 26 || err > 9 * k;
        auto Hit = [&](Act a) { anim.play(a, true); cue = a; };
        if (shake)
        {
            if (*shake == Act::fall) { anim.heading = cos(anim.heading) <= 0 ? -2.75f : -0.4f; wanted = anim.heading; }
            Hit(*shake);
        }
        else if (m.leftClicks > 0) Hit(Act::leftPaw);
        else if (m.rightClicks > 0) Hit(Act::rightPaw);
        else if (m.otherClicks > 0) Hit(Act::bothPaws);
        else if (dragging) anim.play(Act::drag);
        else if (m.volume)
        {
            anim.loudness = *m.volume; bool again = act == Act::meow; Hit(Act::meow);
            if (again) anim.step(0.13f);        // already talking: skip the pop-in
        }
        else if (duration(act) > 0 && !anim.finished() && !(moving && (act == Act::stretch || act == Act::wake) && dist > 70 * k)) { }
        else if (scrollIdle < 0.32 && (std::fabs(m.scroll) > 0 || act == Act::roll)) { if (act != Act::roll) cue = Act::roll; anim.play(Act::roll); }
        else if (moving)
        {
            if (act == Act::sleep && anim.t > 3 && dist < 90 * k) anim.play(Act::wake);
            else anim.play(unit > (act == Act::run ? 190 : 260) ? Act::run : Act::walk);
        }
        else if (m.busy) anim.play(Act::loading);
        else if (act == Act::sleep && idle < 0.1) anim.play(Act::wake);
        else if (idle > (toy == Plaything::none ? 40 : 80) && allowSleep) anim.play(Act::sleep);
        else if (toy != Plaything::none && calm > playFrom)
        {
            anim.toys = toy;
            if (calm < playFrom + playFor) anim.play(Act::play); else { playFrom = calm + random(8, 14); playFor = random(14, 20); anim.play(Act::sit); }
        }
        else if (idle > 6) { if (idle > nextStretch) { nextStretch = idle + random(14, 24); anim.play(Act::stretch, true); } else anim.play(Act::sit); }
        else anim.play(Act::idle);

        anim.gait = anim.act == Act::run ? (float)std::min<double>(3.4, std::max<double>(2, unit / 120)) : (float)std::min<double>(2.6, std::max<double>(1.1, unit / 55));
        if (m.scroll != 0) anim.rollSpeed = clamp((float)std::fabs(m.scroll) * 1.1f + 4, 4, 16) * (m.scroll > 0 ? -1 : 1);
        anim.step((float)dt);
    }
    void jump(P2 p) { pos = p; last = p; trail.reset(); }

private:
    struct Turn { double at, speed; };
    double playFrom = 12, playFor = 15;
    std::optional<P2> last, trail, downAt;  // trail: dragged behind the pointer like a leash, so the cat faces where it is going
    double velocity = 0, scrollIdle = 9, dirX = 0, runX = 0, runStart = 0, clock = 0, cooldown = 0, nextStretch = 14;
    float wanted = -2.3f; bool dragging = false;
    std::vector<Turn> reversals;
    double averageSpeed() const { double n = 0; for (auto &r : reversals) n += r.speed; return n / reversals.size(); }
};

}
