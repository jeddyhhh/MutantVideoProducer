#include "core/Retro3D.h"
#include "core/Model3D.h"

#include <QColor>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonArray>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QOpenGLShaderProgram>
#include <QPainter>
#include <QMatrix4x4>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace retro3d {
namespace {

constexpr float kPi = 3.14159265358979f;

struct Vtx {
    QVector3D p, n; // (n zero: worked out from the triangle, flat)
    float u = 0, v = 0;
    QVector3D c{1, 1, 1}; // (its colour: a model's vertex and material colours)
};
struct Tri {
    Vtx a, b, c;
    int texture = -1; // (a model's: one of its textures)
    bool twoSided = false;
};
using Mesh = std::vector<Tri>;

bool isModel(const QJsonObject& o) { return o.value(QLatin1String("shape")).toString() == QLatin1String("model"); }
std::shared_ptr<const model3d::Model> modelOf(const QJsonObject& o, QString* error = nullptr)
{
    return model3d::load(o.value(QLatin1String("model")).toString(), error);
}
// A model's animation (an index or a name; the first) and the moment in it: the layer's time (or its own "anim_time").
std::pair<int, double> animOf(const QJsonObject& o, const model3d::Model& model, double layerTime)
{
    const QJsonValue which = o.value(QLatin1String("animation"));
    int anim = which.isString() ? int(model.animations.indexOf(which.toString())) : which.toInt(0);
    if (anim >= model.animations.size())
        anim = -1;
    double t = o.contains(QLatin1String("anim_time")) ? o.value(QLatin1String("anim_time")).toDouble(0)
                                                      : layerTime * o.value(QLatin1String("anim_speed")).toDouble(1);
    const double length = model.duration(anim);
    if (!std::isfinite(t))
        t = 0;
    if (length > 0 && o.value(QLatin1String("anim_loop")).toBool(true))
        t = std::fmod(std::fmod(t, length) + length, length);
    return {anim, t};
}
double num(const QJsonObject& o, const char* key, double fallback);
// A model's pose: its parts turned on top of the animation, {"arm-left": {"rx", "ry", "rz"}} in degrees about the part's
// own axes (turned y, then x, then z, as objects are), each part taking what hangs from it along.
model3d::Bend bendOf(const QJsonObject& o, const model3d::Model& model)
{
    model3d::Bend bend;
    const QJsonObject pose = o.value(QLatin1String("pose")).toObject();
    for (auto it = pose.begin(); it != pose.end(); ++it)
        if (const int i = int(model.nodes.indexOf(it.key())); i >= 0 && !it.key().isEmpty()) {
            const QJsonObject a = it.value().toObject();
            bend.push_back({i, QQuaternion::fromAxisAndAngle(0, 1, 0, float(num(a, "ry", 0))) * QQuaternion::fromAxisAndAngle(1, 0, 0, float(num(a, "rx", 0)))
                                   * QQuaternion::fromAxisAndAngle(0, 0, 1, float(num(a, "rz", 0)))});
        }
    return bend;
}
// A model's triangles at that moment.
Mesh modelMesh(const QJsonObject& o, const model3d::Model& model, double layerTime)
{
    const auto [anim, t] = animOf(o, model, layerTime);
    Mesh m;
    const bool mouth = o.value(QLatin1String("mouth")).toBool(true);
    for (const model3d::Triangle& tr : model.pose(anim, t, o.value(QLatin1String("fit")).toBool(true), bendOf(o, model))) {
        if (tr.mouth && !mouth)
            continue;
        auto v = [](const model3d::Corner& c) { return Vtx{c.p, c.n, c.u, c.v, c.color}; };
        m.push_back({v(tr.c[0]), v(tr.c[1]), v(tr.c[2]), tr.texture, tr.twoSided});
    }
    return m;
}

double num(const QJsonObject& o, const char* key, double fallback)
{
    const double v = o.value(QLatin1String(key)).toDouble(fallback);
    return std::isfinite(v) ? std::clamp(v, -1e6, 1e6) : fallback;
}
QColor col(const QJsonObject& o, const char* key, const char* fallback)
{
    const QColor c(o.value(QLatin1String(key)).toString(QLatin1String(fallback)));
    return c.isValid() ? c : QColor(QLatin1String(fallback));
}
// A model's own texture with areas painted over ("recolor": [{"area": [left, top, right, bottom] as fractions of the
// texture, "color"}]): its shading kept (the area's darker texels stay darker), the colour new. Kept, so the same
// recolouring is the same picture (the GPU keeps one copy).
QImage recolored(const QImage& own, const QJsonArray& recolor)
{
    if (recolor.isEmpty() || own.isNull())
        return own;
    static std::mutex mutex;
    static QHash<QString, QImage> done;
    const QString key = QString::number(own.cacheKey()) + QJsonDocument(recolor).toJson(QJsonDocument::Compact);
    std::lock_guard lock(mutex);
    if (const auto it = done.constFind(key); it != done.constEnd())
        return *it;
    QImage out = own.convertToFormat(QImage::Format_ARGB32);
    for (const QJsonValue& v : recolor) {
        const QJsonArray area = v.toObject().value(QLatin1String("area")).toArray();
        const QColor c(v.toObject().value(QLatin1String("color")).toString());
        if (area.size() != 4 || !c.isValid())
            continue;
        const int x0 = std::clamp(int(std::floor(area[0].toDouble() * out.width())), 0, out.width()),
                  y0 = std::clamp(int(std::floor(area[1].toDouble() * out.height())), 0, out.height()),
                  x1 = std::clamp(int(std::ceil(area[2].toDouble() * out.width())), x0, out.width()),
                  y1 = std::clamp(int(std::ceil(area[3].toDouble() * out.height())), y0, out.height());
        int brightest = 1;
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x)
                brightest = std::max(brightest, qGray(out.pixel(x, y)));
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                const QRgb p = out.pixel(x, y);
                const double k = 0.7 + 0.3 * qGray(p) / brightest;
                out.setPixel(x, y, qRgba(int(c.red() * k), int(c.green() * k), int(c.blue() * k), qAlpha(p)));
            }
    }
    if (done.size() > 64)
        done.clear();
    done.insert(key, out);
    return out;
}
int segmentsOf(const QJsonObject& o, int fallback) { return std::clamp(o.value(QLatin1String("segments")).toInt(fallback), 3, kMaxSegments); }

// A triangle of a shape round the origin, turned to face outwards (the shapes are convex).
void outward(Mesh& m, Vtx a, Vtx b, Vtx c)
{
    const QVector3D n = QVector3D::crossProduct(b.p - a.p, c.p - a.p);
    if (n.lengthSquared() < 1e-12f)
        return;
    if (QVector3D::dotProduct(n, a.p + b.p + c.p) < 0)
        std::swap(b, c);
    m.push_back({a, b, c});
}

// A flat face: its middle, the way across it and the way up it (across x up = out), cut into n x n squares.
void face(Mesh& m, QVector3D mid, QVector3D across, QVector3D up, int n)
{
    const QVector3D out = QVector3D::crossProduct(across, up).normalized();
    auto at = [&](int i, int j) {
        const float s = float(i) / n, t = float(j) / n;
        return Vtx{mid + across * (s - 0.5f) + up * (t - 0.5f), out, s, 1 - t};
    };
    for (int j = 0; j < n; ++j)
        for (int i = 0; i < n; ++i) {
            const Vtx a = at(i, j), b = at(i + 1, j), c = at(i + 1, j + 1), d = at(i, j + 1);
            m.push_back({a, b, c});
            m.push_back({a, c, d});
        }
}

Mesh mesh(const QJsonObject& o)
{
    Mesh m;
    const QString shape = o.value(QLatin1String("shape")).toString(QStringLiteral("cube"));
    if (shape == QLatin1String("cube")) {
        const int n = std::clamp(o.value(QLatin1String("segments")).toInt(1), 1, 4);
        const QVector3D X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
        face(m, Z * 0.5f, X, Y, n);
        face(m, -Z * 0.5f, -X, Y, n);
        face(m, X * 0.5f, -Z, Y, n);
        face(m, -X * 0.5f, Z, Y, n);
        face(m, Y * 0.5f, X, -Z, n);
        face(m, -Y * 0.5f, X, Z, n);
    } else if (shape == QLatin1String("sprite")) { // (upright, facing +z: turned to the camera when drawn)
        face(m, {}, {1, 0, 0}, {0, 1, 0}, 1);
    } else if (shape == QLatin1String("disc")) { // (a blob shadow: flat, facing up)
        for (int i = 0; i < 12; ++i) {
            const float a0 = 2 * kPi * i / 12, a1 = 2 * kPi * (i + 1) / 12;
            const QVector3D up(0, 1, 0);
            m.push_back({{{}, up, 0.5f, 0.5f}, {{0.5f * std::cos(a1), 0, 0.5f * std::sin(a1)}, up, 0, 0}, {{0.5f * std::cos(a0), 0, 0.5f * std::sin(a0)}, up, 0, 0}});
        }
    } else if (shape == QLatin1String("plane")) { // (flat on the ground, facing up)
        face(m, {}, {1, 0, 0}, {0, 0, -1}, std::clamp(o.value(QLatin1String("segments")).toInt(4), 1, kMaxPlaneSegments));
    } else if (shape == QLatin1String("pyramid")) {
        const QVector3D top(0, 0.5f, 0), c[4] = {{-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, 0.5f}, {-0.5f, -0.5f, 0.5f}};
        for (int i = 0; i < 4; ++i)
            outward(m, {c[i], {}, 0, 1}, {c[(i + 1) % 4], {}, 1, 1}, {top, {}, 0.5f, 0});
        outward(m, {c[0], {}, 0, 0}, {c[1], {}, 1, 0}, {c[2], {}, 1, 1});
        outward(m, {c[0], {}, 0, 0}, {c[2], {}, 1, 1}, {c[3], {}, 0, 1});
    } else if (shape == QLatin1String("sphere")) {
        const int n = segmentsOf(o, 10), rings = std::max(2, n / 2);
        auto at = [&](int i, int j) {
            const float th = kPi * j / rings, ph = 2 * kPi * i / n;
            const QVector3D d(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
            return Vtx{d * 0.5f, d, float(i) / n, float(j) / rings};
        };
        for (int j = 0; j < rings; ++j)
            for (int i = 0; i < n; ++i) {
                outward(m, at(i, j), at(i + 1, j), at(i + 1, j + 1));
                outward(m, at(i, j), at(i + 1, j + 1), at(i, j + 1));
            }
    } else if (shape == QLatin1String("cylinder") || shape == QLatin1String("cone")) {
        const int n = segmentsOf(o, 10);
        const bool cone = shape == QLatin1String("cone");
        auto ring = [&](int i, float y, float r) { const float ph = 2 * kPi * i / n; return QVector3D(std::cos(ph) * r, y, std::sin(ph) * r); };
        for (int i = 0; i < n; ++i) {
            const float u0 = float(i) / n, u1 = float(i + 1) / n;
            const QVector3D b0 = ring(i, -0.5f, 0.5f), b1 = ring(i + 1, -0.5f, 0.5f);
            if (cone) {
                outward(m, {b0, {}, u0, 1}, {b1, {}, u1, 1}, {{0, 0.5f, 0}, {}, (u0 + u1) / 2, 0});
            } else {
                const QVector3D t0 = ring(i, 0.5f, 0.5f), t1 = ring(i + 1, 0.5f, 0.5f);
                const QVector3D n0(b0.x(), 0, b0.z()), n1(b1.x(), 0, b1.z()); // (smooth round the side)
                outward(m, {b0, n0.normalized(), u0, 1}, {b1, n1.normalized(), u1, 1}, {t1, n1.normalized(), u1, 0});
                outward(m, {b0, n0.normalized(), u0, 1}, {t1, n1.normalized(), u1, 0}, {t0, n0.normalized(), u0, 0});
                outward(m, {t0, {}, 0.5f + t0.x(), 0.5f + t0.z()}, {t1, {}, 0.5f + t1.x(), 0.5f + t1.z()}, {{0, 0.5f, 0}, {}, 0.5f, 0.5f});
            }
            outward(m, {b0, {}, 0.5f + b0.x(), 0.5f + b0.z()}, {b1, {}, 0.5f + b1.x(), 0.5f + b1.z()}, {{0, -0.5f, 0}, {}, 0.5f, 0.5f});
        }
    }
    return m;
}

// A vertex on its way to the screen: clip space, then its colour, texture place and fog; `keep`, for a reflection, how
// far it is on the reflected side of the mirror (what isn't is cut off).
struct CV {
    QVector4D c;
    float r, g, b, u, v, fog, keep;
};
CV lerp(const CV& a, const CV& b, float t)
{
    auto L = [t](float x, float y) { return x + (y - x) * t; };
    return {a.c + (b.c - a.c) * t, L(a.r, b.r), L(a.g, b.g), L(a.b, b.b), L(a.u, b.u), L(a.v, b.v), L(a.fog, b.fog), L(a.keep, b.keep)};
}
// A polygon cut where `dist` goes below 0 (n corners in, up to n + 1 out).
template <class F>
int clipBy(const CV* in, int n, CV* out, F dist)
{
    int m = 0;
    for (int i = 0; i < n; ++i) {
        const CV &a = in[i], &b = in[(i + 1) % n];
        const float da = dist(a), db = dist(b);
        if (da >= 0)
            out[m++] = a;
        if ((da >= 0) != (db >= 0))
            out[m++] = lerp(a, b, da / (da - db));
    }
    return m;
}
// On the screen (pixels), 1/w for depth and perspective.
struct SV {
    float x, y, iw, r, g, b, u, v, fog;
};
struct Draw {
    SV a, b, c;
    float depth; // (the middle's distance: the PS1 draws far to near)
    int texture; // (-1: none)
    float alpha; // (under 1: see-through, blended over what's there)
    int rank;    // (a Rank: what it is, for the order it's drawn in)
    int object;  // (its index in objects; -1 for a shadow, a reflection, the sky, the weather)
};
// The sky (behind everything), reflections (under a mirror), floors, a mirror floor (see-through, over its reflections,
// but hiding what's under it), shadows, the rest.
enum Rank { Sky, Reflect, Floor, MirrorFloor, Shadow, Rest };

const int kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};

