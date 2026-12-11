#include "core/TransitionKernels.h"

#include "core/EffectHelpers.h"
#include "core/ImageOps.h"

#include <algorithm>
#include <cmath>

namespace tfx {
namespace {

constexpr float kPi = 3.14159265358979f;

// ---- Small GLSL-like vector maths, so the C++ kernel reads like the shader ----

struct V2 {
    float x = 0, y = 0;
};
inline V2 operator+(V2 a, V2 b) { return {a.x + b.x, a.y + b.y}; }
inline V2 operator-(V2 a, V2 b) { return {a.x - b.x, a.y - b.y}; }
inline V2 operator*(V2 a, float s) { return {a.x * s, a.y * s}; }
inline V2 operator/(V2 a, float s) { return {a.x / s, a.y / s}; }
inline float dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
inline float length(V2 a) { return std::sqrt(dot(a, a)); }

struct V3 {
    float x = 0, y = 0, z = 0;
};
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

struct V4 {
    float r = 0, g = 0, b = 0, a = 0;
};
inline V4 operator+(V4 x, V4 y) { return {x.r + y.r, x.g + y.g, x.b + y.b, x.a + y.a}; }
inline V4 operator*(V4 x, float s) { return {x.r * s, x.g * s, x.b * s, x.a * s}; }
inline V4 mix(V4 x, V4 y, float t) { return x * (1.0f - t) + y * t; }
inline V4 shadeRgb(V4 c, float s) { return {c.r * s, c.g * s, c.b * s, c.a}; }

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float sgn(float v) { return v > 0 ? 1.0f : (v < 0 ? -1.0f : 0.0f); }
inline float glslMod(float x, float y) { return x - y * std::floor(x / y); }
inline float ss(float e0, float e1, float x) { return imageops::smoothstep(e0, e1, x); }
inline float ease(float t)
{
    t = clampf(t, 0, 1);
    return t * t * (3.0f - 2.0f * t);
}
using imageops::wipeMask;

using fx::hash01;

float valueNoise(V2 q)
{
    const float ix = std::floor(q.x), iy = std::floor(q.y);
    const float fx = q.x - ix, fy = q.y - iy;
    const float ux = fx * fx * (3.0f - 2.0f * fx), uy = fy * fy * (3.0f - 2.0f * fy);
    const uint32_t x = uint32_t(ix), y = uint32_t(iy);
    const float a = hash01(x, y, 9u), b = hash01(x + 1u, y, 9u), c = hash01(x, y + 1u, 9u), d = hash01(x + 1u, y + 1u, 9u);
    const float top = a + (b - a) * ux, bottom = c + (d - c) * ux;
    return top + (bottom - top) * uy;
}

float fbm(V2 q)
{
    float s = 0, amp = 0.5f, norm = 0;
    for (int i = 0; i < 4; ++i) {
        s += amp * valueNoise(q);
        norm += amp;
        q = q * 2.0f + V2{17.3f, 9.1f};
        amp *= 0.5f;
    }
    return s / norm;
}

// Signed distances of unit shapes (y up), after Inigo Quilez.
float sdStar5(V2 p, float r, float rf)
{
    const V2 k1{0.809016994375f, -0.587785252292f};
    const V2 k2{-k1.x, k1.y};
    p.x = std::abs(p.x);
    p = p - k1 * (2.0f * std::max(dot(k1, p), 0.0f));
    p = p - k2 * (2.0f * std::max(dot(k2, p), 0.0f));
    p.x = std::abs(p.x);
    p.y -= r;
    const V2 ba = V2{-k1.y, k1.x} * rf - V2{0, 1};
    const float h = clampf(dot(p, ba) / dot(ba, ba), 0.0f, r);
    return length(p - ba * h) * sgn(p.y * ba.x - p.x * ba.y);
}

float sdHeart(V2 p)
{
    p.x = std::abs(p.x);
    if (p.y + p.x > 1.0f) {
        const V2 d = p - V2{0.25f, 0.75f};
        return std::sqrt(dot(d, d)) - std::sqrt(2.0f) / 4.0f;
    }
    const V2 d1 = p - V2{0, 1};
    const float m = 0.5f * std::max(p.x + p.y, 0.0f);
    const V2 d2 = p - V2{m, m};
    return std::sqrt(std::min(dot(d1, d1), dot(d2, d2))) * sgn(p.x - p.y);
}

float sdHexagon(V2 p, float r)
{
    const float kx = -0.866025404f, ky = 0.5f, kz = 0.577350269f;
    p = {std::abs(p.x), std::abs(p.y)};
    const float t = 2.0f * std::min(kx * p.x + ky * p.y, 0.0f);
    p = p - V2{kx * t, ky * t};
    p = p - V2{clampf(p.x, -kz * r, kz * r), r};
    return length(p) * sgn(p.y);
}

float sdTriangle(V2 p, float r)
{
    const float k = std::sqrt(3.0f);
    p.x = std::abs(p.x) - r;
    p.y = p.y + r / k;
    if (p.x + k * p.y > 0.0f)
        p = V2{p.x - k * p.y, -k * p.x - p.y} / 2.0f;
    p.x -= clampf(p.x, -2.0f * r, 0.0f);
    return -length(p) * sgn(p.y);
}

float sdCross(V2 p, V2 b)
{
    p = {std::abs(p.x), std::abs(p.y)};
    if (p.y > p.x)
        p = {p.y, p.x};
    const V2 q = p - b;
    const float k = std::max(q.y, q.x);
    const V2 w = k > 0.0f ? q : V2{b.y - p.x, -k};
    return sgn(k) * length(V2{std::max(w.x, 0.0f), std::max(w.y, 0.0f)});
}

float sdShape(int shape, V2 p)
{
    switch (shape) {
    case 0: return sdStar5(p, 1.0f, 0.5f);
    case 1: return sdHeart(p + V2{0, 0.5f});
    case 2: return sdHexagon(p, 1.0f);
    case 3: return sdTriangle(p, 1.0f);
    default: return sdCross(p, V2{1.0f, 0.33f});
    }
}
// Radius of the largest circle inside each unit shape (a little under), for growing it past the frame.
constexpr float kShapeInRadius[] = {0.45f, 0.33f, 0.95f, 0.55f, 0.31f};

// Bilinear sample at pixel position p (pixel centres at +0.5), transparent outside.
struct Sampler {
    const QImage* img = nullptr;
    int w = 0, h = 0;

