// Deterministic math and RNG. Only IEEE-exact operations (+ - * / sqrt floor) are used,
// so with -ffp-contract=off results match across x86-64 and arm64.
#pragma once
#include <cmath>
#include <cstdint>

namespace ievo {

constexpr float kPi = 3.14159265358979f;
constexpr float kTau = 6.28318530717959f;

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float wrapAngle(float a) { return a - kTau * std::floor((a + kPi) / kTau); }

inline float dsin(float x) {
    x = wrapAngle(x);
    if (x > kPi * 0.5f) x = kPi - x;
    if (x < -kPi * 0.5f) x = -kPi - x;
    float x2 = x * x;
    return x * (1.0f + x2 * (-0.16666667f + x2 * (0.0083333310f + x2 * (-0.00019840874f + x2 * 2.7525562e-6f))));
}
inline float dcos(float x) { return dsin(x + kPi * 0.5f); }

inline float datan2(float y, float x) {
    float ax = std::fabs(x), ay = std::fabs(y);
    float mx = ax > ay ? ax : ay;
    if (mx == 0.0f) return 0.0f;
    float a = (ax > ay ? ay : ax) / mx;
    float s = a * a;
    float r = ((-0.0464964749f * s + 0.15931422f) * s - 0.327622764f) * s * a + a;
    if (ay > ax) r = kPi * 0.5f - r;
    if (x < 0) r = kPi - r;
    return y < 0 ? -r : r;
}

inline float dtanh(float x) {
    x = clampf(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

struct Vec2 {
    float x = 0, y = 0;
    Vec2() = default;
    Vec2(float X, float Y) : x(X), y(Y) {}
    Vec2 operator+(Vec2 o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(Vec2 o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    Vec2& operator+=(Vec2 o) { x += o.x; y += o.y; return *this; }
    Vec2& operator-=(Vec2 o) { x -= o.x; y -= o.y; return *this; }
};
inline float dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
inline float cross(Vec2 a, Vec2 b) { return a.x * b.y - a.y * b.x; }
inline float len(Vec2 a) { return std::sqrt(dot(a, a)); }
inline Vec2 perp(Vec2 a) { return {-a.y, a.x}; }

// splitmix64: tiny, fast, fully specified.
struct Rng {
    uint64_t s = 1;
    uint64_t next() {
        uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    float uni() { return (float)(next() >> 40) * (1.0f / 16777216.0f); }
    float range(float a, float b) { return a + (b - a) * uni(); }
    int below(int n) { return n <= 0 ? 0 : (int)(next() % (uint64_t)n); }
    bool chance(float p) { return uni() < p; }
    float gauss() { return (uni() + uni() + uni() + uni() - 2.0f) * 1.7320508f; }
};

inline uint32_t mixHash(uint32_t a, uint32_t b, uint32_t c) {
    Rng r{((uint64_t)a << 32) ^ ((uint64_t)b << 11) ^ c};
    return (uint32_t)r.next();
}

}  // namespace ievo