// A frame ready to draw: its triangles on the screen in drawing order, and their pictures (CPU or GPU, the same rules).
struct Frame {
    int W = 1, H = 1;
    bool n64 = false, dither = true, fog = false, hd = false; // (hd: n64's rules, full colour, no limits)
    QColor background;
    QColor fogColor;
    std::vector<QImage> textures; // (Format_ARGB32)
    std::vector<GpuPicture> gl;   // (by texture: one already on the GPU, its QImage null; shorter: the rest aren't)
    std::vector<Draw> draws;
    float focus = 0, focusRange = 0, focusBlur = 0; // (depth of field: sharp at focus, ± range/2; blur pixels at most)
};
bool solidOf(const Draw& d) { return d.rank == MirrorFloor || (d.alpha >= 1 && d.rank != Shadow && d.rank != Sky); } // (what hides what's behind it)
float biasOf(const Draw& d) { return d.rank == Shadow ? 1.002f : 1.0f; }  // (a shadow lies just on the floor)
int alpha256(const Draw& d) { return int(std::lround(d.alpha * 256)); }

thread_local bool gpuAllowed = false;

QString S(const char* s) { return QString::fromLatin1(s); }
float hash01(quint32 x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return float(x & 0xffffff) / float(0x1000000);
}
// "shadow": true or "blob" a round one under it, "cast" its shape on the ground (0: none).
enum { NoShadow, BlobShadow, CastShadow };
int shadowKind(const QJsonObject& o)
{
    const QJsonValue v = o.value(QLatin1String("shadow"));
    if (v.isString())
        return v.toString() == QLatin1String("cast") ? CastShadow : v.toString() == QLatin1String("blob") ? BlobShadow : NoShadow;
    return v.toBool(false) ? BlobShadow : NoShadow;
}

// The biomes: a sky (top, horizon, a sun or moon, stars), fog the horizon's colour, the far light, the ground's two
// colours (and how much it mirrors: water) and the weather.
struct Biome {
    const char *name, *top, *horizon, *sun;
    int stars;
    double fogNear, fogFar;
    const char* light;
    double lx, lz, ambient;
    const char *ground1, *ground2;
    double mirror;
    const char* weather;
    double amount;
    const char* weatherColor;
};
const Biome kBiomes[] = {
    {"plains", "#4f86e0", "#b8d2f2", "#fff4c8", 0, 22, 64, "#fff2dc", -0.4, -0.6, 0.45, "#5c9a3a", "#538e34", 0, "", 0, ""},
    {"forest", "#5a86d0", "#a9c6e6", "#fff4c8", 0, 14, 50, "#f2f0d8", -0.5, -0.4, 0.4, "#3f7a2c", "#386e27", 0, "leaves", 0.15, ""},
    {"jungle", "#4f8ccc", "#9cc8b4", "", 0, 8, 36, "#fff0c8", -0.2, -0.5, 0.45, "#2f8a1e", "#297c19", 0, "rain", 0.3, ""},
    {"desert", "#4a8ee6", "#eedcb4", "#fffae0", 0, 24, 64, "#fff2d6", -0.3, -0.3, 0.55, "#dcc68a", "#d3bb7e", 0, "", 0, ""},
    {"badlands", "#6a96d8", "#e8b48a", "#fff0d0", 0, 18, 60, "#ffe4c8", -0.6, -0.3, 0.5, "#b8643a", "#a9572f", 0, "sand", 0.35, ""},
    {"savanna", "#6a9ee0", "#e6d8a2", "#fff4c0", 0, 22, 64, "#fff0c8", -0.5, -0.5, 0.5, "#a8a648", "#9c9a40", 0, "", 0, ""},
    {"snowy", "#8aa4cc", "#dde6f0", "", 0, 10, 44, "#e8f0ff", -0.3, -0.6, 0.55, "#f2f6fa", "#e3eaf2", 0, "snow", 0.6, ""},
    {"taiga", "#6c88b8", "#c4d0de", "", 0, 12, 48, "#e8eef8", -0.4, -0.6, 0.45, "#5f8058", "#55764f", 0, "snow", 0.25, ""},
    {"swamp", "#56664e", "#8c9a72", "", 0, 6, 28, "#c8d0a0", -0.3, -0.6, 0.35, "#3a4a2a", "#334224", 0.35, "rain", 0.12, ""},
    {"ocean", "#3f78d8", "#b4d0ee", "#fff6d8", 0, 26, 66, "#fff4e0", -0.4, -0.6, 0.45, "#1e5a8a", "#1b5382", 0.5, "", 0, ""},
    {"beach", "#4a8ef0", "#cfe6fa", "#fffae0", 0, 24, 64, "#fff4e0", -0.4, -0.5, 0.5, "#e8d8a0", "#e0cf96", 0, "", 0, ""},
    {"mushroom", "#7a68a8", "#cca4c4", "", 0, 10, 40, "#ffe8f0", -0.4, -0.6, 0.45, "#806878", "#755e6e", 0, "spores", 0.35, ""},
    {"storm", "#262c36", "#4a5262", "", 0, 8, 40, "#a8b0c0", -0.3, -0.6, 0.35, "#3a5a30", "#345228", 0.15, "storm", 0.8, ""},
    {"night", "#02040e", "#101c36", "#e8f0ff", 220, 14, 56, "#8494c8", -0.3, -0.6, 0.2, "#1c2c1c", "#182618", 0, "spores", 0.15, "#fff27a"},
    {"volcanic", "#1e0604", "#9a2a10", "", 0, 6, 34, "#ff8a4a", -0.3, -0.6, 0.5, "#4a1612", "#3c110e", 0, "ash", 0.6, ""},
    {"void", "#04020a", "#2a1844", "", 260, 12, 56, "#d4c4ff", -0.3, -0.6, 0.35, "#d6d6a0", "#caca94", 0, "spores", 0.3, "#c890ff"},
};
// The weather: its colour, how fast it falls (units a second; below 0 rises), the wind across (x), its size, a streak
// (rain and sand: a line that long along its fall, a pixel wide) or a square, glowing (unlit), how solid.
struct Weather {
    const char *name, *color;
    float fall, wind, size, streak;
    bool glow;
    float alpha;
};
const Weather kWeather[] = {
    {"rain", "#9fb4d8", 13, 0.8f, 0.02f, 0.5f, false, 0.55f},  {"storm", "#9fb4d8", 16, 3.0f, 0.02f, 0.6f, false, 0.6f},
    {"snow", "#ffffff", 1.3f, 0.4f, 0.07f, 0, false, 0.95f},   {"ash", "#8a8080", 0.7f, 0.6f, 0.05f, 0, false, 0.9f},
    {"leaves", "#c8862c", 1.1f, 1.2f, 0.13f, 0, false, 1},     {"sand", "#d8b47a", 1.2f, 9, 0.03f, 0.35f, false, 0.6f},
    {"spores", "#e8ffa0", -0.25f, 0.2f, 0.05f, 0, true, 0.9f},
};
// Lightning in a storm at time t: now and then a flash and a flicker (1, 0.6, else 0).
float lightning(double t)
{
    constexpr double period = 2.3;
    const double k = std::floor(t / period);
    const quint32 seed = quint32(qint64(k) & 0xffffffff);
    if (hash01(seed * 3 + 7) > 0.45f)
        return 0;
    const double at = t - (k * period + hash01(seed * 3 + 8) * (period - 0.4));
    return at >= 0 && at < 0.07 ? 1.0f : at >= 0.14 && at < 0.22 ? 0.6f : 0.0f;
}
// A layer with its biome's sky, fog, light, ground and weather where the layer doesn't give its own.
QJsonObject withBiome(QJsonObject L)
{
    const QString name = L.value(QLatin1String("biome")).toString();
    const Biome* b = nullptr;
    for (const Biome& x : kBiomes)
        if (name == QLatin1String(x.name))
            b = &x;
    if (!b)
        return L;
    auto fill = [&](const char* key, const QJsonObject& own) {
        QJsonObject o = L.value(QLatin1String(key)).toObject();
        for (auto it = own.begin(); it != own.end(); ++it)
            if (!o.contains(it.key()))
                o.insert(it.key(), it.value());
        L.insert(QLatin1String(key), o);
    };
    fill("sky", {{S("top"), S(b->top)}, {S("horizon"), S(b->horizon)}, {S("sun"), S(b->sun)}, {S("stars"), b->stars}});
    fill("fog", {{S("color"), S(b->horizon)}, {S("near"), b->fogNear}, {S("far"), b->fogFar}});
    fill("light", {{S("color"), S(b->light)}, {S("x"), b->lx}, {S("y"), -1}, {S("z"), b->lz}, {S("ambient"), b->ambient}});
    if (!L.contains(QLatin1String("weather")) && *b->weather) {
        QJsonObject w{{S("type"), S(b->weather)}, {S("amount"), b->amount}};
        if (*b->weatherColor)
            w.insert(S("color"), S(b->weatherColor));
        L.insert(QLatin1String("weather"), w);
    }
    for (const auto& [key, value] : {std::pair{"ground_plane", QJsonValue(true)}, {"ground_color", QJsonValue(S(b->ground1))},
                                     {"ground_color2", QJsonValue(S(b->ground2))}, {"ground_mirror", QJsonValue(b->mirror)}})
        if (!L.contains(QLatin1String(key)))
            L.insert(QLatin1String(key), value);
    return L;
}
QJsonObject weatherOf(const QJsonObject& L)
{
    const QJsonValue w = L.value(QLatin1String("weather"));
    return w.isString() ? QJsonObject{{S("type"), w}} : w.toObject();
}
// The ground plane a biome (or "ground_plane": true) adds: 144 across, 24 squares (its corners catch lamps' light),
// following the camera in steps of its checks so it never ends (the fog hides its edge).
constexpr int kGroundSegments = 24;
constexpr int kGroundTriangles = kGroundSegments * kGroundSegments * 2;

} // namespace

QStringList shapes()
{
    return {QStringLiteral("cube"),     QStringLiteral("plane"), QStringLiteral("pyramid"), QStringLiteral("sphere"),
            QStringLiteral("cylinder"), QStringLiteral("cone"),  QStringLiteral("sprite"),  QStringLiteral("empty"),
            QStringLiteral("model"),    QStringLiteral("light")};
}

QStringList biomes()
{
    QStringList all;
    for (const Biome& b : kBiomes)
        all << S(b.name);
    return all;
}

QJsonObject withBiomeFilled(const QJsonObject& layer) { return withBiome(layer); }

QStringList weathers()
{
    QStringList all{QStringLiteral("none")};
    for (const Weather& w : kWeather)
        all << S(w.name);
    return all;
}

int triangles(const QJsonObject& object)
{
    int n = 0;
    if (isModel(object)) {
        if (const auto m = modelOf(object))
            n = m->triangles;
    } else
        n = int(mesh(object).size());
    const int shadow = shadowKind(object);
    return n + (shadow == CastShadow ? n : shadow == BlobShadow ? 12 : 0);
}

