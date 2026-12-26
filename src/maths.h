// Small vectors and helpers shared by the animation, the rig and the drawing.
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>

namespace cat {

struct V2 { float x = 0, y = 0; };
struct V3 {
    float x = 0, y = 0, z = 0;
    V3() = default;
    V3(float x, float y, float z) : x(x), y(y), z(z) {}
    float length() const { return std::sqrt(x * x + y * y + z * z); }
    V3 unit() const { float k = 1 / length(); return {x * k, y * k, z * k}; }
    V3 &operator+=(V3 b) { x += b.x; y += b.y; z += b.z; return *this; }
};
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline V3 mix(V3 a, V3 b, float t) { return a + (b - a) * t; }
struct V4 {
    float x = 0, y = 0, z = 0, w = 0;
    V4() = default;
    V4(float x, float y, float z, float w) : x(x), y(y), z(z), w(w) {}
    V4(V3 v, float w) : x(v.x), y(v.y), z(v.z), w(w) {}
};

constexpr float PI = 3.14159265f;
inline float sin(float a) { return std::sin(a); }
inline float cos(float a) { return std::cos(a); }
inline float abs(float a) { return std::fabs(a); }
inline float max(float a, float b) { return a > b ? a : b; }
inline float min(float a, float b) { return a < b ? a : b; }
inline float clamp(float x, float a, float b) { return max(a, min(b, x)); }
inline float clamp01(float x) { return clamp(x, 0, 1); }
inline float smooth(float x) { float t = clamp01(x); return t * t * (3 - 2 * t); }
inline float frac(float x) { return x - std::floor(x); }
inline float mod(float a, float b) { return a - b * std::trunc(a / b); }
inline float wrapAngle(float a) { float x = mod(a, 2 * PI); if (x > PI) x -= 2 * PI; if (x < -PI) x += 2 * PI; return x; }
inline double hypot(double a, double b) { return std::sqrt(a * a + b * b); }
inline double random(double a, double b) { static std::mt19937 r(std::chrono::steady_clock::now().time_since_epoch().count()); return std::uniform_real_distribution<double>(a, b)(r); }

}