    V4 operator()(V2 p) const
    {
        if (!img || p.x < 0 || p.y < 0 || p.x > float(w) || p.y > float(h))
            return {};
        const float fx = p.x - 0.5f, fy = p.y - 0.5f;
        const float flx = std::floor(fx), fly = std::floor(fy);
        const float tx = fx - flx, ty = fy - fly;
        const int x0 = std::clamp(int(flx), 0, w - 1), x1 = std::clamp(int(flx) + 1, 0, w - 1);
        const int y0 = std::clamp(int(fly), 0, h - 1), y1 = std::clamp(int(fly) + 1, 0, h - 1);
        const auto* r0 = reinterpret_cast<const uint32_t*>(img->constScanLine(y0));
        const auto* r1 = reinterpret_cast<const uint32_t*>(img->constScanLine(y1));
        auto unpack = [](uint32_t c) {
            return V4{float((c >> 16) & 0xff), float((c >> 8) & 0xff), float(c & 0xff), float(c >> 24)} * (1.0f / 255.0f);
        };
        const V4 top = mix(unpack(r0[x0]), unpack(r0[x1]), tx);
        const V4 bottom = mix(unpack(r1[x0]), unpack(r1[x1]), tx);
        return mix(top, bottom, ty);
    }
};

// Distortions fold positions past the edge back into the frame (mirrored)
// rather than showing nothing there.
inline float mirror1(float x, float L)
{
    const float m = glslMod(x, 2.0f * L);
    return m <= L ? m : 2.0f * L - m;
}
inline V2 mirrorPos(V2 q, float w, float h) { return {mirror1(q.x, w), mirror1(q.y, h)}; }

// One face of the card / cube: where the ray to screen point l meets it.
struct FaceHit {
    bool hit = false;
    float lambda = 0;
    float s = 0, t = 0;
    bool front = false;
};

FaceHit hitFace(V2 l, float D, V3 P, V3 U, V3 N, float halfW, float halfH, bool twoSided)
{
    FaceHit f;
    const V3 dir{l.x, l.y, D}, cam{0, 0, -D};
    const float dn = dot(dir, N);
    if (std::abs(dn) < 1e-6f || (!twoSided && dn >= 0))
        return f;
    f.lambda = dot(P - cam, N) / dn;
    const V3 q = cam + dir * f.lambda;
    f.s = dot(q - P, U);
    f.t = q.y - P.y;
    f.front = dn < 0;
    f.hit = f.lambda > 0 && std::abs(f.s) <= halfW && std::abs(f.t) <= halfH;
    return f;
}

V4 shade(const Uniforms& u, V2 px, const Sampler& A, const Sampler& B)
{
    const float p = u.p;
    switch (u.mode) {
    case 0: { // Glitch: bands torn sideways, RGB split, blocks flicker over
        const float I = u.a[0], bandH = u.h / u.a[1];
        const uint32_t st = uint32_t(u.a[2]);
        const uint32_t by = uint32_t(std::floor(px.y / bandH));
        V2 s = px;
        if (hash01(by, st, 1u) < I * 0.7f)
            s.x += (hash01(by, st, 2u) - 0.5f) * u.w * 0.3f * I;
        const uint32_t bx = uint32_t(std::floor(px.x / (bandH * 2.0f)));
        const Sampler& src = hash01(bx, by, st + 7u) < p ? B : A;
        const float sp = I * u.w * 0.015f;
        const V4 cr = src(V2{s.x + sp, s.y}), cg = src(s), cb = src(V2{s.x - sp, s.y});
        V4 o{cr.r, cg.g, cb.b, std::max(std::max(cr.a, cg.a), cb.a)};
        if (hash01(by, st, 3u) < I * 0.3f)
            o = shadeRgb(o, 0.6f);
        return o;
    }
    case 1: { // Ripple: rings spread out from the centre
        const V2 c{u.a[0], u.a[1]};
        const V2 d = px - c;
        const float r = length(d);
        const float off = u.a[3] * std::sin(2.0f * kPi * (r / u.a[2] - p * 3.0f));
        const V2 s = mirrorPos(r > 0.001f ? c + d * ((r + off) / r) : px, u.w, u.h);
        const float m = wipeMask(r / u.b[0], p, u.b[1]);
        return mix(m < 1 ? A(s) : V4{}, m > 0 ? B(s) : V4{}, m);
    }
    case 2: { // Swirl
        const V2 c{u.a[0], u.a[1]};
        const V2 d = px - c;
        const float r = length(d);
        V2 s = px;
        if (r < u.a[2]) {
            const float f = 1.0f - r / u.a[2], an = u.a[3] * f * f;
            const float cs = std::cos(an), sn = std::sin(an);
            s = mirrorPos(c + V2{d.x * cs - d.y * sn, d.x * sn + d.y * cs}, u.w, u.h);
        }
        const float t = u.b[0];
        return mix(t < 1 ? A(s) : V4{}, t > 0 ? B(s) : V4{}, t);
    }
    case 3:   // Card Flip
    case 4: { // Cube Spin
        const float W = u.a[0], H = u.a[1], D = u.a[2], ang = u.a[3];
        const bool hor = u.b[0] > 0.5f;
        const float sg = u.b[1], push = u.b[2];
        V2 l = hor ? V2{px.x - u.w / 2, px.y - u.h / 2} : V2{px.y - u.h / 2, px.x - u.w / 2};
        l.x *= sg;
        const float cs = std::cos(ang), sn = std::sin(ang);
        FaceHit best;
        bool onB = false;
        float light = 1;
        if (u.mode == 3) {
            const V3 N{-sn, 0, -cs};
            best = hitFace(l, D, V3{0, 0, push}, V3{cs, 0, -sn}, N, W / 2, H / 2, true);
            onB = !best.front;
            if (onB)
                best.s = -best.s;
            light = 0.55f + 0.45f * std::abs(N.z);
        } else {
            const V3 O{0, 0, W / 2 + push};
            const V3 na{-sn, 0, -cs}, nb{cs, 0, -sn};
            const FaceHit fa = hitFace(l, D, O + na * (W / 2), V3{cs, 0, -sn}, na, W / 2, H / 2, false);
            const FaceHit fb = hitFace(l, D, O + nb * (W / 2), V3{sn, 0, cs}, nb, W / 2, H / 2, false);
            if (fa.hit && (!fb.hit || fa.lambda <= fb.lambda)) {
                best = fa;
                light = 0.55f + 0.45f * cs;
            } else if (fb.hit) {
                best = fb;
                onB = true;
                light = 0.55f + 0.45f * sn;
            }
        }
        if (!best.hit)
            return {};
        const V2 img = hor ? V2{best.s * sg + u.w / 2, best.t + u.h / 2} : V2{best.t + u.w / 2, best.s * sg + u.h / 2};
        return shadeRgb(onB ? B(img) : A(img), light);
    }
    case 5: { // Film Burn
        const float soft = u.a[1];
        const float s = ss(0.2f, 0.8f, fbm(px / u.a[0]));
        const float m = wipeMask(s, p, soft);
        const float ch = clampf((p * (1.0f + soft * 3.0f) - s) / (soft * 3.0f), 0, 1);
        const V4 a = m < 1 ? shadeRgb(A(px), 1.0f - 0.85f * ch) : V4{};
        V4 o = mix(a, m > 0 ? B(px) : V4{}, m);
        const float dist = (s - (p * (1.0f + soft) - soft * 0.5f)) / (soft * 1.5f + 0.02f);
        const float g = std::exp(-dist * dist) * clampf(std::min(p, 1.0f - p) * 12.0f, 0, 1), k = g * g;
        o.r += (u.color[0] + (u.color2[0] - u.color[0]) * k) * g * 1.2f;
        o.g += (u.color[1] + (u.color2[1] - u.color[1]) * k) * g * 1.2f;
        o.b += (u.color[2] + (u.color2[2] - u.color[2]) * k) * g * 1.2f;
        o.a = std::max(o.a, g);
        return o;
    }
    case 6: { // Luma Fade: the brightest parts go first
        const V4 a = A(px);
        float l = a.r * 0.299f + a.g * 0.587f + a.b * 0.114f;
        if (u.a[0] > 0.5f)
            l = 1.0f - l;
        const float m = wipeMask(l, p, u.a[1]);
        return mix(a, m > 0 ? B(px) : V4{}, m);
    }
    case 7: { // Shape Reveal
        const float k = u.a[2];
        if (k < 1e-3f)
            return A(px);
        const V2 c{u.a[0], u.a[1]};
        V2 q = px - c;
        q = V2{u.b[1] * q.x + u.b[2] * q.y, -(-u.b[2] * q.x + u.b[1] * q.y)};
        const float d = k * sdShape(int(u.b[0] + 0.5f), q / k);
        const float m = clampf(0.5f - d / u.a[3], 0, 1);
        V4 o = mix(m < 1 ? A(px) : V4{}, m > 0 ? B(px) : V4{}, m);
        if (u.b[3] > 0) {
            const float ring = clampf(std::min(d + 0.5f, u.b[3] - d + 0.5f), 0, 1);
            o = mix(o, V4{u.color[0], u.color[1], u.color[2], 1}, ring);
        }
        return o;
    }
    case 8: { // Mosaic
        const float block = u.a[0], t = u.a[1];
        V2 s{(std::floor(px.x / block) + 0.5f) * block, (std::floor(px.y / block) + 0.5f) * block};
        s = {clampf(s.x, 0.5f, u.w - 0.5f), clampf(s.y, 0.5f, u.h - 0.5f)};
        return mix(t < 1 ? A(s) : V4{}, t > 0 ? B(s) : V4{}, t);
    }
    case 9: { // Zoom Blur
        const V2 c{u.a[0], u.a[1]};
        const float bl = u.a[2], t = u.a[3];
        V4 acc;
        for (int i = 0; i < 12; ++i) {
            const float f = 1.0f - bl * 0.25f * float(i) / 11.0f;
            const V2 q = (px - c) * f;
            acc = acc + mix(t < 1 ? A(c + q / u.b[0]) : V4{}, t > 0 ? B(c + q / u.b[1]) : V4{}, t);
        }
        return acc * (1.0f / 12.0f);
    }
    case 10: { // Tiles
        const float cols = u.a[0], rows = u.a[1];
        const V2 cell{u.w / cols, u.h / rows};
        const V2 g{std::min(std::floor(px.x / cell.x), cols - 1), std::min(std::floor(px.y / cell.y), rows - 1)};
        const V2 uv{(px.x - (g.x + 0.5f) * cell.x) / (cell.x * 0.5f), (px.y - (g.y + 0.5f) * cell.y) / (cell.y * 0.5f)};
        const int order = int(u.a[2] + 0.5f);
        float d;
        if (order == 0)
            d = ((cols > 1 ? g.x / (cols - 1) : 0.0f) + (rows > 1 ? g.y / (rows - 1) : 0.0f)) / 2.0f;
        else if (order == 1)
            d = hash01(uint32_t(g.x), uint32_t(g.y), 5u);
        else if (order == 2)
            d = std::min(length(V2{(g.x + 0.5f) / cols - 0.5f, (g.y + 0.5f) / rows - 0.5f}) / 0.70711f, 1.0f);
        else
            d = cols > 1 ? g.x / (cols - 1) : 0.0f;
        const float e = ease((p - d * 0.6f) / 0.4f);
        const float m = wipeMask(std::max(std::abs(uv.x), std::abs(uv.y)), e, u.a[3]);
        return mix(m < 1 ? A(px) : V4{}, m > 0 ? B(px) : V4{}, m);
    }
    case 11: { // Light Leak
        const float t = u.b[0];
        V4 o = mix(t < 1 ? A(px) : V4{}, t > 0 ? B(px) : V4{}, t);
        const V2 c{u.a[0], u.a[1]};
        const float R = u.a[2], f = u.a[3];
        const V2 d1 = (px - c) / R;
        const V2 d2 = (px - c - V2{R * 0.8f, R * 0.35f}) / (R * 0.7f);
        const float i1 = f * std::exp(-dot(d1, d1)), i2 = f * std::exp(-dot(d2, d2)) * 0.8f;
        const float lr = clampf(u.color[0] * i1 + u.color2[0] * i2, 0, 1);
        const float lg = clampf(u.color[1] * i1 + u.color2[1] * i2, 0, 1);
        const float lb = clampf(u.color[2] * i1 + u.color2[2] * i2, 0, 1);
        const float ex = 1.0f + 0.5f * f;
        o = V4{o.r * ex, o.g * ex, o.b * ex, o.a};
        o.a = std::max(o.a, std::min(1.0f, std::max(i1, i2)));
        return V4{o.r + lr * (1.0f - o.r), o.g + lg * (1.0f - o.g), o.b + lb * (1.0f - o.b), o.a};
    }
    case 12: { // Flash
        const float f = u.a[0];
        const V4 base = u.a[1] > 0.5f ? B(px) : A(px);
        const float a = base.a + (1.0f - base.a) * f;
        const float k = 1.0f + 2.0f * f;
        return V4{base.r * k + u.color[0] * f, base.g * k + u.color[1] * f, base.b * k + u.color[2] * f, a};
    }
    case 13: { // Wave Wipe
        const bool vert = u.a[0] > 0.5f;
        float along = vert ? px.y / u.h : px.x / u.w;
        if (u.a[1] < 0)
            along = 1.0f - along;
        const float perp = vert ? px.x / u.w : px.y / u.h;
        const float amp = u.a[3];
        float s = along + amp * std::sin(2.0f * kPi * (perp * u.a[2] + p * 1.5f));
        s = (s + amp) / (1.0f + 2.0f * amp);
        const float m = wipeMask(s, p, u.b[0]);
        return mix(m < 1 ? A(px) : V4{}, m > 0 ? B(px) : V4{}, m);
    }
    case 14: { // Slices
        const float n = u.a[0];
        const bool vert = u.a[1] > 0.5f;
        const float along = vert ? px.y : px.x, perp = vert ? px.x : px.y;
        const float L = vert ? u.h : u.w, Lp = vert ? u.w : u.h;
        const float k = std::min(std::floor(perp / (Lp / n)), n - 1);
        const float d = n > 1 ? k / (n - 1) * 0.4f : 0.0f;
        const float e = ease((p - d) / 0.6f);
        const float off = (1.0f - e) * L * (glslMod(k, 2.0f) < 0.5f ? -1.0f : 1.0f);
        const float sa = along - off;
        if (sa >= 0 && sa <= L)
            return B(vert ? V2{px.x, sa} : V2{sa, px.y});
        return A(px);
    }
    case 16: { // Checkerboard: half the squares grow in, then the other half
        const float cell = u.a[0];
        const float gx = std::floor(px.x / cell), gy = std::floor(px.y / cell);
        const V2 uv{(px.x - (gx + 0.5f) * cell) / (cell * 0.5f), (px.y - (gy + 0.5f) * cell) / (cell * 0.5f)};
        const float local = glslMod(gx + gy, 2.0f) < 0.5f ? p * 2.0f : p * 2.0f - 1.0f;
        const float m = wipeMask(std::max(std::abs(uv.x), std::abs(uv.y)), clampf(local, 0, 1), u.a[1]);
        return mix(m < 1 ? A(px) : V4{}, m > 0 ? B(px) : V4{}, m);
    }
    case 17:   // Spiral Wipe
    case 18:   // Fan Blades
    case 26: { // Sunburst
        const V2 d = px - V2{u.a[0], u.a[1]};
        const float an = (std::atan2(d.y, d.x) + kPi) / (2.0f * kPi), r = clampf(length(d) / u.b[0], 0, 1);
        float s;
        if (u.mode == 17)
            s = (r * u.a[2] + an) / (u.a[2] + 1.0f);
        else if (u.mode == 18)
            s = an * u.a[2] - std::floor(an * u.a[2]);
        else
            s = r * 0.7f + (glslMod(std::floor(an * u.a[2]), 2.0f) > 0.5f ? 0.3f : 0.0f);
        const float m = wipeMask(s, p, u.a[3]);
        return mix(m < 1 ? A(px) : V4{}, m > 0 ? B(px) : V4{}, m);
    }
    case 19: { // Chroma Split: the colours fly apart and come back together as the next picture
        const float d = u.a[0], t = u.a[1];
        const V2 qr = mirrorPos(px + V2{d, 0}, u.w, u.h), qg = mirrorPos(px + V2{0, d * 0.5f}, u.w, u.h), qb = mirrorPos(px - V2{d, 0}, u.w, u.h);
        const V4 r = mix(A(qr), B(qr), t), g = mix(A(qg), B(qg), t), b = mix(A(qb), B(qb), t);
        return V4{r.r, g.g, b.b, std::max(std::max(r.a, g.a), b.a)};
    }
    case 20: { // Melt: the picture drips down the frame column by column
        const float d = valueNoise(V2{px.x / u.a[0], 0.5f}) * u.a[1];
        const float e = ease(p * (1.0f + u.a[1]) - d);
        const float y = px.y - e * u.h;
        return y >= 0 ? A(V2{px.x, y}) : B(px);
    }
    case 21: { // Squeeze: squashed out of the frame as the next picture stretches in
        const bool vert = u.a[0] > 0.5f;
        const float e = ease(p), L = vert ? u.h : u.w, along = vert ? px.y : px.x, cut = (1.0f - e) * L;
        if (along < cut && e < 0.9999f) {
            const float s = along / (1.0f - e);
            return A(vert ? V2{px.x, s} : V2{s, px.y});
        }
        if (e <= 0.0001f)
            return A(px);
        const float s = (along - cut) / e;
        return B(vert ? V2{px.x, s} : V2{s, px.y});
    }
    case 22: { // Doors: the picture opens like two doors onto the next
        const float e = ease(p), th = e * kPi * 0.5f, c = std::cos(th), hw2 = u.w * 0.5f;
        const bool left = px.x < hw2;
        const float x = left ? px.x : u.w - px.x; // (from the door's hinge)
        if (x < c * hw2 && c > 0.0001f) {
            const float xa = x / c;
            const float k = 1.0f + std::sin(th) * 0.35f * (xa / hw2);
            const V2 q{left ? xa : u.w - xa, u.h * 0.5f + (px.y - u.h * 0.5f) / k};
            if (q.y >= 0 && q.y <= u.h)
                return shadeRgb(A(q), 0.55f + 0.45f * c);
        }
        const float z = 1.0f + 0.08f * (1.0f - e);
        return B(V2{u.w * 0.5f, u.h * 0.5f} + (px - V2{u.w * 0.5f, u.h * 0.5f}) / z);
    }
    case 23: { // Spin Zoom
        const V2 c{u.w * 0.5f, u.h * 0.5f};
        const V2 d = px - c;
        auto turn = [&](float an, float s) {
            const float cs = std::cos(an), sn = std::sin(an);
            return mirrorPos(c + V2{d.x * cs - d.y * sn, d.x * sn + d.y * cs} * s, u.w, u.h);
        };
        const V2 qa = turn(-u.a[0], 1.0f / u.a[1]), qb = turn(u.a[2], u.a[3]);
        const float t = u.b[0];
        return mix(t < 1 ? A(qa) : V4{}, t > 0 ? B(qb) : V4{}, t);
    }
    case 24: { // Liquid
        const V2 n = px / u.a[1] + V2{p * 3.0f, p * 2.0f};
        const V2 off = V2{fbm(n) - 0.5f, fbm(n + V2{31.0f, 17.0f}) - 0.5f} * (2.0f * u.a[0]);
        const V2 s = mirrorPos(px + off, u.w, u.h);
        const float t = u.a[2];
        return mix(t < 1 ? A(s) : V4{}, t > 0 ? B(s) : V4{}, t);
    }
    case 25: { // Diagonal Stripes: stripes at an angle wiping in alternate directions
        const float cs = u.a[0], sn = u.a[1];
        const float along = px.x * cs + px.y * sn - u.b[0], across = (-px.x * sn + px.y * cs - u.b[1]) / u.b[2];
        const float k = std::floor(along / u.a[2]);
        const float s = glslMod(k, 2.0f) < 0.5f ? across : 1.0f - across;
        const float m = wipeMask(clampf(s, 0, 1), p, u.a[3]);
        return mix(m < 1 ? A(px) : V4{}, m > 0 ? B(px) : V4{}, m);
    }
    case 27: { // Honeycomb: hexagons turn over, at random or from the middle
        const V2 q = px / u.a[0];
        const V2 sxy{1.0f, 1.7320508f};
        const V2 c1{std::floor(q.x / sxy.x) + 0.5f, std::floor(q.y / sxy.y) + 0.5f};
        const V2 c2{std::floor((q.x - 0.5f) / sxy.x) + 0.5f, std::floor((q.y - 1.0f) / sxy.y) + 0.5f};
        const V2 h1{q.x - c1.x * sxy.x, q.y - c1.y * sxy.y};
        const V2 h2{q.x - (c2.x + 0.5f) * sxy.x, q.y - (c2.y + 0.5f) * sxy.y};
        const bool first = dot(h1, h1) < dot(h2, h2);
        const V2 hh = first ? h1 : h2, id = first ? c1 : c2 + V2{0.5f, 0.5f};
        float d;
        if (u.a[1] > 0.5f) {
            const V2 cp = V2{id.x * sxy.x, id.y * sxy.y} * u.a[0] - V2{u.b[0], u.b[1]};
            d = std::min(length(cp) / u.b[2], 1.0f);
        } else {
            d = hash01(uint32_t(id.x * 2.0f + 1000.0f), uint32_t(id.y * 2.0f + 1000.0f), 13u);
        }
        const float e = ease((p - d * 0.6f) / 0.4f);
        const float m = wipeMask(clampf(length(hh) / 0.578f, 0, 1), e, u.a[2]);
        return mix(m < 1 ? A(px) : V4{}, m > 0 ? B(px) : V4{}, m);
    }
    case 28: { // Halftone Dots: dots of the next picture grow until they meet
        const float cell = u.a[0];
        const float gx = std::floor(px.x / cell), gy = std::floor(px.y / cell);
        const float dd = clampf((gx * cell / u.w + gy * cell / u.h) * 0.5f, 0, 1);
        const float e = ease((p - dd * 0.5f) / 0.5f);
        const float dist = length(px - V2{(gx + 0.5f) * cell, (gy + 0.5f) * cell});
        const float rad = e * 0.75f * cell;
        const float m = e >= 0.999f ? 1.0f : (rad <= 0.0f ? 0.0f : clampf(rad - dist + 0.5f, 0, 1));
        return mix(m < 1 ? A(px) : V4{}, m > 0 ? B(px) : V4{}, m);
    }
    case 29: { // Rain Bars: columns of the next picture fall in, each in its own time
        const float col = std::floor(px.x / (u.w / u.a[0]));
        const float d = hash01(uint32_t(col), 3u, 21u) * u.a[1];
        const float e = ease(p * (1.0f + u.a[1]) - d);
        return px.y <= e * u.h ? B(V2{px.x, px.y + (1.0f - e) * u.h}) : A(px);
    }
    case 30: { // Camera Shutter: a turning many-sided opening
        const float r = u.a[2];
        if (r < 1e-3f)
            return A(px);
        const V2 d = px - V2{u.a[0], u.a[1]};
        const float seg = 2.0f * kPi / u.b[0];
        const float an = glslMod(std::atan2(d.y, d.x) + u.b[1], seg);
        const float dist = std::cos(an - seg * 0.5f) * length(d) - r;
        const float m = clampf(0.5f - dist / u.a[3], 0, 1);
        V4 o = mix(m < 1 ? A(px) : V4{}, m > 0 ? B(px) : V4{}, m);
        const float ring = clampf(1.0f - std::abs(dist) / (u.b[2] + 0.001f), 0, 1) * u.b[3];
        return shadeRgb(o, 1.0f - 0.7f * ring);
    }
    case 31: { // Bulge Swap
        const V2 c{u.a[0], u.a[1]};
        const V2 d = px - c;
        const float r = clampf(length(d) / u.a[2], 0, 1);
        const V2 s = mirrorPos(c + d * (1.0f - u.a[3] * (1.0f - r * r)), u.w, u.h);
        const float t = u.b[0];
        return mix(t < 1 ? A(s) : V4{}, t > 0 ? B(s) : V4{}, t);
    }
    case 32: { // Tape Rewind: the picture rolls, tears and hisses, then comes back as the next
        const float I = u.a[0];
        const uint32_t st = uint32_t(u.a[1]);
        const float band = std::floor(px.y / (u.h / 24.0f));
        V2 s{px.x + (hash01(uint32_t(band), st, 4u) - 0.5f) * u.w * 0.12f * I, glslMod(px.y + u.a[2], u.h)};
        s = mirrorPos(s, u.w, u.h);
        V4 o = u.a[3] > 0.5f ? B(s) : A(s);
        const float n = hash01(uint32_t(px.x), uint32_t(px.y), st + 31u);
        const float k = 0.45f * I;
        return V4{o.r + (n - o.r) * k, o.g + (n - o.g) * k, o.b + (n - o.b) * k, o.a + (1.0f - o.a) * k};
    }
    case 33: { // TV Static
        const float N = u.a[0], t = u.a[1];
        V4 o = mix(t < 1 ? A(px) : V4{}, t > 0 ? B(px) : V4{}, t);
        const float n = hash01(uint32_t(px.x * 0.5f), uint32_t(px.y * 0.5f), uint32_t(u.a[2]));
        const float line = hash01(uint32_t(px.y / 3.0f), uint32_t(u.a[2]), 5u) < 0.15f ? 0.6f : 1.0f;
        return V4{o.r + (n * line - o.r) * N, o.g + (n * line - o.g) * N, o.b + (n * line - o.b) * N, o.a + (1.0f - o.a) * N};
    }
    case 34: { // Split Slide: the picture splits in two and the halves slide apart
        const float e = ease(p);
        const bool vert = u.a[0] > 0.5f;
        const bool firstHalf = vert ? px.x < u.w * 0.5f : px.y < u.h * 0.5f;
        const float sh = (firstHalf ? 1.0f : -1.0f) * e * (vert ? u.h : u.w);
        const V2 q = vert ? V2{px.x, px.y + sh} : V2{px.x + sh, px.y};
        if (e < 0.9999f && q.x >= 0 && q.x <= u.w && q.y >= 0 && q.y <= u.h)
            return A(q);
        return B(px);
    }
    case 35: { // Wind: rows blow away to one side, each in its own gust
        const float d = valueNoise(V2{px.y / (u.h / u.a[0]), 4.5f}) * u.a[1];
        const float e = clampf(p * (1.0f + u.a[1]) - d, 0, 1);
        const float g = e * e * e;
        const float x = u.a[2] > 0.5f ? px.x + g * u.w : px.x - g * u.w;
        if (g < 0.9999f && x >= 0 && x <= u.w)
            return mix(A(V2{x, px.y}), B(px), g * 0.5f);
        return B(px);
    }
    case 36: { // Ink Bleed: the next picture spreads like ink from a point
        const V2 d = px - V2{u.a[0], u.a[1]};
        const float s = clampf(length(d) / u.b[0] * 0.7f + fbm(px / u.a[2]) * 0.3f, 0, 1);
        const float m = wipeMask(s, p, u.a[3]);
        V4 o = mix(m < 1 ? A(px) : V4{}, m > 0 ? B(px) : V4{}, m);
        const float z = (s - p) / 0.04f;
        const float ring = std::exp(-z * z) * u.b[1];
        return V4{o.r + (u.color[0] - o.r) * ring, o.g + (u.color[1] - o.g) * ring, o.b + (u.color[2] - o.b) * ring, std::max(o.a, ring)};
    }
    case 37: { // Double Exposure: both pictures at once, brightened, then the next alone
        const V4 a = A(px), b = B(px);
        const float t = u.a[0], k = u.a[1];
        const V4 lin = mix(a, b, t);
        const V4 scr{1.0f - (1.0f - a.r) * (1.0f - b.r), 1.0f - (1.0f - a.g) * (1.0f - b.g), 1.0f - (1.0f - a.b) * (1.0f - b.b), std::max(a.a, b.a)};
        return mix(lin, scr, k);
    }
    case 38: { // Scan Line: a glowing line sweeps over, the next picture behind it
        const bool vert = u.a[0] > 0.5f;
        float along = vert ? px.y : px.x;
        if (u.a[1] < 0)
            along = (vert ? u.h : u.w) - along;
        const float pos = u.a[2], wd = u.a[3];
        V4 o = along < pos ? B(px) : A(px);
        const float z = (along - pos) / wd;
        const float g = std::exp(-z * z) * u.b[0];
        o = V4{o.r + u.color[0] * g, o.g + u.color[1] * g, o.b + u.color[2] * g, std::max(o.a, g)};
        return o;
    }
    case 39: { // Turning Slats: upright slats turn over one after another, the next picture on their backs
        const float n = u.a[0], sw = u.w / n;
        const float k = std::min(std::floor(px.x / sw), n - 1.0f);
        const float d = n > 1 ? k / (n - 1.0f) : 0.0f;
        const float th = ease((p - d * 0.5f) / 0.5f) * kPi, c = std::cos(th);
        const float mid = (k + 0.5f) * sw, x = px.x - mid;
        if (std::abs(x) > std::abs(c) * sw * 0.5f || std::abs(c) < 1e-4f)
            return {};
        const float light = 0.55f + 0.45f * std::abs(c);
        return c > 0 ? shadeRgb(A(V2{mid + x / c, px.y}), light) : shadeRgb(B(V2{mid - x / c, px.y}), light);
    }
    case 40: { // Mirror Fold: the right half folds over onto the left, the next picture under and on its back
        const float th = ease(p) * kPi, c = std::cos(th), cx = u.w * 0.5f;
        const float light = 0.55f + 0.45f * std::abs(c);
        if (px.x >= cx) {
            if (c > 1e-4f && px.x - cx <= c * cx)
                return shadeRgb(A(V2{cx + (px.x - cx) / c, px.y}), light);
            return B(px);
        }
        if (c < -1e-4f && cx - px.x <= -c * cx)
            return shadeRgb(B(V2{cx - (cx - px.x) / -c, px.y}), light);
        return A(px);
    }
    default: { // Kaleidoscope
        const V2 c{u.a[0], u.a[1]};
        const V2 d = px - c;
        const float r = length(d);
        const float seg = 2.0f * kPi / u.a[2];
        float fa = glslMod(std::atan2(d.y, d.x), seg);
        if (fa > seg * 0.5f)
            fa = seg - fa;
        fa += u.b[1];
        const float k = u.a[3];
        const V2 folded = c + V2{std::cos(fa), std::sin(fa)} * (r * (1.0f - 0.3f * k));
        const V2 s = mirrorPos(px + (folded - px) * k, u.w, u.h);
        const float t = u.b[0];
        return mix(t < 1 ? A(s) : V4{}, t > 0 ? B(s) : V4{}, t);
    }
    }
}

// ---- Definitions -----------------------------------------------------------------------

using fx::choice;
using fx::color;
using fx::flag;
using fx::num;

const QStringList kDirections = {QStringLiteral("From left"), QStringLiteral("From right"), QStringLiteral("From top"),
                                 QStringLiteral("From bottom")};

std::vector<ParamDef> center() { return {num("centerX", "Center X", 0, 1, 0.5), num("centerY", "Center Y", 0, 1, 0.5)}; }

void setColor(float* v, const QColor& c)
{
    v[0] = float(c.redF());
    v[1] = float(c.greenF());
    v[2] = float(c.blueF());
    v[3] = 1;
}

void set4(float* v, float a, float b = 0, float c = 0, float d = 0)
{
    v[0] = a;
    v[1] = b;
    v[2] = c;
    v[3] = d;
}

} // namespace

void addTransitions(std::vector<TransitionDef>& list)
{
    struct Entry {
        const char* id;
        const char* name;
        const char* description;
        std::vector<ParamDef> params;
    };
    auto withCenter = [](std::vector<ParamDef> params) {
        auto c = center();
        params.insert(params.begin(), c.begin(), c.end());
        return params;
    };
    const Entry entries[] = {
        {"glitch", "Glitch", "Digital breakup: bands tear sideways, colours split and blocks flicker over to the next picture.",
         {num("intensity", "Intensity", 0, 1, 0.7), num("bands", "Bands", 4, 60, 18, 0)}},
        {"ripple", "Ripple", "Rings spread out from a point like a drop in water, carrying the next picture with them.",
         withCenter({num("waves", "Waves", 1, 40, 10, 0), num("strength", "Strength", 0, 200, 30, 0, " px")})},
        {"swirl", "Swirl", "The picture twists into a whirlpool and untwists as the next one.",
         withCenter({num("twist", "Twist", -1440, 1440, 540, 0, "°"), num("radius", "Radius", 0.1, 2, 1)})},
        {"card_flip", "Card Flip", "The picture flips over in 3D like a card, with the next one on its back.",
         {choice("direction", "Direction", kDirections, 1)}},
        {"cube", "Cube Spin", "Both pictures are faces of a cube that turns to show the next one.",
         {choice("direction", "Direction", kDirections, 1)}},
        {"burn", "Film Burn", "The picture burns away in a glowing, ragged edge.",
         {color("color", "Flame colour", 0xff6a00), color("color2", "Hot core", 0xffe9a0), num("edge", "Edge width", 0.01, 0.4, 0.08),
          num("grain", "Grain size", 0.1, 4, 1)}},
        {"luma_fade", "Luma Fade", "The brightest parts of the picture change first (or the darkest).",
         {flag("invert", "Darkest first", false), num("softness", "Softness", 0, 1, 0.25)}},
        {"shape_reveal", "Shape Reveal", "A growing star, heart, hexagon, triangle or cross reveals the next picture.",
         {choice("shape", "Shape",
                 {QStringLiteral("Star"), QStringLiteral("Heart"), QStringLiteral("Hexagon"), QStringLiteral("Triangle"), QStringLiteral("Cross")}),
          num("centerX", "Center X", 0, 1, 0.5), num("centerY", "Center Y", 0, 1, 0.5), num("angle", "Rotation", -180, 180, 0, 0, "°"),
          num("softness", "Softness", 0, 0.2, 0.005, 3), num("border", "Border width", 0, 60, 8, 0, " px"), color("color", "Border colour", 0xffffff)}},
        {"mosaic", "Mosaic", "The picture breaks into ever bigger blocks, then sharpens again as the next one.",
         {num("size", "Largest block", 4, 300, 80, 0, " px")}},
        {"zoom_blur", "Zoom Blur", "Rushes into the picture with a radial blur and out of the next one.",
         withCenter({num("strength", "Strength", 0.05, 1, 0.6)})},
        {"tiles", "Tiles", "The next picture appears tile by tile.",
         {num("count", "Columns", 2, 48, 10, 0),
          choice("order", "Order", {QStringLiteral("Diagonal"), QStringLiteral("Random"), QStringLiteral("From center"), QStringLiteral("Left to right")}),
          num("softness", "Softness", 0, 0.5, 0.05)}},
        {"light_leak", "Light Leak", "Warm light flares across the lens while the pictures change underneath.",
         {color("color", "Colour 1", 0xff8a3d), color("color2", "Colour 2", 0xff3d8a), num("intensity", "Intensity", 0, 1.5, 1)}},
        {"flash", "Flash", "A burst of light hides the cut (white by default).", {color("color", "Colour", 0xffffff)}},
        {"wave_wipe", "Wave Wipe", "A wipe with a wavy, moving edge.",
         {choice("direction", "Direction", kDirections), num("waves", "Waves", 0.5, 20, 3, 1), num("amplitude", "Amplitude", 0, 0.25, 0.05, 3),
          num("softness", "Softness", 0, 0.5, 0.04)}},
        {"slices", "Slices", "Strips of the next picture slide in from alternate sides.",
         {num("count", "Strips", 2, 48, 10, 0), choice("orientation", "Orientation", {QStringLiteral("Horizontal strips"), QStringLiteral("Vertical strips")})}},
        {"kaleidoscope", "Kaleidoscope", "The picture folds into a turning kaleidoscope and unfolds as the next one.",
         withCenter({num("segments", "Segments", 3, 16, 6, 0)})},
        {"checker", "Checkerboard", "Half the squares of a checkerboard grow into the next picture, then the other half.",
         {num("count", "Squares across", 2, 40, 8, 0), num("softness", "Softness", 0, 0.5, 0.05)}},
        {"spiral", "Spiral Wipe", "The next picture winds in along a spiral from the middle.",
         withCenter({num("turns", "Turns", 1, 10, 3, 1), num("softness", "Softness", 0, 0.5, 0.04)})},
        {"fan_blades", "Fan Blades", "Blades sweep round a point like a fan, each uncovering its slice of the next picture.",
         withCenter({num("blades", "Blades", 2, 24, 6, 0), num("softness", "Softness", 0, 0.5, 0.05)})},
        {"chroma_split", "Chroma Split", "The red, green and blue fly apart and come back together as the next picture.",
         {num("spread", "Spread", 0, 400, 120, 0, " px")}},
        {"melt", "Melt", "The picture melts down the frame in drips, uncovering the next one.",
         {num("drips", "Drips across", 4, 80, 24, 0), num("uneven", "Uneven", 0, 1, 0.6)}},
        {"squeeze", "Squeeze", "The picture is squashed out of the frame as the next one stretches in.",
         {choice("orientation", "Direction", {QStringLiteral("Across"), QStringLiteral("Up and down")})}},
        {"doors", "Doors", "The picture opens like two doors swinging towards you onto the next one.", {}},
        {"spin_zoom", "Spin Zoom", "Spins and rushes into the picture and out of the next one.",
         {num("turns", "Turns", -3, 3, 0.5, 2), num("zoom", "Zoom", 0.5, 6, 2.5, 1)}},
        {"liquid", "Liquid", "The picture turns to rippling liquid and settles as the next one.",
         {num("strength", "Strength", 0, 300, 60, 0, " px"), num("size", "Ripple size", 0.1, 4, 1, 2)}},
        {"diag_stripes", "Diagonal Stripes", "Slanted stripes wipe across in turn, each the other way.",
         {num("count", "Stripes", 2, 60, 12, 0), num("angle", "Angle", -90, 90, 45, 0, "°"), num("softness", "Softness", 0, 0.5, 0.05)}},
        {"sunburst", "Sunburst", "Rays burst out from a point, every other one a little behind.",
         withCenter({num("rays", "Rays", 4, 64, 16, 0), num("softness", "Softness", 0, 0.5, 0.06)})},
        {"honeycomb", "Honeycomb", "The next picture appears hexagon by hexagon.",
         {num("size", "Cell size", 10, 300, 70, 0, " px"),
          choice("order", "Order", {QStringLiteral("Random"), QStringLiteral("From the middle")}), num("softness", "Softness", 0, 0.5, 0.05)}},
        {"halftone", "Halftone Dots", "Dots of the next picture grow across the frame until they meet.",
         {num("size", "Dot spacing", 16, 200, 48, 0, " px")}},
        {"rain_bars", "Rain Bars", "Columns of the next picture fall in from above, each in its own time.",
         {num("count", "Columns", 2, 80, 16, 0), num("spread", "Spread", 0, 2, 0.8)}},
        {"shutter", "Camera Shutter", "A turning many-sided opening like a camera's blades.",
         withCenter({num("blades", "Blades", 3, 16, 7, 0), num("turn", "Turn", -360, 360, 120, 0, "°"), num("edge", "Blade edge", 0, 60, 14, 0, " px")})},
        {"bulge", "Bulge Swap", "The picture swells towards you like a lens, and the next one settles back.",
         withCenter({num("strength", "Strength", 0, 0.95, 0.6)})},
        {"rewind", "Tape Rewind", "Rolls, tears and hisses like a rewinding tape, then plays on as the next picture.",
         {num("rolls", "Rolls", 0, 8, 3, 1)}},
        {"static", "TV Static", "A burst of TV static between the pictures.", {num("amount", "Amount", 0, 1, 0.9)}},
        {"split_slide", "Split Slide", "The picture splits in two and the halves slide apart.",
         {choice("orientation", "Split", {QStringLiteral("Top and bottom"), QStringLiteral("Left and right")})}},
        {"wind", "Wind", "Rows of the picture blow away in gusts.",
         {num("rows", "Gusts", 2, 80, 12, 0), num("spread", "Uneven", 0, 2, 0.7), choice("direction", "Blows", {QStringLiteral("To the left"), QStringLiteral("To the right")}, 1)}},
        {"ink", "Ink Bleed", "The next picture spreads like ink from a point, with a dark ragged edge.",
         withCenter({num("grain", "Grain size", 0.1, 4, 1, 2), num("softness", "Softness", 0, 0.5, 0.08), color("color", "Ink colour", 0x101010)})},
        {"double_exposure", "Double Exposure", "Both pictures at once, brightened like a double exposure, then the next alone.",
         {num("amount", "Brightness", 0, 1, 0.8)}},
        {"scanline", "Scan Line", "A glowing line sweeps over, the next picture behind it.",
         {choice("direction", "Direction", kDirections, 2), num("width", "Glow", 1, 200, 24, 0, " px"), color("color", "Colour", 0x66ccff)}},
        {"slats", "Turning Slats", "Upright slats turn over one after another, the next picture on their backs.",
         {num("count", "Slats", 2, 48, 12, 0)}},
        {"mirror_fold", "Mirror Fold", "The right half folds over onto the left like a page, the next picture underneath.", {}},
    };
    for (const Entry& e : entries) {
        TransitionDef d;
        d.id = QString::fromLatin1(e.id);
        d.name = QString::fromLatin1(e.name);
        d.description = QString::fromLatin1(e.description);
        d.params = e.params;
        const QString id = d.id;
        d.apply = [id](QImage& out, const QImage* a, const QImage* b, double p, const Params& prm, const RenderContext& ctx) {
            Uniforms u;
            setup(id, prm, p, out.size(), ctx.scale, u);
            render(out, a, b, u);
        };
        list.push_back(std::move(d));
    }
}

bool setup(const QString& id, const Params& prm, double pd, QSize size, double scale, Uniforms& u)
{
    u = {};
    const float p = float(std::clamp(pd, 0.0, 1.0));
    const float w = float(std::max(1, size.width())), h = float(std::max(1, size.height()));
    const float diag = std::hypot(w, h);
    const float bell = std::max(0.0f, std::sin(kPi * p)); // (sin(pi) in float is a hair below 0)
    const float sc = float(scale);
    u.p = p;
    u.w = w;
    u.h = h;
    auto n = [&](const char* key) { return float(prm.num(QString::fromLatin1(key))); };
    auto ch = [&](const char* key) { return prm.choice(QString::fromLatin1(key)); };
    const float cx = prm.numbers.count(QStringLiteral("centerX")) ? n("centerX") * w : w / 2;
    const float cy = prm.numbers.count(QStringLiteral("centerY")) ? n("centerY") * h : h / 2;
    const float maxR = std::hypot(std::max(cx, w - cx), std::max(cy, h - cy));
    // Direction choices: axis (0 = left/right, 1 = up/down) and sense.
    auto direction = [&](bool& horizontal, float& sign) {
        const int dir = ch("direction");
        horizontal = dir < 2;
        sign = (dir % 2 == 1) ? 1.0f : -1.0f;
    };

    if (id == QLatin1String("glitch")) {
        u.mode = 0;
        set4(u.a, n("intensity") * bell, std::max(1.0f, std::round(n("bands"))), std::floor(p * 12.0f));
    } else if (id == QLatin1String("ripple")) {
        u.mode = 1;
        set4(u.a, cx, cy, diag / std::max(1.0f, n("waves")), n("strength") * sc * bell);
        set4(u.b, std::max(1.0f, maxR), 0.3f);
    } else if (id == QLatin1String("swirl")) {
        u.mode = 2;
        set4(u.a, cx, cy, std::max(1.0f, n("radius") * diag / 2), n("twist") * kPi / 180.0f * bell);
        set4(u.b, ss(0.35f, 0.65f, p));
    } else if (id == QLatin1String("card_flip") || id == QLatin1String("cube")) {
        const bool cube = id == QLatin1String("cube");
        u.mode = cube ? 4 : 3;
        bool hor;
        float sign;
        direction(hor, sign);
        const float W = hor ? w : h, H = hor ? h : w;
        const float ang = cube ? ease(p) * kPi / 2 : ease(p) * kPi;
        const float push = cube ? W * 0.6f * bell : W * 0.5f * std::sin(ang);
        set4(u.a, W, H, 2.0f * W, ang);
        set4(u.b, hor ? 1.0f : 0.0f, sign, push);
    } else if (id == QLatin1String("burn")) {
        u.mode = 5;
        set4(u.a, std::max(4.0f, h * 0.18f * n("grain")), std::max(0.01f, n("edge")));
        setColor(u.color, prm.color(QStringLiteral("color")));
        setColor(u.color2, prm.color(QStringLiteral("color2")));
    } else if (id == QLatin1String("luma_fade")) {
        u.mode = 6;
        set4(u.a, prm.flag(QStringLiteral("invert")) ? 1.0f : 0.0f, n("softness"));
    } else if (id == QLatin1String("shape_reveal")) {
        u.mode = 7;
        const int shape = std::clamp(ch("shape"), 0, 4);
        const float soft = std::max(1.0f, n("softness") * h);
        const float kMax = (maxR + soft) / kShapeInRadius[shape];
        const float ang = n("angle") * kPi / 180.0f;
        set4(u.a, cx, cy, kMax * p, soft);
        set4(u.b, float(shape), std::cos(ang), std::sin(ang), (p > 0 && p < 1) ? n("border") * sc : 0.0f);
        setColor(u.color, prm.color(QStringLiteral("color")));
    } else if (id == QLatin1String("mosaic")) {
        u.mode = 8;
        const float k = ease(1.0f - std::abs(2.0f * p - 1.0f));
        set4(u.a, std::max(1.0f, std::round(1.0f + (std::max(1.0f, n("size") * sc) - 1.0f) * k)), ss(0.4f, 0.6f, p));
    } else if (id == QLatin1String("zoom_blur")) {
        u.mode = 9;
        const float s = n("strength"), e = ease(p);
        set4(u.a, cx, cy, s * bell, ss(0.4f, 0.6f, p));
        set4(u.b, 1.0f + s * e * 0.6f, 1.0f + s * (1.0f - e) * 0.6f);
    } else if (id == QLatin1String("tiles")) {
        u.mode = 10;
        const float cols = std::max(1.0f, std::round(n("count")));
        set4(u.a, cols, std::max(1.0f, std::round(cols * h / w)), float(ch("order")), n("softness"));
    } else if (id == QLatin1String("light_leak")) {
        u.mode = 11;
        set4(u.a, w * (-0.2f + 1.4f * p), h * (0.3f + 0.15f * bell), 0.45f * std::max(w, h), n("intensity") * std::pow(bell, 1.5f));
        set4(u.b, ss(0.35f, 0.65f, p));
        setColor(u.color, prm.color(QStringLiteral("color")));
        setColor(u.color2, prm.color(QStringLiteral("color2")));
    } else if (id == QLatin1String("flash")) {
        u.mode = 12;
        const float f = 1.0f - std::abs(2.0f * p - 1.0f);
        set4(u.a, f * f, p < 0.5f ? 0.0f : 1.0f);
        setColor(u.color, prm.color(QStringLiteral("color")));
    } else if (id == QLatin1String("wave_wipe")) {
        u.mode = 13;
        bool hor;
        float sign;
        direction(hor, sign);
        set4(u.a, hor ? 0.0f : 1.0f, sign > 0 ? -1.0f : 1.0f, n("waves"), n("amplitude"));
        set4(u.b, n("softness"));
    } else if (id == QLatin1String("slices")) {
        u.mode = 14;
        set4(u.a, std::max(1.0f, std::round(n("count"))), float(ch("orientation")));
    } else if (id == QLatin1String("kaleidoscope")) {
        u.mode = 15;
        set4(u.a, cx, cy, std::max(3.0f, std::round(n("segments"))), bell);
        set4(u.b, ss(0.4f, 0.6f, p), p * kPi * 0.5f);
    } else if (id == QLatin1String("checker")) {
        u.mode = 16;
        set4(u.a, std::max(2.0f, w / std::max(1.0f, std::round(n("count")))), n("softness"));
    } else if (id == QLatin1String("spiral") || id == QLatin1String("fan_blades") || id == QLatin1String("sunburst")) {
        u.mode = id == QLatin1String("spiral") ? 17 : (id == QLatin1String("fan_blades") ? 18 : 26);
        const float k = u.mode == 17 ? n("turns") : std::max(1.0f, std::round(n(u.mode == 18 ? "blades" : "rays")));
        set4(u.a, cx, cy, k, n("softness"));
        set4(u.b, std::max(1.0f, maxR));
    } else if (id == QLatin1String("chroma_split")) {
        u.mode = 19;
        set4(u.a, n("spread") * sc * bell, ss(0.35f, 0.65f, p));
    } else if (id == QLatin1String("melt")) {
        u.mode = 20;
        set4(u.a, w / std::max(1.0f, n("drips")), n("uneven"));
    } else if (id == QLatin1String("squeeze")) {
        u.mode = 21;
        set4(u.a, float(ch("orientation")));
    } else if (id == QLatin1String("doors")) {
        u.mode = 22;
    } else if (id == QLatin1String("spin_zoom")) {
        u.mode = 23;
        const float e = ease(p), turn = n("turns") * 2.0f * kPi, z = n("zoom");
        set4(u.a, e * turn, 1.0f + (z - 1.0f) * e * e, -(1.0f - e) * turn, 1.0f + (z - 1.0f) * (1.0f - e) * (1.0f - e));
        set4(u.b, ss(0.4f, 0.6f, p));
    } else if (id == QLatin1String("liquid")) {
        u.mode = 24;
        set4(u.a, n("strength") * sc * bell, std::max(4.0f, h * 0.15f * n("size")), ss(0.3f, 0.7f, p));
    } else if (id == QLatin1String("diag_stripes")) {
        u.mode = 25;
        const float ang = n("angle") * kPi / 180.0f, c = std::cos(ang), s = std::sin(ang);
        // (the corners' extent along and across the stripes)
        const float al[4] = {0, w * c, h * s, w * c + h * s}, ac[4] = {0, -w * s, h * c, -w * s + h * c};
        const float alMin = *std::min_element(al, al + 4), alMax = *std::max_element(al, al + 4);
        const float acMin = *std::min_element(ac, ac + 4), acMax = *std::max_element(ac, ac + 4);
        set4(u.a, c, s, std::max(1.0f, (alMax - alMin) / std::max(1.0f, std::round(n("count")))), n("softness"));
        set4(u.b, alMin, acMin, std::max(1.0f, acMax - acMin));
    } else if (id == QLatin1String("honeycomb")) {
        u.mode = 27;
        set4(u.a, std::max(4.0f, n("size") * sc), float(ch("order")), n("softness"));
        set4(u.b, w / 2, h / 2, std::hypot(w, h) / 2);
    } else if (id == QLatin1String("halftone")) {
        u.mode = 28;
        set4(u.a, std::max(12.0f, n("size") * sc));
    } else if (id == QLatin1String("rain_bars")) {
        u.mode = 29;
        set4(u.a, std::max(1.0f, std::round(n("count"))), n("spread"));
    } else if (id == QLatin1String("shutter")) {
        u.mode = 30;
        const float soft = std::max(1.0f, 0.004f * h);
        set4(u.a, cx, cy, p * (maxR + soft), soft);
        set4(u.b, std::max(3.0f, std::round(n("blades"))), n("turn") * kPi / 180.0f * p, std::max(1.0f, n("edge") * sc),
             (p > 0 && p < 1) ? 1.0f : 0.0f);
    } else if (id == QLatin1String("bulge")) {
        u.mode = 31;
        set4(u.a, cx, cy, std::max(1.0f, maxR), n("strength") * bell);
        set4(u.b, ss(0.4f, 0.6f, p));
    } else if (id == QLatin1String("rewind")) {
        u.mode = 32;
        set4(u.a, bell, std::floor(p * 40.0f), bell * n("rolls") * h * p, p < 0.5f ? 0.0f : 1.0f);
    } else if (id == QLatin1String("static")) {
        u.mode = 33;
        set4(u.a, std::pow(bell, 0.7f) * n("amount"), ss(0.45f, 0.55f, p), std::floor(p * 60.0f));
    } else if (id == QLatin1String("split_slide")) {
        u.mode = 34;
        set4(u.a, float(ch("orientation")));
    } else if (id == QLatin1String("wind")) {
        u.mode = 35;
        set4(u.a, std::max(1.0f, n("rows")), n("spread"), float(ch("direction")));
    } else if (id == QLatin1String("ink")) {
        u.mode = 36;
        set4(u.a, cx, cy, std::max(4.0f, h * 0.12f * n("grain")), n("softness"));
        set4(u.b, std::max(1.0f, maxR), bell * 0.85f);
        setColor(u.color, prm.color(QStringLiteral("color")));
    } else if (id == QLatin1String("double_exposure")) {
        u.mode = 37;
        set4(u.a, ss(0.3f, 0.7f, p), bell * n("amount"));
    } else if (id == QLatin1String("scanline")) {
        u.mode = 38;
        bool hor;
        float sign;
        direction(hor, sign);
        const float wd = std::max(1.0f, n("width") * sc), L = hor ? w : h;
        set4(u.a, hor ? 0.0f : 1.0f, sign > 0 ? -1.0f : 1.0f, p * (L + 2.0f * wd) - wd, wd);
        set4(u.b, bell);
        setColor(u.color, prm.color(QStringLiteral("color")));
    } else if (id == QLatin1String("slats")) {
        u.mode = 39;
        set4(u.a, std::max(1.0f, std::round(n("count"))));
    } else if (id == QLatin1String("mirror_fold")) {
        u.mode = 40;
    } else {
        return false;
    }
    return true;
}

void render(QImage& out, const QImage* from, const QImage* to, const Uniforms& u)
{
    const int w = out.width(), h = out.height();
    const Sampler A{from && !from->isNull() ? from : nullptr, from ? from->width() : 0, from ? from->height() : 0};
    const Sampler B{to && !to->isNull() ? to : nullptr, to ? to->width() : 0, to ? to->height() : 0};
    uchar* bits = out.bits();
    const qsizetype bpl = out.bytesPerLine();
    parallelFor(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            auto* row = reinterpret_cast<uint32_t*>(bits + bpl * y);
            for (int x = 0; x < w; ++x) {
                const V4 c = shade(u, V2{float(x) + 0.5f, float(y) + 0.5f}, A, B);
                const float a = clampf(c.a, 0, 1);
                auto chan = [a](float v) { return uint32_t(std::lround(clampf(v, 0, a) * 255.0f)); };
                row[x] = (uint32_t(std::lround(a * 255.0f)) << 24) | (chan(c.r) << 16) | (chan(c.g) << 8) | chan(c.b);
            }
        }
    });
}