QString check(const QJsonObject& layer)
{
    const QJsonValue style = layer.value(QLatin1String("style"));
    if (style.isString() && style.toString() != QLatin1String("ps1") && style.toString() != QLatin1String("n64")
        && style.toString() != QLatin1String("hd")) // (or keyed: it switches)
        return QStringLiteral("3D style is ps1, n64 or hd.");
    const QJsonValue objects = layer.value(QLatin1String("objects"));
    if (!objects.isUndefined() && !objects.isArray())
        return QStringLiteral("3D objects must be an array.");
    if (objects.toArray().size() > kMaxObjects)
        return QStringLiteral("3D layers: up to %1 objects.").arg(kMaxObjects);
    if (const QJsonValue b = layer.value(QLatin1String("biome")); b.isString() && !biomes().contains(b.toString()))
        return QStringLiteral("3D biomes: %1.").arg(biomes().join(QStringLiteral(", ")));
    if (const QJsonValue w = layer.value(QLatin1String("weather")); w.isString() || w.isObject()) {
        const QJsonValue type = weatherOf(layer).value(QLatin1String("type"));
        if (type.isString() && !weathers().contains(type.toString()))
            return QStringLiteral("3D weather: %1.").arg(weathers().join(QStringLiteral(", ")));
    }
    const QJsonObject full = withBiome(layer);
    int count = full.value(QLatin1String("ground_plane")).toBool(false) ? kGroundTriangles : 0;
    QHash<QString, QString> parentOf;
    for (const QJsonValue& v : objects.toArray()) {
        const QJsonObject o = v.toObject();
        if (!v.isObject() || !shapes().contains(o.value(QLatin1String("shape")).toString(QStringLiteral("cube"))))
            return QStringLiteral("3D shapes: %1.").arg(shapes().join(QStringLiteral(", ")));
        if (isModel(o)) { // (a model file that's missing isn't drawn, like a missing texture; one that's broken is refused)
            const QJsonValue path = o.value(QLatin1String("model"));
            if (!path.isString() || path.toString().isEmpty())
                return QStringLiteral("3D models need \"model\": the path of an .obj, .gltf or .glb file.");
            QString error;
            const auto m = modelOf(o, &error);
            if (!m && QFileInfo::exists(path.toString()))
                return error;
            if (m && m->triangles > kMaxTriangles)
                return QStringLiteral("%1 has %2 triangles; 3D layers draw up to %3 (make it simpler in a 3D program first).")
                    .arg(QFileInfo(path.toString()).fileName())
                    .arg(m->triangles)
                    .arg(kMaxTriangles);
        }
        if (const QJsonValue r = o.value(QLatin1String("recolor")); !r.isUndefined()) {
            bool ok = r.isArray() && r.toArray().size() <= 64;
            for (const QJsonValue& v : r.toArray()) {
                const QJsonArray area = v.toObject().value(QLatin1String("area")).toArray();
                ok = ok && area.size() == 4 && QColor(v.toObject().value(QLatin1String("color")).toString()).isValid();
                for (const QJsonValue& n : area)
                    ok = ok && n.isDouble() && n.toDouble() >= 0 && n.toDouble() <= 1;
            }
            if (!ok)
                return QStringLiteral("3D \"recolor\": up to 64 [{\"area\": [left, top, right, bottom] (0-1 of the texture), \"color\"}].");
        }
        if (const QJsonValue sh = o.value(QLatin1String("shadow")); sh.isString() && sh.toString() != QLatin1String("cast") && sh.toString() != QLatin1String("blob"))
            return QStringLiteral("3D shadows: true (round, under it), \"blob\" (the same) or \"cast\" (its shape, along the light).");
        count += triangles(o);
        const QString id = o.value(QLatin1String("id")).toString();
        if (!id.isEmpty() && parentOf.contains(id))
            return QStringLiteral("3D object ids must be different (\"%1\" twice).").arg(id);
        if (!id.isEmpty())
            parentOf.insert(id, o.value(QLatin1String("parent")).toString());
    }
    QHash<QString, QJsonObject> byId;
    for (const QJsonValue& v : objects.toArray())
        if (const QString id = v.toObject().value(QLatin1String("id")).toString(); !id.isEmpty())
            byId.insert(id, v.toObject());
    for (const QJsonValue& v : objects.toArray()) {
        if (const QString t = v.toObject().value(QLatin1String("target")).toString(); !t.isEmpty() && !parentOf.contains(t))
            return QStringLiteral("3D light target \"%1\" isn't an object id in this layer.").arg(t);
        if (const QJsonValue bone = v.toObject().value(QLatin1String("bone")); !bone.isUndefined() && !bone.toString().isEmpty()) {
            const QJsonObject parent = byId.value(v.toObject().value(QLatin1String("parent")).toString());
            if (!bone.isString() || !isModel(parent))
                return QStringLiteral("3D \"bone\": the name of a part of the model that is the object's parent.");
            if (const auto m = modelOf(parent); m && !m->nodes.contains(bone.toString())) {
                QStringList parts = m->nodes;
                parts.removeAll(QString());
                return QStringLiteral("%1 has no part \"%2\" (its parts: %3).")
                    .arg(QFileInfo(parent.value(QLatin1String("model")).toString()).fileName(), bone.toString(), parts.join(QStringLiteral(", ")));
            }
        }
        if (const QJsonValue pose = v.toObject().value(QLatin1String("pose")); !pose.isUndefined()) {
            if (!pose.isObject() || !isModel(v.toObject()))
                return QStringLiteral("3D \"pose\": on a model, {part: {rx, ry, rz}} with its parts' names.");
            const QJsonObject turns = pose.toObject();
            if (const auto m = modelOf(v.toObject()))
                for (auto it = turns.begin(); it != turns.end(); ++it)
                    if (!m->nodes.contains(it.key()) || it.key().isEmpty() || !it.value().isObject()) {
                        QStringList parts = m->nodes;
                        parts.removeAll(QString());
                        return QStringLiteral("3D pose: %1 has no part \"%2\" (its parts: %3), or its turn isn't {rx, ry, rz}.")
                            .arg(QFileInfo(v.toObject().value(QLatin1String("model")).toString()).fileName(), it.key(), parts.join(QStringLiteral(", ")));
                    }
        }
        QString p = v.toObject().value(QLatin1String("parent")).toString();
        for (int depth = 0; !p.isEmpty(); ++depth, p = parentOf.value(p)) {
            if (!parentOf.contains(p))
                return QStringLiteral("3D parent \"%1\" isn't an object id in this layer.").arg(p);
            if (depth >= 16)
                return QStringLiteral("3D parents: 16 deep at most, and never round in a circle.");
        }
    }
    if (const QString id = layer.value(QLatin1String("focus")).toObject().value(QLatin1String("target")).toString(); !id.isEmpty() && !parentOf.contains(id))
        return QStringLiteral("3D focus target \"%1\" isn't an object id in this layer.").arg(id);
    const QJsonObject cam = layer.value(QLatin1String("camera")).toObject();
    for (const char* key : {"target", "follow"}) {
        const QString id = cam.value(QLatin1String(key)).toString();
        if (!id.isEmpty() && !parentOf.contains(id))
            return QStringLiteral("The 3D camera's %1 \"%2\" isn't an object id in this layer.").arg(QLatin1String(key), id);
    }
    if (const QJsonValue fr = cam.value(QLatin1String("frame")); !fr.isUndefined() && !fr.isObject() // (keyed: as keyed)
        && !(fr.isDouble() ? fr.toDouble() > 0 : QStringList{QStringLiteral("close"), QStringLiteral("medium"), QStringLiteral("wide")}.contains(fr.toString())))
        return QStringLiteral("The 3D camera's frame: close, medium, wide or how many units high (with a target to frame).");
    if (count > kMaxTriangles)
        return QStringLiteral("3D layers: up to %1 triangles (these objects make %2; use fewer segments).").arg(kMaxTriangles).arg(count);
    return {};
}

// The layer's triangles, lit, on the screen and in the order they're drawn in: the sky, reflections, floors, shadows,
// the objects and the weather.
// The picture ("@n") an object shows, or -1.
static int pictureNumber(const QJsonObject& o)
{
    const QString t = o.value(QLatin1String("texture")).toString();
    bool ok = false;
    const int i = t.startsWith(QLatin1Char('@')) ? t.mid(1).toInt(&ok) : -1;
    return ok ? i : -1;
}

// (`gl`: the pictures ("@n") already on the GPU, for drawing there only)
static Frame prepare(const QJsonObject& layer, QSize pixels, const std::function<QImage(const QJsonObject&)>& texture, Seen* seen,
                     const std::vector<GpuPicture>* gl = nullptr)
{
    const QJsonObject L = withBiome(layer);
    Frame f;
    const QString style = L.value(QLatin1String("style")).toString();
    f.hd = style == QLatin1String("hd");
    const int W = f.W = std::clamp(pixels.width(), 1, f.hd ? kHdWidth : kMaxLines * 4),
              H = f.H = std::clamp(pixels.height(), 1, f.hd ? kHdHeight : kMaxLines);
    f.background = col(L, "background", "#00000000"); // (clear by default: the 3D sits over the layers below)
    const bool n64 = f.n64 = f.hd || style == QLatin1String("n64");
    f.dither = !f.hd && L.value(QLatin1String("dither")).toBool(true);
    const QJsonArray objects = L.value(QLatin1String("objects")).toArray();
    const int count = std::min<int>(objects.size(), kMaxObjects);
    const double layerTime = num(L, "time", 0); // (models' animations play by it, and the weather)

    // Where each object is: its parent's place, moved and turned (a parent's size doesn't stretch its children).
    QHash<QString, int> index;
    for (int k = 0; k < count; ++k)
        if (const QString id = objects[k].toObject().value(QLatin1String("id")).toString(); !id.isEmpty() && !index.contains(id))
            index.insert(id, k);
    std::vector<QMatrix4x4> frames(static_cast<size_t>(count));
    std::vector<char> state(size_t(count), 0), shown(size_t(count), 1);
    std::function<void(int, int)> place = [&](int k, int depth) {
        if (state[size_t(k)] == 2)
            return;
        const QJsonObject o = objects[k].toObject();
        QMatrix4x4 f;
        const QJsonValue seen = o.value(QLatin1String("visible"));
        bool visible = seen.isDouble() ? seen.toDouble() != 0 : seen.toBool(true); // (0/1 too, as keys give)
        const int p = index.value(o.value(QLatin1String("parent")).toString(), -1);
        if (p >= 0 && state[size_t(p)] != 1 && depth < 16) { // (a circle is refused when checked; here it's just cut)
            state[size_t(k)] = 1;
            place(p, depth + 1);
            f = frames[size_t(p)];
            visible = visible && shown[size_t(p)];
            // On a part of a model ("bone"): placed against the model as made, it moves as that part moves.
            const QJsonObject po = objects[p].toObject();
            if (const QString bone = o.value(QLatin1String("bone")).toString(); !bone.isEmpty() && isModel(po))
                if (const auto m = modelOf(po)) {
                    const float s = float(num(po, "scale", 1)), sx = s * float(num(po, "sx", 1)), sy = s * float(num(po, "sy", 1)),
                                sz = s * float(num(po, "sz", 1));
                    if (std::abs(sx) > 1e-6f && std::abs(sy) > 1e-6f && std::abs(sz) > 1e-6f) {
                        QMatrix4x4 g; // (the model's own size and joint, as it's drawn)
                        g.scale(sx, sy, sz);
                        g.translate(-float(num(po, "pivot_x", 0)), -float(num(po, "pivot_y", 0)), -float(num(po, "pivot_z", 0)));
                        const auto [anim, t] = animOf(po, *m, layerTime);
                        f = f * g * m->nodeMotion(anim, t, po.value(QLatin1String("fit")).toBool(true), bone, bendOf(po, *m)) * g.inverted();
                    }
                }
        }
        f.translate(float(num(o, "x", 0)), float(num(o, "y", 0)), float(num(o, "z", 0)));
        f.rotate(float(num(o, "ry", 0)), 0, 1, 0);
        f.rotate(float(num(o, "rx", 0)), 1, 0, 0);
        f.rotate(float(num(o, "rz", 0)), 0, 0, 1);
        frames[size_t(k)] = f;
        shown[size_t(k)] = visible;
        state[size_t(k)] = 2;
    };
    for (int k = 0; k < count; ++k)
        place(k, 0);
    auto worldOf = [&](const QString& id) { const int k = index.value(id, -1); return k >= 0 ? frames[size_t(k)].map(QVector3D()) : QVector3D(); };

    // The camera: where it is (or that far from an object it follows), what it looks at (or the object it watches), how wide.
    const QJsonObject cam = L.value(QLatin1String("camera")).toObject();
    QVector3D eye(num(cam, "x", 0), num(cam, "y", 1.5), num(cam, "z", 5));
    QVector3D look(num(cam, "look_x", 0), num(cam, "look_y", 0), num(cam, "look_z", 0));
    if (const QString id = cam.value(QLatin1String("follow")).toString(); !id.isEmpty())
        eye += worldOf(id);
    if (const QString id = cam.value(QLatin1String("target")).toString(); !id.isEmpty())
        look += worldOf(id);
    const float fov = float(std::clamp(num(cam, "fov", 60), 10.0, 150.0));
    // "frame": the target shown close (head and shoulders), medium (from the waist), wide (all of it, room round it) or
    // a number of units high: the camera keeps its direction from the target, at the distance that frames it.
    if (const int k = index.value(cam.value(QLatin1String("target")).toString(), -1); k >= 0 && cam.contains(QLatin1String("frame"))) {
        const QJsonObject t = objects[k].toObject();
        const QJsonValue fr = cam.value(QLatin1String("frame"));
        const float s = float(num(t, "scale", 1)), h = std::max(0.01f, std::abs(s * float(num(t, "sy", 1))));
        const QVector3D middle = frames[size_t(k)].map(QVector3D(-s * float(num(t, "sx", 1) * num(t, "pivot_x", 0)), -h * float(num(t, "pivot_y", 0)),
                                                                 -s * float(num(t, "sz", 1) * num(t, "pivot_z", 0))));
        const QString kind = fr.toString();
        const float shown = fr.isDouble() ? float(std::max(0.01, fr.toDouble())) : kind == QLatin1String("close") ? 0.45f * h : kind == QLatin1String("medium") ? 0.9f * h : 1.8f * h;
        const float up = kind == QLatin1String("close") ? 0.28f * h : kind == QLatin1String("medium") ? 0.12f * h : 0;
        look += middle - frames[size_t(k)].map(QVector3D()) + QVector3D(0, up, 0);
        const QVector3D away = (eye - look).lengthSquared() > 1e-8f ? (eye - look).normalized() : QVector3D(0, 0, 1);
        eye = look + away * (shown / 2 / std::tan(fov * kPi / 360));
    }
    if ((look - eye).lengthSquared() < 1e-8f)
        look = eye + QVector3D(0, 0, -1);
    QMatrix4x4 view, proj;
    view.lookAt(eye, look, std::abs(QVector3D::dotProduct((look - eye).normalized(), {0, 1, 0})) > 0.999f ? QVector3D(0, 0, -1) : QVector3D(0, 1, 0));
    if (const float roll = float(num(cam, "roll", 0)); roll != 0) { // (the camera tipped sideways: the picture turns the other way)
        QMatrix4x4 r;
        r.rotate(roll, 0, 0, 1);
        view = r * view;
    }
    proj.perspective(fov, float(W) / H, 0.05f, 1000.0f);
    const QMatrix4x4 viewProj = proj * view;
    const float focal = H * 0.5f / std::tan(fov * kPi / 360); // (pixels a thing 1 across, 1 away, takes)

    // Depth of field: sharp at a distance (or on an object), blurring further from it.
    const QJsonObject focusO = L.value(QLatin1String("focus")).toObject();
    f.focusBlur = float(std::clamp(num(focusO, "blur", 0), 0.0, 8.0));
    f.focusRange = float(std::max(0.0, num(focusO, "range", 1)));
    f.focus = float(std::max(0.05, num(focusO, "distance", 5)));
    if (const QString id = focusO.value(QLatin1String("target")).toString(); !id.isEmpty() && index.contains(id))
        f.focus = std::max(0.05f, -view.map(worldOf(id)).z());

    // One light from far away, the light everywhere (lightning in a storm brightens it), and the lamps.
    const QJsonObject light = L.value(QLatin1String("light")).toObject();
    QVector3D toLight = -QVector3D(num(light, "x", -0.4), num(light, "y", -1), num(light, "z", -0.6));
    toLight = toLight.lengthSquared() > 0 ? toLight.normalized() : QVector3D(0, 1, 0);
    const QColor lc = col(light, "color", "#ffffff");
    const QVector3D sun(lc.redF(), lc.greenF(), lc.blueF());
    float ambient = float(std::clamp(num(light, "ambient", 0.35), 0.0, 1.0));
    const QJsonObject fogO = L.value(QLatin1String("fog")).toObject();
    const QColor fc = col(fogO, "color", "#000000");
    const float fogNear = float(num(fogO, "near", 10)), fogFar = float(num(fogO, "far", 0));
    const bool fog = f.fog = !fogO.isEmpty() && fogFar > fogNear;
    f.fogColor = fc;
    auto fogAt = [&](float dist) { return fog ? std::clamp((dist - fogNear) / (fogFar - fogNear), 0.0f, 1.0f) : 0.0f; };
    const float ground = float(num(L, "ground", 0));
    const float shadowAlpha = float(std::clamp(num(L, "shadow_opacity", 0.5), 0.0, 1.0));
    const float corrupt = float(std::clamp(num(L, "corrupt_models", 0), 0.0, 1.0)); // (models torn, the badly decimated look)
    const QJsonObject weatherO = weatherOf(L);
    const Weather* weather = nullptr;
    for (const Weather& w : kWeather)
        if (weatherO.value(QLatin1String("type")).toString() == QLatin1String(w.name))
            weather = &w;
    const float weatherAmount = float(std::clamp(num(weatherO, "amount", 0.5), 0.0, 1.0));
    const float flash = weather && QLatin1String(weather->name) == QLatin1String("storm") ? lightning(layerTime) * std::min(1.0f, weatherAmount * 1.5f) : 0.0f;
    ambient = std::max(ambient, 0.9f * flash);

    // Lamps (as the consoles lit things: at the corners, the colour in between blended): a point light shines all round,
    // fading to nothing at its range; a spot only within its angle, down its own -y (or at its target).
    struct Lamp {
        QVector3D at, dir, color;
        float range, cosOuter, cosInner;
        bool spot;
    };
    std::vector<Lamp> lamps;
    for (int k = 0; k < count; ++k) {
        const QJsonObject o = objects[k].toObject();
        if (o.value(QLatin1String("shape")).toString() != QLatin1String("light") || !shown[size_t(k)])
            continue;
        Lamp l;
        l.at = frames[size_t(k)].map(QVector3D());
        const QColor c = col(o, "color", "#ffffff");
        l.color = QVector3D(c.redF(), c.greenF(), c.blueF()) * float(std::clamp(num(o, "intensity", 1), 0.0, 16.0));
        l.range = float(std::max(0.01, num(o, "range", 6)));
        l.spot = o.value(QLatin1String("kind")).toString() == QLatin1String("spot");
        const QString target = o.value(QLatin1String("target")).toString();
        l.dir = !target.isEmpty() && index.contains(target) ? worldOf(target) - l.at : frames[size_t(k)].mapVector({0, -1, 0});
        l.dir = l.dir.lengthSquared() > 1e-10f ? l.dir.normalized() : QVector3D(0, -1, 0);
        const double angle = std::clamp(num(o, "angle", 30), 1.0, 89.0), soft = std::clamp(num(o, "softness", 0.3), 0.0, 1.0);
        l.cosOuter = float(std::cos(angle * kPi / 180));
        l.cosInner = std::max(l.cosOuter + 1e-4f, float(std::cos(angle * (1 - soft) * kPi / 180)));
        lamps.push_back(l);
    }
    if (int(lamps.size()) > kMaxLights) { // (more than the console could: the nearest the camera light the picture)
        std::stable_sort(lamps.begin(), lamps.end(), [&](const Lamp& a, const Lamp& b) { return (a.at - eye).lengthSquared() < (b.at - eye).lengthSquared(); });
        lamps.resize(kMaxLights);
    }
    auto lightAt = [&](const QVector3D& w, const QVector3D& n) {
        QVector3D sum = QVector3D(ambient, ambient, ambient) + sun * (std::max(0.0f, QVector3D::dotProduct(n, toLight)) * (1 - ambient));
        for (const Lamp& l : lamps) {
            QVector3D v = l.at - w;
            const float dist = v.length();
            if (dist >= l.range || dist < 1e-6f)
                continue;
            v /= dist;
            float k = std::max(0.0f, QVector3D::dotProduct(n, v)) * (1 - (dist / l.range) * (dist / l.range));
            if (l.spot)
                k *= std::clamp((QVector3D::dotProduct(-v, l.dir) - l.cosOuter) / (l.cosInner - l.cosOuter), 0.0f, 1.0f);
            sum += l.color * k;
        }
        return sum;
    };

    // A mirror: the first object with "mirror" (a floor of water, ice, a polished hall), or the ground's. What's above
    // it is drawn again upside down under it, and the mirror over that, see-through by its amount.
    int mirrorObject = -1;
    float mirrorY = ground;
    for (int k = 0; k < count && mirrorObject < 0; ++k)
        if (shown[size_t(k)] && num(objects[k].toObject(), "mirror", 0) > 0) {
            mirrorObject = k;
            mirrorY = frames[size_t(k)].map(QVector3D()).y();
        }
    const bool groundPlane = L.value(QLatin1String("ground_plane")).toBool(false);
    const float groundMirror = groundPlane ? float(std::clamp(num(L, "ground_mirror", 0), 0.0, 1.0)) : 0.0f;
    const bool mirrorOn = mirrorObject >= 0 || groundMirror > 0;

    // The sky's colours (also what chrome reflects).
    const QJsonObject skyO = L.value(QLatin1String("sky")).toObject();
    QColor skyTop = col(skyO, "top", "#4a70b8"), skyHorizon = col(skyO, "horizon", "#d8e4f0");
    if (flash > 0) {
        auto lighten = [&](QColor c) { return QColor::fromRgbF(c.redF() + (0.88 - c.redF()) * flash, c.greenF() + (0.9 - c.greenF()) * flash, c.blueF() + (1 - c.blueF()) * flash); };
        skyTop = lighten(skyTop);
        skyHorizon = lighten(skyHorizon);
    }

    std::vector<QImage>& textures = f.textures;
    std::vector<Draw>& draws = f.draws;
    int budget = kMaxTriangles;
    const int cap = f.hd ? kTextureHd : n64 ? kTextureN64 : kTexturePs1;
    auto checker = [](QColor c1, QColor c2, int n) {
        QImage t(64, 64, QImage::Format_ARGB32);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x)
                t.setPixel(x, y, ((x * n / 64) + (y * n / 64)) % 2 ? c2.rgba() : c1.rgba());
        return t;
    };
    // Chrome without a picture of its own reflects the sky over a dark ground (an N64 metal look).
    auto chromeTexture = [&] {
        QImage t(64, 64, QImage::Format_ARGB32);
        const QColor dark = col(L, "ground_color", "#3a3630").darker(160);
        for (int y = 0; y < 64; ++y) {
            const float k = y / 31.0f;
            const QColor c = y < 32 ? QColor::fromRgbF(skyTop.redF() + (skyHorizon.redF() - skyTop.redF()) * k, skyTop.greenF() + (skyHorizon.greenF() - skyTop.greenF()) * k,
                                                       skyTop.blueF() + (skyHorizon.blueF() - skyTop.blueF()) * k)
                               : y < 35 ? QColor(Qt::white) : dark;
            for (int x = 0; x < 64; ++x)
                t.setPixel(x, y, c.rgba());
        }
        return t;
    };

    struct Look {
        QColor color;
        int texture = -1;
        int modelBase = -1; // (a model's own textures start here; -1: its triangles all show `texture`)
        bool unlit = false, twoSided = false, flat = false, chrome = false;
        float tile = 1, alpha = 1;
        int rank = Rest;
    };
    // A shape's triangles lit, cut at the near plane, put on the screen and kept to draw. `mirrored`: its reflection
    // (lit where it is, drawn under the mirror, what's below the mirror cut off).
    auto submit = [&](const Mesh& m, const QMatrix4x4& model, const Look& lk, int object, bool mirrored = false) {
        const QMatrix4x4 normals = model.inverted().transposed();
        for (const Tri& tri : m) {
            const QVector3D flat = QVector3D::crossProduct(tri.b.p - tri.a.p, tri.c.p - tri.a.p).normalized();
            const int textureNow = lk.modelBase >= 0 ? (tri.texture >= 0 ? lk.modelBase + tri.texture : -1) : lk.texture;
            CV v[3];
            const Vtx* src[3] = {&tri.a, &tri.b, &tri.c};
            for (int i = 0; i < 3; ++i) {
                QVector3D w = model.map(src[i]->p);
                const QVector3D n = normals.mapVector(src[i]->n.isNull() || lk.flat ? flat : src[i]->n).normalized();
                const QVector3D lit = lk.unlit ? QVector3D(1, 1, 1) : lightAt(w, n);
                float keep = 1;
                if (mirrored) {
                    keep = w.y() - mirrorY;
                    w.setY(2 * mirrorY - w.y());
                }
                float u = src[i]->u * lk.tile, tv = src[i]->v * lk.tile;
                if (lk.chrome) { // (the texture is what's round it: looked up by which way the surface faces on the screen)
                    const QVector3D e = view.mapVector(n).normalized();
                    u = 0.5f + 0.5f * e.x();
                    tv = 0.5f - 0.5f * e.y();
                }
                const QVector3D& vc = src[i]->c;
                v[i] = {viewProj * QVector4D(w, 1),
                        float(lk.color.redF()) * vc.x() * std::min(1.0f, lit.x()),
                        float(lk.color.greenF()) * vc.y() * std::min(1.0f, lit.y()),
                        float(lk.color.blueF()) * vc.z() * std::min(1.0f, lit.z()),
                        u,
                        tv,
                        fogAt(-view.map(w).z()),
                        keep};
            }
            // A reflection keeps what's under the mirror; then what's behind the camera is cut off (z >= -w).
            CV cut[4], poly[5];
            const int nc = mirrored ? clipBy(v, 3, cut, [](const CV& c) { return c.keep; }) : 0;
            const int np = clipBy(mirrored ? cut : v, mirrored ? nc : 3, poly, [](const CV& c) { return c.c.z() + c.c.w(); });
            for (int i = 1; i + 1 < np; ++i) {
                SV sv[3];
                const CV* c3[3] = {&poly[0], &poly[i], &poly[i + 1]};
                for (int j = 0; j < 3; ++j) {
                    const CV& c = *c3[j];
                    const float iw = 1.0f / std::max(1e-6f, c.c.w());
                    float x = (c.c.x() * iw + 1) * 0.5f * W, y = (1 - c.c.y() * iw) * 0.5f * H;
                    if (!n64) { // (the PS1 has no fractions of a pixel: the wobble)
                        x = std::round(x);
                        y = std::round(y);
                    }
                    sv[j] = {x, y, iw, c.r, c.g, c.b, c.u, c.v, c.fog};
                }
                const float area = (sv[1].x - sv[0].x) * (sv[2].y - sv[0].y) - (sv[1].y - sv[0].y) * (sv[2].x - sv[0].x);
                const bool away = mirrored ? area < 0 : area > 0; // (the screen's y runs down: facing us is negative; a reflection turns it round)
                if (area == 0 || (away && !lk.twoSided && !tri.twoSided))
                    continue;
                draws.push_back({sv[0], sv[1], sv[2], (c3[0]->c.w() + c3[1]->c.w() + c3[2]->c.w()) / 3, textureNow, lk.alpha, lk.rank, object});
            }
        }
    };
    // Two triangles on the screen as they are (the sky, the weather).
    auto quad = [&](const SV& a, const SV& b, const SV& c, const SV& d, float alpha, int rank, float depth) {
        auto tri = [&](const SV& p, const SV& q, const SV& r) {
            if ((q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x) != 0)
                draws.push_back({p, q, r, depth, -1, alpha, rank, -1});
        };
        tri(a, b, c);
        tri(a, c, d);
    };

    // The ground plane (a biome's): first of the floors.
    if (groundPlane) {
        constexpr float step = 8, across = 144;
        QMatrix4x4 at;
        at.translate(std::round(eye.x() / step) * step, ground, std::round(eye.z() / step) * step);
        at.scale(across, 1, across);
        textures.push_back(checker(col(L, "ground_color", "#5c9a3a"), col(L, "ground_color2", "#538e34"), 2));
        Look g;
        g.color = Qt::white;
        g.texture = int(textures.size()) - 1;
        g.tile = across / step;
        g.rank = groundMirror > 0 ? MirrorFloor : Floor;
        g.alpha = 1 - groundMirror;
        budget -= kGroundTriangles;
        if (g.alpha > 0.002f)
            submit(mesh(QJsonObject{{S("shape"), S("plane")}, {S("segments"), kGroundSegments}}), at, g, -1);
    }

    // A cast shadow: the shape flattened onto the ground along the far light (kept off the horizon).
    QVector3D slant = toLight;
    slant.setY(std::max(slant.y(), 0.15f));
    const float ax = slant.x() / slant.y(), az = slant.z() / slant.y();
    const QMatrix4x4 flatten(1, -ax, 0, ax * ground, 0, 0, 0, ground + 0.002f, 0, -az, 1, az * ground, 0, 0, 0, 1);

    for (int k = 0; k < count; ++k) {
        const QJsonObject o = objects[k].toObject();
        const QString shape = o.value(QLatin1String("shape")).toString(QStringLiteral("cube"));
        if (!shown[size_t(k)] || shape == QLatin1String("light")) // (an empty draws nothing but can still have a shadow; a lamp only lights)
            continue;
        const int shadow = shadowKind(o);
        const std::shared_ptr<const model3d::Model> loaded = isModel(o) ? modelOf(o) : nullptr;
        Mesh m = loaded ? modelMesh(o, *loaded, layerTime) : mesh(o);
        if (loaded && corrupt > 0) {
            // Corrupted models: the same triangles gone every frame (holes you see through), a few pulled into spikes.
            const quint32 seed = quint32(qHash(o.value(QLatin1String("id")).toString()));
            Mesh torn;
            torn.reserve(m.size());
            for (size_t i = 0; i < m.size(); ++i) {
                const float h = hash01(seed ^ quint32(i * 2654435761u));
                if (h < corrupt * 0.45f)
                    continue;
                torn.push_back(m[i]);
                if (h < corrupt * 0.55f) { // (a corner dragged out along the face: a spike)
                    auto& tri = torn.back();
                    const QVector3D mid = (tri.a.p + tri.b.p + tri.c.p) / 3;
                    tri.a.p = mid + (tri.a.p - mid) * (1.5f + 2.5f * corrupt);
                }
            }
            m.swap(torn);
        }
        const int cost = int(m.size()) + (shadow == CastShadow ? int(m.size()) : shadow == BlobShadow ? 12 : 0);
        if (cost > budget)
            break; // (the limit: what's left isn't drawn)
        budget -= cost;

        const float s = float(num(o, "scale", 1)), sx = s * float(num(o, "sx", 1)), sy = s * float(num(o, "sy", 1)), sz = s * float(num(o, "sz", 1));
        const QVector3D at = frames[size_t(k)].map(QVector3D());
        QMatrix4x4 model;
        const bool sprite = shape == QLatin1String("sprite");
        if (sprite) { // (always facing the camera; upright ones only turn about y, like trees)
            QVector3D toEye = eye - at;
            if (o.value(QLatin1String("upright")).toBool(false))
                toEye.setY(0);
            toEye = toEye.lengthSquared() > 1e-8f ? toEye.normalized() : QVector3D(0, 0, 1);
            QVector3D right = QVector3D::crossProduct({0, 1, 0}, toEye);
            right = right.lengthSquared() > 1e-8f ? right.normalized() : QVector3D(1, 0, 0);
            const QVector3D up = QVector3D::crossProduct(toEye, right);
            model.translate(at);
            model *= QMatrix4x4(right.x(), up.x(), toEye.x(), 0, right.y(), up.y(), toEye.y(), 0, right.z(), up.z(), toEye.z(), 0, 0, 0, 0, 1);
            model.rotate(float(num(o, "rz", 0)), 0, 0, 1);
        } else
            model = frames[size_t(k)];
        model.scale(sx, sy, sz);
        model.translate(-float(num(o, "pivot_x", 0)), -float(num(o, "pivot_y", 0)), -float(num(o, "pivot_z", 0)));

        // Its picture: a texture or video (made small, as the consoles' were), or a checkerboard of its two colours;
        // chrome reflects its picture, or the sky.
        Look lk;
        lk.chrome = o.value(QLatin1String("chrome")).toBool(false);
        QImage t;
        const int onGpu = gl && !m.empty() ? pictureNumber(o) : -1;
        if (onGpu >= 0 && onGpu < int(gl->size()) && (*gl)[size_t(onGpu)].tex) { // (already small: as texture() gives it)
            textures.emplace_back();
            f.gl.resize(textures.size());
            f.gl.back() = (*gl)[size_t(onGpu)];
            lk.texture = int(textures.size()) - 1;
        } else if (o.value(QLatin1String("texture")).toString() == QLatin1String("checker"))
            t = checker(col(o, "color1", "#ffffff"), col(o, "color2", "#808080"), std::clamp(o.value(QLatin1String("checks")).toInt(8), 1, 32));
        else if (texture && !m.empty())
            t = texture(o);
        if (t.isNull() && lk.texture < 0 && lk.chrome && !m.empty()) // (not over a picture already on the GPU)
            t = chromeTexture();
        if (!t.isNull()) {
            if (t.width() > cap || t.height() > cap)
                t = t.scaled(cap, cap, Qt::KeepAspectRatio, Qt::FastTransformation);
            textures.push_back(t.convertToFormat(QImage::Format_ARGB32));
            lk.texture = int(textures.size()) - 1;
        } else if (loaded) { // (a model's own textures, unless the object gives it one)
            lk.modelBase = int(textures.size());
            const QJsonArray recolor = o.value(QLatin1String("recolor")).toArray();
            for (const QImage& own : loaded->textures) {
                const QImage mine = recolored(own, recolor);
                textures.push_back(mine.width() > cap || mine.height() > cap ? mine.scaled(cap, cap, Qt::KeepAspectRatio, Qt::FastTransformation) : mine);
            }
        }
        lk.color = col(o, "color", lk.texture >= 0 || loaded ? "#ffffff" : "#c0c0c0");
        lk.unlit = o.value(QLatin1String("unlit")).toBool(sprite);
        lk.twoSided = o.value(QLatin1String("double_sided")).toBool(sprite);
        lk.flat = o.value(QLatin1String("flat")).toBool(false);
        lk.tile = float(num(o, "tile", 1));
        lk.alpha = float(std::clamp(num(o, "opacity", 1), 0.0, 1.0));
        lk.rank = k == mirrorObject ? MirrorFloor : o.value(QLatin1String("floor")).toBool(false) ? Floor : Rest;
        if (k == mirrorObject)
            lk.alpha *= 1 - float(std::clamp(num(o, "mirror", 0), 0.0, 1.0));
        if (lk.alpha > 0.002f)
            submit(m, model, lk, k);
        if (mirrorOn && lk.rank == Rest && lk.alpha > 0.002f) { // (its reflection; floors aren't reflected)
            Look r = lk;
            r.rank = Reflect;
            submit(m, model, r, -1, true);
        }

        Look dark;
        dark.color = Qt::black;
        dark.unlit = true;
        dark.twoSided = true;
        dark.alpha = shadowAlpha;
        dark.rank = Shadow;
        if (shadow == BlobShadow) { // (a round one on the ground under it: the N64's way; the PS1's games did it too)
            const float r = float(num(o, "shadow_size", 0.5 * std::max(std::abs(sx), std::abs(sz)) * 2));
            QMatrix4x4 disc;
            disc.translate(at.x(), ground + 0.002f, at.z());
            disc.scale(r, 1, r);
            submit(mesh(QJsonObject{{QStringLiteral("shape"), QStringLiteral("disc")}}), disc, dark, -1);
        } else if (shadow == CastShadow) // (its shape flattened on the ground, as some of their games did)
            submit(m, flatten * model, dark, -1);
    }

    // The weather: drops, flakes, ash, leaves, sand or spores filling a box round the camera, each where its fall (and
    // the wind) has taken it by now, wrapping round the box, so it's the same at the same time; fogged with distance.
    if (weather && weatherAmount > 0) {
        const int n = int(std::lround(weatherAmount * kMaxWeather));
        const float wind = float(num(weatherO, "wind", weather->wind));
        const QColor wc = col(weatherO, "color", weather->color);
        const QVector3D vel(wind, -weather->fall, 0), box(28, 16, 28), lo = eye - QVector3D(14, 6, 14);
        const float bright = weather->glow ? 1.0f : std::min(1.0f, ambient + 0.6f * (1 - ambient)) * (1 + 0.3f * flash);
        const float t = float(layerTime);
        auto wrap = [](float v, float from, float size) { return from + std::fmod(std::fmod(v - from, size) + size, size); };
        auto onScreen = [&](const QVector3D& p, float& x, float& y, float& w) {
            const QVector4D c = viewProj * QVector4D(p, 1);
            w = c.w();
            if (w < 0.1f)
                return false;
            x = (c.x() / w + 1) * 0.5f * W;
            y = (1 - c.y() / w) * 0.5f * H;
            return x > -8 && x < W + 8 && y > -8 && y < H + 8;
        };
        for (int i = 0; i < n; ++i) {
            const quint32 seed = quint32(i) * 5;
            const float h1 = hash01(seed + 1), h2 = hash01(seed + 2), h3 = hash01(seed + 3), h4 = hash01(seed + 4);
            QVector3D p = QVector3D(h1 * box.x(), h2 * box.y(), h3 * box.z()) + vel * t;
            if (weather->streak <= 0) // (flakes drift)
                p += QVector3D(std::sin(t * 1.3f + h4 * 6.283f) * 0.35f, 0, std::cos(t * 1.1f + h1 * 6.283f) * 0.35f);
            p = QVector3D(wrap(p.x(), lo.x(), box.x()), wrap(p.y(), lo.y(), box.y()), wrap(p.z(), lo.z(), box.z()));
            if (p.y() < ground)
                continue;
            float x0, y0, w0;
            if (!onScreen(p, x0, y0, w0))
                continue;
            QColor c = wc;
            if (QLatin1String(weather->name) == QLatin1String("leaves") && h4 > 0.5f) // (some still green)
                c = QColor(122, 154, 56);
            const float fogF = fogAt(w0), r = float(c.redF()) * bright, g = float(c.greenF()) * bright, b = float(c.blueF()) * bright;
            auto sv = [&](float x, float y) {
                if (!n64) {
                    x = std::round(x);
                    y = std::round(y);
                }
                return SV{x, y, 1 / w0, r, g, b, 0, 0, fogF};
            };
            float x1 = x0, y1 = y0, w1 = w0;
            if (weather->streak > 0 && onScreen(p - vel.normalized() * weather->streak, x1, y1, w1) && std::hypot(x1 - x0, y1 - y0) >= 1) {
                const float len = std::hypot(x1 - x0, y1 - y0), nx = -(y1 - y0) / len * 0.5f, ny = (x1 - x0) / len * 0.5f;
                quad(sv(x0 + nx, y0 + ny), sv(x1 + nx, y1 + ny), sv(x1 - nx, y1 - ny), sv(x0 - nx, y0 - ny), weather->alpha, Rest, w0);
            } else {
                const float half = std::max(0.5f, weather->size * 0.5f * focal / w0);
                quad(sv(x0 - half, y0 - half), sv(x0 + half, y0 - half), sv(x0 + half, y0 + half), sv(x0 - half, y0 + half), weather->alpha, Rest, w0);
            }
        }
    }

    // The sky: from its top colour overhead to the horizon's at the horizon (and below), a sun or moon where the far
    // light comes from, stars. Behind everything.
    if (!skyO.isEmpty()) {
        constexpr float far = 1e-4f; // (1/w: as far as can be)
        auto sv = [&](float x, float y, const QColor& c) { return SV{x, y, far, float(c.redF()), float(c.greenF()), float(c.blueF()), 0, 0, 0}; };
        float horizon = H * 0.5f;
        QVector3D ahead = look - eye;
        ahead.setY(0);
        if (ahead.lengthSquared() > 1e-8f)
            if (const QVector4D c = viewProj * QVector4D(eye + ahead.normalized() * 500, 1); c.w() > 1e-6f)
                horizon = (1 - c.y() / c.w()) * 0.5f * H;
        const float span = H * 0.6f;
        auto colourAt = [&](float y) {
            const float k = std::clamp((horizon - y) / span, 0.0f, 1.0f);
            return QColor::fromRgbF(skyHorizon.redF() + (skyTop.redF() - skyHorizon.redF()) * k, skyHorizon.greenF() + (skyTop.greenF() - skyHorizon.greenF()) * k,
                                    skyHorizon.blueF() + (skyTop.blueF() - skyHorizon.blueF()) * k);
        };
        for (const auto& [from, to] : {std::pair{-1e9f, horizon - span}, {horizon - span, horizon}, {horizon, 1e9f}}) {
            const float y0 = std::clamp(from, 0.0f, float(H)), y1 = std::clamp(to, 0.0f, float(H));
            if (y1 > y0)
                quad(sv(0, y0, colourAt(y0)), sv(float(W), y0, colourAt(y0)), sv(float(W), y1, colourAt(y1)), sv(0, y1, colourAt(y1)), 1, Sky, 0);
        }
        if (const QColor sunColour(skyO.value(QLatin1String("sun")).toString()); sunColour.isValid() && sunColour.alpha() > 0)
            if (const QVector4D c = viewProj * QVector4D(eye + toLight * 500, 1); c.w() > 1e-6f) {
                const float x = (c.x() / c.w() + 1) * 0.5f * W, y = (1 - c.y() / c.w()) * 0.5f * H;
                const float r = std::tan(float(std::clamp(num(skyO, "sun_size", 6), 0.5, 40.0)) * kPi / 360) * focal;
                for (int i = 0; i < 12; ++i) {
                    const float a0 = 2 * kPi * i / 12, a1 = 2 * kPi * (i + 1) / 12;
                    draws.push_back({sv(x, y, sunColour), sv(x + r * std::cos(a1), y + r * std::sin(a1), sunColour),
                                     sv(x + r * std::cos(a0), y + r * std::sin(a0), sunColour), 0, -1, 1, Sky, -1});
                }
            }
        const int stars = std::clamp(skyO.value(QLatin1String("stars")).toInt(0), 0, 400);
        for (int i = 0; i < stars; ++i) {
            const float az = hash01(quint32(i) * 3 + 101) * 2 * kPi, el = 0.05f + hash01(quint32(i) * 3 + 102) * 1.45f;
            const float b = 0.45f + 0.55f * hash01(quint32(i) * 3 + 103);
            const QVector4D c = viewProj * QVector4D(eye + QVector3D(std::cos(el) * std::cos(az), std::sin(el), std::cos(el) * std::sin(az)) * 500, 1);
            if (c.w() <= 1e-6f)
                continue;
            const float x = std::floor((c.x() / c.w() + 1) * 0.5f * W), y = std::floor((1 - c.y() / c.w()) * 0.5f * H);
            const QColor s = QColor::fromRgbF(b, b, std::min(1.0f, b * 1.1f));
            if (x >= 0 && y >= 0 && x < W && y < H)
                quad(sv(x, y, s), sv(x + 1, y, s), sv(x + 1, y + 1, s), sv(x, y + 1, s), 1, Sky, 0);
        }
    }

    // The order. The PS1 has no depth buffer: the sky, reflections far to near, floors, shadows, then the rest far to
    // near (close things can poke through). The N64 has one: the sky, reflections, the mirror, what's solid, shadows,
    // then see-through things far to near (they don't hide others).
    auto groupOf = [&](const Draw& d) {
        if (d.rank == Sky || d.rank == Reflect)
            return d.rank == Sky ? 0 : 1;
        if (n64)
            return d.rank == MirrorFloor ? 2 : d.rank == Shadow ? 4 : d.alpha < 1 ? 5 : 3;
        return d.rank == Floor || d.rank == MirrorFloor ? 2 : d.rank == Shadow ? 4 : 5;
    };
    std::stable_sort(draws.begin(), draws.end(), [&](const Draw& a, const Draw& b) {
        const int ga = groupOf(a), gb = groupOf(b);
        if (ga != gb)
            return ga < gb;
        return (ga == 1 || ga == 5) && a.depth > b.depth;
    });
    if (seen) {
        seen->ids.assign(size_t(W) * H, -1);
        seen->frames = frames;
        seen->shown.assign(shown.begin(), shown.end());
        seen->viewProj = viewProj;
        seen->eye = eye;
    }
    return f;
}