// The same kernels in GLSL (keep in step with shade() above).
const char* const kGlsl = R"(
uniform sampler2D uFrom;
uniform sampler2D uTo;
uniform int uMode;
uniform float uP;
uniform vec2 uSize;
uniform vec4 uA;
uniform vec4 uB;
uniform vec4 uColor;
uniform vec4 uColor2;
const float PI = 3.14159265358979;

float h01(uint x, uint y, uint seed) { return float(hash32(x, y, seed) & 0xffffffu) / 16777216.0; }
vec4 sA(vec2 q) {
    if (q.x < 0.0 || q.y < 0.0 || q.x > uSize.x || q.y > uSize.y) return vec4(0.0);
    return texture(uFrom, q / uSize);
}
vec4 sB(vec2 q) {
    if (q.x < 0.0 || q.y < 0.0 || q.x > uSize.x || q.y > uSize.y) return vec4(0.0);
    return texture(uTo, q / uSize);
}
vec2 mirrorPos(vec2 q) {
    vec2 m = mod(q, 2.0 * uSize);
    return vec2(m.x <= uSize.x ? m.x : 2.0 * uSize.x - m.x, m.y <= uSize.y ? m.y : 2.0 * uSize.y - m.y);
}
vec4 sAB(bool useB, vec2 q) { return useB ? sB(q) : sA(q); }
vec4 blend2(vec2 qa, vec2 qb, float m) {
    vec4 a = m < 1.0 ? sA(qa) : vec4(0.0);
    vec4 b = m > 0.0 ? sB(qb) : vec4(0.0);
    return mix(a, b, m);
}
float valueNoise(vec2 q) {
    vec2 i = floor(q);
    vec2 f = q - i;
    vec2 u = f * f * (3.0 - 2.0 * f);
    uint x = uint(i.x), y = uint(i.y);
    float a = h01(x, y, 9u), b = h01(x + 1u, y, 9u), c = h01(x, y + 1u, 9u), d = h01(x + 1u, y + 1u, 9u);
    float top = a + (b - a) * u.x, bottom = c + (d - c) * u.x;
    return top + (bottom - top) * u.y;
}
float fbm(vec2 q) {
    float s = 0.0, amp = 0.5, norm = 0.0;
    for (int i = 0; i < 4; ++i) { s += amp * valueNoise(q); norm += amp; q = q * 2.0 + vec2(17.3, 9.1); amp *= 0.5; }
    return s / norm;
}
float sdStar5(vec2 p, float r, float rf) {
    const vec2 k1 = vec2(0.809016994375, -0.587785252292);
    const vec2 k2 = vec2(-k1.x, k1.y);
    p.x = abs(p.x);
    p -= 2.0 * max(dot(k1, p), 0.0) * k1;
    p -= 2.0 * max(dot(k2, p), 0.0) * k2;
    p.x = abs(p.x);
    p.y -= r;
    vec2 ba = rf * vec2(-k1.y, k1.x) - vec2(0.0, 1.0);
    float h = clamp(dot(p, ba) / dot(ba, ba), 0.0, r);
    return length(p - ba * h) * sign(p.y * ba.x - p.x * ba.y);
}
float sdHeart(vec2 p) {
    p.x = abs(p.x);
    if (p.y + p.x > 1.0) return length(p - vec2(0.25, 0.75)) - sqrt(2.0) / 4.0;
    vec2 d1 = p - vec2(0.0, 1.0);
    vec2 d2 = p - vec2(0.5 * max(p.x + p.y, 0.0));
    return sqrt(min(dot(d1, d1), dot(d2, d2))) * sign(p.x - p.y);
}
float sdHexagon(vec2 p, float r) {
    const vec3 k = vec3(-0.866025404, 0.5, 0.577350269);
    p = abs(p);
    p -= 2.0 * min(dot(k.xy, p), 0.0) * k.xy;
    p -= vec2(clamp(p.x, -k.z * r, k.z * r), r);
    return length(p) * sign(p.y);
}
float sdTriangle(vec2 p, float r) {
    const float k = sqrt(3.0);
    p.x = abs(p.x) - r;
    p.y = p.y + r / k;
    if (p.x + k * p.y > 0.0) p = vec2(p.x - k * p.y, -k * p.x - p.y) / 2.0;
    p.x -= clamp(p.x, -2.0 * r, 0.0);
    return -length(p) * sign(p.y);
}
float sdCross(vec2 p, vec2 b) {
    p = abs(p);
    if (p.y > p.x) p = p.yx;
    vec2 q = p - b;
    float k = max(q.y, q.x);
    vec2 w = k > 0.0 ? q : vec2(b.y - p.x, -k);
    return sign(k) * length(max(w, 0.0));
}
float sdShape(int shape, vec2 p) {
    if (shape == 0) return sdStar5(p, 1.0, 0.5);
    if (shape == 1) return sdHeart(p + vec2(0.0, 0.5));
    if (shape == 2) return sdHexagon(p, 1.0);
    if (shape == 3) return sdTriangle(p, 1.0);
    return sdCross(p, vec2(1.0, 0.33));
}
float easeT(float t) { t = clamp(t, 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }
// Card / cube face: x = hit, y = lambda, zw = face coordinates; front in `front`.
vec4 hitFace(vec2 l, float D, vec3 P, vec3 U, vec3 N, float hw, float hh, bool twoSided, out bool front) {
    vec3 dir = vec3(l, D), cam = vec3(0.0, 0.0, -D);
    float dn = dot(dir, N);
    front = dn < 0.0;
    if (abs(dn) < 1e-6 || (!twoSided && dn >= 0.0)) return vec4(0.0);
    float lam = dot(P - cam, N) / dn;
    vec3 q = cam + dir * lam;
    float s = dot(q - P, U), t = q.y - P.y;
    bool hit = lam > 0.0 && abs(s) <= hw && abs(t) <= hh;
    return vec4(hit ? 1.0 : 0.0, lam, s, t);
}

vec4 shadeFx(vec2 px) {
    float p = uP;
    if (uMode == 0) {
        float I = uA.x, bandH = uSize.y / uA.y;
        uint st = uint(uA.z);
        uint by = uint(floor(px.y / bandH));
        vec2 s = px;
        if (h01(by, st, 1u) < I * 0.7) s.x += (h01(by, st, 2u) - 0.5) * uSize.x * 0.3 * I;
        uint bx = uint(floor(px.x / (bandH * 2.0)));
        bool useB = h01(bx, by, st + 7u) < p;
        float sp = I * uSize.x * 0.015;
        vec4 cr = sAB(useB, vec2(s.x + sp, s.y)), cg = sAB(useB, s), cb = sAB(useB, vec2(s.x - sp, s.y));
        vec4 o = vec4(cr.r, cg.g, cb.b, max(max(cr.a, cg.a), cb.a));
        if (h01(by, st, 3u) < I * 0.3) o.rgb *= 0.6;
        return o;
    }
    if (uMode == 1) {
        vec2 c = uA.xy;
        vec2 d = px - c;
        float r = length(d);
        float off = uA.w * sin(2.0 * PI * (r / uA.z - p * 3.0));
        vec2 s = mirrorPos(r > 0.001 ? c + d * ((r + off) / r) : px);
        return blend2(s, s, wipeMask(r / uB.x, p, uB.y));
    }
    if (uMode == 2) {
        vec2 c = uA.xy;
        vec2 d = px - c;
        float r = length(d);
        vec2 s = px;
        if (r < uA.z) {
            float f = 1.0 - r / uA.z, an = uA.w * f * f;
            float cs = cos(an), sn = sin(an);
            s = mirrorPos(c + vec2(d.x * cs - d.y * sn, d.x * sn + d.y * cs));
        }
        return blend2(s, s, uB.x);
    }
    if (uMode == 3 || uMode == 4) {
        float W = uA.x, H = uA.y, D = uA.z, ang = uA.w;
        bool hor = uB.x > 0.5;
        float sg = uB.y, push = uB.z;
        vec2 l = hor ? vec2(px.x - uSize.x / 2.0, px.y - uSize.y / 2.0) : vec2(px.y - uSize.y / 2.0, px.x - uSize.x / 2.0);
        l.x *= sg;
        float cs = cos(ang), sn = sin(ang);
        vec4 best = vec4(0.0);
        bool onB = false;
        float light = 1.0;
        bool front;
        if (uMode == 3) {
            vec3 N = vec3(-sn, 0.0, -cs);
            best = hitFace(l, D, vec3(0.0, 0.0, push), vec3(cs, 0.0, -sn), N, W / 2.0, H / 2.0, true, front);
            onB = !front;
            if (onB) best.z = -best.z;
            light = 0.55 + 0.45 * abs(N.z);
        } else {
            vec3 O = vec3(0.0, 0.0, W / 2.0 + push);
            vec3 na = vec3(-sn, 0.0, -cs), nb = vec3(cs, 0.0, -sn);
            vec4 fa = hitFace(l, D, O + na * (W / 2.0), vec3(cs, 0.0, -sn), na, W / 2.0, H / 2.0, false, front);
            vec4 fb = hitFace(l, D, O + nb * (W / 2.0), vec3(sn, 0.0, cs), nb, W / 2.0, H / 2.0, false, front);
            if (fa.x > 0.5 && (fb.x < 0.5 || fa.y <= fb.y)) { best = fa; light = 0.55 + 0.45 * cs; }
            else if (fb.x > 0.5) { best = fb; onB = true; light = 0.55 + 0.45 * sn; }
        }
        if (best.x < 0.5) return vec4(0.0);
        vec2 img = hor ? vec2(best.z * sg + uSize.x / 2.0, best.w + uSize.y / 2.0) : vec2(best.w + uSize.x / 2.0, best.z * sg + uSize.y / 2.0);
        vec4 c = sAB(onB, img);
        return vec4(c.rgb * light, c.a);
    }
    if (uMode == 5) {
        float soft = uA.y;
        float s = ss(0.2, 0.8, fbm(px / uA.x));
        float m = wipeMask(s, p, soft);
        float ch = clamp((p * (1.0 + soft * 3.0) - s) / (soft * 3.0), 0.0, 1.0);
        vec4 a = m < 1.0 ? sA(px) : vec4(0.0);
        a.rgb *= 1.0 - 0.85 * ch;
        vec4 o = mix(a, m > 0.0 ? sB(px) : vec4(0.0), m);
        float dist = (s - (p * (1.0 + soft) - soft * 0.5)) / (soft * 1.5 + 0.02);
        float g = exp(-dist * dist) * clamp(min(p, 1.0 - p) * 12.0, 0.0, 1.0), k = g * g;
        o.rgb += (uColor.rgb + (uColor2.rgb - uColor.rgb) * k) * g * 1.2;
        o.a = max(o.a, g);
        return o;
    }
    if (uMode == 6) {
        vec4 a = sA(px);
        float l = a.r * 0.299 + a.g * 0.587 + a.b * 0.114;
        if (uA.x > 0.5) l = 1.0 - l;
        float m = wipeMask(l, p, uA.y);
        return mix(a, m > 0.0 ? sB(px) : vec4(0.0), m);
    }
    if (uMode == 7) {
        float k = uA.z;
        if (k < 1e-3) return sA(px);
        vec2 q = px - uA.xy;
        q = vec2(uB.y * q.x + uB.z * q.y, -(-uB.z * q.x + uB.y * q.y));
        float d = k * sdShape(int(uB.x + 0.5), q / k);
        float m = clamp(0.5 - d / uA.w, 0.0, 1.0);
        vec4 o = blend2(px, px, m);
        if (uB.w > 0.0) {
            float ring = clamp(min(d + 0.5, uB.w - d + 0.5), 0.0, 1.0);
            o = mix(o, vec4(uColor.rgb, 1.0), ring);
        }
        return o;
    }
    if (uMode == 8) {
        float block = uA.x;
        vec2 s = (floor(px / block) + 0.5) * block;
        s = clamp(s, vec2(0.5), uSize - 0.5);
        return blend2(s, s, uA.y);
    }
    if (uMode == 9) {
        vec2 c = uA.xy;
        float bl = uA.z, t = uA.w;
        vec4 acc = vec4(0.0);
        for (int i = 0; i < 12; ++i) {
            float f = 1.0 - bl * 0.25 * float(i) / 11.0;
            vec2 q = (px - c) * f;
            acc += blend2(c + q / uB.x, c + q / uB.y, t);
        }
        return acc * (1.0 / 12.0);
    }
    if (uMode == 10) {
        float cols = uA.x, rows = uA.y;
        vec2 cell = uSize / vec2(cols, rows);
        vec2 g = min(floor(px / cell), vec2(cols - 1.0, rows - 1.0));
        vec2 uv = (px - (g + 0.5) * cell) / (cell * 0.5);
        int order = int(uA.z + 0.5);
        float d;
        if (order == 0) d = ((cols > 1.0 ? g.x / (cols - 1.0) : 0.0) + (rows > 1.0 ? g.y / (rows - 1.0) : 0.0)) / 2.0;
        else if (order == 1) d = h01(uint(g.x), uint(g.y), 5u);
        else if (order == 2) d = min(length((g + 0.5) / vec2(cols, rows) - 0.5) / 0.70711, 1.0);
        else d = cols > 1.0 ? g.x / (cols - 1.0) : 0.0;
        float e = easeT((p - d * 0.6) / 0.4);
        return blend2(px, px, wipeMask(max(abs(uv.x), abs(uv.y)), e, uA.w));
    }
    if (uMode == 11) {
        vec4 o = blend2(px, px, uB.x);
        vec2 c = uA.xy;
        float R = uA.z, f = uA.w;
        vec2 d1 = (px - c) / R;
        vec2 d2 = (px - c - vec2(R * 0.8, R * 0.35)) / (R * 0.7);
        float i1 = f * exp(-dot(d1, d1)), i2 = f * exp(-dot(d2, d2)) * 0.8;
        vec3 lt = clamp(uColor.rgb * i1 + uColor2.rgb * i2, 0.0, 1.0);
        o.rgb *= 1.0 + 0.5 * f;
        o.a = max(o.a, min(1.0, max(i1, i2)));
        return vec4(o.rgb + lt * (1.0 - o.rgb), o.a);
    }
    if (uMode == 12) {
        float f = uA.x;
        vec4 base = uA.y > 0.5 ? sB(px) : sA(px);
        return vec4(base.rgb * (1.0 + 2.0 * f) + uColor.rgb * f, base.a + (1.0 - base.a) * f);
    }
    if (uMode == 13) {
        bool vert = uA.x > 0.5;
        float along = vert ? px.y / uSize.y : px.x / uSize.x;
        if (uA.y < 0.0) along = 1.0 - along;
        float perp = vert ? px.x / uSize.x : px.y / uSize.y;
        float amp = uA.w;
        float s = along + amp * sin(2.0 * PI * (perp * uA.z + p * 1.5));
        s = (s + amp) / (1.0 + 2.0 * amp);
        return blend2(px, px, wipeMask(s, p, uB.x));
    }
    if (uMode == 14) {
        float n = uA.x;
        bool vert = uA.y > 0.5;
        float along = vert ? px.y : px.x, perp = vert ? px.x : px.y;
        float L = vert ? uSize.y : uSize.x, Lp = vert ? uSize.x : uSize.y;
        float k = min(floor(perp / (Lp / n)), n - 1.0);
        float d = n > 1.0 ? k / (n - 1.0) * 0.4 : 0.0;
        float e = easeT((p - d) / 0.6);
        float off = (1.0 - e) * L * (mod(k, 2.0) < 0.5 ? -1.0 : 1.0);
        float sa = along - off;
        if (sa >= 0.0 && sa <= L) return sB(vert ? vec2(px.x, sa) : vec2(sa, px.y));
        return sA(px);
    }
)" R"(
    if (uMode == 16) {
        float cell = uA.x;
        vec2 g = floor(px / cell);
        vec2 uv = (px - (g + 0.5) * cell) / (cell * 0.5);
        float local = mod(g.x + g.y, 2.0) < 0.5 ? p * 2.0 : p * 2.0 - 1.0;
        return blend2(px, px, wipeMask(max(abs(uv.x), abs(uv.y)), clamp(local, 0.0, 1.0), uA.y));
    }
    if (uMode == 17 || uMode == 18 || uMode == 26) {
        vec2 d = px - uA.xy;
        float an = (atan(d.y, d.x) + PI) / (2.0 * PI), r = clamp(length(d) / uB.x, 0.0, 1.0);
        float s;
        if (uMode == 17) s = (r * uA.z + an) / (uA.z + 1.0);
        else if (uMode == 18) s = an * uA.z - floor(an * uA.z);
        else s = r * 0.7 + (mod(floor(an * uA.z), 2.0) > 0.5 ? 0.3 : 0.0);
        return blend2(px, px, wipeMask(s, p, uA.w));
    }
    if (uMode == 19) {
        float d = uA.x, t = uA.y;
        vec2 qr = mirrorPos(px + vec2(d, 0.0)), qg = mirrorPos(px + vec2(0.0, d * 0.5)), qb = mirrorPos(px - vec2(d, 0.0));
        vec4 r = mix(sA(qr), sB(qr), t), g = mix(sA(qg), sB(qg), t), b = mix(sA(qb), sB(qb), t);
        return vec4(r.r, g.g, b.b, max(max(r.a, g.a), b.a));
    }
    if (uMode == 20) {
        float d = valueNoise(vec2(px.x / uA.x, 0.5)) * uA.y;
        float e = easeT(p * (1.0 + uA.y) - d);
        float y = px.y - e * uSize.y;
        return y >= 0.0 ? sA(vec2(px.x, y)) : sB(px);
    }
    if (uMode == 21) {
        bool vert = uA.x > 0.5;
        float e = easeT(p), L = vert ? uSize.y : uSize.x, along = vert ? px.y : px.x, cut = (1.0 - e) * L;
        if (along < cut && e < 0.9999) {
            float s = along / (1.0 - e);
            return sA(vert ? vec2(px.x, s) : vec2(s, px.y));
        }
        if (e <= 0.0001) return sA(px);
        float s = (along - cut) / e;
        return sB(vert ? vec2(px.x, s) : vec2(s, px.y));
    }
    if (uMode == 22) {
        float e = easeT(p), th = e * PI * 0.5, c = cos(th), hw2 = uSize.x * 0.5;
        bool left = px.x < hw2;
        float x = left ? px.x : uSize.x - px.x;
        if (x < c * hw2 && c > 0.0001) {
            float xa = x / c;
            float k = 1.0 + sin(th) * 0.35 * (xa / hw2);
            vec2 q = vec2(left ? xa : uSize.x - xa, uSize.y * 0.5 + (px.y - uSize.y * 0.5) / k);
            if (q.y >= 0.0 && q.y <= uSize.y) {
                vec4 a = sA(q);
                return vec4(a.rgb * (0.55 + 0.45 * c), a.a);
            }
        }
        float z = 1.0 + 0.08 * (1.0 - e);
        return sB(uSize * 0.5 + (px - uSize * 0.5) / z);
    }
    if (uMode == 23) {
        vec2 c = uSize * 0.5;
        vec2 d = px - c;
        float ca = cos(-uA.x), sa = sin(-uA.x), cb = cos(uA.z), sb = sin(uA.z);
        vec2 qa = mirrorPos(c + vec2(d.x * ca - d.y * sa, d.x * sa + d.y * ca) * (1.0 / uA.y));
        vec2 qb = mirrorPos(c + vec2(d.x * cb - d.y * sb, d.x * sb + d.y * cb) * uA.w);
        return blend2(qa, qb, uB.x);
    }
    if (uMode == 24) {
        vec2 n = px / uA.y + vec2(p * 3.0, p * 2.0);
        vec2 off = vec2(fbm(n) - 0.5, fbm(n + vec2(31.0, 17.0)) - 0.5) * (2.0 * uA.x);
        vec2 s = mirrorPos(px + off);
        return blend2(s, s, uA.z);
    }
    if (uMode == 25) {
        float cs = uA.x, sn = uA.y;
        float along = px.x * cs + px.y * sn - uB.x, across = (-px.x * sn + px.y * cs - uB.y) / uB.z;
        float k = floor(along / uA.z);
        float s = mod(k, 2.0) < 0.5 ? across : 1.0 - across;
        return blend2(px, px, wipeMask(clamp(s, 0.0, 1.0), p, uA.w));
    }
    if (uMode == 27) {
        vec2 q = px / uA.x;
        vec2 sxy = vec2(1.0, 1.7320508);
        vec2 c1 = floor(q / sxy) + 0.5;
        vec2 c2 = floor((q - vec2(0.5, 1.0)) / sxy) + 0.5;
        vec2 h1 = q - c1 * sxy;
        vec2 h2 = q - (c2 + 0.5) * sxy;
        bool first = dot(h1, h1) < dot(h2, h2);
        vec2 hh = first ? h1 : h2, id = first ? c1 : c2 + 0.5;
        float d;
        if (uA.y > 0.5) d = min(length(id * sxy * uA.x - uB.xy) / uB.z, 1.0);
        else d = h01(uint(id.x * 2.0 + 1000.0), uint(id.y * 2.0 + 1000.0), 13u);
        float e = easeT((p - d * 0.6) / 0.4);
        return blend2(px, px, wipeMask(clamp(length(hh) / 0.578, 0.0, 1.0), e, uA.z));
    }
    if (uMode == 28) {
        float cell = uA.x;
        vec2 g = floor(px / cell);
        float dd = clamp((g.x * cell / uSize.x + g.y * cell / uSize.y) * 0.5, 0.0, 1.0);
        float e = easeT((p - dd * 0.5) / 0.5);
        float dist = length(px - (g + 0.5) * cell);
        float rad = e * 0.75 * cell;
        float m = e >= 0.999 ? 1.0 : (rad <= 0.0 ? 0.0 : clamp(rad - dist + 0.5, 0.0, 1.0));
        return blend2(px, px, m);
    }
    if (uMode == 29) {
        float col = floor(px.x / (uSize.x / uA.x));
        float d = h01(uint(col), 3u, 21u) * uA.y;
        float e = easeT(p * (1.0 + uA.y) - d);
        return px.y <= e * uSize.y ? sB(vec2(px.x, px.y + (1.0 - e) * uSize.y)) : sA(px);
    }
    if (uMode == 30) {
        float r = uA.z;
        if (r < 1e-3) return sA(px);
        vec2 d = px - uA.xy;
        float seg = 2.0 * PI / uB.x;
        float an = mod(atan(d.y, d.x) + uB.y, seg);
        float dist = cos(an - seg * 0.5) * length(d) - r;
        vec4 o = blend2(px, px, clamp(0.5 - dist / uA.w, 0.0, 1.0));
        float ring = clamp(1.0 - abs(dist) / (uB.z + 0.001), 0.0, 1.0) * uB.w;
        return vec4(o.rgb * (1.0 - 0.7 * ring), o.a);
    }
    if (uMode == 31) {
        vec2 c = uA.xy;
        vec2 d = px - c;
        float r = clamp(length(d) / uA.z, 0.0, 1.0);
        vec2 s = mirrorPos(c + d * (1.0 - uA.w * (1.0 - r * r)));
        return blend2(s, s, uB.x);
    }
    if (uMode == 32) {
        float I = uA.x;
        uint st = uint(uA.y);
        float band = floor(px.y / (uSize.y / 24.0));
        vec2 s = vec2(px.x + (h01(uint(band), st, 4u) - 0.5) * uSize.x * 0.12 * I, mod(px.y + uA.z, uSize.y));
        s = mirrorPos(s);
        vec4 o = uA.w > 0.5 ? sB(s) : sA(s);
        float n = h01(uint(px.x), uint(px.y), st + 31u);
        float k = 0.45 * I;
        return vec4(o.rgb + (vec3(n) - o.rgb) * k, o.a + (1.0 - o.a) * k);
    }
    if (uMode == 33) {
        float N = uA.x;
        vec4 o = blend2(px, px, uA.y);
        float n = h01(uint(px.x * 0.5), uint(px.y * 0.5), uint(uA.z));
        float line = h01(uint(px.y / 3.0), uint(uA.z), 5u) < 0.15 ? 0.6 : 1.0;
        return vec4(o.rgb + (vec3(n * line) - o.rgb) * N, o.a + (1.0 - o.a) * N);
    }
    if (uMode == 34) {
        float e = easeT(p);
        bool vert = uA.x > 0.5;
        bool firstHalf = vert ? px.x < uSize.x * 0.5 : px.y < uSize.y * 0.5;
        float sh = (firstHalf ? 1.0 : -1.0) * e * (vert ? uSize.y : uSize.x);
        vec2 q = vert ? vec2(px.x, px.y + sh) : vec2(px.x + sh, px.y);
        if (e < 0.9999 && q.x >= 0.0 && q.x <= uSize.x && q.y >= 0.0 && q.y <= uSize.y) return sA(q);
        return sB(px);
    }
    if (uMode == 35) {
        float d = valueNoise(vec2(px.y / (uSize.y / uA.x), 4.5)) * uA.y;
        float e = clamp(p * (1.0 + uA.y) - d, 0.0, 1.0);
        float g = e * e * e;
        float x = uA.z > 0.5 ? px.x + g * uSize.x : px.x - g * uSize.x;
        if (g < 0.9999 && x >= 0.0 && x <= uSize.x) return mix(sA(vec2(x, px.y)), sB(px), g * 0.5);
        return sB(px);
    }
    if (uMode == 36) {
        vec2 d = px - uA.xy;
        float s = clamp(length(d) / uB.x * 0.7 + fbm(px / uA.z) * 0.3, 0.0, 1.0);
        vec4 o = blend2(px, px, wipeMask(s, p, uA.w));
        float z = (s - p) / 0.04;
        float ring = exp(-z * z) * uB.y;
        return vec4(o.rgb + (uColor.rgb - o.rgb) * ring, max(o.a, ring));
    }
    if (uMode == 37) {
        vec4 a = sA(px), b = sB(px);
        vec4 lin = mix(a, b, uA.x);
        vec4 scr = vec4(1.0 - (1.0 - a.rgb) * (1.0 - b.rgb), max(a.a, b.a));
        return mix(lin, scr, uA.y);
    }
    if (uMode == 38) {
        bool vert = uA.x > 0.5;
        float along = vert ? px.y : px.x;
        if (uA.y < 0.0) along = (vert ? uSize.y : uSize.x) - along;
        float pos = uA.z, wd = uA.w;
        vec4 o = along < pos ? sB(px) : sA(px);
        float z = (along - pos) / wd;
        float g = exp(-z * z) * uB.x;
        return vec4(o.rgb + uColor.rgb * g, max(o.a, g));
    }
    if (uMode == 39) {
        float n = uA.x, sw = uSize.x / n;
        float k = min(floor(px.x / sw), n - 1.0);
        float d = n > 1.0 ? k / (n - 1.0) : 0.0;
        float th = easeT((p - d * 0.5) / 0.5) * PI, c = cos(th);
        float mid = (k + 0.5) * sw, x = px.x - mid;
        if (abs(x) > abs(c) * sw * 0.5 || abs(c) < 1e-4) return vec4(0.0);
        float light = 0.55 + 0.45 * abs(c);
        vec4 o = c > 0.0 ? sA(vec2(mid + x / c, px.y)) : sB(vec2(mid - x / c, px.y));
        return vec4(o.rgb * light, o.a);
    }
    if (uMode == 40) {
        float th = easeT(p) * PI, c = cos(th), cx = uSize.x * 0.5;
        float light = 0.55 + 0.45 * abs(c);
        if (px.x >= cx) {
            if (c > 1e-4 && px.x - cx <= c * cx) { vec4 o = sA(vec2(cx + (px.x - cx) / c, px.y)); return vec4(o.rgb * light, o.a); }
            return sB(px);
        }
        if (c < -1e-4 && cx - px.x <= -c * cx) { vec4 o = sB(vec2(cx - (cx - px.x) / -c, px.y)); return vec4(o.rgb * light, o.a); }
        return sA(px);
    }
    vec2 c = uA.xy;
    vec2 d = px - c;
    float r = length(d);
    float seg = 2.0 * PI / uA.z;
    float fa = mod(atan(d.y, d.x), seg);
    if (fa > seg * 0.5) fa = seg - fa;
    fa += uB.y;
    float k = uA.w;
    vec2 folded = c + vec2(cos(fa), sin(fa)) * (r * (1.0 - 0.3 * k));
    vec2 s = mirrorPos(px + (folded - px) * k);
    return blend2(s, s, uB.x);
}

void main() {
    vec4 c = shadeFx(vPix);
    float a = clamp(c.a, 0.0, 1.0);
    fragColor = vec4(clamp(c.rgb, vec3(0.0), vec3(a)), a);
}
)";

} // namespace tfx