// The frame drawn on the CPU (and, for the 3D editor, the object at each pixel).
static QImage rasterCpu(const Frame& f, Seen* seen)
{
    const int W = f.W, H = f.H;
    const bool n64 = f.n64, dither = f.dither, fog = f.fog, hd = f.hd;
    QImage out(W, H, QImage::Format_ARGB32_Premultiplied);
    out.fill(f.background);
    std::vector<float> zbuf(n64 ? size_t(W) * H : 0, 0.0f);
    std::vector<char> shaded; // (a pixel is darkened by one shadow at most, however many overlap: the GPU's stencil)
    const float fr = f.fogColor.redF(), fg = f.fogColor.greenF(), fb = f.fogColor.blueF();

    for (const Draw& d : f.draws) {
        const SV &a = d.a, &b = d.b, &c = d.c;
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (area == 0)
            continue;
        const int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, c.x})))), x1 = std::min(W - 1, int(std::ceil(std::max({a.x, b.x, c.x}))));
        const int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, c.y})))), y1 = std::min(H - 1, int(std::ceil(std::max({a.y, b.y, c.y}))));
        const QImage* tex = d.texture >= 0 ? &f.textures[size_t(d.texture)] : nullptr;
        const bool solid = solidOf(d);
        const float bias = biasOf(d);
        const int a256 = alpha256(d);
        const bool shadow = d.rank == Shadow;
        if (shadow && shaded.empty())
            shaded.assign(size_t(W) * H, 0);
        for (int y = y0; y <= y1; ++y) {
            QRgb* line = reinterpret_cast<QRgb*>(out.scanLine(y));
            const float py = y + 0.5f;
            for (int x = x0; x <= x1; ++x) {
                const float px = x + 0.5f;
                const float w0 = ((c.x - b.x) * (py - b.y) - (c.y - b.y) * (px - b.x)) / area;
                const float w1 = ((a.x - c.x) * (py - c.y) - (a.y - c.y) * (px - c.x)) / area;
                const float w2 = 1 - w0 - w1;
                if (w0 < 0 || w1 < 0 || w2 < 0)
                    continue;
                const float iw = w0 * a.iw + w1 * b.iw + w2 * c.iw;
                if (shadow && shaded[size_t(y) * W + x])
                    continue;
                if (n64 && iw * bias <= zbuf[size_t(y) * W + x])
                    continue;
                // The N64 corrects for perspective; the PS1 doesn't (textures swim and bend).
                const float k0 = n64 ? w0 * a.iw / iw : w0, k1 = n64 ? w1 * b.iw / iw : w1, k2 = n64 ? w2 * c.iw / iw : w2;
                auto at = [&](float SV::*f) { return k0 * a.*f + k1 * b.*f + k2 * c.*f; };
                float r = at(&SV::r), g = at(&SV::g), bl = at(&SV::b);
                if (tex) {
                    const float u = at(&SV::u), v = at(&SV::v);
                    const int tw = tex->width(), th = tex->height();
                    auto texel = [&](int tx, int ty) {
                        tx = ((tx % tw) + tw) % tw;
                        ty = ((ty % th) + th) % th;
                        return reinterpret_cast<const QRgb*>(tex->constScanLine(ty))[tx];
                    };
                    float tr, tg, tb, ta;
                    const float fx = (u - std::floor(u)) * tw, fy = (v - std::floor(v)) * th;
                    if (n64) { // (smoothed between texels)
                        const float sx = fx - 0.5f, sy = fy - 0.5f;
                        const int ix = int(std::floor(sx)), iy = int(std::floor(sy));
                        const float ax = sx - ix, ay = sy - iy;
                        const QRgb q00 = texel(ix, iy), q10 = texel(ix + 1, iy), q01 = texel(ix, iy + 1), q11 = texel(ix + 1, iy + 1);
                        auto mix = [&](int (*ch)(QRgb)) {
                            return ((ch(q00) * (1 - ax) + ch(q10) * ax) * (1 - ay) + (ch(q01) * (1 - ax) + ch(q11) * ax) * ay) / 255.0f;
                        };
                        tr = mix(qRed);
                        tg = mix(qGreen);
                        tb = mix(qBlue);
                        ta = mix(qAlpha);
                    } else {
                        const QRgb q = texel(int(fx), int(fy));
                        tr = qRed(q) / 255.0f;
                        tg = qGreen(q) / 255.0f;
                        tb = qBlue(q) / 255.0f;
                        ta = qAlpha(q) / 255.0f;
                    }
                    if (ta < 0.5f) // (see-through texels cut holes: leaves, fences)
                        continue;
                    r *= tr;
                    g *= tg;
                    bl *= tb;
                }
                if (fog) {
                    const float k = at(&SV::fog);
                    r += (fr - r) * k;
                    g += (fg - g) * k;
                    bl += (fb - bl) * k;
                }
                if (n64 && solid)
                    zbuf[size_t(y) * W + x] = iw;
                if (shadow)
                    shaded[size_t(y) * W + x] = 1;
                // 15-bit colour, dithered (HD: full colour).
                const float dz = dither ? (kBayer[(y & 3) * 4 + (x & 3)] + 0.5f) / 16 : 0.5f;
                auto q5 = [&](float ch) { return hd ? std::clamp(int(ch * 255 + 0.5f), 0, 255) : std::clamp(int(ch * 31 + dz), 0, 31) * 255 / 31; };
                const QRgb src = qRgb(q5(r), q5(g), q5(bl));
                if (seen && d.object >= 0)
                    seen->ids[size_t(y) * W + x] = d.object;
                if (a256 >= 256)
                    line[x] = src;
                else {
                    const QRgb dst = line[x];
                    auto blend = [&](int s, int t) { return (s * a256 + t * (256 - a256)) >> 8; };
                    line[x] = qRgba(blend(qRed(src), qRed(dst)), blend(qGreen(src), qGreen(dst)), blend(qBlue(src), qBlue(dst)),
                                    blend(255, qAlpha(dst)));
                }
            }
        }
    }
    return out;
}

// ---- The same frame drawn by the GPU (OpenGL 3.3, the GPU compositor's context) -------------------------------------
// The triangles are put on the screen by prepare() as for the CPU; the shader colours each pixel by the CPU's rules
// (the PS1's wobbling textures, the N64's smoothed ones and depth buffer, 15-bit colour dithered). Only edges can
// differ by a pixel (OpenGL's rule for a pixel on the line between two triangles).
namespace {
const char* kVertex3d = R"(#version 330 core
layout(location = 0) in vec3 aPos;  // x, y (pixels, row 0 at the top), 1/w
layout(location = 1) in vec3 aRgb;
layout(location = 2) in vec3 aUvf;  // u, v, fog
layout(location = 3) in vec2 aAb;   // alpha, depth bias
uniform vec2 uSize;
uniform bool uPersp;
out vec3 vRgb;
out vec3 vUvf;
flat out float vAlpha;
void main() {
    float w = uPersp ? 1.0 / max(aPos.z, 1e-6) : 1.0; // (the N64 corrects textures for perspective, the PS1 doesn't)
    float depth = 1.0 - 2.0 * clamp(aPos.z * aAb.y / 64.0, 0.0, 1.0); // (nearer: lower)
    gl_Position = vec4((aPos.xy / uSize * 2.0 - 1.0) * w, depth * w, w);
    vRgb = aRgb;
    vUvf = aUvf;
    vAlpha = aAb.x;
}
)";
const char* kFragment3d = R"(#version 330 core
in vec3 vRgb;
in vec3 vUvf;
flat in float vAlpha;
uniform sampler2D uTex;
uniform bool uHasTex, uN64, uDither, uFog, uHd;
uniform ivec4 uRect;  // the part of the texture that is the picture (texels)
uniform bool uPremul; // (a picture from the GPU compositor: premultiplied, where the CPU's aren't)
uniform vec3 uFogColor;
out vec4 fragColor;
const int bayer[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
vec4 texel(ivec2 p, ivec2 s)
{
    vec4 t = texelFetch(uTex, uRect.xy + p - s * ivec2(floor(vec2(p) / vec2(s))), 0);
    return uPremul && t.a > 0.0 ? vec4(t.rgb / t.a, t.a) : t;
}
void main() {
    vec3 c = vRgb;
    if (uHasTex) {
        ivec2 s = uRect.zw;
        vec2 f = (vUvf.xy - floor(vUvf.xy)) * vec2(s);
        vec4 t;
        if (uN64) {
            vec2 sp = f - 0.5;
            ivec2 i = ivec2(floor(sp));
            vec2 a = sp - vec2(i);
            t = mix(mix(texel(i, s), texel(i + ivec2(1, 0), s), a.x), mix(texel(i + ivec2(0, 1), s), texel(i + ivec2(1, 1), s), a.x), a.y);
        } else
            t = texel(ivec2(f), s);
        if (t.a < 0.5) // (see-through texels cut holes)
            discard;
        c *= t.rgb;
    }
    if (uFog)
        c += (uFogColor - c) * vUvf.z;
    ivec2 px = ivec2(gl_FragCoord.xy);
    float dz = uDither ? (float(bayer[(px.y & 3) * 4 + (px.x & 3)]) + 0.5) / 16.0 : 0.5;
    ivec3 q = uHd ? clamp(ivec3(c * 255.0 + 0.5), 0, 255) : clamp(ivec3(c * 31.0 + dz), 0, 31) * 255 / 31;
    fragColor = vec4(vec3(q) / 255.0, vAlpha);
}
)";

// One OpenGL context's programs, buffers, targets and textures.
struct Gpu : QOpenGLExtraFunctions {
    std::unique_ptr<QOpenGLShaderProgram> program;
    GLuint vao = 0, vbo = 0;
    struct Target {
        GLuint fbo = 0, tex = 0, depth = 0;
        QSize size;
    };
    std::vector<Target> targets; // (taken in turn: a picture drawn with one stays as it was while the next is made)
    size_t nextTarget = 0;
    struct Texture {
        GLuint id = 0;
        quint64 used = 0;
    };
    std::unordered_map<qint64, Texture> textures; // (by the picture's cacheKey: a model's own stay uploaded)
    quint64 calls = 0;
    bool ok = false;

    explicit Gpu(QOpenGLContext* context)
    {
        initializeOpenGLFunctions();
        program = std::make_unique<QOpenGLShaderProgram>();
        ok = context->format().version() >= qMakePair(3, 3) && program->addCacheableShaderFromSourceCode(QOpenGLShader::Vertex, kVertex3d)
             && program->addCacheableShaderFromSourceCode(QOpenGLShader::Fragment, kFragment3d) && program->link();
        glGenVertexArrays(1, &vao);
        glGenBuffers(1, &vbo);
    }
    ~Gpu()
    {
        for (Target& t : targets) {
            glDeleteFramebuffers(1, &t.fbo);
            glDeleteTextures(1, &t.tex);
            glDeleteRenderbuffers(1, &t.depth);
        }
        for (auto& [key, t] : textures)
            glDeleteTextures(1, &t.id);
        glDeleteBuffers(1, &vbo);
        glDeleteVertexArrays(1, &vao);
    }
    Target& target(QSize size)
    {
        constexpr size_t kTargets = 4;
        if (targets.size() < kTargets)
            targets.resize(kTargets);
        Target& t = targets[nextTarget++ % kTargets];
        if (t.size != size) {
            if (!t.fbo) {
                glGenFramebuffers(1, &t.fbo);
                glGenTextures(1, &t.tex);
                glGenRenderbuffers(1, &t.depth);
            }
            glBindTexture(GL_TEXTURE_2D, t.tex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.width(), size.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glBindRenderbuffer(GL_RENDERBUFFER, t.depth);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, size.width(), size.height());
            glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, t.depth);
            t.size = size;
        }
        return t;
    }
    GLuint texture(const QImage& image)
    {
        Texture& t = textures[image.cacheKey()];
        t.used = calls;
        if (!t.id) {
            glGenTextures(1, &t.id);
            glBindTexture(GL_TEXTURE_2D, t.id);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, int(image.bytesPerLine() / 4));
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.width(), image.height(), 0, GL_BGRA, GL_UNSIGNED_BYTE, image.constBits());
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        }
        return t.id;
    }
    void forgetOld() // (pictures not drawn lately: a video's earlier frames)
    {
        for (auto it = textures.begin(); it != textures.end();)
            if (calls - it->second.used > 16) {
                glDeleteTextures(1, &it->second.id);
                it = textures.erase(it);
            } else
                ++it;
    }

    // Draws the frame into a target; its texture (0: couldn't). OpenGL's state is put back as it was.
    GLuint draw(const Frame& f)
    {
        if (!ok)
            return 0;
        ++calls;
        GLint was[12];
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &was[0]);
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &was[1]);
        glGetIntegerv(GL_VIEWPORT, &was[2]); // (4)
        glGetIntegerv(GL_CURRENT_PROGRAM, &was[6]);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &was[7]);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &was[8]);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &was[9]);
        glGetIntegerv(GL_DEPTH_FUNC, &was[10]);
        GLint blendWas[4], texWas = 0;
        glGetIntegerv(GL_BLEND_SRC_RGB, &blendWas[0]);
        glGetIntegerv(GL_BLEND_DST_RGB, &blendWas[1]);
        glGetIntegerv(GL_BLEND_SRC_ALPHA, &blendWas[2]);
        glGetIntegerv(GL_BLEND_DST_ALPHA, &blendWas[3]);
        GLboolean depthMaskWas = GL_TRUE, colorMaskWas[4];
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMaskWas);
        glGetBooleanv(GL_COLOR_WRITEMASK, colorMaskWas);
        GLint stencilWas[8]; // (func, ref, mask, fail, depth fail, pass, write mask, clear)
        glGetIntegerv(GL_STENCIL_FUNC, &stencilWas[0]);
        glGetIntegerv(GL_STENCIL_REF, &stencilWas[1]);
        glGetIntegerv(GL_STENCIL_VALUE_MASK, &stencilWas[2]);
        glGetIntegerv(GL_STENCIL_FAIL, &stencilWas[3]);
        glGetIntegerv(GL_STENCIL_PASS_DEPTH_FAIL, &stencilWas[4]);
        glGetIntegerv(GL_STENCIL_PASS_DEPTH_PASS, &stencilWas[5]);
        glGetIntegerv(GL_STENCIL_WRITEMASK, &stencilWas[6]);
        glGetIntegerv(GL_STENCIL_CLEAR_VALUE, &stencilWas[7]);
        GLfloat clearWas[4], clearDepthWas = 1;
        glGetFloatv(GL_COLOR_CLEAR_VALUE, clearWas);
        glGetFloatv(GL_DEPTH_CLEAR_VALUE, &clearDepthWas);
        const GLboolean blendOn = glIsEnabled(GL_BLEND), depthOn = glIsEnabled(GL_DEPTH_TEST), scissorOn = glIsEnabled(GL_SCISSOR_TEST),
                        stencilOn = glIsEnabled(GL_STENCIL_TEST), cullOn = glIsEnabled(GL_CULL_FACE);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texWas);

        Target& t = target({f.W, f.H});
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
        glViewport(0, 0, f.W, f.H);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_STENCIL_TEST);
        glDisable(GL_CULL_FACE);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_TRUE);
        const QColor& bg = f.background;
        glClearColor(float(bg.redF() * bg.alphaF()), float(bg.greenF() * bg.alphaF()), float(bg.blueF() * bg.alphaF()), float(bg.alphaF()));
        glClearDepthf(1);
        glClearStencil(0);
        glStencilMask(0xff);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        glStencilFunc(GL_EQUAL, 0, 0xff); // (shadows: one per pixel, as the CPU draws them)
        glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);

        // Every triangle's corners in drawing order; drawn in runs of one picture and one depth rule.
        std::vector<float> v;
        v.reserve(f.draws.size() * 3 * 11);
        for (const Draw& d : f.draws) {
            const float a = alpha256(d) >= 256 ? 1.0f : alpha256(d) / 256.0f, bias = biasOf(d);
            for (const SV* s : {&d.a, &d.b, &d.c})
                v.insert(v.end(), {s->x, s->y, s->iw, s->r, s->g, s->b, s->u, s->v, s->fog, a, bias});
        }
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_STREAM_DRAW);
        const GLsizei stride = 11 * sizeof(float);
        const int counts[4] = {3, 3, 3, 2};
        for (int i = 0, at = 0; i < 4; at += counts[i++]) {
            glEnableVertexAttribArray(GLuint(i));
            glVertexAttribPointer(GLuint(i), counts[i], GL_FLOAT, GL_FALSE, stride, reinterpret_cast<const void*>(size_t(at) * sizeof(float)));
        }
        program->bind();
        program->setUniformValue("uSize", QVector2D(float(f.W), float(f.H)));
        program->setUniformValue("uPersp", f.n64);
        program->setUniformValue("uN64", f.n64);
        program->setUniformValue("uDither", f.dither);
        program->setUniformValue("uHd", f.hd);
        program->setUniformValue("uFog", f.fog);
        program->setUniformValue("uFogColor", QVector3D(float(f.fogColor.redF()), float(f.fogColor.greenF()), float(f.fogColor.blueF())));
        program->setUniformValue("uTex", 0);
        glEnable(GL_BLEND);
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        if (f.n64) {
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LESS);
        } else
            glDisable(GL_DEPTH_TEST);
        for (size_t i = 0; i < f.draws.size();) {
            const Draw& d = f.draws[i];
            size_t j = i + 1;
            while (j < f.draws.size() && f.draws[j].texture == d.texture && solidOf(f.draws[j]) == solidOf(d)
                   && (f.draws[j].rank == Shadow) == (d.rank == Shadow))
                ++j;
            d.rank == Shadow ? glEnable(GL_STENCIL_TEST) : glDisable(GL_STENCIL_TEST);
            program->setUniformValue("uHasTex", d.texture >= 0);
            if (d.texture >= 0) {
                const GpuPicture* g = size_t(d.texture) < f.gl.size() && f.gl[size_t(d.texture)].tex ? &f.gl[size_t(d.texture)] : nullptr;
                const QImage& img = f.textures[size_t(d.texture)];
                const QRect r = g ? g->rect : QRect(QPoint(), img.size());
                glBindTexture(GL_TEXTURE_2D, g ? GLuint(g->tex) : texture(img));
                glUniform4i(program->uniformLocation("uRect"), r.x(), r.y(), r.width(), r.height());
                program->setUniformValue("uPremul", g != nullptr);
            }
            glDepthMask(solidOf(d) ? GL_TRUE : GL_FALSE);
            glDrawArrays(GL_TRIANGLES, GLint(i * 3), GLsizei((j - i) * 3));
            i = j;
        }
        forgetOld();

        // OpenGL as it was.
        for (GLuint i = 0; i < 4; ++i)
            glDisableVertexAttribArray(i);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(was[0]));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(was[1]));
        glViewport(was[2], was[3], was[4], was[5]);
        glUseProgram(GLuint(was[6]));
        glBindVertexArray(GLuint(was[7]));
        glBindBuffer(GL_ARRAY_BUFFER, GLuint(was[8]));
        glBindTexture(GL_TEXTURE_2D, GLuint(texWas));
        glActiveTexture(GLenum(was[9]));
        glDepthFunc(GLenum(was[10]));
        glBlendFuncSeparate(GLenum(blendWas[0]), GLenum(blendWas[1]), GLenum(blendWas[2]), GLenum(blendWas[3]));
        glDepthMask(depthMaskWas);
        glColorMask(colorMaskWas[0], colorMaskWas[1], colorMaskWas[2], colorMaskWas[3]);
        glClearColor(clearWas[0], clearWas[1], clearWas[2], clearWas[3]);
        glClearDepthf(clearDepthWas);
        glStencilFunc(GLenum(stencilWas[0]), stencilWas[1], GLuint(stencilWas[2]));
        glStencilOp(GLenum(stencilWas[3]), GLenum(stencilWas[4]), GLenum(stencilWas[5]));
        glStencilMask(GLuint(stencilWas[6]));
        glClearStencil(stencilWas[7]);
        auto restore = [&](GLenum cap, GLboolean on) { on ? glEnable(cap) : glDisable(cap); };
        restore(GL_BLEND, blendOn);
        restore(GL_DEPTH_TEST, depthOn);
        restore(GL_SCISSOR_TEST, scissorOn);
        restore(GL_STENCIL_TEST, stencilOn);
        restore(GL_CULL_FACE, cullOn);
        return t.tex;
    }
    QImage read(const Frame& f, GLuint tex)
    {
        Target* t = nullptr;
        for (Target& c : targets)
            if (c.tex == tex)
                t = &c;
        if (!t)
            return {};
        QImage out(f.W, f.H, QImage::Format_ARGB32_Premultiplied);
        GLint was = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &was);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, t->fbo);
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glReadPixels(0, 0, f.W, f.H, GL_BGRA, GL_UNSIGNED_BYTE, out.bits()); // (row 0 is the top: as drawn)
        glBindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(was));
        return out;
    }
};

// This thread's context's (made the first time, freed with the context).
Gpu* gpuHere()
{
    QOpenGLContext* context = QOpenGLContext::currentContext();
    if (!gpuAllowed || !context)
        return nullptr;
    static std::mutex mutex;
    static std::map<QOpenGLContext*, std::unique_ptr<Gpu>> all;
    std::lock_guard lock(mutex);
    auto& gpu = all[context];
    if (!gpu) {
        gpu = std::make_unique<Gpu>(context);
        QObject::connect(context, &QOpenGLContext::aboutToBeDestroyed, context, [context] { // (current then)
            std::lock_guard lock(mutex);
            all.erase(context);
        });
    }
    return gpu->ok ? gpu.get() : nullptr;
}
} // namespace

// Depth of field after drawing: how far each pixel is (the nearest solid thing on it; the sky and empty pixels far),
// and the picture mixed from copies blurred 1, 2, 4 and 8 pixels by how far each pixel is from the focus. Sharp pixels
// are left out of the blurred copies, so what's in focus doesn't bleed into the blur round it.
static void applyFocus(QImage& img, const Frame& f)
{
    if (f.focusBlur <= 0 || img.isNull())
        return;
    img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int W = img.width(), H = img.height();
    const size_t N = size_t(W) * H;
    std::vector<float> iwAt(N, 0.0f); // (1 / distance; 0: far)
    for (const Draw& d : f.draws) {
        if (d.rank == Sky || d.rank == Shadow || d.alpha < 1)
            continue;
        const SV &a = d.a, &b = d.b, &c = d.c;
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (area == 0)
            continue;
        const int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, c.x})))), x1 = std::min(W - 1, int(std::ceil(std::max({a.x, b.x, c.x}))));
        const int y0 = std::max(0, int(std::floor(std::min({a.y, b.y, c.y})))), y1 = std::min(H - 1, int(std::ceil(std::max({a.y, b.y, c.y}))));
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) {
                const float px = x + 0.5f, py = y + 0.5f;
                const float w0 = ((c.x - b.x) * (py - b.y) - (c.y - b.y) * (px - b.x)) / area;
                const float w1 = ((a.x - c.x) * (py - c.y) - (a.y - c.y) * (px - c.x)) / area;
                const float w2 = 1 - w0 - w1;
                if (w0 < 0 || w1 < 0 || w2 < 0)
                    continue;
                float& z = iwAt[size_t(y) * W + x];
                z = std::max(z, w0 * a.iw + w1 * b.iw + w2 * c.iw);
            }
    }
    std::vector<float> blurAt(N);
    for (size_t i = 0; i < N; ++i) {
        const float dist = iwAt[i] > 0 ? 1 / iwAt[i] : 1e6f;
        blurAt[i] = f.focusBlur * std::clamp((std::abs(dist - f.focus) - f.focusRange / 2) / std::max(f.focus, 0.5f), 0.0f, 1.0f);
    }
    // The channels (premultiplied) of the pixels that blur, and which they are; box-blurred along rows, then columns.
    std::vector<std::array<float, 5>> src(N);
    for (int y = 0; y < H; ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < W; ++x) {
            const size_t i = size_t(y) * W + x;
            const float w = blurAt[i] >= 0.5f ? 1.0f : 0.0f;
            src[i] = {qRed(line[x]) * w, qGreen(line[x]) * w, qBlue(line[x]) * w, qAlpha(line[x]) * w, w};
        }
    }
    auto boxBlur = [&](int r) {
        std::vector<std::array<float, 5>> tmp(N), out(N);
        auto pass = [&](const std::vector<std::array<float, 5>>& from, std::vector<std::array<float, 5>>& to, bool across) {
            const int n = across ? W : H, lines = across ? H : W;
            for (int l = 0; l < lines; ++l) {
                auto at = [&](int i) { i = std::clamp(i, 0, n - 1); return across ? size_t(l) * W + i : size_t(i) * W + l; };
                std::array<float, 5> sum{};
                for (int i = -r; i <= r; ++i)
                    for (int c = 0; c < 5; ++c)
                        sum[size_t(c)] += from[at(i)][size_t(c)];
                for (int i = 0; i < n; ++i) {
                    to[at(i)] = sum;
                    for (int c = 0; c < 5; ++c)
                        sum[size_t(c)] += from[at(i + r + 1)][size_t(c)] - from[at(i - r)][size_t(c)];
                }
            }
        };
        pass(src, tmp, true);
        pass(tmp, out, false);
        return out;
    };
    const int radii[] = {0, 1, 2, 4, 8};
    std::vector<std::vector<std::array<float, 5>>> level(1);
    for (int i = 1; i < 5 && radii[i - 1] < f.focusBlur; ++i)
        level.push_back(boxBlur(radii[i]));
    for (int y = 0; y < H; ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < W; ++x) {
            const size_t i = size_t(y) * W + x;
            const float blur = blurAt[i];
            if (blur < 0.5f)
                continue;
            const QRgb own = line[x];
            auto colourOf = [&](int k, int c) { // (level k's channel c: the average of the blurring pixels near, or its own)
                if (k == 0)
                    return float(c == 0 ? qRed(own) : c == 1 ? qGreen(own) : c == 2 ? qBlue(own) : qAlpha(own));
                const auto& v = level[size_t(k)][i];
                return v[4] > 0 ? v[size_t(c)] / v[4] : float(c == 0 ? qRed(own) : c == 1 ? qGreen(own) : c == 2 ? qBlue(own) : qAlpha(own));
            };
            int k = 0;
            while (k + 1 < int(level.size()) && radii[k + 1] <= blur)
                ++k;
            const float t = k + 1 < int(level.size()) ? (blur - radii[k]) / float(radii[k + 1] - radii[k]) : 0.0f;
            int ch[4];
            for (int c = 0; c < 4; ++c) {
                const float lo = colourOf(k, c), hi = k + 1 < int(level.size()) ? colourOf(k + 1, c) : lo;
                ch[c] = std::clamp(int(std::lround(lo + (hi - lo) * t)), 0, 255);
            }
            ch[0] = std::min(ch[0], ch[3]), ch[1] = std::min(ch[1], ch[3]), ch[2] = std::min(ch[2], ch[3]); // (premultiplied)
            line[x] = qRgba(ch[0], ch[1], ch[2], ch[3]);
        }
    }
}

GpuScope::GpuScope() : previous(gpuAllowed) { gpuAllowed = !qEnvironmentVariableIsSet("MVP_CPU_3D"); }
GpuScope::~GpuScope() { gpuAllowed = previous; }

QImage render(const QJsonObject& L, QSize pixels, const std::function<QImage(const QJsonObject&)>& texture, Seen* seen)
{
    const Frame f = prepare(L, pixels, texture, seen);
    QImage out;
    if (!seen)
        if (Gpu* gpu = gpuHere())
            if (const GLuint tex = gpu->draw(f))
                out = gpu->read(f, tex);
    if (out.isNull())
        out = rasterCpu(f, seen);
    applyFocus(out, f);
    return out;
}

unsigned renderTexture(const QJsonObject& L, QSize pixels, const std::function<QImage(const QJsonObject&)>& texture)
{
    Gpu* gpu = gpuHere();
    if (!gpu || num(L.value(QLatin1String("focus")).toObject(), "blur", 0) > 0) // (depth of field is drawn after, on the picture: render())
        return 0;
    return gpu->draw(prepare(L, pixels, texture, nullptr));
}

// The 3D effects' layer without the objects whose picture ("@n") is missing.
static QJsonObject withPictures(const QJsonObject& layer, const std::function<bool(int)>& has)
{
    QJsonObject L = layer;
    QJsonArray kept;
    for (const QJsonValue& v : layer.value(QLatin1String("objects")).toArray())
        if (!v.toObject().value(QLatin1String("texture")).toString().startsWith(QLatin1Char('@')) || has(pictureNumber(v.toObject())))
            kept.append(v);
    L[QLatin1String("objects")] = kept;
    return L;
}
// The 3D's own size, `lines` high, for a frame.
static QSize sizeOver(int lines, QSize frame)
{
    if (lines <= 0) // (HD: the frame's own size)
        return frame.boundedTo(QSize(kHdWidth, kHdHeight)).expandedTo(QSize(1, 1));
    const int h = std::clamp(lines, 96, kMaxLines);
    return {std::clamp(int(std::lround(h * double(frame.width()) / frame.height())), 1, kMaxLines * 4), h};
}

int textureSide(const QJsonObject& layer)
{
    const QString style = layer.value(QLatin1String("style")).toString();
    return style == QLatin1String("hd") ? kTextureHd : style == QLatin1String("n64") ? kTextureN64 : kTexturePs1;
}

std::vector<QImage> cut(const std::vector<Pic>& pictures, const QImage* frame0, const QImage* frame1)
{
    std::vector<QImage> out;
    out.reserve(pictures.size());
    for (const Pic& p : pictures) {
        const QImage* f = p.frame == 0 ? frame0 : p.frame == 1 ? frame1 : nullptr;
        out.push_back(!f || f->isNull() || p.rect.isEmpty() ? QImage() : p.rect == f->rect() ? *f : f->copy(p.rect));
    }
    return out;
}

void drawOver(QImage& onto, const QJsonObject& layer, int lines, const std::vector<QImage>& pictures)
{
    if (onto.isNull())
        return;
    auto has = [&](int i) { return i >= 0 && i < int(pictures.size()) && !pictures[size_t(i)].isNull(); };
    const QJsonObject L = withPictures(layer, has);
    const int cap = textureSide(L);
    std::vector<QImage> small(pictures.size());
    const QImage img = render(L, sizeOver(lines, onto.size()), [&](const QJsonObject& o) {
        const int i = pictureNumber(o);
        if (!has(i))
            return QImage();
        if (small[size_t(i)].isNull()) // (smoothly, once: the renderer's own shrinking is the console's, rough)
            small[size_t(i)] = pictures[size_t(i)].width() > cap || pictures[size_t(i)].height() > cap // (only shrunk: a smaller one as it is)
                                   ? pictures[size_t(i)].scaled(cap, cap, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                                   : pictures[size_t(i)];
        return small[size_t(i)];
    });
    QPainter p(&onto);
    p.setRenderHint(QPainter::SmoothPixmapTransform, false);
    p.drawImage(QRect(QPoint(), onto.size()), img);
}

unsigned drawOverTexture(const QJsonObject& layer, int lines, QSize frame, const std::vector<GpuPicture>& pictures)
{
    Gpu* gpu = gpuHere();
    if (!gpu || frame.isEmpty() || num(layer.value(QLatin1String("focus")).toObject(), "blur", 0) > 0) // (depth of field: on the CPU's picture)
        return 0;
    const QJsonObject L = withPictures(layer, [&](int i) { return i >= 0 && i < int(pictures.size()) && pictures[size_t(i)].tex; });
    return gpu->draw(prepare(L, sizeOver(lines, frame), {}, nullptr, &pictures));
}

QJsonObject card(const QString& id, int picture, double w, double h, const QJsonObject& more)
{
    QJsonObject o{{QStringLiteral("id"), id},  {QStringLiteral("shape"), QStringLiteral("plane")}, {QStringLiteral("rx"), 90},
                  {QStringLiteral("sx"), w},   {QStringLiteral("sz"), h}, {QStringLiteral("segments"), 4},
                  {QStringLiteral("texture"), QStringLiteral("@%1").arg(picture)}};
    for (auto it = more.begin(); it != more.end(); ++it)
        o[it.key()] = it.value();
    return o;
}

QJsonObject empty(const QString& id, const QJsonObject& more)
{
    QJsonObject o{{QStringLiteral("id"), id}, {QStringLiteral("shape"), QStringLiteral("empty")}};
    for (auto it = more.begin(); it != more.end(); ++it)
        o[it.key()] = it.value();
    return o;
}

} // namespace retro3d
