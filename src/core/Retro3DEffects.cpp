// The 3D video effects (Video FX > 3D): the frame as the texture of shapes, cards and little scenes drawn by the Retro3D
// renderer in the manner of the first 3D consoles (PS1 or N64: low resolution, small textures, 15-bit colour), or in HD. Moves are
// timed in beats (the project's tempo map, else 120 BPM). The GPU renderer draws them from its own textures (fx3d::shot).
#include "core/EffectHelpers.h"
#include "core/Effects.h"
#include "core/Retro3D.h"
#include "core/TempoMap.h"

#include <QJsonArray>
#include <QVector3D>
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>

namespace {
using fx::choice;
using fx::num;
using retro3d::card;
using retro3d::empty;

constexpr double kPi = 3.14159265358979323846;
constexpr double kFov = 40;
const double kNear = 0.5 / std::tan(kFov / 2 * kPi / 180); // (the camera's distance at which the frame fills the view)

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }
double frac(double v) { return v - std::floor(v); }
double easeIn(double t) { t = clamp01(t); return t * t * t; }
double easeOut(double t) { t = clamp01(t); return 1 - std::pow(1 - t, 3); }
double easeInOut(double t) { t = clamp01(t); return t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2; }
double landed(double n, double len) // (moves landing on whole numbers, each taking `len` of the gap before)
{
    len = std::clamp(len, 0.01, 1.0);
    const double m = n + len;
    return std::floor(m) - 1 + easeInOut(frac(m) / len);
}
double hit(double beats, double sharp = 6) { return std::exp(-frac(std::max(0.0, beats)) * sharp); }
double rnd(int a, int b) { return double(fx::hash32(uint32_t(a + 7919), uint32_t(b + 104729), 0x33444658u) & 0xffffffu) / double(0x1000000); }
QString hue(double degrees, int s = 190, int v = 255) { return QColor::fromHsv(int(std::fmod(std::fmod(degrees, 360) + 360, 360)), s, v).name(); }

using KV = std::initializer_list<std::pair<const char*, QJsonValue>>;
QJsonObject M(KV kv)
{
    QJsonObject o;
    for (const auto& [k, v] : kv)
        o.insert(QLatin1String(k), v);
    return o;
}
QJsonObject O(const QString& id, const char* shape, KV kv = {})
{
    QJsonObject o = M(kv);
    o[QStringLiteral("id")] = id;
    o[QStringLiteral("shape")] = QLatin1String(shape);
    return o;
}
QString S(const char* s) { return QString::fromLatin1(s); }
QString N(const char* s, int i) { return QLatin1String(s) + QString::number(i); }
QString at(int picture) { return S("@") + QString::number(picture); }

// What one effect builds for one frame.
struct Scene {
    const Params& p;
    double A = 16.0 / 9; // (the frame's width over its height; world units are the frame's height)
    double t = 0;        // beats since the event started
    QSize size;          // the frame's
    const QImage* image = nullptr; // its pixels, where one has them (the GPU renderer doesn't)
    bool needsPixels = false;      // (set by an effect that reads them and found none)
    std::vector<retro3d::Pic> pictures; // ("@0": the frame)
    QJsonArray objects;
    QJsonObject camera, more;
    double num(const char* id) const { return p.num(QLatin1String(id)); }
    int pick(const char* id) const { return p.choice(QLatin1String(id)); }
    QString color(const char* id) const { return p.color(QLatin1String(id)).name(); }
    void add(const QJsonObject& o) { objects.append(o); }
    int part(double x, double y, double w, double h) // (a part of the frame, fractions; its number)
    {
        pictures.push_back({0, QRectF(x * size.width(), y * size.height(), w * size.width(), h * size.height()).toAlignedRect()});
        return int(pictures.size()) - 1;
    }
    int square() { return part((1 - 1 / A) / 2, 0, 1 / A, 1); }
    int upright(double aspect) { const double w = aspect / A; return part((1 - w) / 2, 0, w, 1); } // (width/height = aspect)
    // The frame on a card w wide, front and back (the back the right way round).
    void twoSided(const QString& id, int picture, double w, double h, const QJsonObject& keys)
    {
        QJsonObject front = card(id, picture, w, h, keys), back = card(id + S("_back"), picture, w, h, keys);
        back[S("ry")] = keys.value(S("ry")).toDouble() + 180;
        add(front);
        add(back);
    }
};
using Build = std::function<void(Scene&)>;
std::map<QString, Build>& builds() // (by effect id)
{
    static std::map<QString, Build> all;
    return all;
}

double beatsOf(const RenderContext& ctx)
{
    if (ctx.tempo && ctx.tempo->active())
        return ctx.tempo->beatAt(ctx.timelineTime) - ctx.tempo->beatAt(ctx.timelineTime - ctx.time);
    return double(ctx.time) / kUsPerSecond * 2; // (120 BPM)
}

// What the effect shows at one frame of `size` (`image`: its pixels, or none). False: nothing (it needs the pixels).
bool shotOf(const Build& build, const Params& p, const RenderContext& ctx, QSize size, const QImage* image, retro3d::Shot& out)
{
    Scene s{p};
    s.A = double(size.width()) / size.height();
    s.t = std::max(0.0, beatsOf(ctx));
    s.size = size;
    s.image = image;
    s.pictures = {{0, QRect(QPoint(), size)}};
    s.camera = M({{"y", 0}, {"z", kNear}, {"fov", kFov}});
    build(s);
    if (s.needsPixels)
        return false;
    QJsonObject layer = s.more;
    layer[S("style")] = QLatin1String(retro3d::consoleStyle(s.pick("console")));
    layer[S("objects")] = s.objects;
    layer[S("camera")] = s.camera;
    if (!layer.contains(S("light")))
        layer[S("light")] = M({{"x", 0.25}, {"y", -0.35}, {"z", -1}, {"ambient", 0.45}});
    out.layer = layer;
    out.lines = s.pick("console") == 2 ? 0 : int(std::lround(s.num("lines"))); // (HD: the frame's own size)
    out.pictures = std::move(s.pictures);
    return true;
}

void add(std::vector<EffectDef>& list, const char* id, const char* name, const char* folder, const char* description,
         std::vector<ParamDef> params, Build build)
{
    params.push_back(choice("behind", "Behind it", {QStringLiteral("Black"), QStringLiteral("What's below")}));
    ParamDef console = choice("console", "Console", {QStringLiteral("PS1"), QStringLiteral("N64"), QStringLiteral("HD")});
    console.tooltip = QStringLiteral("PS1 or N64: the look of the first 3D consoles. HD: the project's own resolution, smooth textures, full colour");
    params.push_back(console);
    ParamDef lines = num("lines", "Lines", 96, retro3d::kMaxLines, 240, 0);
    lines.tooltip = QStringLiteral("The 3D's resolution: lines over the frame's height (not for HD)");
    params.push_back(lines);
    EffectDef e;
    e.id = QStringLiteral("fx3d_") + QLatin1String(id);
    e.name = QString::fromUtf8(name);
    e.category = QStringLiteral("3D/") + QLatin1String(folder);
    e.description = QString::fromUtf8(description);
    e.params = std::move(params);
    builds()[e.id] = build;
    e.apply = [build = std::move(build)](QImage& img, const Params& p, const RenderContext& ctx, std::unique_ptr<EffectState>&) {
        retro3d::Shot shot;
        if (img.isNull() || !shotOf(build, p, ctx, img.size(), &img, shot))
            return;
        QImage out(img.size(), QImage::Format_ARGB32_Premultiplied);
        out.fill(p.choice(QStringLiteral("behind")) ? Qt::transparent : Qt::black);
        retro3d::drawOver(out, shot.layer, shot.lines, retro3d::cut(shot.pictures, &img));
        img = std::move(out);
    };
    list.push_back(std::move(e));
}

QJsonObject looking(double x, double y, double z, double lx, double ly, double lz, double fov = kFov)
{
    return M({{"x", x}, {"y", y}, {"z", z}, {"look_x", lx}, {"look_y", ly}, {"look_z", lz}, {"fov", fov}});
}
ParamDef turnParam(double def = 90) { return num("turn", "Turn", -720, 720, def, 0, "° a bar"); }
ParamDef sizeParam(double def) { return num("size", "Size", 0.1, 1.5, def, 2); }

// Pieces of the frame, cols x rows (j from the top), each placed by `place` (an empty object: left out).
void pieces(Scene& s, int cols, int rows, const char* shape, double depth, const std::function<QJsonObject(int i, int j, int k, double x0, double y0)>& place,
            double size = 1)
{
    const double w = s.A * size / cols, h = size / rows;
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < cols; ++i) {
            const int k = j * cols + i;
            QJsonObject o = place(i, j, k, -s.A * size / 2 + (i + 0.5) * w, size / 2 - (j + 0.5) * h);
            if (o.isEmpty())
                continue;
            const int pic = s.part(double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows);
            if (QLatin1String(shape) == QLatin1String("plane")) {
                QJsonObject c = card(N("piece", k), pic, w, h, o);
                s.add(c);
            } else {
                o[S("id")] = N("piece", k);
                o[S("shape")] = S("cube");
                o[S("texture")] = at(pic);
                o[S("sx")] = w;
                o[S("sy")] = h;
                o[S("sz")] = w * depth;
                s.add(o);
            }
        }
}
int gridCols(const Scene& s, int maxObjects) { return std::max(1, std::min(int(std::lround(s.num("columns"))), maxObjects)); }
int gridRows(const Scene& s, int cols, int maxObjects) { return std::max(1, std::min(int(std::lround(s.num("rows"))), maxObjects / cols)); }

void addShapes(std::vector<EffectDef>& list)
{
    add(list, "cube", "3D Spinning Cube", "Shapes", "The picture on every side of a turning box.", {turnParam(), num("tilt", "Tilt", -60, 60, 20, 0, "°"), sizeParam(0.38)},
        [](Scene& s) {
            const double z = s.num("size");
            s.add(O(S("box"), "cube", {{"texture", "@0"}, {"segments", 2}, {"sx", z * s.A}, {"sy", z}, {"sz", z * s.A}, {"rx", s.num("tilt")}, {"ry", s.num("turn") * s.t / 4}}));
        });
    add(list, "globe", "3D Globe Wrap", "Shapes", "The picture wrapped round a turning ball.", {turnParam(), num("tilt", "Tilt", -60, 60, 15, 0, "°"), sizeParam(0.8)},
        [](Scene& s) {
            s.add(empty(S("tilt"), M({{"rz", s.num("tilt")}})));
            s.add(O(S("ball"), "sphere", {{"parent", "tilt"}, {"texture", "@0"}, {"segments", 16}, {"scale", s.num("size")}, {"sz", -s.num("size")},
                                          {"double_sided", true}, {"ry", 90 + s.num("turn") * s.t / 4}}));
        });
    add(list, "cylinder", "3D Drum", "Shapes", "The picture wrapped round a turning drum.", {turnParam(), num("tilt", "Tilt", -60, 60, 12, 0, "°"), sizeParam(0.7)},
        [](Scene& s) {
            const double z = s.num("size");
            s.add(O(S("drum"), "cylinder", {{"texture", "@0"}, {"segments", 16}, {"sx", z * 0.9}, {"sy", z}, {"sz", z * 0.9}, {"rx", s.num("tilt")},
                                            {"ry", s.num("turn") * s.t / 4}}));
        });
    add(list, "cone", "3D Cone", "Shapes", "The picture wrapped round a spinning cone.", {turnParam(180), num("tilt", "Tilt", -60, 60, 15, 0, "°"), sizeParam(0.75)},
        [](Scene& s) {
            const double z = s.num("size");
            s.add(O(S("cone"), "cone", {{"texture", "@0"}, {"segments", 16}, {"sx", z * 0.9}, {"sy", z}, {"sz", z * 0.9}, {"rx", s.num("tilt")},
                                        {"ry", s.num("turn") * s.t / 4}}));
        });
    add(list, "pyramid", "3D Pyramid", "Shapes", "The picture on the sides of a turning pyramid.", {turnParam(), num("tilt", "Tilt", -60, 60, 15, 0, "°"), sizeParam(0.7)},
        [](Scene& s) {
            const int sq = s.square();
            const double z = s.num("size");
            s.add(O(S("pyramid"), "pyramid", {{"texture", at(sq)}, {"scale", z}, {"rx", s.num("tilt")}, {"ry", s.num("turn") * s.t / 4}}));
        });
    add(list, "prism", "3D Prism", "Shapes", "The picture on the three sides of a prism that turns a side on the beat.",
        {num("every", "Turn every", 0.25, 16, 2, 2, " beats"), num("snap", "Turn over", 0.05, 1, 0.4, 2), sizeParam(0.6)},
        [](Scene& s) {
            const double w = s.A * s.num("size"), h = s.num("size"), a = w / (2 * std::sqrt(3.0));
            s.add(empty(S("prism"), M({{"z", -a}, {"rx", 8}, {"ry", -120 * std::max(0.0, landed(s.t / s.num("every"), s.num("snap")))}})));
            for (int f = 0; f < 3; ++f) {
                const double ang = f * 2 * kPi / 3;
                s.add(card(N("side", f), 0, w, h, M({{"parent", "prism"}, {"x", a * std::sin(ang)}, {"z", a * std::cos(ang)}, {"ry", f * 120}})));
            }
        });
    add(list, "unfold", "3D Unfold", "Shapes", "The picture on an open box whose sides fold up and flatten out again with the beat.",
        {num("every", "Fold every", 0.5, 16, 2, 2, " beats"), sizeParam(0.42)},
        [](Scene& s) {
            const int sq = s.square();
            const double z = s.num("size"), fold = 0.5 - 0.5 * std::cos(kPi * s.t / s.num("every"));
            s.add(empty(S("box"), M({{"rx", 25}, {"ry", 30 * std::sin(kPi * s.t / 4)}})));
            s.add(card(S("middle"), sq, z, z, M({{"parent", "box"}, {"double_sided", true}})));
            struct Side { const char* id; double x, y; const char* axis; double sign; };
            const Side sides[4] = {{"left", -1, 0, "ry", -1}, {"right", 1, 0, "ry", 1}, {"top", 0, 1, "rx", -1}, {"bottom", 0, -1, "rx", 1}};
            for (const Side& d : sides) {
                const QString hinge = S(d.id) + S("_hinge");
                QJsonObject h = empty(hinge, M({{"parent", "box"}, {"x", d.x * z / 2}, {"y", d.y * z / 2}}));
                h[QLatin1String(d.axis)] = d.sign * 90 * fold;
                s.add(h);
                s.add(card(S(d.id), sq, z, z, M({{"parent", hinge}, {"x", d.x * z / 2}, {"y", d.y * z / 2}, {"double_sided", true}})));
            }
        });
    add(list, "tube", "3D Tube Ride", "Shapes", "Flying down a spinning tube lined with the picture.",
        {num("speed", "Speed", -4, 4, 1, 2, " rings a beat"), num("spin", "Spin", -360, 360, 45, 0, "° a bar")},
        [](Scene& s) {
            const int n = 9, sides = 6; // (rings of flat panels: a cylinder has caps, and a triangle across the camera is left out)
            const double L = 0.9, R = 0.7, w = 2 * R * std::tan(kPi / sides), f = frac(s.t * s.num("speed"));
            s.add(empty(S("spin"), M({{"z", kNear}, {"rz", s.num("spin") * s.t / 4}})));
            for (int k = 0; k < n; ++k)
                for (int i = 0; i < sides; ++i) {
                    const double a = 2 * kPi * (i + 0.5) / sides;
                    s.add(O(N("panel", k * sides + i), "plane", {{"parent", "spin"}, {"texture", "@0"}, {"double_sided", true}, {"unlit", true},
                                                                 {"x", R * std::sin(a)}, {"y", -R * std::cos(a)}, {"z", -(k + 0.5 - f) * L},
                                                                 {"rz", a * 180 / kPi}, {"sx", w * 1.01}, {"sz", L * 1.01}}));
                }
            s.more[S("fog")] = M({{"color", "#000000"}, {"near", 1}, {"far", L * n}});
        });
    add(list, "ring", "3D Ring of Screens", "Shapes", "Copies of the picture on screens all round you, turning past.", {turnParam(45), num("count", "Screens", 5, 12, 8, 0)},
        [](Scene& s) {
            const int n = int(std::lround(s.num("count")));
            const double R = 1.2, w = 2 * R * std::tan(kPi / n) * 0.96, h = w / s.A, turn = s.num("turn") * s.t / 4;
            for (int i = 0; i < n; ++i) {
                const double a = (i * 360.0 / n + turn) * kPi / 180;
                s.add(card(N("screen", i), 0, w, h, M({{"x", R * std::sin(a)}, {"z", -R * std::cos(a)}, {"ry", -(i * 360.0 / n + turn)}, {"unlit", true}})));
            }
            s.camera = looking(0, 0.05, 0, 0, 0, -1, 60);
        });
    add(list, "dome", "3D Planetarium", "Shapes", "The picture on the inside of a dome over you; the view turns slowly round it.", {turnParam(30), num("look", "Look up", 0, 80, 30, 0, "°")},
        [](Scene& s) {
            s.add(O(S("dome"), "sphere", {{"texture", "@0"}, {"segments", 16}, {"scale", 6}, {"double_sided", true}, {"unlit", true}}));
            const double a = s.num("turn") * s.t / 4 * kPi / 180, up = s.num("look") * kPi / 180;
            s.camera = looking(0, 0, 0, std::sin(a) * std::cos(up), std::sin(up), -std::cos(a) * std::cos(up), 70);
        });
}

void addMoves(std::vector<EffectDef>& list)
{
    add(list, "tilt", "3D Tilt Sway", "Moves", "The picture tilts and sways gently in 3D.", {num("amount", "Sway", 0, 60, 20, 0, "°"), sizeParam(0.85)},
        [](Scene& s) {
            const double a = s.num("amount"), z = s.num("size");
            s.add(card(S("picture"), 0, s.A * z, z, M({{"ry", a * std::sin(kPi * s.t / 4)}, {"rx", 90 + a * 0.6 * std::cos(kPi * s.t / 5.3)}})));
        });
    add(list, "flip", "3D Flip on the Beat", "Moves", "The picture flips over on the beat.",
        {num("every", "Flip every", 0.25, 16, 2, 2, " beats"), num("snap", "Flip over", 0.05, 1, 0.4, 2),
         choice("axis", "Flips round", {QStringLiteral("Upright axis"), QStringLiteral("Level axis")}), sizeParam(0.85)},
        [](Scene& s) {
            const double z = s.num("size"), a = 180 * std::max(0.0, landed(s.t / s.num("every"), s.num("snap")));
            const char* axis = s.pick("axis") ? "rx" : "ry";
            QJsonObject e = empty(S("card"));
            e[QLatin1String(axis)] = a;
            s.add(e);
            s.add(card(S("front"), 0, s.A * z, z, M({{"parent", "card"}})));
            QJsonObject turned = empty(S("turned"), M({{"parent", "card"}}));
            turned[QLatin1String(axis)] = 180;
            s.add(turned);
            s.add(card(S("back"), 0, s.A * z, z, M({{"parent", "turned"}})));
        });
    add(list, "spin", "3D Spin", "Moves", "The picture spins round and round.", {num("every", "A turn every", 0.25, 32, 4, 2, " beats"), sizeParam(0.8)},
        [](Scene& s) {
            const double z = s.num("size");
            s.twoSided(S("picture"), 0, s.A * z, z, M({{"ry", 360 * s.t / s.num("every")}}));
        });
    add(list, "flag", "3D Flag Wave", "Moves", "The picture ripples like a flag on a pole.",
        {num("waves", "Waves", 0.5, 4, 1.5, 2), num("amount", "Ripple", 0, 0.3, 0.1, 2), num("speed", "Speed", 0, 4, 1, 2), sizeParam(0.8)},
        [](Scene& s) {
            const int n = 16;
            const double z = s.num("size"), w = s.A * z / n, amp = s.num("amount") * z, k = 2 * kPi * s.num("waves") / n;
            s.add(O(S("pole"), "cylinder", {{"color", "#b0b0b8"}, {"x", -s.A * z / 2 - 0.02}, {"y", -0.05}, {"sx", 0.03}, {"sy", z * 1.4}, {"sz", 0.03}, {"segments", 6}}));
            for (int i = 0; i < n; ++i) {
                const double ph = i * k - s.t * s.num("speed") * kPi, fall = double(i) / n;
                const int pic = s.part(double(i) / n, 0, 1.0 / n, 1);
                s.add(card(N("strip", i), pic, w * 1.02, z, M({{"x", -s.A * z / 2 + (i + 0.5) * w}, {"z", amp * fall * std::sin(ph)},
                                                               {"ry", -std::atan(amp * fall * k / w * std::cos(ph)) * 180 / kPi}, {"segments", 2}, {"double_sided", true}})));
            }
        });
    add(list, "curl", "3D Page Curl", "Moves", "The picture curls up from the bottom like a page lifting, and lies flat again.",
        {num("every", "Curl every", 0.5, 32, 4, 2, " beats"), num("amount", "Curl", 0, 40, 18, 0, "°"), sizeParam(0.85)},
        [](Scene& s) {
            const int n = 12;
            const double z = s.num("size"), h = z / n, c = s.num("amount") * (0.5 - 0.5 * std::cos(2 * kPi * s.t / s.num("every")));
            QString parent = S("base");
            s.add(empty(parent, M({{"y", -z / 2}})));
            for (int j = 0; j < n; ++j) { // (from the bottom up, each strip hinged on the one below)
                const QString hinge = N("hinge", j);
                s.add(empty(hinge, M({{"parent", parent}, {"y", j ? h : 0.0}, {"rx", j ? c * j / n : 0.0}})));
                const int pic = s.part(0, double(n - 1 - j) / n, 1, 1.0 / n);
                s.add(card(N("strip", j), pic, s.A * z, h * 1.02, M({{"parent", hinge}, {"y", h / 2}, {"segments", 2}, {"double_sided", true}})));
                parent = hinge;
            }
        });
    add(list, "float", "3D Float", "Moves", "The picture floats and drifts over the ground, its shadow under it.", {num("amount", "Drift", 0, 1, 0.5, 2), sizeParam(0.7)},
        [](Scene& s) {
            const double z = s.num("size"), a = s.num("amount");
            s.add(card(S("picture"), 0, s.A * z, z, M({{"y", 0.05 + 0.06 * a * std::sin(kPi * s.t / 2)}, {"rz", 4 * a * std::sin(kPi * s.t / 3)},
                                                       {"ry", 12 * a * std::sin(kPi * s.t / 5)}, {"shadow", true}, {"shadow_size", s.A * z * 0.3}})));
            s.add(O(S("floor"), "plane", {{"texture", "checker"}, {"checks", 12}, {"color", "#5a6070"}, {"color2", "#b0b4c0"}, {"floor", true}, {"y", -0.5}, {"scale", 8}, {"segments", 8}}));
            s.more[S("ground")] = -0.5;
            s.more[S("shadow_opacity")] = 0.6;
            s.camera = looking(0, 0.25, kNear, 0, -0.08, 0);
        });
    add(list, "orbit", "3D Orbit", "Moves", "The camera circles round the picture.", {turnParam(45), num("height", "Camera height", -0.6, 1, 0.15, 2), sizeParam(0.8)},
        [](Scene& s) {
            const double z = s.num("size"), a = s.num("turn") * s.t / 4 * kPi / 180;
            s.twoSided(S("picture"), 0, s.A * z, z, M({}));
            s.camera = looking(kNear * std::sin(a), kNear * s.num("height"), kNear * std::cos(a), 0, 0, 0);
        });
    add(list, "dolly", "3D Dolly Zoom", "Moves", "The picture stays the same size while the camera rushes in and the world behind it stretches.",
        {num("every", "In and out over", 1, 32, 8, 1, " beats"), num("amount", "Amount", 0, 0.9, 0.6, 2), sizeParam(0.6)},
        [](Scene& s) {
            const double z = s.num("size"), d = kNear * (1 + 2 * s.num("amount") * (0.5 - 0.5 * std::cos(2 * kPi * s.t / s.num("every"))));
            for (int j = 0; j < 3; ++j)
                for (int i = 0; i < 3; ++i)
                    s.add(card(N("wall", j * 3 + i), 0, s.A * 0.95, 0.95, M({{"x", (i - 1) * s.A}, {"y", (j - 1) * 1.0}, {"z", -2.5}, {"color", "#707070"}})));
            s.add(card(S("picture"), 0, s.A * z, z, M({{"unlit", true}})));
            s.camera = looking(0, 0, d, 0, 0, d - 1, 2 * std::atan(0.5 / d) * 180 / kPi);
        });
    add(list, "tumble", "3D Slow Tumble", "Moves", "The picture tumbles slowly round every way.", {num("speed", "Speed", 0, 4, 1, 2), sizeParam(0.7)},
        [](Scene& s) {
            const double z = s.num("size"), v = s.num("speed") * s.t;
            s.add(empty(S("spin"), M({{"rx", v * 37}, {"ry", v * 53}, {"rz", v * 23}})));
            s.twoSided(S("picture"), 0, s.A * z, z, M({{"parent", "spin"}}));
        });
    add(list, "beat_bounce", "3D Beat Bounce", "Moves", "The picture jumps out towards you on the beat and settles back.",
        {num("every", "Every", 0.25, 16, 1, 2, " beats"), num("amount", "Amount", 0, 1, 0.4, 2), sizeParam(0.8)},
        [](Scene& s) {
            const double z = s.num("size"), u = frac(s.t / s.num("every"));
            s.add(card(S("picture"), 0, s.A * z, z, M({{"z", 0.5 * s.num("amount") * std::exp(-u * 5)}, {"rx", 90 - 8 * s.num("amount") * std::exp(-u * 5)}})));
        });
    add(list, "lay_back", "3D Lay Back", "Moves", "The picture leans back into the distance, as if lying on the floor ahead.",
        {num("angle", "Lean", 0, 85, 55, 0, "°"), num("sway", "Sway", 0, 30, 6, 0, "°")},
        [](Scene& s) {
            s.add(card(S("picture"), 0, s.A, 1, M({{"y", -0.5}, {"pivot_z", 0.5}, {"rx", 90 - s.num("angle")}, {"ry", s.num("sway") * std::sin(kPi * s.t / 4)}})));
        });
}

void addScenes(std::vector<EffectDef>& list)
{
    add(list, "tv_room", "3D TV Room", "Scenes", "The picture on a TV in a little room, the camera drifting.", {fx::color("wall", "Wall colour", 0x6a5a7a), num("drift", "Drift", 0, 1, 0.5, 2)},
        [](Scene& s) {
            const double d = s.num("drift"), w = 0.95, h = w / s.A;
            s.add(O(S("floor"), "plane", {{"texture", "checker"}, {"checks", 10}, {"color", "#a07040"}, {"color2", "#c8c8c8"}, {"floor", true}, {"y", -0.5}, {"z", -1}, {"scale", 6}, {"segments", 8}}));
            s.add(O(S("wall"), "plane", {{"color", s.color("wall")}, {"floor", true}, {"rx", 90}, {"y", 1}, {"z", -1.2}, {"sx", 8}, {"sz", 3}}));
            s.add(O(S("stand"), "cube", {{"color", "#3a2a20"}, {"y", -0.36}, {"z", -0.75}, {"sx", w * 1.3}, {"sy", 0.28}, {"sz", 0.45}}));
            s.add(O(S("tv"), "cube", {{"color", "#202024"}, {"y", -0.22 + h / 2 + 0.05}, {"z", -0.8}, {"sx", w * 1.08}, {"sy", h * 1.12}, {"sz", 0.3}, {"floor", true}}));
            s.add(card(S("screen"), 0, w, h, M({{"y", -0.22 + h / 2 + 0.05}, {"z", -0.649}, {"unlit", true}})));
            s.add(O(S("pot"), "cylinder", {{"color", "#b85a3a"}, {"x", -0.95}, {"y", -0.42}, {"z", -0.7}, {"sx", 0.16}, {"sy", 0.16}, {"sz", 0.16}, {"segments", 8}}));
            s.add(O(S("plant"), "cone", {{"color", "#2f7a32"}, {"x", -0.95}, {"y", -0.15}, {"z", -0.7}, {"sx", 0.3}, {"sy", 0.45}, {"sz", 0.3}, {"segments", 6}}));
            const double x = 0.3 * d * std::sin(kPi * s.t / 8);
            s.camera = looking(x, 0.05, kNear - 0.1, x * 0.3, -0.05, -0.8);
        });
    add(list, "cinema", "3D Cinema", "Scenes", "The picture on a big screen seen from the back of a dark cinema, over rows of seats.", {fx::color("seats", "Seat colour", 0x7a1a24)},
        [](Scene& s) {
            s.add(card(S("screen"), 0, s.A * 1.6, 1.6, M({{"y", 0.35}, {"z", -2.6}, {"unlit", true}})));
            s.add(O(S("floor"), "plane", {{"color", "#18141a"}, {"floor", true}, {"y", -0.7}, {"z", -1}, {"scale", 8}}));
            for (int r = 0; r < 4; ++r)
                for (int c = 0; c < 9; ++c) {
                    const double x = (c - 4) * 0.36, z = 0.5 - r * 0.55, y = -0.55 + r * 0.06;
                    s.add(O(N("seat", r * 9 + c), "cube", {{"color", s.color("seats")}, {"x", x}, {"y", y}, {"z", z}, {"sx", 0.3}, {"sy", 0.32}, {"sz", 0.12}}));
                }
            s.more[S("light")] = M({{"x", 0}, {"y", 0}, {"z", 1}, {"ambient", 0.25}});
            s.camera = looking(0, -0.05, kNear + 0.4, 0, 0.1, -2);
        });
    add(list, "city", "3D City Billboard", "Scenes", "The picture on a big billboard over a low-poly city street; the camera glides by.", {num("speed", "Glide", 0, 2, 0.5, 2), fx::color("sky", "Sky colour", 0xf0a868)},
        [](Scene& s) {
            const double x = 0.5 * std::sin(kPi * s.t * s.num("speed") / 8);
            s.add(O(S("sky"), "plane", {{"color", s.color("sky")}, {"unlit", true}, {"floor", true}, {"rx", 90}, {"z", -12}, {"y", 3}, {"sx", 60}, {"sz", 20}}));
            s.add(O(S("street"), "plane", {{"color", "#3a3a40"}, {"floor", true}, {"y", -0.6}, {"z", -3}, {"scale", 20}}));
            for (int k = 0; k < 12; ++k) {
                const double bx = (k - 5.5) * 0.9, bh = 1.2 + 2.2 * rnd(k, 1), bz = -3.5 - rnd(k, 2) * 2;
                s.add(O(N("building", k), "cube", {{"color", hue(210 + 30 * rnd(k, 3), 40, 90 + int(60 * rnd(k, 4)))}, {"x", bx}, {"y", -0.6 + bh / 2}, {"z", bz},
                                                   {"sx", 0.8}, {"sy", bh}, {"sz", 0.8}}));
            }
            s.add(O(S("tower"), "cube", {{"color", "#4a4a58"}, {"y", -0.6 + 1.2}, {"z", -2.6}, {"sx", 1.9}, {"sy", 2.4}, {"sz", 0.6}}));
            s.add(card(S("billboard"), 0, 1.6, 1.6 / s.A, M({{"y", 0.35}, {"z", -2.2}, {"unlit", true}})));
            s.camera = looking(x, -0.2, kNear, x * 0.5, 0.15, -2.3);
            s.more[S("fog")] = M({{"color", s.color("sky")}, {"near", 4}, {"far", 12}});
        });
    add(list, "gallery", "3D Gallery", "Scenes", "Copies of the picture hang framed on a gallery wall; the camera walks past them.", {num("speed", "Walk", -2, 2, 0.5, 2)},
        [](Scene& s) {
            const double gap = 1.5, w = 0.9, h = w / s.A, x = s.t * s.num("speed") * 0.25, x0 = std::floor(x / gap) * gap;
            s.add(O(S("wall"), "plane", {{"color", "#e8e2d4"}, {"floor", true}, {"rx", 90}, {"x", x}, {"z", -1}, {"sx", 12}, {"sz", 4}}));
            s.add(O(S("floor"), "plane", {{"texture", "checker"}, {"checks", 12}, {"color", "#8a6a4a"}, {"color2", "#d0d0d0"}, {"floor", true}, {"x", x0}, {"y", -0.55}, {"scale", 6}}));
            for (int k = -2; k <= 3; ++k) {
                const double px = x0 + k * gap;
                s.add(O(N("frame", k + 2), "cube", {{"color", "#a07020"}, {"floor", true}, {"x", px}, {"y", 0.08}, {"z", -0.98}, {"sx", w * 1.12}, {"sy", h + w * 0.12}, {"sz", 0.03}}));
                s.add(card(N("painting", k + 2), 0, w, h, M({{"x", px}, {"y", 0.08}, {"z", -0.96}})));
            }
            s.camera = looking(x, 0, kNear - 0.4, x + 0.15, 0, -1);
        });
    add(list, "mirror_floor", "3D Mirror Floor", "Scenes", "The picture standing on a dark shiny floor, reflected in it.", {num("sway", "Sway", 0, 45, 15, 0, "°"), sizeParam(0.65)},
        [](Scene& s) {
            const double z = s.num("size"), w = s.A * z, y0 = -0.4, ry = s.num("sway") * std::sin(kPi * s.t / 4);
            s.add(O(S("floor"), "plane", {{"color", "#0c0c14"}, {"floor", true}, {"y", y0}, {"scale", 8}}));
            s.add(card(S("reflection"), 0, w, -z, M({{"y", y0 - z / 2}, {"ry", ry}, {"opacity", 0.3}, {"double_sided", true}, {"unlit", true}})));
            s.add(card(S("picture"), 0, w, z, M({{"y", y0 + z / 2 + 0.002}, {"ry", ry}, {"unlit", true}})));
            s.camera = looking(0, 0.12, kNear, 0, -0.03, 0);
        });
    add(list, "water", "3D Water Reflection", "Scenes", "The picture over still water, its reflection rippling below.", {num("ripple", "Ripple", 0, 0.1, 0.03, 3), sizeParam(0.65)},
        [](Scene& s) {
            const double z = s.num("size"), w = s.A * z, y0 = -0.35;
            const int n = 10;
            s.add(O(S("water"), "plane", {{"color", "#183858"}, {"floor", true}, {"y", y0}, {"scale", 10}}));
            s.add(card(S("picture"), 0, w, z, M({{"y", y0 + z / 2 + 0.01}, {"unlit", true}})));
            for (int j = 0; j < n; ++j) {
                const int pic = s.part(0, 1 - double(j + 1) / n, 1, 1.0 / n);
                s.add(card(N("ripple", j), pic, w, -z / n, M({{"x", s.num("ripple") * std::sin(j * 1.3 + s.t * kPi)}, {"y", y0 - (j + 0.5) * z / n},
                                                             {"opacity", 0.4 - 0.025 * j}, {"double_sided", true}, {"unlit", true}, {"segments", 1}})));
            }
            s.camera = looking(0, 0.1, kNear, 0, -0.05, 0);
        });
    add(list, "phone", "3D Phone", "Scenes", "The middle of the picture on an upright phone screen, turning gently.", {num("sway", "Sway", 0, 60, 25, 0, "°"), sizeParam(0.85)},
        [](Scene& s) {
            const int pic = s.upright(9.0 / 16);
            const double h = s.num("size"), w = h * 9 / 16;
            s.add(empty(S("phone"), M({{"ry", s.num("sway") * std::sin(kPi * s.t / 4)}, {"rx", 8 * std::sin(kPi * s.t / 6)}})));
            s.add(O(S("body"), "cube", {{"parent", "phone"}, {"color", "#18181c"}, {"sx", w * 1.1}, {"sy", h * 1.08}, {"sz", w * 0.1}, {"floor", true}}));
            s.add(card(S("screen"), pic, w, h, M({{"parent", "phone"}, {"z", w * 0.051}, {"unlit", true}})));
            s.add(O(S("lens"), "cylinder", {{"parent", "phone"}, {"color", "#303038"}, {"y", h * 0.45}, {"z", -w * 0.052}, {"rx", 90}, {"scale", w * 0.12}, {"sy", 0.005}, {"segments", 8}}));
        });
    add(list, "laptop", "3D Laptop", "Scenes", "The picture on the screen of a laptop that turns slowly on the desk.", {num("sway", "Sway", 0, 60, 25, 0, "°"), sizeParam(0.6)},
        [](Scene& s) {
            const double z = s.num("size"), w = s.A * z, D = z * 0.9;
            s.add(empty(S("laptop"), M({{"y", -0.25}, {"rx", 12}, {"ry", s.num("sway") * std::sin(kPi * s.t / 4)}})));
            s.add(O(S("base"), "cube", {{"parent", "laptop"}, {"color", "#a8acb4"}, {"z", D / 2}, {"sx", w * 1.08}, {"sy", 0.03}, {"sz", D}}));
            s.add(O(S("keys"), "plane", {{"parent", "laptop"}, {"texture", "checker"}, {"checks", 12}, {"color", "#303034"}, {"color2", "#888888"},
                                         {"y", 0.0151}, {"z", D * 0.4}, {"sx", w * 0.9}, {"sz", D * 0.5}}));
            s.add(empty(S("hinge"), M({{"parent", "laptop"}, {"rx", -12}})));
            s.add(O(S("lid"), "cube", {{"parent", "hinge"}, {"color", "#a8acb4"}, {"floor", true}, {"y", z * 0.54}, {"z", -0.012}, {"sx", w * 1.08}, {"sy", z * 1.08}, {"sz", 0.02}}));
            s.add(card(S("screen"), 0, w, z, M({{"parent", "hinge"}, {"y", z * 0.54}, {"z", 0.0}, {"unlit", true}})));
        });
    add(list, "table", "3D On the Table", "Scenes", "The picture as a photo lying on a table, the camera circling over it.", {turnParam(30), fx::color("wood", "Table colour", 0x7a4a2a)},
        [](Scene& s) {
            const double w = 1.2, h = w / s.A, a = s.num("turn") * s.t / 4 * kPi / 180;
            s.add(O(S("table"), "plane", {{"texture", "checker"}, {"checks", 3}, {"color", s.color("wood")}, {"color2", "#d8d0c8"}, {"floor", true}, {"y", -0.001}, {"scale", 5}}));
            s.add(O(S("border"), "plane", {{"color", "#f4f4f0"}, {"floor", true}, {"ry", 8}, {"sx", w * 1.08}, {"sz", h + w * 0.08}, {"y", 0.0005}}));
            s.add(O(S("photo"), "plane", {{"texture", "@0"}, {"ry", 8}, {"sx", w}, {"sz", h}, {"y", 0.004}}));
            s.add(O(S("mug"), "cylinder", {{"color", "#e8e8f0"}, {"x", 0.85}, {"z", -0.35}, {"y", 0.12}, {"sx", 0.22}, {"sy", 0.24}, {"sz", 0.22}, {"segments", 10}}));
            s.camera = looking(1.4 * std::sin(a), 1.3, 1.4 * std::cos(a), 0, 0, 0, 45);
        });
    add(list, "space", "3D Space Screen", "Scenes", "The picture on a panel drifting in space, a planet and stars behind.", {fx::color("planet", "Planet colour", 0x3a6ad8), sizeParam(0.7)},
        [](Scene& s) {
            const double z = s.num("size"), w = s.A * z;
            s.add(O(S("space"), "plane", {{"color", "#020308"}, {"unlit", true}, {"floor", true}, {"rx", 90}, {"z", -20}, {"sx", 80}, {"sz", 40}}));
            for (int i = 0; i < 40; ++i)
                s.add(O(N("star", i), "cube", {{"color", "#ffffff"}, {"unlit", true}, {"x", (rnd(i, 1) - 0.5) * 16}, {"y", (rnd(i, 2) - 0.5) * 9}, {"z", -8 - rnd(i, 3) * 4},
                                               {"scale", 0.03 + 0.03 * rnd(i, 4)}}));
            s.add(O(S("planet"), "sphere", {{"color", s.color("planet")}, {"x", 2.2}, {"y", 0.8}, {"z", -6}, {"scale", 2.6}, {"segments", 12}, {"ry", s.t * 10}}));
            s.add(empty(S("panel"), M({{"ry", 18 * std::sin(kPi * s.t / 8)}, {"rx", 8 * std::sin(kPi * s.t / 6)}, {"rz", 4 * std::sin(kPi * s.t / 5)}})));
            s.add(O(S("frame"), "cube", {{"parent", "panel"}, {"color", "#8a8e98"}, {"floor", true}, {"z", -0.03}, {"sx", w * 1.08}, {"sy", z * 1.12}, {"sz", 0.05}}));
            s.add(card(S("picture"), 0, w, z, M({{"parent", "panel"}, {"unlit", true}})));
            s.more[S("light")] = M({{"x", -1}, {"y", -0.3}, {"z", -0.6}, {"ambient", 0.3}});
        });
    add(list, "stage", "3D Stage", "Scenes", "The picture on a screen at the back of a stage, coloured spotlights sweeping in time.", {num("speed", "Sweep", 0, 4, 1, 2)},
        [](Scene& s) {
            s.add(O(S("floor"), "plane", {{"color", "#24202a"}, {"floor", true}, {"y", -0.5}, {"z", -0.8}, {"scale", 6}}));
            s.add(card(S("screen"), 0, s.A * 0.85, 0.85, M({{"y", 0.08}, {"z", -1.4}, {"unlit", true}})));
            for (int k = 0; k < 4; ++k) {
                const double x = (k - 1.5) * 0.6, sw = 25 * std::sin(kPi * s.t * s.num("speed") / 2 + k * 1.7);
                s.add(empty(N("lamp", k), M({{"x", x}, {"y", 0.75}, {"z", -0.5}, {"rz", sw}, {"rx", 15}})));
                s.add(O(N("beam", k), "cone", {{"parent", N("lamp", k)}, {"color", hue(k * 90 + s.t * 30)}, {"unlit", true}, {"opacity", 0.25},
                                               {"y", -0.6}, {"sx", 0.5}, {"sy", 1.2}, {"sz", 0.5}, {"segments", 10}}));
            }
            s.camera = looking(0, 0.05, kNear, 0, 0, -1);
        });
    add(list, "snow_globe", "3D Snow Globe", "Scenes", "The picture inside a snow globe, snow swirling round it and shaken up on the beat.",
        {num("every", "Shake every", 0.5, 32, 4, 2, " beats"), sizeParam(0.5)},
        [](Scene& s) {
            const double z = s.num("size"), w = s.A * z, R = w * 0.62, shake = hit(s.t / s.num("every"), 4);
            s.add(O(S("base"), "cylinder", {{"color", "#6a3a1a"}, {"y", -R * 0.75}, {"sx", R * 1.5}, {"sy", R * 0.35}, {"sz", R * 1.5}, {"segments", 14}}));
            s.add(card(S("picture"), 0, w * 0.9, z * 0.9, M({{"y", 0.0}, {"rz", 4 * shake * std::sin(s.t * 30)}, {"unlit", true}})));
            for (int i = 0; i < 24; ++i) {
                const double u = frac(rnd(i, 1) + s.t * 0.12 - shake * 0.3), a = 2 * kPi * rnd(i, 2) + s.t * (0.3 + shake);
                s.add(O(N("snow", i), "sprite", {{"color", "#ffffff"}, {"x", R * 0.8 * rnd(i, 3) * std::cos(a)}, {"z", R * 0.6 * std::sin(a)},
                                                 {"y", R * 0.9 - u * R * 1.6}, {"scale", 0.012 + 0.01 * rnd(i, 4)}}));
            }
            s.add(O(S("glass"), "sphere", {{"color", "#c8e8ff"}, {"unlit", true}, {"opacity", 0.18}, {"y", R * 0.05}, {"scale", R * 2}, {"segments", 12}}));
        });
}

void addBreakups(std::vector<EffectDef>& list)
{
    add(list, "tiles_float", "3D Floating Tiles", "Breakups", "The picture in tiles that drift gently back and forth in depth.",
        {num("columns", "Columns", 2, 10, 6, 0), num("rows", "Rows", 2, 8, 4, 0), num("amount", "Drift", 0, 1, 0.4, 2)},
        [](Scene& s) {
            const int cols = gridCols(s, 60), rows = gridRows(s, cols, 60);
            const double a = s.num("amount") * 0.3;
            pieces(s, cols, rows, "plane", 0, [&](int, int, int k, double x0, double y0) {
                const double ph = 2 * kPi * (s.t * 0.25 + rnd(k, 1));
                return M({{"x", x0}, {"y", y0}, {"z", a * std::sin(ph)}, {"rx", 90 + 10 * a * std::cos(ph)}, {"ry", 12 * a * std::sin(ph * 1.3)}});
            });
        });
    add(list, "burst", "3D Burst on the Beat", "Breakups", "The picture bursts into tiles on the beat that fly back together.",
        {num("columns", "Columns", 2, 10, 6, 0), num("rows", "Rows", 2, 8, 4, 0), num("every", "Every", 0.25, 16, 1, 2, " beats"), num("amount", "Burst", 0, 2, 0.6, 2)},
        [](Scene& s) {
            const int cols = gridCols(s, 60), rows = gridRows(s, cols, 60);
            const double out = s.num("amount") * std::exp(-frac(s.t / s.num("every")) * 5);
            pieces(s, cols, rows, "plane", 0, [&](int, int, int k, double x0, double y0) {
                return M({{"x", x0 * (1 + out * 0.6)}, {"y", y0 * (1 + out * 0.6)}, {"z", out * (0.3 + rnd(k, 1))},
                          {"rx", 90 + out * 90 * (rnd(k, 2) - 0.5)}, {"rz", out * 90 * (rnd(k, 3) - 0.5)}});
            });
        });
    add(list, "strips_turn", "3D Turning Strips", "Breakups", "The picture in upright strips that each turn right round in a wave, landing on the beat.",
        {num("strips", "Strips", 3, 30, 10, 0), num("every", "Turn every", 0.5, 16, 4, 2, " beats"), num("wave", "Wave over", 0, 4, 1, 2, " beats")},
        [](Scene& s) {
            const int n = std::min(60, int(std::lround(s.num("strips"))));
            for (int i = 0; i < n; ++i) {
                const double tt = s.t - s.num("wave") * i / std::max(1, n - 1), turns = tt < 0 ? 0 : std::max(0.0, landed(tt / s.num("every"), 0.5));
                s.add(card(N("strip", i), s.part(double(i) / n, 0, 1.0 / n, 1), s.A / n, 1,
                           M({{"x", -s.A / 2 + (i + 0.5) * s.A / n}, {"ry", 360 * turns}, {"double_sided", true}, {"segments", 2}})));
            }
        });
    add(list, "slats", "3D Turning Slats", "Breakups", "The picture in level slats that roll right over one after another, landing on the beat.",
        {num("strips", "Slats", 3, 30, 8, 0), num("every", "Turn every", 0.5, 16, 4, 2, " beats"), num("wave", "Wave over", 0, 4, 1, 2, " beats")},
        [](Scene& s) {
            const int n = std::min(60, int(std::lround(s.num("strips"))));
            for (int j = 0; j < n; ++j) {
                const double tt = s.t - s.num("wave") * j / std::max(1, n - 1), turns = tt < 0 ? 0 : std::max(0.0, landed(tt / s.num("every"), 0.5));
                s.add(card(N("slat", j), s.part(0, double(j) / n, 1, 1.0 / n), s.A, 1.0 / n,
                           M({{"y", 0.5 - (j + 0.5) / n}, {"rx", 90 + 360 * turns}, {"double_sided", true}, {"segments", 2}})));
            }
        });
    add(list, "relief", "3D Brightness Relief", "Breakups", "The picture as a wall of blocks, the bright parts standing out further, pulsing on the beat.",
        {num("columns", "Columns", 4, 12, 10, 0), num("rows", "Rows", 3, 8, 6, 0), num("depth", "Depth", 0, 1, 0.4, 2), num("turn", "Turned", -60, 60, 25, 0, "°")},
        [](Scene& s) {
            const int cols = gridCols(s, 62), rows = gridRows(s, cols, 62);
            if (!s.image) { // (the brightness: from the pixels)
                s.needsPixels = true;
                return;
            }
            const QImage small = s.image->scaled(cols, rows, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            const double d = s.num("depth") * 0.5 * (1 + 0.3 * hit(s.t, 5));
            s.add(empty(S("wall"), M({{"ry", s.num("turn") * std::sin(kPi * s.t / 8)}, {"rx", 10}})));
            pieces(s, cols, rows, "cube", 0.9, [&](int i, int j, int, double x0, double y0) {
                const double lum = qGray(small.pixel(i, j)) / 255.0;
                return M({{"parent", "wall"}, {"x", x0}, {"y", y0}, {"z", lum * d}});
            }, 0.9);
        });
    add(list, "steps", "3D Steps", "Breakups", "The picture in level bands set back one behind another like steps, seen from the side.",
        {num("strips", "Steps", 3, 16, 8, 0), num("depth", "Step depth", 0, 0.5, 0.15, 2), num("turn", "Turned", -70, 70, 35, 0, "°")},
        [](Scene& s) {
            const int n = int(std::lround(s.num("strips")));
            s.add(empty(S("steps"), M({{"ry", s.num("turn") * (0.7 + 0.3 * std::sin(kPi * s.t / 8))}, {"rx", 12}, {"z", -0.1}})));
            for (int j = 0; j < n; ++j)
                s.add(card(N("step", j), s.part(0, double(j) / n, 1, 1.0 / n), s.A * 0.8, 0.8 / n,
                           M({{"parent", "steps"}, {"y", 0.4 - (j + 0.5) * 0.8 / n}, {"z", (j - n / 2.0) * s.num("depth")}, {"double_sided", true}})));
        });
    add(list, "shuffle", "3D Shuffle", "Breakups", "The picture in tiles that hop to new places on the beat, then hop home.",
        {num("columns", "Columns", 2, 5, 3, 0), num("rows", "Rows", 2, 5, 3, 0), num("every", "Every", 0.25, 16, 2, 2, " beats")},
        [](Scene& s) {
            const int cols = gridCols(s, 25), rows = gridRows(s, cols, 25), n = cols * rows;
            const double b = s.t / s.num("every");
            const int m = int(std::floor(b));
            const double u = easeInOut(clamp01((b - m) / 0.4));
            auto order = [&](int beat) { // (shuffled on odd beats, home on even ones)
                std::vector<int> o(static_cast<size_t>(n));
                for (int i = 0; i < n; ++i)
                    o[size_t(i)] = i;
                if (beat % 2)
                    for (int i = n - 1; i > 0; --i)
                        std::swap(o[size_t(i)], o[size_t(int(rnd(beat, i) * (i + 1)))]);
                return o;
            };
            const std::vector<int> from = order(m - 1), to = order(m);
            pieces(s, cols, rows, "plane", 0, [&](int, int, int k, double, double) {
                auto place = [&](int slot) { return QPointF(-s.A / 2 + (slot % cols + 0.5) * s.A / cols, 0.5 - (slot / cols + 0.5) / rows); };
                const QPointF a = place(from[size_t(k)]), c = place(to[size_t(k)]), p = a + (c - a) * u;
                return M({{"x", p.x()}, {"y", p.y()}, {"z", 0.3 * std::sin(kPi * u) * (a != c)}});
            });
        });
    add(list, "fold", "3D Accordion", "Breakups", "The picture folds up like a paper fan in upright pleats, then opens out again.",
        {num("strips", "Pleats", 2, 20, 8, 0), num("every", "Fold every", 0.5, 32, 4, 2, " beats"), num("angle", "Folds to", 0, 85, 60, 0, "°")},
        [](Scene& s) {
            const int n = int(std::lround(s.num("strips")));
            const double a = s.num("angle") * (0.5 - 0.5 * std::cos(2 * kPi * s.t / s.num("every"))) * kPi / 180, w = s.A / n, step = w * std::cos(a);
            for (int i = 0; i < n; ++i) {
                const double sign = i % 2 ? -1 : 1;
                s.add(card(N("pleat", i), s.part(double(i) / n, 0, 1.0 / n, 1), w, 1,
                           M({{"x", -step * n / 2 + (i + 0.5) * step}, {"z", -w * std::sin(a) / 2}, {"ry", sign * a * 180 / kPi}, {"double_sided", true}})));
            }
        });
    add(list, "spiral", "3D Spiral", "Breakups", "The picture in upright strips wound round a turning spiral.", {num("strips", "Strips", 6, 40, 20, 0), turnParam(90), num("wind", "Winding", 0, 720, 300, 0, "°")},
        [](Scene& s) {
            const int n = std::min(60, int(std::lround(s.num("strips"))));
            const double R = 0.6, w = s.A * 0.7 / n * 1.6;
            for (int i = 0; i < n; ++i) {
                const double a = (s.num("wind") * (double(i) / n - 0.5) + s.num("turn") * s.t / 4) * kPi / 180;
                s.add(card(N("strip", i), s.part(double(i) / n, 0, 1.0 / n, 1), w, 0.7, M({{"x", R * std::sin(a)}, {"z", R * std::cos(a) - R}, {"y", (double(i) / n - 0.5) * 0.3},
                                                                                         {"ry", a * 180 / kPi}, {"double_sided", true}})));
            }
        });
    add(list, "spin_blocks", "3D Spinning Blocks", "Breakups", "The picture as blocks that each spin a quarter turn in a wave, landing on the beat.",
        {num("columns", "Columns", 2, 10, 6, 0), num("rows", "Rows", 2, 8, 4, 0), num("every", "Spin every", 0.25, 16, 1, 2, " beats")},
        [](Scene& s) {
            const int cols = gridCols(s, 60), rows = gridRows(s, cols, 60);
            pieces(s, cols, rows, "cube", 1, [&](int i, int j, int, double x0, double y0) {
                const double tt = s.t - 0.5 * (double(i) / cols + double(j) / rows), turns = tt < 0 ? 0 : std::max(0.0, landed(tt / s.num("every"), 0.4));
                return M({{"x", x0}, {"y", y0}, {"z", -s.A / cols / 2}, {"ry", 90 * turns}});
            });
        });
}

void addGames(std::vector<EffectDef>& list)
{
    add(list, "arcade", "3D Arcade Screen", "Games", "The picture on the screen of an arcade cabinet that sways; its joystick and buttons go on the beat.",
        {fx::color("body", "Cabinet colour", 0x2a3a8c), num("sway", "Sway", 0, 60, 18, 0, "°")},
        [](Scene& s) {
            const double h = 0.5, w = h * s.A, W = w * 1.3, D = h * 1.2, t = s.t;
            const QColor body = s.p.color(QStringLiteral("body"));
            s.add(empty(S("cab"), M({{"y", 0.12}, {"rx", 6}, {"ry", s.num("sway") * std::sin(kPi * t / 4)}})));
            s.add(O(S("body"), "cube", {{"parent", "cab"}, {"color", body.name()}, {"y", -h * 0.6}, {"sx", W}, {"sy", h * 2.6}, {"sz", D}, {"floor", true}}));
            s.add(card(S("screen"), 0, w, h, M({{"parent", "cab"}, {"y", h * 0.15}, {"z", D / 2 + 0.006}, {"unlit", true}})));
            s.add(O(S("marquee"), "cube", {{"parent", "cab"}, {"color", hue(t * 45, 150)}, {"unlit", true}, {"y", h * 0.86}, {"z", h * 0.1}, {"sx", W * 1.04}, {"sy", h * 0.26}, {"sz", D * 1.2}}));
            s.add(O(S("panel"), "cube", {{"parent", "cab"}, {"color", body.darker(160).name()}, {"y", -h * 0.5}, {"z", D / 2 + h * 0.22}, {"rx", 20}, {"sx", W}, {"sy", h * 0.12}, {"sz", h * 0.5}}));
            s.add(empty(S("stick"), M({{"parent", "cab"}, {"x", -w * 0.28}, {"y", -h * 0.42}, {"z", D / 2 + h * 0.25}, {"rz", 25 * std::sin(kPi * t)}})));
            s.add(O(S("shaft"), "cylinder", {{"parent", "stick"}, {"color", "#222222"}, {"y", h * 0.09}, {"sx", h * 0.05}, {"sy", h * 0.18}, {"sz", h * 0.05}, {"segments", 6}}));
            s.add(O(S("ball"), "sphere", {{"parent", "stick"}, {"color", "#e02828"}, {"y", h * 0.2}, {"scale", h * 0.1}, {"segments", 8}}));
            static const char* colours[3] = {"#e33b3b", "#f5d22c", "#3b7bf5"};
            for (int k = 0; k < 3; ++k)
                s.add(O(N("button", k), "cylinder", {{"parent", "cab"}, {"color", colours[k]}, {"x", w * (0.02 + k * 0.16)},
                                                     {"y", -h * (0.42 + 0.03 * (int(std::floor(t)) % 3 == k ? hit(t, 8) : 0))}, {"z", D / 2 + h * 0.25},
                                                     {"sx", h * 0.08}, {"sy", h * 0.04}, {"sz", h * 0.08}, {"segments", 8}}));
            s.camera = looking(0, 0.1, kNear * 1.7, 0, -0.02, 0);
        });
    add(list, "handheld", "3D Handheld", "Games", "The picture on the screen of a chunky handheld games console, its buttons pressed on the beat.",
        {fx::color("body", "Body colour", 0xd8d4cc), num("sway", "Sway", 0, 45, 14, 0, "°")},
        [](Scene& s) {
            const double h = 0.5, w = h * s.A, t = s.t;
            s.add(empty(S("console"), M({{"ry", s.num("sway") * std::sin(kPi * t / 4)}, {"rx", 10 + 5 * std::sin(kPi * t / 6)}})));
            s.add(O(S("body"), "cube", {{"parent", "console"}, {"color", s.color("body")}, {"sx", w * 1.9}, {"sy", h * 1.35}, {"sz", 0.12}, {"floor", true}}));
            s.add(O(S("bezel"), "cube", {{"parent", "console"}, {"color", "#3a3a44"}, {"floor", true}, {"z", 0.061}, {"sx", w * 1.12}, {"sy", h * 1.14}, {"sz", 0.002}}));
            s.add(card(S("screen"), 0, w, h, M({{"parent", "console"}, {"z", 0.064}, {"unlit", true}})));
            const double px = -w * 0.78, bx = w * 0.78;
            s.add(O(S("padH"), "cube", {{"parent", "console"}, {"color", "#26262a"}, {"x", px}, {"z", 0.07}, {"sx", h * 0.3}, {"sy", h * 0.1}, {"sz", 0.02}}));
            s.add(O(S("padV"), "cube", {{"parent", "console"}, {"color", "#26262a"}, {"x", px}, {"z", 0.07}, {"sx", h * 0.1}, {"sy", h * 0.3}, {"sz", 0.02}}));
            for (int k = 0; k < 2; ++k)
                s.add(O(N("button", k), "cylinder", {{"parent", "console"}, {"color", k ? "#c83060" : "#7a2a8a"}, {"x", bx + (k ? -1 : 1) * h * 0.1}, {"y", (k ? -1 : 1) * h * 0.06},
                                                     {"z", 0.07 - 0.008 * (int(std::floor(t)) % 2 == k ? hit(t, 8) : 0)}, {"rx", 90}, {"sx", h * 0.13}, {"sy", 0.015}, {"sz", h * 0.13}, {"segments", 10}}));
        });
    add(list, "corridor", "3D Endless Corridor", "Games", "The picture on the walls, floor and ceiling of a corridor rushing towards you.", {num("speed", "Speed", -4, 4, 0.5, 2, " panels a beat")},
        [](Scene& s) {
            const int n = 6;
            const double W = s.A, L = s.A, f = frac(s.t * s.num("speed"));
            for (int k = 0; k < n; ++k) {
                const double z = kNear - (k + 0.5 - f) * L;
                s.add(card(N("left", k), 0, L, 1, M({{"x", -W / 2}, {"ry", 90}, {"z", z}, {"unlit", true}})));
                s.add(card(N("right", k), 0, L, 1, M({{"x", W / 2}, {"ry", -90}, {"z", z}, {"unlit", true}})));
                s.add(O(N("floor", k), "plane", {{"texture", "@0"}, {"unlit", true}, {"y", -0.5}, {"z", z}, {"sx", W}, {"sz", L}}));
                s.add(O(N("ceiling", k), "plane", {{"texture", "@0"}, {"unlit", true}, {"y", 0.5}, {"rx", 180}, {"z", z}, {"sx", W}, {"sz", L}}));
            }
            s.more[S("fog")] = M({{"color", "#000000"}, {"near", L}, {"far", L * n}});
        });
    add(list, "roadside", "3D Roadside", "Games", "Driving down a race track past copies of the picture on billboards.", {num("speed", "Speed", 0.25, 8, 1.5, 2, " billboards a beat"), fx::color("sky", "Sky colour", 0x6fa8ff)},
        [](Scene& s) {
            const double g = -0.32, L = 2.2, travel = s.t * s.num("speed") * L, f = frac(travel / L), f2 = frac(travel / 1.1), w = 0.6, h = w / s.A;
            const double sway = 0.12 * std::sin(kPi * s.t / 4);
            s.add(empty(S("world"), M({{"x", -sway}, {"rz", sway * 10}})));
            s.add(O(S("sky"), "plane", {{"parent", "world"}, {"color", s.color("sky")}, {"unlit", true}, {"floor", true}, {"rx", 90}, {"z", -40}, {"y", 8}, {"sx", 240}, {"sz", 40}}));
            for (int side = -1; side <= 1; side += 2)
                s.add(O(N("grass", side + 1), "plane", {{"parent", "world"}, {"color", "#3f8f3a"}, {"floor", true}, {"y", g}, {"x", side * 15.4}, {"z", -20}, {"sx", 29.2}, {"sz", 60}}));
            s.add(O(S("road"), "plane", {{"parent", "world"}, {"color", "#4d4d52"}, {"floor", true}, {"y", g}, {"z", -20}, {"sx", 1.6}, {"sz", 60}}));
            for (int k = 0; k < 8; ++k)
                s.add(O(N("dash", k), "cube", {{"parent", "world"}, {"color", "#f0f0f0"}, {"y", g + 0.003}, {"z", kNear - (k + 1 - f2) * 1.1}, {"sx", 0.05}, {"sy", 0.005}, {"sz", 0.5}}));
            for (int k = 0; k < 5; ++k)
                for (int side = -1; side <= 1; side += 2) {
                    const double z = kNear - (k + 1 - f) * L, x = side * (0.95 + w / 2);
                    s.add(card(N("board", k * 2 + (side > 0)), 0, w, h, M({{"parent", "world"}, {"x", x}, {"z", z}, {"y", g + 0.3 + h / 2}, {"ry", -side * 15}})));
                    s.add(O(N("post", k * 2 + (side > 0)), "cylinder", {{"parent", "world"}, {"color", "#9a9a9a"}, {"x", x}, {"z", z - 0.02}, {"y", g + 0.15}, {"sx", 0.05}, {"sy", 0.3}, {"sz", 0.05}, {"segments", 5}}));
                }
            s.add(O(S("bonnet"), "cube", {{"color", "#c8202a"}, {"y", -0.3}, {"z", kNear - 0.75}, {"rx", 4}, {"sx", 0.9}, {"sy", 0.12}, {"sz", 0.6}}));
            s.more[S("fog")] = M({{"color", s.color("sky")}, {"near", 5}, {"far", 16}});
        });
    add(list, "tiny_planet", "3D Tiny Planet", "Games", "The picture wrapped round a little low-poly planet with a ring and a moon going round.", {turnParam(60), sizeParam(0.6)},
        [](Scene& s) {
            const double z = s.num("size"), a = s.t * 90 * kPi / 180;
            s.add(empty(S("tilt"), M({{"rz", 18}, {"rx", 10}})));
            s.add(O(S("planet"), "sphere", {{"parent", "tilt"}, {"texture", "@0"}, {"segments", 10}, {"scale", z}, {"sz", -z}, {"double_sided", true}, {"ry", 90 + s.num("turn") * s.t / 4}}));
            s.add(O(S("ring"), "cylinder", {{"parent", "tilt"}, {"color", "#e8d8a0"}, {"opacity", 0.55}, {"unlit", true}, {"sx", z * 1.8}, {"sy", 0.004}, {"sz", z * 1.8}, {"segments", 16}, {"double_sided", true}}));
            s.add(O(S("moon"), "cube", {{"parent", "tilt"}, {"color", "#c8c8d0"}, {"x", z * 1.25 * std::cos(a)}, {"z", z * 1.25 * std::sin(a)}, {"y", z * 0.15}, {"scale", z * 0.14}, {"ry", s.t * 60}}));
        });
    add(list, "dungeon", "3D Dungeon", "Games", "A step a beat down a torch-lit stone corridor hung with paintings of the picture.",
        {num("every", "Step every", 0.25, 16, 1, 2, " beats"), fx::color("stone", "Stone colour", 0x8a8278)},
        [](Scene& s) {
            const double pos = std::max(0.0, landed(s.t / s.num("every"), 0.4)), Wc = 1.2, w = 0.55, h = w / s.A;
            const QColor stone = s.p.color(QStringLiteral("stone"));
            s.add(empty(S("world"), M({{"z", pos}, {"y", -0.035 * std::sin(kPi * frac(pos))}})));
            const int k0 = int(std::floor(pos));
            for (int k = k0 - 1; k <= k0 + 6; ++k) {
                const double z = -k;
                const int i = k - k0 + 1;
                auto slab = [&](const char* id, double x, double y, double rx, double rz, double sx, const QColor& c) {
                    s.add(O(N(id, i), "plane", {{"parent", "world"}, {"texture", "checker"}, {"checks", 4}, {"color", c.name()}, {"color2", "#9a9a9a"}, {"unlit", true},
                                                {"x", x}, {"y", y}, {"z", z}, {"rx", rx}, {"rz", rz}, {"sx", sx}, {"sz", 1}}));
                };
                slab("left", -Wc / 2, 0, 0, -90, 1, stone);
                slab("right", Wc / 2, 0, 0, 90, 1, stone);
                slab("floor", 0, -0.5, 0, 0, Wc, stone.darker(130));
                slab("ceiling", 0, 0.5, 180, 0, Wc, stone.darker(170));
                if (k % 2 == 0) {
                    const int side = (k / 2) % 2 ? 1 : -1;
                    const double x = side * Wc / 2;
                    s.add(O(N("frame", i), "cube", {{"parent", "world"}, {"color", "#a07020"}, {"x", x - side * 0.004}, {"z", z}, {"y", 0.02}, {"sx", 0.01}, {"sy", h * 1.14}, {"sz", w * 1.1}}));
                    s.add(card(N("painting", i), 0, w, h, M({{"parent", "world"}, {"x", x - side * 0.015}, {"z", z}, {"y", 0.02}, {"ry", -90 * side}, {"unlit", true}})));
                    s.add(O(N("torch", i), "cube", {{"parent", "world"}, {"color", hue(28 + 14 * rnd(int(s.t * 8), k), 220, 255)}, {"unlit", true},
                                                    {"x", -x + side * 0.03}, {"z", z}, {"y", 0.12}, {"sx", 0.05}, {"sy", 0.12}, {"sz", 0.05}}));
                }
            }
            s.more[S("fog")] = M({{"color", "#140a04"}, {"near", 1.2}, {"far", 6.5}});
        });
    add(list, "game_menu", "3D Game Menu", "Games", "The picture on a tilted panel beside a game menu whose highlight moves down a line on the beat.",
        {num("every", "Move every", 0.25, 16, 1, 2, " beats"), fx::color("frame", "Highlight colour", 0xffd21e), fx::color("bars", "Menu colour", 0x2a4a8a)},
        [](Scene& s) {
            const double w = 1.0, h = w / s.A, sel = std::max(0.0, landed(s.t / s.num("every"), 0.3)), row = std::fmod(sel, 5.0);
            s.add(O(S("back"), "plane", {{"texture", "checker"}, {"checks", 16}, {"color", "#141a30"}, {"color2", "#9090a0"}, {"floor", true}, {"rx", 90}, {"z", -2}, {"sx", 12}, {"sz", 8}}));
            s.add(card(S("picture"), 0, w, h, M({{"x", 0.32}, {"ry", -22}, {"z", -0.2}, {"unlit", true}})));
            for (int k = 0; k < 5; ++k) {
                const double near = std::max(0.0, 1 - std::abs(row - k));
                s.add(O(N("bar", k), "cube", {{"color", s.color("bars")}, {"x", -0.55 + 0.06 * near}, {"y", 0.3 - k * 0.15}, {"z", 0.05 * near}, {"ry", 18},
                                              {"sx", 0.62}, {"sy", 0.11}, {"sz", 0.04}}));
            }
            s.add(O(S("highlight"), "cube", {{"color", s.p.color(QStringLiteral("frame")).lighter(100 + int(40 * hit(s.t, 4))).name()}, {"unlit", true}, {"floor", true},
                                             {"x", -0.49}, {"y", 0.3 - row * 0.15}, {"z", 0.02}, {"ry", 18}, {"sx", 0.66}, {"sy", 0.13}, {"sz", 0.02}}));
        });
}

// ---- More 3D effects ------------------------------------------------------------------------------------------------

double bump(double v) { return std::sin(kPi * clamp01(v)); } // (0 at both ends, 1 in the middle)
// The frame on a card hung from its own empty (`place`), with the frame on its back the right way round too.
// `overTop`: it turns over about a level axis (the back is stored upside down so it comes up the right way).
void hung(Scene& s, const QString& id, int picture, double w, double h, const QJsonObject& place, bool overTop = false)
{
    s.add(empty(id, place));
    s.add(card(id + S("_f"), picture, w, h, M({{"parent", id}})));
    s.add(card(id + S("_b"), picture, w, h, overTop ? M({{"parent", id}, {"rx", 270}}) : M({{"parent", id}, {"ry", 180}})));
}
ParamDef everyParam(double def = 4) { return num("every", "Every", 0.25, 32, def, 2, " beats"); }

void addMoreShapes(std::vector<EffectDef>& list)
{
    add(list, "diamond", "3D Diamond", "Shapes", "The picture on a turning diamond: two pyramids base to base.", {turnParam(), sizeParam(0.45)},
        [](Scene& s) {
            const double z = s.num("size");
            const int pic = s.square();
            s.add(empty(S("gem"), M({{"ry", s.num("turn") * s.t / 4}, {"rx", 12 * std::sin(kPi * s.t / 8)}})));
            s.add(O(S("top"), "pyramid", {{"parent", "gem"}, {"texture", at(pic)}, {"y", z * 0.3}, {"sx", z}, {"sy", z * 0.6}, {"sz", z}}));
            s.add(O(S("bottom"), "pyramid", {{"parent", "gem"}, {"texture", at(pic)}, {"y", -z * 0.6}, {"rx", 180}, {"sx", z}, {"sy", z * 1.2}, {"sz", z}}));
        });
    add(list, "hex_prism", "3D Hex Prism", "Shapes", "The picture wrapped round a turning six-sided column.", {turnParam(), num("tilt", "Tilt", -60, 60, 15, 0, "°"), sizeParam(0.7)},
        [](Scene& s) {
            const double z = s.num("size");
            s.add(O(S("prism"), "cylinder", {{"texture", "@0"}, {"segments", 6}, {"rz", s.num("tilt")}, {"ry", s.num("turn") * s.t / 4}, {"sx", z * 0.8}, {"sy", z}, {"sz", z * 0.8}}));
        });
    add(list, "box_stack", "3D Box Stack", "Shapes", "The picture in three stacked boxes that each turn a quarter on the beat, one after another.",
        {everyParam(4), num("snap", "Turn over", 0.05, 1, 0.35, 2), sizeParam(0.5)},
        [](Scene& s) {
            const double z = s.num("size"), h = z / 3;
            for (int k = 0; k < 3; ++k) {
                const double turn = std::max(0.0, landed(s.t / s.num("every") - k * 0.12, s.num("snap")));
                s.add(O(N("box", k), "cube", {{"texture", at(s.part(0, k / 3.0, 1, 1 / 3.0))}, {"y", z / 2 - (k + 0.5) * h}, {"ry", (k % 2 ? 90 : -90) * turn},
                                              {"rx", 12}, {"sx", z * s.A}, {"sy", h * 0.98}, {"sz", z * s.A}}));
            }
        });
    add(list, "twin_globes", "3D Twin Globes", "Shapes", "Two balls wrapped in the picture circle each other, turning.", {everyParam(8), sizeParam(0.45)},
        [](Scene& s) {
            const double z = s.num("size"), a = 2 * kPi * s.t / s.num("every");
            for (int k = 0; k < 2; ++k) {
                const double b = a + k * kPi;
                s.add(O(N("globe", k), "sphere", {{"texture", "@0"}, {"segments", 14}, {"x", 0.45 * std::cos(b)}, {"y", 0.08 * std::sin(b * 2)}, {"z", -0.4 + 0.45 * std::sin(b)},
                                                  {"ry", -720 * s.t / s.num("every")}, {"scale", z}}));
            }
        });
    add(list, "saturn", "3D Ringed Planet", "Shapes", "The picture wrapped round a planet with a tilted ring of rocks going round it.",
        {turnParam(45), sizeParam(0.55), fx::color("rocks", "Ring colour", 0xc8b89a)},
        [](Scene& s) {
            const double z = s.num("size");
            s.add(O(S("planet"), "sphere", {{"texture", "@0"}, {"segments", 16}, {"ry", s.num("turn") * s.t / 4}, {"scale", z}}));
            s.add(empty(S("ring"), M({{"rx", 72}, {"rz", 18}, {"ry", 0}})));
            for (int k = 0; k < 48; ++k) {
                const double a = 2 * kPi * k / 48 + s.t * 0.2, r = z * (0.85 + 0.25 * rnd(k, 1));
                s.add(O(N("rock", k), "cube", {{"parent", "ring"}, {"color", s.color("rocks")}, {"x", r * std::cos(a)}, {"y", r * std::sin(a)}, {"z", 0.02 * (rnd(k, 2) - 0.5)},
                                               {"rx", 90 * rnd(k, 3)}, {"ry", 90 * rnd(k, 4)}, {"scale", 0.02 + 0.03 * rnd(k, 5)}}));
            }
        });
    add(list, "hand_fan", "3D Hand Fan", "Shapes", "The picture in strips fanned out like a hand fan that snaps open and shut on the beat.",
        {num("strips", "Strips", 4, 16, 9, 0), everyParam(2), num("spread", "Opens to", 30, 180, 120, 0, "°")},
        [](Scene& s) {
            const int n = int(std::lround(s.num("strips")));
            const double open = 0.15 + 0.85 * std::abs(std::sin(kPi * s.t / s.num("every") / 2)), spread = s.num("spread") * open, w = 0.9 * s.A / n;
            for (int i = 0; i < n; ++i) {
                const double a = (double(i) / std::max(1, n - 1) - 0.5) * spread;
                const QString id = N("rib", i);
                s.add(empty(id, M({{"y", -0.45}, {"z", 0.002 * i}, {"rz", -a}})));
                s.add(card(id + S("_c"), s.part(double(i) / n, 0, 1.0 / n, 1), w * 1.4, 0.85, M({{"parent", id}, {"y", 0.43}, {"double_sided", true}})));
            }
            s.add(O(S("pin"), "cylinder", {{"color", "#c0a040"}, {"y", -0.45}, {"z", 0.05}, {"rx", 90}, {"sx", 0.05}, {"sy", 0.02}, {"sz", 0.05}, {"segments", 8}}));
        });
    add(list, "spinning_top", "3D Spinning Top", "Shapes", "The picture on a spinning top that wobbles round as it spins.", {num("speed", "Spin", 0, 8, 3, 2, " turns a beat"), sizeParam(0.6)},
        [](Scene& s) {
            const double z = s.num("size"), wob = 12 + 4 * std::sin(s.t);
            s.add(empty(S("top"), M({{"y", -0.1}, {"ry", 90 * s.t}, {"rx", wob}})));
            s.add(O(S("body"), "cone", {{"parent", "top"}, {"texture", "@0"}, {"segments", 12}, {"rz", 180}, {"ry", 360 * s.t * s.num("speed")}, {"sx", z}, {"sy", z * 0.7}, {"sz", z}}));
            s.add(O(S("lid"), "cylinder", {{"parent", "top"}, {"texture", "@0"}, {"segments", 12}, {"y", z * 0.4}, {"ry", 360 * s.t * s.num("speed")}, {"sx", z}, {"sy", z * 0.1}, {"sz", z}}));
            s.add(O(S("stem"), "cylinder", {{"parent", "top"}, {"color", "#b03030"}, {"y", z * 0.6}, {"sx", z * 0.08}, {"sy", z * 0.35}, {"sz", z * 0.08}, {"segments", 6}}));
            s.add(O(S("floor"), "plane", {{"color", "#2a2a34"}, {"floor", true}, {"y", -0.1 - z * 0.36}, {"scale", 6}}));
            s.camera = looking(0, 0.25, kNear, 0, -0.05, 0);
        });
    add(list, "crystal", "3D Crystal Cluster", "Shapes", "The picture on a cluster of tall crystals that turns slowly and glints on the beat.", {turnParam(30), sizeParam(0.8)},
        [](Scene& s) {
            const double z = s.num("size"), glint = hit(s.t, 5);
            const int pic = s.square();
            s.add(empty(S("cluster"), M({{"y", -0.25}, {"ry", s.num("turn") * s.t / 4}})));
            for (int k = 0; k < 9; ++k) {
                const double a = k ? 2 * kPi * k / 8 : 0, lean = k ? 28 : 0, h = z * (k ? 0.5 + 0.3 * rnd(k, 1) : 0.95);
                const QString id = N("arm", k);
                s.add(empty(id, M({{"parent", "cluster"}, {"ry", a * 180 / kPi}, {"rx", lean}})));
                s.add(O(id + S("_c"), "pyramid", {{"parent", id}, {"texture", at(pic)}, {"y", h / 2}, {"sx", z * 0.16}, {"sy", h}, {"sz", z * 0.16}, {"unlit", glint > 0.5 && k % 3 == int(s.t) % 3}}));
            }
        });
    add(list, "cube_cluster", "3D Cube Cluster", "Shapes", "A block of 27 little cubes wrapped in the picture that bursts apart on the beat and pulls back together.",
        {everyParam(2), num("burst", "Burst", 0, 2, 0.8, 2), sizeParam(0.45)},
        [](Scene& s) {
            const double z = s.num("size"), c = z / 3, out = s.num("burst") * std::exp(-frac(s.t / s.num("every")) * 4);
            const int pic = s.square();
            s.add(empty(S("block"), M({{"ry", 25 * s.t}, {"rx", 20 + 8 * std::sin(s.t / 3)}})));
            for (int k = 0; k < 27; ++k) {
                const int i = k % 3 - 1, j = k / 3 % 3 - 1, l = k / 9 - 1;
                const double f = 1 + out;
                s.add(O(N("cube", k), "cube", {{"parent", "block"}, {"texture", at(pic)}, {"x", i * c * f}, {"y", j * c * f}, {"z", l * c * f},
                                               {"rx", out * 90 * (rnd(k, 1) - 0.5)}, {"ry", out * 90 * (rnd(k, 2) - 0.5)}, {"scale", c * 0.95}}));
            }
        });
    add(list, "open_book", "3D Open Book", "Shapes", "The picture across the two pages of an open book; a page flips over on the beat.",
        {everyParam(4), fx::color("cover", "Cover colour", 0x5a2a1a)},
        [](Scene& s) {
            const double w = 0.62 * s.A / 2, h = 0.62, open = 14 + 4 * std::sin(kPi * s.t / 8), flip = clamp01(frac(s.t / s.num("every")) / 0.45);
            const int left = s.part(0, 0, 0.5, 1), right = s.part(0.5, 0, 0.5, 1);
            s.add(empty(S("book"), M({{"rx", -28}, {"y", -0.05}})));
            s.add(O(S("cover"), "cube", {{"parent", "book"}, {"color", s.color("cover")}, {"z", -0.03}, {"sx", w * 2.12}, {"sy", h * 1.06}, {"sz", 0.02}}));
            s.add(card(S("left"), left, w, h, M({{"parent", "book"}, {"pivot_x", 0.5}, {"ry", open}})));
            s.add(card(S("right"), right, w, h, M({{"parent", "book"}, {"pivot_x", -0.5}, {"ry", -open}})));
            s.add(empty(S("leaf"), M({{"parent", "book"}, {"z", 0.004}, {"ry", -open - (180 - 2 * open) * easeInOut(flip)}}))); // (from the right page over to the left)
            s.add(card(S("leaf_f"), right, w, h, M({{"parent", "leaf"}, {"x", w / 2}})));
            s.add(card(S("leaf_b"), left, w, h, M({{"parent", "leaf"}, {"x", w / 2}, {"ry", 180}})));
        });
}

void addMoreMoves(std::vector<EffectDef>& list)
{
    add(list, "pendulum", "3D Pendulum", "Moves", "The picture hangs on a rod from above and swings like a pendulum, a swing to each side every few beats.",
        {everyParam(2), num("swing", "Swing", 0, 70, 30, 0, "°"), sizeParam(0.6)},
        [](Scene& s) {
            const double z = s.num("size"), a = s.num("swing") * std::sin(kPi * s.t / s.num("every"));
            s.add(empty(S("pivot"), M({{"y", 0.55}, {"rz", a}, {"ry", 0.3 * a}})));
            s.add(O(S("rod"), "cube", {{"parent", "pivot"}, {"color", "#a0a0a8"}, {"y", -0.2}, {"sx", 0.012}, {"sy", 0.4}, {"sz", 0.012}}));
            s.add(card(S("picture"), 0, s.A * z, z, M({{"parent", "pivot"}, {"y", -0.4 - z / 2}})));
            s.add(O(S("pin"), "sphere", {{"color", "#d0b040"}, {"y", 0.55}, {"z", 0.02}, {"scale", 0.04}, {"segments", 6}}));
        });
    add(list, "jelly", "3D Jelly", "Moves", "The picture squashes and stretches on the beat and wobbles like jelly.", {num("amount", "Wobble", 0, 0.6, 0.25, 2), sizeParam(0.85)},
        [](Scene& s) {
            const double z = s.num("size"), f = frac(s.t), w = s.num("amount") * std::exp(-f * 4) * std::cos(f * 18);
            s.add(card(S("picture"), 0, s.A * z * (1 + w), z * (1 - w), M({{"y", -z * w / 2}, {"ry", 20 * w}})));
        });
    add(list, "coin_toss", "3D Coin Toss", "Moves", "The picture is tossed up spinning like a coin and lands back in place on the beat.",
        {everyParam(2), num("height", "Height", 0, 1.5, 0.3, 2), num("flips", "Flips", 1, 8, 3, 0), sizeParam(0.55)},
        [](Scene& s) {
            const double z = s.num("size"), u = frac(s.t / s.num("every"));
            hung(s, S("coin"), 0, s.A * z, z, M({{"y", s.num("height") * 4 * u * (1 - u)}, {"z", -0.4 * bump(u)}, {"rx", 360 * std::round(s.num("flips")) * u}}), true);
        });
    add(list, "beat_push", "3D Beat Push", "Moves", "The picture punches out towards you on every beat, tipping one way then the other.",
        {num("amount", "Push", 0, 1, 0.35, 2), num("tip", "Tip", 0, 30, 10, 0, "°"), sizeParam(0.85)},
        [](Scene& s) {
            const double z = s.num("size"), h = hit(s.t, 5), side = int(std::floor(s.t)) % 2 ? 1 : -1;
            s.add(card(S("picture"), 0, s.A * z, z, M({{"z", s.num("amount") * h}, {"ry", side * s.num("tip") * h}})));
        });
    add(list, "quake", "3D Earthquake", "Moves", "The view shakes and the picture rattles in 3D on every beat.", {num("amount", "Shake", 0, 1, 0.4, 2), sizeParam(0.9)},
        [](Scene& s) {
            const double z = s.num("size"), h = hit(s.t, 4) * s.num("amount"), k = std::floor(s.t * 24);
            auto j = [&](int c) { return (rnd(int(k), c) - 0.5) * h; };
            s.add(card(S("picture"), 0, s.A * z, z, M({{"x", 0.06 * j(1)}, {"y", 0.06 * j(2)}, {"ry", 12 * j(3)}})));
            s.camera = looking(0.08 * j(4), 0.08 * j(5), kNear, 0.03 * j(6), 0, 0);
        });
    add(list, "drift", "3D Drift Away", "Moves", "The picture floats off into the distance and comes back, turning gently, once every few bars.",
        {everyParam(8), num("distance", "Distance", 0.5, 8, 3, 1), sizeParam(0.85)},
        [](Scene& s) {
            const double z = s.num("size"), u = bump(frac(s.t / s.num("every")));
            hung(s, S("picture"), 0, s.A * z, z, M({{"x", 0.3 * u}, {"y", 0.15 * u}, {"z", -s.num("distance") * u * u}, {"ry", 50 * u}, {"rz", 15 * u}}));
        });
    add(list, "seesaw", "3D Seesaw", "Moves", "The picture tips left and right on a seesaw, landing on each beat.", {num("tip", "Tip", 0, 30, 12, 0, "°"), sizeParam(0.7)},
        [](Scene& s) {
            const double z = s.num("size"), a = s.num("tip") * std::cos(kPi * std::max(0.0, landed(s.t, 0.4))); // (one side, then the other, on the beats)
            s.add(empty(S("beam"), M({{"y", -0.3}, {"rz", a}})));
            s.add(card(S("picture"), 0, s.A * z, z, M({{"parent", "beam"}, {"y", z / 2 + 0.03}})));
            s.add(O(S("plank"), "cube", {{"parent", "beam"}, {"color", "#8a5a30"}, {"y", 0.015}, {"sx", s.A * z * 1.1}, {"sy", 0.03}, {"sz", 0.1}}));
            s.add(O(S("pivot"), "pyramid", {{"color", "#505058"}, {"y", -0.38}, {"sx", 0.16}, {"sy", 0.16}, {"sz", 0.12}}));
        });
    add(list, "boomerang", "3D Boomerang", "Moves", "The picture is thrown out on a curve, spinning, and comes back to land on the beat.",
        {everyParam(4), num("reach", "Reach", 0.2, 3, 1.2, 2), sizeParam(0.6)},
        [](Scene& s) {
            const double z = s.num("size"), u = frac(s.t / s.num("every")), a = 2 * kPi * easeInOut(u), R = s.num("reach");
            hung(s, S("rang"), 0, s.A * z, z, M({{"x", R * 0.6 * std::sin(a)}, {"z", -R * (1 - std::cos(a)) / 2}, {"y", 0.1 * std::sin(2 * a)}, {"ry", 720 * easeInOut(u)}, {"rx", 15 * std::sin(a)}}));
        });
    add(list, "corkscrew", "3D Corkscrew", "Moves", "The picture corkscrews away from you and back again, spinning as it goes.",
        {everyParam(4), num("distance", "Distance", 0.5, 6, 2, 1), sizeParam(0.7)},
        [](Scene& s) {
            const double z = s.num("size"), u = frac(s.t / s.num("every")), b = bump(u), a = 4 * kPi * u;
            s.add(empty(S("screw"), M({{"x", 0.3 * b * std::cos(a)}, {"y", 0.3 * b * std::sin(a)}, {"z", -s.num("distance") * b}, {"rz", 360 * u}})));
            s.add(card(S("picture"), 0, s.A * z, z, M({{"parent", "screw"}})));
        });
    add(list, "coaster", "3D Rollercoaster", "Moves", "The view rides a rollercoaster track round the picture, dipping and banking.",
        {num("speed", "Ride", 0, 2, 0.5, 2), fx::color("track", "Track colour", 0xd04040)},
        [](Scene& s) {
            const double a = 1.1 * std::sin(s.t * s.num("speed") * kPi / 8); // (back and forth along the track in front of it)
            auto at = [&](double t) { return QVector3D(float(2.0 * std::sin(t)), float(-0.25 + 0.3 * std::sin(3 * t)), float(1.6 * std::cos(t) - 0.2)); };
            s.add(card(S("screen"), 0, s.A * 1.1, 1.1, M({{"y", 0.25}, {"z", -0.4}, {"unlit", true}})));
            s.add(O(S("ground"), "plane", {{"texture", "checker"}, {"checks", 16}, {"color", "#3a7a3a"}, {"color2", "#4a8a4a"}, {"floor", true}, {"y", -0.9}, {"scale", 10}}));
            for (int k = 0; k < 40; ++k) {
                const QVector3D p = at(-1.4 + 2.8 * k / 40), q = at(-1.4 + 2.8 * (k + 1) / 40);
                const QVector3D m = (p + q) / 2, d = q - p;
                s.add(O(N("rail", k), "cube", {{"color", s.color("track")}, {"x", m.x()}, {"y", m.y() - 0.06}, {"z", m.z()}, {"ry", std::atan2(d.x(), d.z()) * 180 / kPi},
                                               {"sx", 0.16}, {"sy", 0.02}, {"sz", d.length() * 1.05}}));
            }
            const QVector3D e = at(a);
            s.camera = M({{"x", e.x()}, {"y", e.y() + 0.12}, {"z", e.z()}, {"look_x", 0}, {"look_y", 0.2}, {"look_z", -0.4}, {"fov", 55}, {"roll", 14 * std::sin(a * 3)}});
        });
}

void addMoreScenes(std::vector<EffectDef>& list)
{
    add(list, "drive_in", "3D Drive-in", "Scenes", "The picture on the screen of a drive-in cinema at night, over rows of parked cars under the stars.", {num("drift", "Drift", 0, 1, 0.4, 2)},
        [](Scene& s) {
            s.add(O(S("night"), "plane", {{"color", "#0a1030"}, {"unlit", true}, {"floor", true}, {"rx", 90}, {"z", -8}, {"y", 2}, {"sx", 40}, {"sz", 20}}));
            for (int k = 0; k < 60; ++k)
                s.add(O(N("star", k), "cube", {{"color", "#ffffff"}, {"unlit", true}, {"x", (rnd(k, 1) - 0.5) * 14}, {"y", 0.8 + 3 * rnd(k, 2)}, {"z", -7.5}, {"scale", 0.03 + 0.03 * rnd(k, 3) * (0.6 + 0.4 * std::sin(s.t * 3 + k))}}));
            s.add(O(S("ground"), "plane", {{"color", "#20201c"}, {"floor", true}, {"y", -0.6}, {"z", -2}, {"scale", 20}}));
            s.add(O(S("frame"), "cube", {{"color", "#d8d8d8"}, {"y", 0.55}, {"z", -3.05}, {"sx", 1.7 * s.A + 0.1}, {"sy", 1.8}, {"sz", 0.05}}));
            s.add(card(S("screen"), 0, 1.7 * s.A, 1.7, M({{"y", 0.55}, {"z", -3.0}, {"unlit", true}})));
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 5; ++c) {
                    const int k = r * 5 + c;
                    const double x = (c - 2) * 0.75 + (r % 2) * 0.3, z = 0.2 - r * 0.8;
                    s.add(O(N("car", k), "cube", {{"color", hue(360 * rnd(k, 4), 110, 120)}, {"x", x}, {"y", -0.5}, {"z", z}, {"sx", 0.5}, {"sy", 0.18}, {"sz", 0.26}}));
                    s.add(O(N("cab", k), "cube", {{"color", hue(360 * rnd(k, 4), 110, 90)}, {"x", x - 0.03}, {"y", -0.36}, {"z", z}, {"sx", 0.28}, {"sy", 0.12}, {"sz", 0.24}}));
                }
            s.more[S("light")] = M({{"x", 0}, {"y", -0.3}, {"z", 1}, {"ambient", 0.25}});
            const double x = 0.4 * s.num("drift") * std::sin(kPi * s.t / 16);
            s.camera = looking(x, -0.1, kNear + 0.9, 0, 0.35, -3);
        });
    add(list, "aquarium", "3D Aquarium", "Scenes", "The picture is the back of a fish tank: little fish swim past and bubbles rise.", {num("fish", "Fish", 0, 20, 10, 0)},
        [](Scene& s) {
            const double W = s.A * 0.95;
            s.add(card(S("back"), 0, W, 0.95, M({{"z", -0.35}, {"unlit", true}})));
            s.add(O(S("sand"), "cube", {{"color", "#d8c090"}, {"y", -0.47}, {"z", -0.15}, {"sx", W}, {"sy", 0.06}, {"sz", 0.42}}));
            for (int k = 0; k < int(s.num("fish")); ++k) {
                const double dir = k % 2 ? 1 : -1, x = dir * (frac(s.t * (0.04 + 0.05 * rnd(k, 1)) + rnd(k, 2)) - 0.5) * (W - 0.12), y = -0.3 + 0.65 * rnd(k, 3) + 0.03 * std::sin(s.t * 2 + k);
                const QString id = N("fish", k), c = hue(360 * rnd(k, 4), 220, 255);
                s.add(empty(id, M({{"x", x}, {"y", y}, {"z", -0.3 + 0.35 * rnd(k, 5)}, {"ry", dir > 0 ? 0 : 180}})));
                s.add(O(id + S("_b"), "sphere", {{"parent", id}, {"color", c}, {"sx", 0.09}, {"sy", 0.05}, {"sz", 0.03}, {"segments", 6}}));
                s.add(O(id + S("_t"), "cone", {{"parent", id}, {"color", c}, {"x", -0.06}, {"rz", -90}, {"ry", 25 * std::sin(s.t * 8 + k)}, {"sx", 0.05}, {"sy", 0.05}, {"sz", 0.02}, {"segments", 4}}));
            }
            for (int k = 0; k < 16; ++k)
                s.add(O(N("bubble", k), "sphere", {{"color", "#e0f4ff"}, {"opacity", 0.7}, {"x", (rnd(k, 6) - 0.5) * W}, {"y", -0.45 + frac(s.t * 0.15 + rnd(k, 7)) * 0.95}, {"z", -0.1 + 0.2 * rnd(k, 8)},
                                                   {"scale", 0.012 + 0.015 * rnd(k, 9)}, {"segments", 6}}));
            s.add(O(S("glass_top"), "cube", {{"color", "#202428"}, {"y", 0.49}, {"z", -0.15}, {"sx", W + 0.04}, {"sy", 0.03}, {"sz", 0.44}}));
            s.more[S("fog")] = M({{"color", "#1a5a8a"}, {"near", 0.8}, {"far", 3}});
            s.more[S("light")] = M({{"x", 0}, {"y", -1}, {"z", -0.3}, {"ambient", 0.55}});
        });
    add(list, "jumbotron", "3D Stadium Screen", "Scenes", "The picture on a giant screen over a stadium crowd that jumps on the beat.", {fx::color("crowd", "Crowd colour", 0x3060c0)},
        [](Scene& s) {
            s.add(O(S("sky"), "plane", {{"color", "#101420"}, {"unlit", true}, {"floor", true}, {"rx", 90}, {"z", -6}, {"y", 2}, {"sx", 40}, {"sz", 20}}));
            s.add(O(S("tower"), "cube", {{"color", "#303038"}, {"y", 1.0}, {"z", -2.6}, {"sx", 1.6 * s.A + 0.15}, {"sy", 1.75}, {"sz", 0.2}}));
            s.add(card(S("screen"), 0, 1.6 * s.A, 1.6, M({{"y", 1.0}, {"z", -2.49}, {"unlit", true}})));
            for (int r = 0; r < 6; ++r)
                for (int c = 0; c < 16; ++c) {
                    const int k = r * 16 + c;
                    const double jump = 0.08 * hit(s.t - 0.1 * rnd(k, 1), 6);
                    s.add(O(N("fan", k), "cube", {{"color", rnd(k, 2) < 0.7 ? s.color("crowd") : hue(360 * rnd(k, 3), 160, 230)}, {"x", (c - 7.5) * 0.24}, {"y", -0.55 + r * 0.14 + jump},
                                                  {"z", -0.2 - r * 0.32}, {"sx", 0.14}, {"sy", 0.2}, {"sz", 0.1}}));
                }
            for (int side = -1; side <= 1; side += 2)
                s.add(O(N("flood", side + 1), "cube", {{"color", "#fffbe0"}, {"unlit", true}, {"x", side * 2.4}, {"y", 1.9}, {"z", -2.2}, {"sx", 0.5}, {"sy", 0.2}, {"sz", 0.05}}));
            s.camera = looking(0.2 * std::sin(s.t * kPi / 8), -0.1, kNear + 0.8, 0, 0.45, -2.5);
        });
    add(list, "tv_shop", "3D TV Shop", "Scenes", "The picture on a row of TVs in a shop window, the camera walking past.", {num("speed", "Walk", -1, 1, 0.3, 2)},
        [](Scene& s) {
            const double gap = 0.75, x = s.t * s.num("speed") * 0.25, x0 = std::floor(x / gap) * gap;
            s.add(O(S("wall"), "plane", {{"color", "#3c3038"}, {"floor", true}, {"rx", 90}, {"x", x}, {"z", -0.6}, {"sx", 14}, {"sz", 4}}));
            s.add(O(S("shelf"), "cube", {{"color", "#6a4a2a"}, {"x", x}, {"y", -0.32}, {"z", -0.35}, {"sx", 14}, {"sy", 0.06}, {"sz", 0.5}}));
            for (int k = -3; k <= 4; ++k) {
                const double px = x0 + k * gap, sz = 0.4 + 0.12 * rnd(int(std::lround(px / gap)) + 100, 1), h = sz / s.A;
                s.add(O(N("tv", k + 3), "cube", {{"color", rnd(int(std::lround(px / gap)) + 100, 2) < 0.5 ? "#1c1c20" : "#8a6a48"}, {"floor", true}, {"x", px}, {"y", -0.29 + h * 0.6}, {"z", -0.4}, {"sx", sz * 1.15}, {"sy", h * 1.2}, {"sz", 0.3}}));
                s.add(card(N("screen", k + 3), 0, sz, h, M({{"x", px}, {"y", -0.29 + h * 0.6}, {"z", -0.249}, {"unlit", true}})));
            }
            s.add(O(S("glass"), "cube", {{"color", "#a0c0d0"}, {"opacity", 0.12}, {"x", x}, {"z", 0.2}, {"sx", 14}, {"sy", 3}, {"sz", 0.01}}));
            s.camera = looking(x, -0.05, kNear + 0.1, x, -0.1, -0.4);
        });
    add(list, "easel", "3D Easel", "Scenes", "The picture as a painting on a wooden easel in a studio, the camera circling slowly.", {num("orbit", "Circle", 0, 60, 25, 0, "°")},
        [](Scene& s) {
            const double w = 0.8, h = w / s.A, a = s.num("orbit") * std::sin(kPi * s.t / 16) * kPi / 180;
            s.add(O(S("floor"), "plane", {{"color", "#7a6048"}, {"floor", true}, {"y", -0.75}, {"scale", 8}}));
            s.add(O(S("wall"), "plane", {{"color", "#d8d0c0"}, {"floor", true}, {"rx", 90}, {"z", -1.6}, {"sx", 10}, {"sz", 4}}));
            s.add(card(S("canvas"), 0, w, h, M({{"y", 0.05}, {"rx", 82}})));
            s.add(O(S("canvas_back"), "cube", {{"color", "#e8e0d0"}, {"y", 0.05}, {"z", -0.02}, {"rx", -8}, {"sx", w}, {"sy", h}, {"sz", 0.03}}));
            for (int k = 0; k < 3; ++k) {
                const double lx = k == 2 ? 0 : (k ? 0.3 : -0.3), lz = k == 2 ? -0.35 : -0.05;
                s.add(O(N("leg", k), "cube", {{"color", "#8a5a2a"}, {"x", lx}, {"y", -0.2}, {"z", lz}, {"rx", k == 2 ? -22 : -5}, {"rz", k == 2 ? 0 : (k ? -8 : 8)}, {"sx", 0.03}, {"sy", 1.15}, {"sz", 0.03}}));
            }
            s.add(O(S("ledge"), "cube", {{"color", "#8a5a2a"}, {"y", 0.05 - h / 2 - 0.02}, {"z", 0.02}, {"sx", w * 1.1}, {"sy", 0.03}, {"sz", 0.08}}));
            s.camera = looking(1.4 * std::sin(a), 0.05, 1.4 * std::cos(a) - 0.1, 0, 0, 0);
        });
    add(list, "train", "3D Train Window", "Scenes", "The picture rushes past outside the windows of a moving train carriage.", {num("speed", "Speed", 0, 4, 1.5, 2)},
        [](Scene& s) {
            const double L = 1.3, f = frac(s.t * s.num("speed") * 0.25);
            const double x0 = -4 * s.A * frac(s.t * s.num("speed") * 0.05);
            for (int k = -1; k <= 1; ++k) // (the view outside, scrolling past, end to end)
                s.add(card(N("outside", k + 1), 0, 4 * s.A, 4, M({{"x", x0 + k * 4 * s.A}, {"z", -3}, {"unlit", true}})));
            for (int k = -2; k <= 2; ++k) {
                const double x = (k - f) * L;
                s.add(O(N("post", k + 2), "cube", {{"color", "#c8c0a8"}, {"x", x}, {"z", -0.5}, {"sx", 0.25}, {"sy", 1.2}, {"sz", 0.05}}));
            }
            s.add(O(S("under"), "cube", {{"color", "#c8c0a8"}, {"y", -0.45}, {"z", -0.5}, {"sx", 8}, {"sy", 0.3}, {"sz", 0.06}}));
            s.add(O(S("over"), "cube", {{"color", "#c8c0a8"}, {"y", 0.5}, {"z", -0.5}, {"sx", 8}, {"sy", 0.25}, {"sz", 0.06}}));
            s.add(O(S("table"), "cube", {{"color", "#6a5040"}, {"y", -0.32}, {"z", -0.3}, {"sx", 0.7}, {"sy", 0.03}, {"sz", 0.4}}));
            const double rock = 0.006 * std::sin(s.t * 13);
            s.camera = looking(0, rock, kNear * 0.75, 0, rock - 0.02, -1);
        });
    add(list, "disco", "3D Disco", "Scenes", "The picture on the wall of a disco: a mirror ball spins and the dance floor lights up on the beat.", {fx::color("floor", "Floor colour", 0xd040c0)},
        [](Scene& s) {
            s.add(card(S("wall"), 0, 1.5 * s.A, 1.5, M({{"y", 0.4}, {"z", -2}, {"unlit", true}})));
            const int beat = int(std::floor(s.t));
            for (int j = 0; j < 6; ++j)
                for (int i = 0; i < 8; ++i) {
                    const int k = j * 8 + i;
                    const bool on = rnd(k, beat) < 0.4;
                    s.add(O(N("tile", k), "cube", {{"color", on ? hue(rnd(k, beat + 7) * 360, 200, 255) : "#28202c"}, {"unlit", on}, {"x", (i - 3.5) * 0.42}, {"y", -0.62}, {"z", 0.3 - j * 0.42},
                                                   {"sx", 0.4}, {"sy", 0.04}, {"sz", 0.4}}));
                }
            s.add(O(S("ball"), "sphere", {{"color", "#e0e0e8"}, {"chrome", true}, {"segments", 12}, {"y", 0.95}, {"z", -0.6}, {"ry", 40 * s.t}, {"scale", 0.3}}));
            s.add(O(S("chain"), "cube", {{"color", "#808080"}, {"y", 1.3}, {"z", -0.6}, {"sx", 0.01}, {"sy", 0.4}, {"sz", 0.01}}));
            for (int k = 0; k < 3; ++k)
                s.add(O(N("spot", k), "light", {{"color", hue(120 * k + 30 * s.t, 220, 255)}, {"x", (k - 1) * 1.2}, {"y", 1.6}, {"z", 0}, {"rx", 20 * std::sin(s.t + k)}, {"rz", 30 * std::cos(s.t * 0.7 + k)},
                                                {"intensity", 1.2}, {"range", 5}, {"angle", 22}}));
            s.more[S("light")] = M({{"x", 0}, {"y", -1}, {"z", -0.4}, {"ambient", 0.3}});
            s.camera = looking(0.15 * std::sin(kPi * s.t / 8), 0.1, kNear + 0.7, 0, 0.2, -1.5);
        });
    add(list, "polaroids", "3D Polaroids", "Scenes", "Instant photos of the picture drop onto a table one by one on the beat and pile up.", {everyParam(1), fx::color("table", "Table colour", 0x5a3a28)},
        [](Scene& s) {
            const double n = s.t / s.num("every");
            const int last = int(std::floor(n));
            s.add(O(S("table"), "plane", {{"color", s.color("table")}, {"floor", true}, {"y", -0.01}, {"scale", 6}}));
            for (int k = std::max(0, last - 11); k <= last; ++k) {
                const double u = k == last ? easeOut(clamp01(frac(n) / 0.35)) : 1, ph = 0.72, w = 0.62, h = w / s.A;
                const QString id = N("photo", k % 12);
                s.add(empty(id, M({{"x", 0.35 * (rnd(k, 1) - 0.5)}, {"y", 0.002 * (k - last + 12) + 0.6 * (1 - u)}, {"z", 0.25 * (rnd(k, 2) - 0.5)}, {"ry", 50 * (rnd(k, 3) - 0.5)}})));
                s.add(O(id + S("_card"), "cube", {{"parent", id}, {"color", "#ffffff"}, {"sx", ph}, {"sy", 0.004}, {"sz", ph * 1.18}}));
                s.add(O(id + S("_pic"), "plane", {{"parent", id}, {"texture", "@0"}, {"y", 0.003}, {"z", -ph * 0.08}, {"sx", w}, {"sz", h}}));
            }
            s.camera = looking(0, 1.25, 0.55, 0, 0, 0);
        });
    add(list, "control_room", "3D Control Room", "Scenes", "The picture on a wall of monitors in a control room; a desk of buttons blinks on the beat.", {fx::color("wall", "Wall colour", 0x22262e)},
        [](Scene& s) {
            s.add(O(S("wall"), "plane", {{"color", s.color("wall")}, {"floor", true}, {"rx", 90}, {"z", -1.2}, {"sx", 10}, {"sz", 5}}));
            for (int j = 0; j < 3; ++j)
                for (int i = 0; i < 3; ++i) {
                    const int k = j * 3 + i;
                    const double w = 0.62, h = w / s.A, x = (i - 1) * 0.68, y = 0.45 - j * (h + 0.06);
                    s.add(O(N("monitor", k), "cube", {{"color", "#111114"}, {"floor", true}, {"x", x}, {"y", y}, {"z", -1.12}, {"sx", w + 0.03}, {"sy", h + 0.03}, {"sz", 0.1}}));
                    s.add(card(N("screen", k), 0, w, h, M({{"x", x}, {"y", y}, {"z", -1.069}, {"unlit", true}})));
                }
            s.add(O(S("desk"), "cube", {{"color", "#3a3a42"}, {"y", -0.55}, {"z", -0.3}, {"rx", 15}, {"sx", 2.2}, {"sy", 0.08}, {"sz", 0.7}}));
            const int beat = int(std::floor(s.t * 2));
            for (int k = 0; k < 24; ++k)
                s.add(O(N("button", k), "cube", {{"color", rnd(k, beat) < 0.5 ? hue(360 * rnd(k, 1), 220, 255) : "#404048"}, {"unlit", true}, {"x", (k % 12 - 5.5) * 0.15}, {"y", -0.5 + (k / 12) * 0.04},
                                                 {"z", -0.45 + (k / 12) * 0.15}, {"rx", 15}, {"sx", 0.07}, {"sy", 0.02}, {"sz", 0.06}}));
            s.camera = looking(0.1 * std::sin(kPi * s.t / 8), -0.05, kNear + 0.45, 0, 0.05, -1);
        });
    add(list, "mirror_room", "3D Hall of Mirrors", "Scenes", "Inside a six-sided room with the picture on every wall; the view turns round it.", {num("turn", "Turn", -180, 180, 30, 0, "° a bar")},
        [](Scene& s) {
            const double w = 1.0, R = w / (2 * std::tan(kPi / 6)), h = w / s.A * 1.15;
            for (int k = 0; k < 6; ++k) {
                const double a = k * kPi / 3;
                s.add(card(N("wall", k), 0, w, h, M({{"x", -R * std::sin(a)}, {"z", -R * std::cos(a)}, {"ry", a * 180 / kPi}, {"unlit", true}})));
            }
            s.add(O(S("floor"), "plane", {{"color", "#10101a"}, {"mirror", true}, {"y", -h / 2}, {"scale", 4}}));
            s.add(O(S("ceiling"), "plane", {{"color", "#181820"}, {"rx", 180}, {"y", h / 2}, {"scale", 4}}));
            const double a = s.num("turn") * s.t / 4 * kPi / 180;
            s.camera = M({{"x", 0}, {"y", 0}, {"z", 0}, {"look_x", -std::sin(a)}, {"look_y", -0.05}, {"look_z", -std::cos(a)}, {"fov", 70}});
        });
}

void addMoreBreakups(std::vector<EffectDef>& list)
{
    add(list, "ripple_tiles", "3D Ripple Tiles", "Breakups", "Ripples run out from the middle through the picture's tiles on every beat.",
        {num("columns", "Columns", 3, 16, 12, 0), num("rows", "Rows", 2, 10, 7, 0), num("amount", "Height", 0, 1, 0.25, 2)},
        [](Scene& s) {
            const int cols = gridCols(s, 200), rows = gridRows(s, cols, 200);
            pieces(s, cols, rows, "plane", 0, [&](int, int, int, double x0, double y0) {
                const double r = std::hypot(x0, y0), q = s.t - r * 2.2;
                return M({{"x", x0}, {"y", y0}, {"z", s.num("amount") * hit(q, 3) * (q >= 0)}});
            });
        });
    add(list, "wave_strips", "3D Wave Strips", "Breakups", "The picture in level strips that roll in and out of depth like a wave.",
        {num("strips", "Strips", 4, 40, 16, 0), num("amount", "Wave", 0, 0.5, 0.12, 2), num("speed", "Speed", 0, 4, 1, 2)},
        [](Scene& s) {
            const int n = std::min(80, int(std::lround(s.num("strips"))));
            for (int j = 0; j < n; ++j) {
                const double ph = 2 * kPi * j / n * 2 - s.t * s.num("speed") * kPi;
                s.add(card(N("strip", j), s.part(0, double(j) / n, 1, 1.0 / n), s.A, 1.0 / n * 1.02,
                           M({{"y", 0.5 - (j + 0.5) / n}, {"z", s.num("amount") * std::sin(ph)}, {"rx", 90 - 35 * s.num("amount") * 4 * std::cos(ph)}, {"double_sided", true}})));
            }
        });
    add(list, "tile_rain", "3D Tile Rain", "Breakups", "Tiles of the picture keep falling out and dropping back into place from above.",
        {num("columns", "Columns", 3, 14, 8, 0), num("rows", "Rows", 2, 9, 5, 0), everyParam(4)},
        [](Scene& s) {
            const int cols = gridCols(s, 120), rows = gridRows(s, cols, 120);
            pieces(s, cols, rows, "cube", 0.3, [&](int, int, int k, double x0, double y0) {
                const double u = frac(s.t / s.num("every") + rnd(k, 1)), out = u < 0.25 ? u / 0.25 : 0, back = u >= 0.25 && u < 0.4 ? 1 - (u - 0.25) / 0.15 : 0;
                return M({{"x", x0}, {"y", y0 - 1.6 * out * out + 1.2 * back * back}, {"z", 0.3 * out}, {"rx", 200 * out * (rnd(k, 2) - 0.5)}});
            });
        });
    add(list, "cube_wave", "3D Cube Wave", "Breakups", "The picture on a grid of cubes that roll over a quarter turn in a wave from corner to corner.",
        {num("columns", "Columns", 3, 14, 8, 0), num("rows", "Rows", 2, 9, 5, 0), everyParam(2)},
        [](Scene& s) {
            const int cols = gridCols(s, 120), rows = gridRows(s, cols, 120);
            pieces(s, cols, rows, "cube", 1, [&](int i, int j, int, double x0, double y0) {
                const double d = double(i + j) / (cols + rows - 2), turns = std::max(0.0, landed(s.t / s.num("every") - d, 0.4));
                return M({{"x", x0}, {"y", y0}, {"z", -0.08}, {"rx", 90 * turns}});
            });
        });
    add(list, "checker_flip", "3D Checker Flip", "Breakups", "Every other tile flips over on one beat, the rest on the next, like a chequerboard.",
        {num("columns", "Columns", 2, 14, 8, 0), num("rows", "Rows", 2, 9, 5, 0), num("snap", "Flip over", 0.05, 1, 0.4, 2)},
        [](Scene& s) {
            const int cols = gridCols(s, 100), rows = gridRows(s, cols, 100);
            const double w = s.A / cols, h = 1.0 / rows;
            for (int j = 0; j < rows; ++j)
                for (int i = 0; i < cols; ++i) {
                    const int k = j * cols + i;
                    const double off = (i + j) % 2 ? 0.0 : 1.0, turn = std::max(0.0, landed((s.t - off) / 2, s.num("snap")));
                    hung(s, N("tile", k), s.part(double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows), w, h,
                         M({{"x", -s.A / 2 + (i + 0.5) * w}, {"y", 0.5 - (j + 0.5) * h}, {(i + j) % 2 ? "ry" : "rx", 180 * turn}}), (i + j) % 2 == 0);
                }
        });
    add(list, "layers", "3D Parallax Layers", "Breakups", "Copies of the picture at three depths sway past each other, the far ones darker.",
        {num("sway", "Sway", 0, 1, 0.5, 2), num("gap", "Gap", 0.1, 2, 0.6, 2)},
        [](Scene& s) {
            const double g = s.num("gap");
            for (int k = 2; k >= 0; --k) {
                const double z = -g * k, sz = 0.8 * (1 + 0.25 * k);
                s.add(card(N("layer", k), 0, s.A * sz, sz, M({{"z", z}, {"opacity", k ? 0.55 : 1.0}, {"unlit", k == 0}})));
            }
            const double x = 0.4 * s.num("sway") * std::sin(kPi * s.t / 4), y = 0.15 * s.num("sway") * std::sin(kPi * s.t / 6);
            s.camera = looking(x, y, kNear * 0.95, 0, 0, -g);
        });
    add(list, "depth_mosaic", "3D Depth Mosaic", "Breakups", "The picture's tiles sit at different depths and breathe in and out with the beat.",
        {num("columns", "Columns", 3, 16, 10, 0), num("rows", "Rows", 2, 10, 6, 0), num("amount", "Depth", 0, 1, 0.3, 2)},
        [](Scene& s) {
            const int cols = gridCols(s, 160), rows = gridRows(s, cols, 160);
            const double breath = 0.6 + 0.4 * std::cos(kPi * s.t / 2);
            pieces(s, cols, rows, "cube", 0.25, [&](int, int, int k, double x0, double y0) {
                return M({{"x", x0}, {"y", y0}, {"z", s.num("amount") * (rnd(k, 1) - 0.3) * breath}});
            });
            s.camera = looking(0.25 * std::sin(kPi * s.t / 8), 0.1 * std::sin(kPi * s.t / 5), kNear, 0, 0, 0);
        });
    add(list, "slide_puzzle", "3D Sliding Puzzle", "Breakups", "The picture as a sliding tile puzzle with one gap: a tile slides into it on every beat.",
        {num("columns", "Columns", 3, 6, 4, 0), num("rows", "Rows", 2, 5, 3, 0), num("snap", "Slide", 0.05, 1, 0.4, 2)},
        [](Scene& s) {
            const int cols = std::clamp(int(std::lround(s.num("columns"))), 3, 6), rows = std::clamp(int(std::lround(s.num("rows"))), 2, 5), n = cols * rows;
            const double w = s.A / cols, h = 1.0 / rows;
            std::vector<int> spot(static_cast<size_t>(n)); // (the tile in each place; n - 1 is the gap)
            for (int k = 0; k < n; ++k)
                spot[size_t(k)] = k;
            int gap = n - 1, from = -1, prev = -1;
            const double moves = std::max(0.0, landed(s.t, s.num("snap")));
            const int done = int(std::floor(moves));
            for (int m = 0; m <= done && m < 4000; ++m) { // (a random walk of the gap, never straight back)
                const int gx = gap % cols, gy = gap / cols;
                int options[4], c = 0;
                for (int d = 0; d < 4; ++d) {
                    const int nx = gx + (d == 0) - (d == 1), ny = gy + (d == 2) - (d == 3);
                    if (nx >= 0 && nx < cols && ny >= 0 && ny < rows && ny * cols + nx != prev)
                        options[c++] = ny * cols + nx;
                }
                const int next = options[int(rnd(m, 77) * c) % std::max(1, c)];
                if (m == done) {
                    from = next;
                    break;
                }
                std::swap(spot[size_t(gap)], spot[size_t(next)]);
                prev = gap;
                gap = next;
            }
            const double f = moves - done;
            s.add(O(S("tray"), "cube", {{"color", "#1a1a20"}, {"z", -0.04}, {"sx", s.A * 1.03}, {"sy", 1.03}, {"sz", 0.02}}));
            for (int place = 0; place < n; ++place) {
                const int tile = spot[size_t(place)];
                if (tile == n - 1)
                    continue;
                double px = place % cols, py = place / cols;
                if (place == from) {
                    px += (gap % cols - px) * f;
                    py += (gap / cols - py) * f;
                }
                const int pic = s.part(double(tile % cols) / cols, double(tile / cols) / rows, 1.0 / cols, 1.0 / rows);
                s.add(O(N("tile", tile), "cube", {{"texture", at(pic)}, {"x", -s.A / 2 + (px + 0.5) * w}, {"y", 0.5 - (py + 0.5) * h}, {"sx", w * 0.97}, {"sy", h * 0.97}, {"sz", 0.04}}));
            }
            s.camera = looking(0, -0.25, kNear * 1.05, 0, 0, 0);
        });
    add(list, "bead_curtain", "3D Bead Curtain", "Breakups", "The picture in hanging strips like a bead curtain that something brushes through every bar.",
        {num("strips", "Strips", 6, 40, 20, 0), everyParam(4)},
        [](Scene& s) {
            const int n = std::min(80, int(std::lround(s.num("strips"))));
            const double u = frac(s.t / s.num("every")), pass = -0.2 + 1.4 * u;
            for (int i = 0; i < n; ++i) {
                const double f = (i + 0.5) / n, d = f - pass, push = std::exp(-d * d * 60) * (d > 0 ? 1 : -1), sway = std::exp(-std::max(0.0, -d) * 6) * (d < 0) * std::sin(-d * 30);
                const QString id = N("strand", i);
                s.add(empty(id, M({{"x", -s.A / 2 + f * s.A}, {"y", 0.5}, {"rz", 25 * push + 8 * sway}, {"rx", -20 * std::abs(push)}})));
                s.add(card(id + S("_c"), s.part(double(i) / n, 0, 1.0 / n, 1), s.A / n * 0.9, 1, M({{"parent", id}, {"y", -0.5}, {"double_sided", true}})));
            }
        });
    add(list, "pop_blocks", "3D Pop-out Blocks", "Breakups", "On every beat a few blocks of the picture pop out towards you and sink back.",
        {num("columns", "Columns", 3, 16, 10, 0), num("rows", "Rows", 2, 10, 6, 0), num("amount", "Pop", 0, 1, 0.35, 2)},
        [](Scene& s) {
            const int cols = gridCols(s, 160), rows = gridRows(s, cols, 160), beat = int(std::floor(s.t));
            pieces(s, cols, rows, "cube", 0.5, [&](int, int, int k, double x0, double y0) {
                const double pop = rnd(k, beat) < 0.18 ? hit(s.t, 3) : 0;
                return M({{"x", x0}, {"y", y0}, {"z", s.num("amount") * pop}});
            });
            s.camera = looking(0.3, 0.2, kNear, 0, 0, 0);
        });
}

void addMoreGames(std::vector<EffectDef>& list)
{
    add(list, "maze", "3D Maze Walk", "Games", "The view walks down maze corridors whose walls are the picture, turning at each corner.", {num("speed", "Walk", 0.1, 2, 0.5, 2, " squares a beat")},
        [](Scene& s) {
            const double u = frac(s.t * s.num("speed") / 5) * 5; // (4 squares down a corridor, then a turn into the next: it looks the same)
            const double z = -4 * std::min(1.0, u / 4), a = clamp01(u - 4) * kPi / 2;
            auto floor = [&](const QString& id, double x, double fz) {
                s.add(O(id, "plane", {{"texture", "checker"}, {"checks", 2}, {"color", "#505060"}, {"color2", "#707080"}, {"x", x}, {"y", -0.5}, {"z", fz}, {"scale", 1}}));
            };
            for (int k = -1; k <= 4; ++k) { // (down -z; the right side open at the end)
                s.add(card(N("l", k + 1), 0, 1, 1, M({{"x", -0.5}, {"z", -k}, {"ry", 90}, {"unlit", true}})));
                if (k < 4)
                    s.add(card(N("r", k + 1), 0, 1, 1, M({{"x", 0.5}, {"z", -k}, {"ry", -90}, {"unlit", true}})));
                floor(N("f", k + 1), 0, -k);
            }
            s.add(card(S("end"), 0, 1, 1, M({{"z", -4.5}, {"unlit", true}})));
            for (int k = 1; k <= 5; ++k) { // (then along +x)
                s.add(card(N("sf", k), 0, 1, 1, M({{"x", k}, {"z", -4.5}, {"unlit", true}})));
                s.add(card(N("sb", k), 0, 1, 1, M({{"x", k}, {"z", -3.5}, {"ry", 180}, {"unlit", true}})));
                floor(N("sfl", k), k, -4);
            }
            s.camera = M({{"x", 0}, {"y", 0}, {"z", z}, {"look_x", std::sin(a)}, {"look_y", 0}, {"look_z", z - std::cos(a)}, {"fov", 70}});
            s.more[S("fog")] = M({{"color", "#000000"}, {"near", 1}, {"far", 4.5}});
        });
    add(list, "platforms", "3D Platformer", "Games", "The picture as the far backdrop of a side-scrolling platform game: blocks scroll by and a little hero hops on the beat.",
        {num("speed", "Scroll", 0, 2, 0.5, 2), fx::color("hero", "Hero colour", 0xe03030)},
        [](Scene& s) {
            const double x = s.t * s.num("speed"), x0 = std::floor(x);
            s.add(card(S("backdrop"), 0, 6 * s.A, 6, M({{"x", x * 0.85}, {"y", 0.8}, {"z", -6}, {"unlit", true}})));
            for (int k = -3; k <= 5; ++k) {
                const double bx = x0 + k, h = int(std::floor(bx)) % 3 == 0 ? 0.3 : 0;
                s.add(O(N("ground", k + 3), "cube", {{"texture", "checker"}, {"checks", 2}, {"color", "#8a5a2a"}, {"color2", "#a8703a"}, {"x", bx}, {"y", -0.75}, {"sx", 1}, {"sy", 0.3}, {"sz", 0.5}}));
                if (rnd(int(bx) + 500, 1) < 0.5)
                    s.add(O(N("block", k + 3), "cube", {{"color", "#e0a030"}, {"x", bx}, {"y", 0.1 + h}, {"sx", 0.22}, {"sy", 0.22}, {"sz", 0.22}}));
                if (rnd(int(bx) + 500, 2) < 0.6)
                    s.add(O(N("coin", k + 3), "cylinder", {{"color", "#ffd030"}, {"x", bx + 0.5}, {"y", -0.2}, {"rx", 90}, {"rz", 120 * s.t}, {"sx", 0.1}, {"sy", 0.02}, {"sz", 0.1}, {"segments", 8}}));
            }
            const double hop = 0.35 * 4 * frac(s.t) * (1 - frac(s.t));
            s.add(O(S("hero"), "cube", {{"color", s.color("hero")}, {"x", x}, {"y", -0.48 + hop}, {"sx", 0.14}, {"sy", 0.22}, {"sz", 0.14}}));
            s.add(O(S("hero_head"), "cube", {{"color", "#f0c090"}, {"x", x + 0.02}, {"y", -0.29 + hop}, {"sx", 0.12}, {"sy", 0.12}, {"sz", 0.12}}));
            s.camera = looking(x + 0.3, 0, 2.2, x + 0.3, 0, 0);
        });
    add(list, "bowling", "3D Bowling", "Games", "The picture above the end of a bowling lane; a ball rolls down and knocks the pins flying every few beats.", {everyParam(4)},
        [](Scene& s) {
            const double u = frac(s.t / s.num("every")), roll = clamp01(u / 0.5), knock = clamp01((u - 0.5) / 0.3);
            s.add(card(S("screen"), 0, 2.4 * s.A, 2.4, M({{"y", 1.0}, {"z", -6.4}, {"unlit", true}})));
            s.add(O(S("lane"), "plane", {{"texture", "checker"}, {"checks", 12}, {"color", "#c89058"}, {"color2", "#d8a068"}, {"floor", true}, {"y", -0.5}, {"z", -3}, {"sx", 1.1}, {"sz", 7}}));
            s.add(O(S("ball"), "sphere", {{"color", "#2040a0"}, {"segments", 10}, {"x", 0.1 * std::sin(roll * 3)}, {"y", -0.39}, {"z", 0.3 - 5.6 * roll}, {"rx", -900 * roll}, {"scale", 0.22}}));
            static const int row[10] = {0, 1, 1, 2, 2, 2, 3, 3, 3, 3};
            static const double col[10] = {0, -0.5, 0.5, -1, 0, 1, -1.5, -0.5, 0.5, 1.5};
            for (int k = 0; k < 10; ++k) {
                const double fly = knock * (0.5 + rnd(k, int(s.t / s.num("every"))));
                s.add(O(N("pin", k), "cylinder", {{"color", "#f4f4f4"}, {"x", col[k] * 0.12 + fly * (rnd(k, 3) - 0.5) * 1.2}, {"y", -0.36 + fly * 0.6 * (1 - knock)}, {"z", -5.3 - row[k] * 0.12 - fly * 0.5},
                                                  {"rx", -120 * fly}, {"rz", 200 * fly * (rnd(k, 4) - 0.5)}, {"sx", 0.06}, {"sy", 0.28}, {"sz", 0.06}, {"segments", 6}}));
            }
            s.camera = looking(0, -0.1, 1.2, 0, -0.1, -4);
        });
    add(list, "select_screen", "3D Character Select", "Games", "Copies of the picture stand round a turning podium; the next one comes to the front on the beat.",
        {everyParam(2), num("snap", "Turn over", 0.05, 1, 0.4, 2), fx::color("podium", "Podium colour", 0x4060c0)},
        [](Scene& s) {
            const double R = 0.9, turn = std::max(0.0, landed(s.t / s.num("every"), s.num("snap"))) * 72;
            s.add(O(S("podium"), "cylinder", {{"color", s.color("podium")}, {"segments", 16}, {"y", -0.55}, {"z", -R}, {"ry", turn}, {"sx", 2.4 * R}, {"sy", 0.1}, {"sz", 2.4 * R}}));
            s.add(O(S("back"), "plane", {{"texture", "checker"}, {"checks", 20}, {"color", "#101830"}, {"color2", "#182440"}, {"floor", true}, {"rx", 90}, {"z", -3}, {"scale", 12}}));
            for (int k = 0; k < 5; ++k) {
                const double a = (k * 72 - turn) * kPi / 180, w = 0.42 * s.A, h = 0.42;
                s.add(card(N("pick", k), 0, w, h, M({{"x", R * std::sin(a)}, {"y", -0.5 + h / 2 + 0.02}, {"z", -R + R * std::cos(a)}, {"unlit", std::cos(a) > 0.95}})));
            }
            s.camera = looking(0, 0.15, kNear + 0.35, 0, -0.25, -R);
        });
    add(list, "arena", "3D Arena", "Games", "The picture on a giant screen over a chequered arena ringed with pillars; the view circles.", {num("orbit", "Circle", 0, 90, 35, 0, "°")},
        [](Scene& s) {
            s.add(O(S("floor"), "plane", {{"texture", "checker"}, {"checks", 14}, {"color", "#30304a"}, {"color2", "#50506a"}, {"floor", true}, {"y", -0.6}, {"scale", 10}, {"segments", 14}}));
            s.add(card(S("screen"), 0, 1.4 * s.A, 1.4, M({{"y", 0.5}, {"z", -2.5}, {"unlit", true}})));
            for (int k = 0; k < 10; ++k) {
                const double a = 2 * kPi * k / 10;
                s.add(O(N("pillar", k), "cylinder", {{"color", "#9a8a70"}, {"x", 3.2 * std::sin(a)}, {"y", 0.3}, {"z", 3.2 * std::cos(a) - 0.5}, {"sx", 0.3}, {"sy", 1.8}, {"sz", 0.3}, {"segments", 8}}));
                s.add(O(N("flame", k), "cone", {{"color", "#ff9020"}, {"unlit", true}, {"x", 3.2 * std::sin(a)}, {"y", 1.32 + 0.04 * std::sin(s.t * 9 + k)}, {"z", 3.2 * std::cos(a) - 0.5}, {"sx", 0.16}, {"sy", 0.26}, {"sz", 0.16}, {"segments", 5}}));
            }
            const double a = s.num("orbit") * std::sin(kPi * s.t / 16) * kPi / 180;
            s.camera = looking(2.6 * std::sin(a), 0.4, 2.6 * std::cos(a) - 0.5, 0, 0.2, -1.5);
            s.more[S("fog")] = M({{"color", "#0a0a14"}, {"near", 3}, {"far", 9}});
        });
    add(list, "mine_cart", "3D Mine Cart", "Games", "A mine cart ride down a tunnel, rattling along the rails towards the picture at the far end.", {num("speed", "Speed", 0, 4, 1, 2)},
        [](Scene& s) {
            const double f = frac(s.t * s.num("speed") * 0.5), rattle = 0.01 * std::sin(s.t * 31);
            s.add(card(S("end"), 0, 1.0 * s.A, 1.0, M({{"z", -6.4}, {"unlit", true}})));
            for (int k = 0; k < 14; ++k) {
                const double z = 0.5 - (k - f) * 0.5;
                s.add(O(N("sleeper", k), "cube", {{"color", "#5a3a20"}, {"y", -0.55}, {"z", z}, {"sx", 0.7}, {"sy", 0.04}, {"sz", 0.1}}));
                if (k % 3 == 0) {
                    s.add(O(N("postL", k), "cube", {{"color", "#6a4a28"}, {"x", -0.85}, {"z", z}, {"sx", 0.08}, {"sy", 1.3}, {"sz", 0.08}}));
                    s.add(O(N("postR", k), "cube", {{"color", "#6a4a28"}, {"x", 0.85}, {"z", z}, {"sx", 0.08}, {"sy", 1.3}, {"sz", 0.08}}));
                    s.add(O(N("beam", k), "cube", {{"color", "#6a4a28"}, {"y", 0.62}, {"z", z}, {"sx", 1.8}, {"sy", 0.08}, {"sz", 0.08}}));
                }
            }
            for (int side = -1; side <= 1; side += 2)
                s.add(O(N("rail", side + 1), "cube", {{"color", "#8a8a90"}, {"x", side * 0.22}, {"y", -0.52}, {"z", -3}, {"sx", 0.03}, {"sy", 0.03}, {"sz", 8}}));
            s.add(O(S("rock"), "cube", {{"color", "#3a3028"}, {"z", -3}, {"sx", 2}, {"sy", 1.5}, {"sz", 9}, {"floor", true}, {"double_sided", true}}));
            s.more[S("fog")] = M({{"color", "#000000"}, {"near", 3}, {"far", 12}});
            s.camera = looking(rattle, -0.2 + rattle, 0.8, 0, -0.1, -6.4);
        });
    add(list, "star_flight", "3D Star Flight", "Games", "Flying through a field of stars towards the picture hanging in space, banking on the beat.", {num("speed", "Speed", 0, 4, 1, 2)},
        [](Scene& s) {
            s.add(card(S("planet"), 0, 1.6 * s.A, 1.6, M({{"z", -6}, {"unlit", true}})));
            for (int k = 0; k < 120; ++k) {
                const double z = -6 + 7 * frac(s.t * s.num("speed") * 0.15 + rnd(k, 1));
                s.add(O(N("star", k), "cube", {{"color", "#ffffff"}, {"unlit", true}, {"x", (rnd(k, 2) - 0.5) * 6}, {"y", (rnd(k, 3) - 0.5) * 4}, {"z", z}, {"sx", 0.015}, {"sy", 0.015}, {"sz", 0.08 * s.num("speed")}}));
            }
            s.camera = M({{"x", 0}, {"y", 0}, {"z", 1}, {"look_x", 0}, {"look_y", 0}, {"look_z", -6}, {"fov", 50}, {"roll", 12 * std::sin(kPi * s.t / 4)}});
            s.more[S("background")] = S("#000008");
        });
    add(list, "loading", "3D Loading Screen", "Games", "The picture on a cube spinning over a progress bar that fills up every few bars.", {everyParam(8), fx::color("bar", "Bar colour", 0x40d070)},
        [](Scene& s) {
            const double u = frac(s.t / s.num("every"));
            s.add(O(S("cube"), "cube", {{"texture", at(s.square())}, {"y", 0.1}, {"ry", 120 * s.t}, {"rx", 20}, {"scale", 0.42}}));
            for (int k = 0; k < 12; ++k)
                s.add(O(N("bar", k), "cube", {{"color", (k + 0.5) / 12 < u ? s.color("bar") : "#30303a"}, {"unlit", (k + 0.5) / 12 < u}, {"x", (k - 5.5) * 0.11}, {"y", -0.36}, {"sx", 0.09}, {"sy", 0.05}, {"sz", 0.04}}));
            for (int k = 0; k < 3; ++k)
                s.add(O(N("dot", k), "sphere", {{"color", "#e0e0e0"}, {"unlit", true}, {"x", 0.75 + k * 0.06}, {"y", -0.36 + 0.03 * hit(s.t * 2 - k * 0.2, 5)}, {"scale", 0.025}, {"segments", 6}}));
        });
    add(list, "pinball", "3D Pinball Table", "Games", "The picture is the playfield of a tilted pinball table: the ball races about and the flippers flick on the beat.", {fx::color("rails", "Rail colour", 0xc0c0c8)},
        [](Scene& s) {
            const double fw = 1.44, fh = fw / s.A;
            s.add(empty(S("table"), M({{"rx", -55}})));
            s.add(O(S("field"), "plane", {{"parent", "table"}, {"texture", "@0"}, {"rx", 90}, {"sx", fw}, {"sz", fh}}));
            for (int side = -1; side <= 1; side += 2) {
                s.add(O(N("rail", side + 1), "cube", {{"parent", "table"}, {"color", s.color("rails")}, {"x", side * fw / 2}, {"z", 0.03}, {"sx", 0.03}, {"sy", fh}, {"sz", 0.06}}));
                const double flick = hit(s.t + (side > 0 ? 0.5 : 0), 6);
                s.add(empty(N("flip", side + 1), M({{"parent", "table"}, {"x", side * fw * 0.2}, {"y", -fh * 0.38}, {"z", 0.03}, {"rz", side * (-25 + 50 * flick)}})));
                s.add(O(N("flipper", side + 1), "cube", {{"parent", N("flip", side + 1)}, {"color", "#e03030"}, {"x", -side * fw * 0.09}, {"sx", fw * 0.18}, {"sy", 0.03}, {"sz", 0.04}}));
            }
            for (int k = 0; k < 3; ++k)
                s.add(O(N("bumper", k), "cylinder", {{"parent", "table"}, {"color", hue(120 * k, 200, 255)}, {"unlit", int(std::floor(s.t)) % 3 == k}, {"x", (k - 1) * fw * 0.22}, {"y", fh * 0.15 + (k == 1) * fh * 0.12},
                                                     {"z", 0.03}, {"rx", 90}, {"sx", 0.09}, {"sy", 0.06}, {"sz", 0.09}, {"segments", 10}}));
            const double bx = std::sin(s.t * 2.3) * 0.38 * fw, by = std::sin(s.t * 1.7 + 1) * 0.38 * fh;
            s.add(O(S("ball"), "sphere", {{"parent", "table"}, {"color", "#e8e8f0"}, {"chrome", true}, {"x", bx}, {"y", by}, {"z", 0.035}, {"scale", 0.05}, {"segments", 8}}));
            s.camera = looking(0, 0.05, kNear * 1.1, 0, -0.08, 0);
        });
    add(list, "race_screen", "3D Race Track", "Games", "The picture on a big screen beside a race track as little cars race round past the view.", {num("cars", "Cars", 1, 10, 6, 0), num("speed", "Speed", 0, 3, 1, 2)},
        [](Scene& s) {
            s.add(O(S("grass"), "plane", {{"color", "#3a8a3a"}, {"floor", true}, {"y", -0.5}, {"scale", 12}}));
            s.add(O(S("track"), "cylinder", {{"color", "#38383e"}, {"segments", 16}, {"y", -0.49}, {"z", -1.4}, {"sx", 4.2}, {"sy", 0.01}, {"sz", 2.8}}));
            s.add(O(S("infield"), "cylinder", {{"color", "#3a8a3a"}, {"segments", 16}, {"y", -0.478}, {"z", -1.4}, {"sx", 2.9}, {"sy", 0.012}, {"sz", 1.5}}));
            s.add(O(S("stand"), "cube", {{"color", "#505058"}, {"y", 0.3}, {"z", -1.4}, {"sx", 1.2 * s.A + 0.1}, {"sy", 1.3}, {"sz", 0.1}}));
            s.add(card(S("screen"), 0, 1.2 * s.A, 1.2, M({{"y", 0.35}, {"z", -1.34}, {"unlit", true}})));
            for (int k = 0; k < int(s.num("cars")); ++k) {
                const double a = s.t * s.num("speed") * 0.6 + k * 2 * kPi / s.num("cars") + 0.2 * std::sin(k * 7.1), lane = 1.0 + 0.08 * (k % 3);
                const double x = 1.75 * lane * std::sin(a), z = -1.4 + 1.08 * lane * std::cos(a);
                const QString id = N("car", k), c = hue(360.0 * k / s.num("cars"), 220, 240);
                s.add(empty(id, M({{"x", x}, {"y", -0.45}, {"z", z}, {"ry", a * 180 / kPi + 90}})));
                s.add(O(id + S("_b"), "cube", {{"parent", id}, {"color", c}, {"sx", 0.22}, {"sy", 0.06}, {"sz", 0.11}}));
                s.add(O(id + S("_c"), "cube", {{"parent", id}, {"color", "#202028"}, {"x", -0.02}, {"y", 0.05}, {"sx", 0.09}, {"sy", 0.05}, {"sz", 0.09}}));
            }
            s.camera = looking(0, 0.15, 1.6, 0, -0.1, -1.4);
        });
}


// ---- Wild 3D effects: Trippy, Chaos, Worlds, Shatter and Arcade ------------------------------------------------------

// A box from a to b (`thick` across): a rod, a beam, a laser, a chain.
QJsonObject rod(const QString& id, QVector3D a, QVector3D b, double thick, KV kv = {})
{
    QJsonObject o = O(id, "cube", kv);
    const QVector3D m = (a + b) / 2, d = b - a;
    o[S("x")] = m.x();
    o[S("y")] = m.y();
    o[S("z")] = m.z();
    o[S("ry")] = std::atan2(d.x(), d.z()) * 180 / kPi;
    o[S("rx")] = std::atan2(-d.y(), std::hypot(d.x(), d.z())) * 180 / kPi;
    o[S("sx")] = thick;
    o[S("sy")] = thick;
    o[S("sz")] = std::max(0.001f, d.length());
    return o;
}
// The frame on a card whose place and turns (`place`, with rz turning it in its own plane) are on an empty it hangs from.
void spunCard(Scene& s, const QString& id, int picture, double w, double h, QJsonObject place)
{
    QJsonObject look;
    for (const char* k : {"opacity", "color", "unlit", "double_sided"})
        if (place.contains(S(k)))
            look[S(k)] = place.take(S(k));
    s.add(empty(id + S("_at"), place));
    look[S("parent")] = id + S("_at");
    s.add(card(id, picture, w, h, look));
}
double tri(double v) { return 1 - std::abs(frac(v) * 2 - 1); } // (0, up to 1 half way, back to 0)
QJsonObject turnedAlong(double dx, double dy, double dz) // (turns that point an object's z along a direction)
{
    return M({{"ry", std::atan2(dx, dz) * 180 / kPi}, {"rx", std::atan2(-dy, std::hypot(dx, dz)) * 180 / kPi}});
}
// A tunnel of `sides`-sided rings along -z, each wall the picture; `move` (0..1) brings the rings a step nearer.
void tunnel(Scene& s, int sides, double R, double gap, int rings, double move, const std::function<void(int n, QJsonObject& ring, QJsonObject& wall)>& look)
{
    const double w = 2 * R * std::tan(kPi / sides) * 1.02;
    for (int k = 0; k < rings; ++k) {
        const int n = k - int(std::floor(move)); // (the ring's own number, the same as it moves along)
        QJsonObject ring = M({{"z", 1.0 - (k + 1 - frac(move)) * gap}});
        QJsonObject wall = M({{"texture", "@0"}, {"unlit", true}, {"double_sided", true}, {"y", -R}, {"sx", w}, {"sz", gap * 1.02}});
        look(n, ring, wall);
        const QString id = N("ring", k);
        s.add(empty(id, ring));
        for (int j = 0; j < sides; ++j) {
            const QString side = id + S("_") + QString::number(j);
            s.add(empty(side, M({{"parent", id}, {"rz", 360.0 * j / sides}})));
            QJsonObject p = wall;
            p[S("parent")] = side;
            p[S("id")] = side + S("w");
            p[S("shape")] = S("plane");
            s.add(p);
        }
    }
}

void addTrippy(std::vector<EffectDef>& list)
{
    add(list, "kaleido_tunnel", "3D Kaleidoscope Tunnel", "Trippy", "You fly down a six-sided tunnel lined with the picture, each ring turned a little further than the last.",
        {num("speed", "Speed", 0, 4, 1, 2, " rings a beat"), num("twist", "Twist", -60, 60, 15, 0, "° a ring")},
        [](Scene& s) {
            const double twist = s.num("twist");
            tunnel(s, 6, 0.6, 0.55, 14, s.t * s.num("speed"), [&](int n, QJsonObject& ring, QJsonObject& wall) {
                ring[S("rz")] = n * twist + 20 * s.t;
                wall[S("color")] = hue(n * 40.0, 70);
            });
        });
    add(list, "droste", "3D Droste Zoom", "Trippy", "The picture holds a smaller copy of itself, which holds another: the view zooms in for ever, turning.",
        {everyParam(4), num("turn", "Turn", -90, 90, 20, 0, "° a copy"), num("shrink", "Each copy", 0.3, 0.85, 0.62, 2)},
        [](Scene& s) {
            const double u = frac(s.t / s.num("every")), f = s.num("shrink"), turn = s.num("turn");
            for (int k = 0; k < 12; ++k) {
                const double z = std::pow(f, k - u), z0 = 0.003 * k;
                s.add(O(N("frame", k), "cube", {{"color", k % 2 ? "#f4f0e8" : "#202024"}, {"unlit", true}, {"z", z0 - 0.0015}, {"rz", turn * (k - u)},
                                                {"sx", s.A * z * 1.07}, {"sy", z * 1.07}, {"sz", 0.001}}));
                spunCard(s, N("copy", k), 0, s.A * z, z, M({{"z", z0}, {"rz", turn * (k - u)}, {"unlit", true}}));
            }
        });
    add(list, "hypno_spiral", "3D Hypno Spiral", "Trippy", "Copies of the picture stream out along a turning spiral, growing as they go.",
        {num("speed", "Speed", 0, 4, 0.5, 2), turnParam(90), num("copies", "Copies", 8, 96, 48, 0)},
        [](Scene& s) {
            const int n = int(std::lround(s.num("copies")));
            for (int i = 0; i < n; ++i) {
                const double q = (i + frac(s.t * s.num("speed"))) / n, a = 6 * kPi * q + s.num("turn") * s.t / 4 * kPi / 180, z = 0.04 + 0.3 * q;
                spunCard(s, N("copy", i), 0, s.A * z, z, M({{"x", 1.1 * q * std::cos(a)}, {"y", 1.1 * q * std::sin(a) * 0.62}, {"z", -0.3 + 0.001 * i}, {"rz", a * 180 / kPi + 90}}));
            }
        });
    add(list, "chrome_ball", "3D Chrome Ball", "Trippy", "A mirror ball of chrome reflects the picture, swelling on the beat over a polished floor.",
        {num("pulse", "Pulse", 0, 0.5, 0.15, 2), sizeParam(0.55)},
        [](Scene& s) {
            const double z = s.num("size") * (1 + s.num("pulse") * hit(s.t, 5));
            s.add(card(S("back"), 0, s.A * 2.4, 2.4, M({{"z", -2.2}, {"y", 0.3}, {"unlit", true}, {"color", "#707070"}})));
            s.add(O(S("floor"), "plane", {{"color", "#18181c"}, {"floor", true}, {"mirror", 0.55}, {"y", -0.45}, {"scale", 8}}));
            s.add(O(S("ball"), "sphere", {{"texture", "@0"}, {"chrome", true}, {"segments", 16}, {"y", -0.45 + z / 2 + 0.05 * hit(s.t, 3)}, {"ry", 30 * s.t}, {"scale", z}}));
            s.camera = looking(0, 0.05, kNear, 0, -0.1, 0);
        });
    add(list, "melt", "3D Melt", "Trippy", "The picture melts: its strips sag and drip down, then it snaps back whole.",
        {everyParam(4), num("strips", "Strips", 4, 48, 20, 0), num("drip", "Drip", 0, 2, 0.8, 2)},
        [](Scene& s) {
            const int n = int(std::lround(s.num("strips")));
            const double u = frac(s.t / s.num("every")), w = s.A / n;
            for (int i = 0; i < n; ++i) {
                const double d = s.num("drip") * (0.3 + 0.7 * rnd(i, 1)) * u * u, wob = 6 * std::sin(s.t * 3 + i) * u;
                s.add(card(N("strip", i), s.part(double(i) / n, 0, 1.0 / n, 1), w * 1.01, 1 + d, M({{"x", -s.A / 2 + (i + 0.5) * w}, {"y", -d / 2 - d * 0.3}, {"z", 0.02 * wob}})));
            }
        });
    add(list, "wormhole", "3D Wormhole", "Trippy", "You ride a bending eight-sided tube lined with the picture, its rings shifting colour.",
        {num("speed", "Speed", 0, 4, 1.5, 2), num("bend", "Bend", 0, 1, 0.5, 2)},
        [](Scene& s) {
            const double bend = s.num("bend");
            tunnel(s, 8, 0.55, 0.45, 16, s.t * s.num("speed"), [&](int n, QJsonObject& ring, QJsonObject& wall) {
                const double z = ring.value(S("z")).toDouble(), far = std::max(0.0, 1.0 - z);
                ring[S("x")] = bend * 0.12 * far * std::sin(n * 0.45 + s.t * 0.5);
                ring[S("y")] = bend * 0.1 * far * std::cos(n * 0.35 + s.t * 0.4);
                ring[S("rz")] = 8.0 * n;
                wall[S("color")] = hue(n * 25.0 + s.t * 30, 120);
            });
        });
    add(list, "fractal_cubes", "3D Fractal Cubes", "Trippy", "A cube of the picture with smaller cubes at its corners, and smaller ones at theirs, breathing on the beat.",
        {turnParam(45), sizeParam(0.32)},
        [](Scene& s) {
            const double z = s.num("size"), b1 = 1 + 0.35 * hit(s.t, 4), b2 = 1 + 0.35 * hit(s.t + 0.5, 4);
            const int pic = s.square();
            s.add(empty(S("f0"), M({{"ry", s.num("turn") * s.t / 4}, {"rx", 25}})));
            s.add(O(S("c"), "cube", {{"parent", "f0"}, {"texture", at(pic)}, {"scale", z}}));
            for (int i = 0; i < 8; ++i) {
                const double x = i & 1 ? 1 : -1, y = i & 2 ? 1 : -1, w = i & 4 ? 1 : -1, d = z * 0.75 * b1;
                const QString id = N("f1_", i);
                s.add(empty(id, M({{"parent", "f0"}, {"x", x * d}, {"y", y * d}, {"z", w * d}, {"ry", -90 * s.t}})));
                s.add(O(id + S("c"), "cube", {{"parent", id}, {"texture", at(pic)}, {"scale", z / 2}}));
                for (int j = 0; j < 8; ++j) {
                    const double e = z * 0.375 * b2;
                    s.add(O(id + S("_") + QString::number(j), "cube", {{"parent", id}, {"texture", at(pic)}, {"x", (j & 1 ? 1 : -1) * e}, {"y", (j & 2 ? 1 : -1) * e},
                                                                       {"z", (j & 4 ? 1 : -1) * e}, {"scale", z / 4}}));
                }
            }
        });
    add(list, "lava_lamp", "3D Lava Lamp", "Trippy", "Blobs of the picture rise and sink slowly in a glowing lava lamp.", {num("blobs", "Blobs", 1, 12, 7, 0), fx::color("glow", "Glow", 0xff7020)},
        [](Scene& s) {
            s.add(O(S("glass"), "cylinder", {{"color", s.color("glow")}, {"opacity", 0.22}, {"segments", 16}, {"unlit", true}, {"sx", 0.62}, {"sy", 1.1}, {"sz", 0.62}}));
            s.add(O(S("base"), "cone", {{"color", "#9090a0"}, {"segments", 16}, {"y", -0.68}, {"rz", 180}, {"sx", 0.75}, {"sy", 0.3}, {"sz", 0.75}}));
            s.add(O(S("cap"), "cone", {{"color", "#9090a0"}, {"segments", 16}, {"y", 0.62}, {"sx", 0.5}, {"sy", 0.16}, {"sz", 0.5}}));
            s.add(O(S("lamp"), "light", {{"color", s.color("glow")}, {"range", 3}, {"y", -0.4}, {"z", 0.6}}));
            for (int k = 0; k < int(s.num("blobs")); ++k) {
                const double ph = s.t * (0.08 + 0.05 * rnd(k, 1)) + rnd(k, 2), y = -0.42 + 0.84 * tri(ph), r = 0.09 + 0.08 * rnd(k, 3);
                s.add(O(N("blob", k), "sphere", {{"texture", "@0"}, {"segments", 10}, {"x", 0.14 * std::sin(ph * 7 + k)}, {"y", y}, {"z", 0.12 * std::cos(ph * 5 + k)},
                                                 {"sx", r * (1 + 0.2 * std::sin(s.t + k))}, {"sy", r * (1.3 + 0.3 * std::cos(s.t * 0.7 + k))}, {"sz", r}, {"ry", 40 * s.t}}));
            }
            s.more[S("light")] = M({{"x", 0}, {"y", -0.3}, {"z", -1}, {"ambient", 0.35}});
        });
    add(list, "helix", "3D Double Helix", "Trippy", "Copies of the picture climb two twisting strands joined by glowing rungs, like DNA.",
        {turnParam(90), num("copies", "Copies", 6, 40, 24, 0)},
        [](Scene& s) {
            const int n = int(std::lround(s.num("copies")));
            for (int i = 0; i < n; ++i) {
                const double a = i * 0.55 + s.num("turn") * s.t / 4 * kPi / 180, y = -0.85 + 1.7 * i / std::max(1, n - 1);
                QVector3D p[2];
                for (int k = 0; k < 2; ++k) {
                    const double b = a + k * kPi;
                    p[k] = QVector3D(float(0.42 * std::cos(b)), float(y), float(0.42 * std::sin(b)));
                    s.add(O(N(k ? "b" : "a", i), "sprite", {{"texture", "@0"}, {"x", p[k].x()}, {"y", p[k].y()}, {"z", p[k].z()}, {"sx", 0.11 * s.A}, {"sy", 0.11}}));
                }
                s.add(rod(N("rung", i), p[0], p[1], 0.015, {{"color", hue(i * 15.0 + s.t * 40)}, {"unlit", true}}));
            }
        });
    add(list, "hypercube", "3D Hypercube", "Trippy", "A four-dimensional cube turning through itself: its corners are the picture, its edges glow.",
        {num("speed", "Speed", 0, 2, 0.4, 2), sizeParam(0.5)},
        [](Scene& s) {
            const double a = s.t * s.num("speed") * kPi / 4, b = s.t * 0.15, z = s.num("size");
            const int pic = s.square();
            QVector3D v[16];
            for (int i = 0; i < 16; ++i) {
                double x = i & 1 ? 1 : -1, y = i & 2 ? 1 : -1, zz = i & 4 ? 1 : -1, w = i & 8 ? 1 : -1;
                const double x2 = x * std::cos(a) - w * std::sin(a), w2 = x * std::sin(a) + w * std::cos(a); // (turned in x-w)
                const double y2 = y * std::cos(b) - zz * std::sin(b), z2 = y * std::sin(b) + zz * std::cos(b);
                const double f = z / (2.6 - w2);
                v[i] = QVector3D(float(x2 * f), float(y2 * f), float(z2 * f));
                s.add(O(N("corner", i), "cube", {{"texture", at(pic)}, {"x", v[i].x()}, {"y", v[i].y()}, {"z", v[i].z()}, {"rx", 30 * s.t}, {"ry", 45 * s.t}, {"scale", 0.1 * f / z * 2}}));
            }
            int e = 0;
            for (int i = 0; i < 16; ++i)
                for (int bit = 1; bit < 16; bit <<= 1)
                    if (!(i & bit))
                        s.add(rod(N("edge", e++), v[i], v[i | bit], 0.012, {{"color", hue(bit * 70.0 + s.t * 20)}, {"unlit", true}}));
        });
    add(list, "ghost_trail", "3D Ghost Trail", "Trippy", "The picture loops round in 3D trailing fading ghosts of itself.", {num("ghosts", "Ghosts", 1, 12, 7, 0), sizeParam(0.5)},
        [](Scene& s) {
            const double z = s.num("size");
            auto at3 = [&](double t) { return M({{"x", 0.55 * std::sin(t * 0.8)}, {"y", 0.28 * std::sin(t * 1.3)}, {"z", -0.3 + 0.4 * std::cos(t * 0.8)}, {"ry", 35 * std::cos(t * 0.8)}, {"rz", 12 * std::sin(t)}}); };
            const int n = int(s.num("ghosts"));
            for (int k = n; k >= 0; --k) {
                QJsonObject o = at3(s.t - 0.12 * k);
                if (k)
                    o[S("opacity")] = 0.55 * std::pow(0.72, k);
                spunCard(s, N("ghost", k), 0, s.A * z, z, o);
            }
        });
    add(list, "gravity_well", "3D Gravity Well", "Trippy", "The picture is a rubber sheet: a well pulls its middle down on every beat and lets it spring back.",
        {num("depth", "Depth", 0, 1.5, 0.6, 2), num("columns", "Columns", 4, 32, 24, 0), num("rows", "Rows", 3, 18, 14, 0)},
        [](Scene& s) {
            const int cols = gridCols(s, 32), rows = gridRows(s, cols, 600);
            const double d = s.num("depth") * (0.4 + 0.6 * hit(s.t, 3)), cx = 0.4 * std::sin(s.t * 0.3), cy = 0.2 * std::cos(s.t * 0.4);
            pieces(s, cols, rows, "plane", 0, [&](int, int, int, double x0, double y0) {
                const double r2 = ((x0 - cx) * (x0 - cx) + (y0 - cy) * (y0 - cy)) / 0.12;
                return M({{"x", x0}, {"y", y0}, {"z", -d * std::exp(-r2)}});
            });
            s.camera = looking(0, -0.55, kNear * 0.9, 0, 0, -0.2);
        });
    add(list, "synthwave", "3D Synthwave", "Trippy", "A neon grid rolls towards you under purple mountains, the picture as a striped sun on the horizon.",
        {num("speed", "Speed", 0, 4, 1, 2), fx::color("grid", "Grid colour", 0xff2bd6)},
        [](Scene& s) {
            s.more[S("sky")] = M({{"top", "#0b0420"}, {"horizon", "#7a1e6e"}});
            const QString g = s.color("grid");
            s.add(O(S("ground"), "plane", {{"color", "#0b0418"}, {"floor", true}, {"unlit", true}, {"y", -0.5}, {"z", -6}, {"sx", 30}, {"sz", 16}}));
            for (int k = 0; k < 15; ++k)
                s.add(rod(N("long", k), QVector3D(float((k - 7) * 0.6), -0.49f, 1.5f), QVector3D(float((k - 7) * 0.6), -0.49f, -13.f), 0.02, {{"color", g}, {"unlit", true}}));
            for (int k = 0; k < 18; ++k) {
                const float z = float(1.5 - (k + frac(s.t * s.num("speed"))) * 0.8);
                s.add(rod(N("across", k), QVector3D(-5, -0.49f, z), QVector3D(5, -0.49f, z), 0.02, {{"color", g}, {"unlit", true}}));
            }
            const int sun = s.square();
            s.add(card(S("sun"), sun, 3.2, 3.2, M({{"y", 0.5}, {"z", -13.5}, {"unlit", true}})));
            for (int k = 0; k < 6; ++k)
                s.add(O(N("band", k), "cube", {{"color", "#7a1e6e"}, {"unlit", true}, {"y", 0.35 - k * 0.27}, {"z", -13.4}, {"sx", 3.3}, {"sy", 0.04 + 0.025 * k}, {"sz", 0.01}}));
            for (int k = 0; k < 12; ++k)
                s.add(O(N("hill", k), "pyramid", {{"color", "#2a0b4a"}, {"flat", true}, {"x", (k - 5.5) * 1.3 + 0.4 * rnd(k, 1)}, {"y", -0.5 + 0.5 * (0.6 + rnd(k, 2))}, {"z", -11 - rnd(k, 3)},
                                                  {"sx", 1.6}, {"sy", 1.0 + 1.2 * rnd(k, 2)}, {"sz", 1.2}}));
            s.camera = looking(0, -0.25, 1.4, 0, -0.1, -5);
        });
    add(list, "mobius", "3D Möbius Strip", "Trippy", "The picture runs round a twisted loop with only one side, turning slowly.", {turnParam(30), sizeParam(0.55)},
        [](Scene& s) {
            const int n = 48;
            const double R = s.num("size"), seg = 2 * kPi * R / n * 1.12;
            s.add(empty(S("band"), M({{"rx", 38}, {"ry", s.num("turn") * s.t / 4}, {"rz", 10 * std::sin(s.t / 4)}})));
            for (int i = 0; i < n; ++i) {
                const double u = 2 * kPi * i / n;
                const QString id = N("seg", i);
                s.add(empty(id, M({{"parent", "band"}, {"ry", -u * 180 / kPi}})));
                s.add(empty(id + S("t"), M({{"parent", id}, {"x", R}, {"rz", u * 90 / kPi}})));
                s.add(O(id + S("p"), "plane", {{"parent", id + S("t")}, {"texture", at(s.part(double(i) / n, 0, 1.0 / n, 1))}, {"double_sided", true}, {"ry", 90}, {"sx", seg}, {"sz", R * 0.6}}));
            }
        });
    add(list, "donut", "3D Donut", "Trippy", "The picture wrapped all the way round a turning ring doughnut.", {turnParam(60), sizeParam(0.42)},
        [](Scene& s) {
            const int n = 24, m = 10;
            const double R = s.num("size"), r = R * 0.42;
            s.add(empty(S("torus"), M({{"rx", 58 + 15 * std::sin(s.t / 3)}, {"rz", 10}})));
            for (int i = 0; i < n; ++i) {
                const double u = 360.0 * i / n + s.num("turn") * s.t / 4;
                const QString id = N("u", i);
                s.add(empty(id, M({{"parent", "torus"}, {"ry", u}})));
                for (int j = 0; j < m; ++j) {
                    const QString jd = id + S("_") + QString::number(j);
                    s.add(empty(jd, M({{"parent", id}, {"x", R}, {"rz", 360.0 * j / m}})));
                    s.add(card(jd + S("c"), s.part(double(i) / n, double(j) / m, 1.0 / n, 1.0 / m), 2 * kPi * (R + r) / n * 1.05, 2 * kPi * r / m * 1.08,
                               M({{"parent", jd}, {"x", r}, {"ry", 90}})));
                }
            }
        });
    add(list, "endless_stairs", "3D Endless Stairs", "Trippy", "Steps of the picture wind down a spiral well for ever, the view looking down as they turn.",
        {num("speed", "Speed", 0, 4, 1, 2), num("steps", "Steps", 10, 60, 40, 0)},
        [](Scene& s) {
            const int n = int(std::lround(s.num("steps")));
            for (int k = 0; k < n; ++k) {
                const double q = k - frac(s.t * s.num("speed")), a = 24 * q * kPi / 180;
                s.add(O(N("step", k), "cube", {{"texture", "@0"}, {"x", 0.5 * std::cos(a)}, {"y", -0.12 * q}, {"z", 0.5 * std::sin(a)}, {"ry", -24 * q},
                                               {"sx", 0.5}, {"sy", 0.08}, {"sz", 0.28}}));
            }
            s.more[S("fog")] = M({{"color", "#000000"}, {"near", 1.5}, {"far", 5}});
            s.camera = looking(0.05, 1.0, 0.7, 0, -2, 0, 60);
        });
    add(list, "eyeballs", "3D Eyeballs", "Trippy", "Two big eyeballs with the picture as their irises dart about, looking somewhere new on every beat.",
        {num("snap", "Look", 0.05, 1, 0.25, 2), sizeParam(0.55)},
        [](Scene& s) {
            const double z = s.num("size"), b = std::floor(s.t), u = easeInOut(clamp01(frac(s.t) / s.num("snap")));
            const double ry = 35 * ((rnd(int(b), 1) - 0.5) * u + (rnd(int(b) - 1, 1) - 0.5) * (1 - u)), rx = 25 * ((rnd(int(b), 2) - 0.5) * u + (rnd(int(b) - 1, 2) - 0.5) * (1 - u));
            const int pic = s.square();
            for (int k = 0; k < 2; ++k) {
                const QString id = N("eye", k);
                s.add(empty(id, M({{"x", (k ? 0.5 : -0.5) * z * 1.6}, {"ry", ry}, {"rx", rx}})));
                s.add(O(id + S("w"), "sphere", {{"parent", id}, {"color", "#f4f0ea"}, {"segments", 16}, {"scale", z}}));
                s.add(O(id + S("i"), "sphere", {{"parent", id}, {"texture", at(pic)}, {"segments", 16}, {"z", z * 0.42}, {"ry", -90}, {"sx", z * 0.16}, {"sy", z * 0.55}, {"sz", z * 0.55}}));
                s.add(O(id + S("p"), "sphere", {{"parent", id}, {"color", "#050505"}, {"segments", 10}, {"z", z * 0.5}, {"sx", z * 0.18 * (1 + 0.4 * hit(s.t, 4))}, {"sy", z * 0.18 * (1 + 0.4 * hit(s.t, 4))}, {"sz", z * 0.04}}));
            }
        });
    add(list, "atom", "3D Atom", "Trippy", "The picture is the nucleus of an atom: copies of it whizz round on three tilted orbits.", {num("speed", "Speed", 0, 4, 1, 2), sizeParam(0.35)},
        [](Scene& s) {
            const double z = s.num("size");
            s.add(O(S("core"), "sphere", {{"texture", "@0"}, {"segments", 14}, {"ry", 40 * s.t}, {"scale", z * (1 + 0.15 * hit(s.t, 5))}}));
            for (int o = 0; o < 3; ++o) {
                const QString id = N("orbit", o);
                s.add(empty(id, M({{"rx", 70}, {"ry", o * 60.0}, {"rz", 0}})));
                for (int k = 0; k < 24; ++k) {
                    const double a = 2 * kPi * k / 24;
                    s.add(O(id + S("d") + QString::number(k), "cube", {{"parent", id}, {"color", hue(o * 120.0)}, {"unlit", true}, {"x", 0.75 * std::cos(a)}, {"y", 0.75 * std::sin(a)}, {"scale", 0.012}}));
                }
                for (int k = 0; k < 3; ++k) {
                    const double a = 2 * kPi * k / 3 + s.t * s.num("speed") * (1 + 0.3 * o);
                    s.add(O(id + S("e") + QString::number(k), "sprite", {{"parent", id}, {"texture", "@0"}, {"x", 0.75 * std::cos(a)}, {"y", 0.75 * std::sin(a)}, {"sx", 0.14 * s.A}, {"sy", 0.14}}));
                }
            }
        });
    add(list, "zoetrope", "3D Zoetrope", "Trippy", "The picture round the inside of a spinning drum, glimpsed through its slits like an old moving-picture toy.",
        {num("speed", "Spin", 0, 4, 1, 2, " turns a bar"), num("slits", "Slits", 6, 24, 12, 0)},
        [](Scene& s) {
            const int n = int(std::lround(s.num("slits")));
            const double R = 0.6, w = 2 * kPi * R / n;
            s.add(empty(S("drum"), M({{"y", -0.05}, {"ry", 360 * s.num("speed") * s.t / 4}})));
            for (int k = 0; k < n; ++k) {
                const double a = 360.0 * k / n;
                const QString id = N("bay", k);
                s.add(empty(id, M({{"parent", "drum"}, {"ry", a}})));
                s.add(card(id + S("p"), 0, w * 0.95, w * 0.95 / s.A * 1.6, M({{"parent", id}, {"z", R * 0.92}})));
                s.add(O(id + S("s"), "cube", {{"parent", id}, {"color", "#1a1a1a"}, {"x", w * 0.5}, {"z", R}, {"ry", 0}, {"sx", w * 0.3}, {"sy", 0.75}, {"sz", 0.02}}));
            }
            s.add(O(S("base"), "cylinder", {{"color", "#7a2020"}, {"segments", 16}, {"y", -0.48}, {"sx", 1.35}, {"sy", 0.06}, {"sz", 1.35}}));
            s.camera = looking(0, 0.35, 1.9, 0, -0.1, 0);
        });
    add(list, "infinity_mirror", "3D Infinity Mirror", "Trippy", "The picture between two mirrors: copies of it run back for ever inside a ring of coloured lights.",
        {num("copies", "Copies", 4, 30, 18, 0), num("sway", "Sway", 0, 1, 0.4, 2)},
        [](Scene& s) {
            const int n = int(std::lround(s.num("copies")));
            for (int k = n - 1; k >= 0; --k) {
                const double z = -0.55 * k, sh = std::pow(0.88, k), g = (kNear + 0.2 - z) / (kNear + 0.2) * std::pow(1.13, k);
                const QString c = QColor::fromRgbF(float(sh), float(0.9 * sh + 0.1 * sh * sh), float(sh)).name();
                QJsonObject o = card(N("copy", k), 0, s.A * 0.5 * g, 0.5 * g, M({{"z", z}, {"unlit", true}, {"color", c}, {"double_sided", true}}));
                if (k % 2)
                    o[S("ry")] = 180; // (a mirror's copy is the other way round)
                s.add(o);
                for (int d = 0; d < 20; ++d) {
                    const double a = 2 * kPi * d / 20;
                    s.add(O(N("led", k * 20 + d), "cube", {{"color", hue(d * 18.0 + s.t * 60, 200, int(255 * sh))}, {"unlit", true}, {"x", 0.5 * g * s.A / 2 * 1.15 * std::cos(a)},
                                                           {"y", 0.5 * g * 0.62 * std::sin(a)}, {"z", z + 0.01}, {"scale", 0.025 * g}}));
                }
            }
            const double w = s.num("sway");
            s.camera = looking(0.25 * w * std::sin(s.t * kPi / 8), 0.12 * w * std::cos(s.t * kPi / 6), kNear + 0.2, 0, 0, -3);
        });
}

void addChaos(std::vector<EffectDef>& list)
{
    add(list, "tornado", "3D Tornado", "Chaos", "The picture spins in the eye of a tornado while torn-off copies of it whirl up the funnel.",
        {num("speed", "Speed", 0, 4, 1, 2), num("debris", "Debris", 0, 80, 40, 0), sizeParam(0.45)},
        [](Scene& s) {
            const double z = s.num("size");
            hung(s, S("eye"), 0, s.A * z, z, M({{"y", 0.08 * std::sin(s.t * 1.7)}, {"ry", 200 * s.t * s.num("speed")}, {"rz", 8 * std::sin(s.t * 2.3)}}));
            for (int k = 0; k < int(s.num("debris")); ++k) {
                const double h = frac(s.t * 0.12 * s.num("speed") + rnd(k, 1)), r = 0.2 + 0.75 * h, a = s.t * s.num("speed") * (3 - h) + 2 * kPi * rnd(k, 2);
                s.add(card(N("bit", k), 0, 0.12 * s.A, 0.12, M({{"x", r * std::cos(a)}, {"y", -0.7 + 1.5 * h}, {"z", -0.3 + r * std::sin(a)}, {"rx", 300 * s.t * rnd(k, 3)},
                                                                {"ry", 400 * s.t * rnd(k, 4)}, {"double_sided", true}})));
            }
            s.more[S("fog")] = M({{"color", "#3a3a44"}, {"near", 1.5}, {"far", 4}});
        });
    add(list, "ricochet", "3D Ricochet", "Chaos", "The picture bounces off the walls, floor and ceiling of a box, flipping each time it hits.",
        {num("speed", "Speed", 0, 4, 1, 2), sizeParam(0.32)},
        [](Scene& s) {
            const double z = s.num("size"), v = s.t * s.num("speed"), W = 0.75, H = 0.42, D = 0.6;
            s.add(O(S("floor"), "plane", {{"texture", "checker"}, {"checks", 8}, {"color", "#30304a"}, {"color2", "#505070"}, {"floor", true}, {"y", -H - z / 2}, {"z", -D}, {"sx", 2 * W + 2 * z}, {"sz", 2 * D + 2}}));
            s.add(O(S("back"), "cube", {{"color", "#24243a"}, {"y", 0}, {"z", -2 * D - z}, {"sx", 2 * W + 2 * z}, {"sy", 2 * H + z}, {"sz", 0.02}}));
            const double x = -W + 2 * W * tri(v * 0.37), y = -H + 2 * H * tri(v * 0.53), d = -2 * D * tri(v * 0.29);
            const int bounces = int(std::floor(v * 0.37 * 2) + std::floor(v * 0.53 * 2) + std::floor(v * 0.29 * 2));
            hung(s, S("ball"), 0, s.A * z, z, M({{"x", x}, {"y", y}, {"z", d}, {"ry", 180.0 * bounces}, {"rz", 15 * std::sin(v)}}));
            s.camera = looking(0, 0.1, 1.9, 0, 0, -D);
        });
    add(list, "slam", "3D Slam", "Chaos", "The picture drops from the sky and slams down on the beat, squashing flat as the view shakes and dust flies.",
        {everyParam(4), num("shake", "Shake", 0, 1, 0.5, 2), sizeParam(0.65)},
        [](Scene& s) {
            const double z = s.num("size"), u = frac(s.t / s.num("every")), fall = clamp01((u - 0.7) / 0.3), after = u < 0.7 ? u / 0.7 : 1;
            const double y = u >= 0.7 ? 2 * (1 - easeIn(fall)) : 0, sq = u < 0.7 ? 0.35 * std::exp(-after * 8) * std::cos(after * 30) : 0;
            s.add(O(S("ground"), "plane", {{"color", "#4a4038"}, {"floor", true}, {"y", -0.42}, {"scale", 8}}));
            s.add(card(S("picture"), 0, s.A * z * (1 + sq), z * (1 - sq), M({{"y", -0.42 + z * (1 - sq) / 2 + y}})));
            for (int k = 0; k < 16 && u < 0.7; ++k) {
                const double c = after, side = k % 2 ? 1 : -1;
                s.add(O(N("dust", k), "cube", {{"color", "#b0a090"}, {"opacity", std::max(0.0, 1 - c * 1.5)}, {"x", side * (s.A * z / 2 + c * 0.8 * rnd(k, 1))},
                                               {"y", -0.4 + c * 0.25 * rnd(k, 2)}, {"z", 0.3 * (rnd(k, 3) - 0.5)}, {"scale", 0.04 + 0.05 * c}}));
            }
            const double sh = u < 0.7 ? s.num("shake") * std::exp(-after * 6) * std::sin(after * 70) : 0;
            s.camera = looking(0.05 * sh, 0.04 * sh, kNear, 0, 0, 0);
        });
    add(list, "rotor", "3D Rotor", "Chaos", "Four copies of the picture are the blades of a rotor that spins up and lifts off.", {num("speed", "Spin", 0, 8, 2, 2, " turns a beat")},
        [](Scene& s) {
            const double lift = 0.15 * std::sin(kPi * s.t / 8);
            s.add(empty(S("rotor"), M({{"y", lift}, {"ry", 360 * s.t * s.num("speed")}, {"rz", 8 * std::sin(s.t * 0.7)}, {"rx", 6 * std::cos(s.t * 0.5)}})));
            for (int k = 0; k < 4; ++k) {
                const QString id = N("blade", k);
                s.add(empty(id, M({{"parent", "rotor"}, {"ry", 90.0 * k}})));
                s.add(O(id + S("p"), "plane", {{"parent", id}, {"texture", "@0"}, {"double_sided", true}, {"x", 0.36}, {"sx", 0.62}, {"sz", 0.62 / s.A}}));
            }
            s.add(O(S("hub"), "cylinder", {{"color", "#404048"}, {"y", lift - 0.05}, {"segments", 10}, {"sx", 0.1}, {"sy", 0.12}, {"sz", 0.1}}));
            s.camera = looking(0, 1.0, 1.7, 0, -0.05, 0);
        });
    add(list, "washing_machine", "3D Washing Machine", "Chaos", "The picture tumbles round and round behind the round glass door of a washing machine.",
        {num("speed", "Spin", 0, 4, 1, 2, " turns a beat")},
        [](Scene& s) {
            const double a = 360 * s.t * s.num("speed"), b = a * kPi / 180;
            s.add(O(S("body"), "cube", {{"color", "#e8e8ec"}, {"z", -0.32}, {"sx", 1.3}, {"sy", 1.35}, {"sz", 0.6}}));
            s.add(O(S("drum"), "disc", {{"color", "#202024"}, {"segments", 16}, {"z", -0.015}, {"rx", 90}, {"scale", 0.86}}));
            spunCard(s, S("load"), 0, 0.32 * s.A, 0.32, M({{"x", 0.07 * std::cos(b)}, {"y", -0.03 + 0.07 * std::sin(b)}, {"z", -0.005}, {"rz", a * 1.3}}));
            for (int k = 0; k < 24; ++k) {
                const double c = 2 * kPi * k / 24;
                s.add(O(N("rim", k), "cube", {{"color", "#9aa0aa"}, {"chrome", true}, {"x", 0.45 * std::cos(c)}, {"y", 0.45 * std::sin(c)}, {"z", 0.01}, {"rz", c * 180 / kPi}, {"sx", 0.06}, {"sy", 0.13}, {"sz", 0.06}}));
            }
            s.add(O(S("glass"), "disc", {{"color", "#a8d0ff"}, {"opacity", 0.25}, {"segments", 16}, {"z", 0.015}, {"rx", 90}, {"scale", 0.86}}));
            s.add(O(S("dial"), "cylinder", {{"color", "#505058"}, {"segments", 10}, {"x", 0.45}, {"y", 0.56}, {"z", 0.0}, {"rx", 90}, {"sx", 0.1}, {"sy", 0.04}, {"sz", 0.1}}));
            s.camera = looking(0.15 * std::sin(s.t * 6) * hit(s.t, 3) * 0.1, 0, kNear + 0.1, 0, 0, 0);
        });
    add(list, "card_flurry", "3D Card Flurry", "Chaos", "On every beat a burst of copies of the picture flies out in all directions, spinning, and falls away.",
        {everyParam(1), num("copies", "Copies", 4, 80, 36, 0), num("force", "Force", 0.2, 3, 1.2, 2)},
        [](Scene& s) {
            const double u = frac(s.t / s.num("every")), b = std::floor(s.t / s.num("every")), f = s.num("force");
            s.add(card(S("main"), 0, s.A * 0.5, 0.5, M({{"z", -0.6}, {"color", "#a0a0a0"}})));
            for (int k = 0; k < int(s.num("copies")); ++k) {
                const double a = 2 * kPi * rnd(k, int(b)), e = rnd(k, int(b) + 7) * 2 - 1;
                s.add(card(N("card", k), 0, 0.15 * s.A, 0.15, M({{"x", f * u * std::cos(a)}, {"y", f * u * std::sin(a) * 0.7 + f * 0.4 * e * u - 1.2 * u * u}, {"z", -0.3 + f * 0.8 * u * rnd(k, 3)},
                                                                 {"rx", 700 * u * (rnd(k, 4) - 0.5)}, {"ry", 900 * u * (rnd(k, 5) - 0.5)}, {"double_sided", true}})));
            }
        });
    add(list, "rocket", "3D Rocket", "Chaos", "The picture is painted on a rocket that loops the loop through the stars, flames roaring.", {num("speed", "Speed", 0, 4, 1, 2)},
        [](Scene& s) {
            const double a = s.t * s.num("speed") * kPi / 4;
            auto pos = [](double a) { return QVector3D(float(1.0 * std::sin(a)), float(0.45 * std::sin(2 * a)), float(-0.8 + 0.6 * std::cos(a))); };
            const QVector3D p = pos(a), d = pos(a + 0.05) - p;
            QJsonObject r = turnedAlong(d.x(), d.y(), d.z());
            r[S("x")] = p.x();
            r[S("y")] = p.y();
            r[S("z")] = p.z();
            s.add(empty(S("rocket"), r));
            s.add(O(S("body"), "cylinder", {{"parent", "rocket"}, {"texture", "@0"}, {"segments", 12}, {"rx", 90}, {"sx", 0.22}, {"sy", 0.7}, {"sz", 0.22}}));
            s.add(O(S("nose"), "cone", {{"parent", "rocket"}, {"color", "#d03030"}, {"segments", 12}, {"z", 0.47}, {"rx", 90}, {"sx", 0.22}, {"sy", 0.25}, {"sz", 0.22}}));
            for (int k = 0; k < 3; ++k)
                s.add(O(N("flame", k), "cone", {{"parent", "rocket"}, {"color", k ? "#ffd040" : "#ff5010"}, {"unlit", true}, {"segments", 8}, {"z", -0.45 - 0.08 * k}, {"rx", -90},
                                                {"sx", 0.18 - 0.05 * k}, {"sy", 0.25 + 0.15 * std::abs(std::sin(s.t * 20 + k))}, {"sz", 0.18 - 0.05 * k}}));
            for (int k = 0; k < 4; ++k)
                s.add(O(N("fin", k), "cube", {{"parent", "rocket"}, {"color", "#d03030"}, {"z", -0.3}, {"rz", 90.0 * k}, {"y", 0.14}, {"sx", 0.02}, {"sy", 0.14}, {"sz", 0.18}}));
            for (int k = 0; k < 120; ++k)
                s.add(O(N("star", k), "cube", {{"color", "#ffffff"}, {"unlit", true}, {"x", (rnd(k, 1) - 0.5) * 8}, {"y", (rnd(k, 2) - 0.5) * 5}, {"z", -3 - 3 * rnd(k, 3)}, {"scale", 0.02}}));
            s.camera = looking(0, 0.1, 1.9, p.x() * 0.4, p.y() * 0.4, -0.8);
        });
    add(list, "yoyo", "3D Yo-yo", "Chaos", "The picture on both sides of a yo-yo that spins down its string and climbs back up on the beat.", {everyParam(2), sizeParam(0.4)},
        [](Scene& s) {
            const double z = s.num("size"), u = frac(s.t / s.num("every")), y = 0.6 - 0.8 * bump(u);
            const int pic = s.square();
            s.add(rod(S("string"), QVector3D(0, 0.75f, 0), QVector3D(0, float(y), 0), 0.006, {{"color", "#f0f0f0"}, {"unlit", true}}));
            s.add(empty(S("yoyo"), M({{"y", y - z / 2}, {"rz", 720 * u * (u < 0.5 ? 1 : -1)}})));
            s.add(card(S("front"), pic, z, z, M({{"parent", "yoyo"}, {"z", 0.04}})));
            s.add(card(S("back"), pic, z, z, M({{"parent", "yoyo"}, {"z", -0.04}, {"ry", 180}})));
            s.add(O(S("axle"), "cylinder", {{"parent", "yoyo"}, {"color", "#303030"}, {"segments", 10}, {"rx", 90}, {"sx", z * 0.2}, {"sy", 0.08}, {"sz", z * 0.2}}));
            s.camera = looking(0.5, 0.1, kNear, 0, 0, 0);
        });
    add(list, "gyroscope", "3D Gyroscope", "Chaos", "The picture spins at the heart of a gyroscope whose three golden rings turn every which way.",
        {num("speed", "Speed", 0, 4, 1, 2), sizeParam(0.45)},
        [](Scene& s) {
            const double z = s.num("size"), v = s.t * s.num("speed");
            s.add(empty(S("g0"), M({{"ry", 70 * v}})));
            s.add(empty(S("g1"), M({{"parent", "g0"}, {"rx", 95 * v}})));
            s.add(empty(S("g2"), M({{"parent", "g1"}, {"ry", 130 * v}})));
            const char* rings[] = {"g0", "g1", "g2"};
            for (int r = 0; r < 3; ++r)
                for (int k = 0; k < 32; ++k) {
                    const double a = 2 * kPi * k / 32, R = 0.62 - 0.08 * r;
                    s.add(O(N(rings[r], k), "cube", {{"parent", rings[r]}, {"color", "#e0b040"}, {"x", R * std::cos(a)}, {"y", R * std::sin(a)}, {"rz", a * 180 / kPi}, {"sx", 0.04}, {"sy", 0.13}, {"sz", 0.04}}));
                }
            hung(s, S("heart"), 0, s.A * z * 0.7, z * 0.7, M({{"parent", "g2"}, {"rz", 200 * v}}));
        });
    add(list, "dice_throw", "3D Dice Throw", "Chaos", "The picture on a die thrown across a table: it bounces, tumbles and lands on the beat.", {everyParam(4), sizeParam(0.4)},
        [](Scene& s) {
            const double z = s.num("size"), u = clamp01(frac(s.t / s.num("every")) / 0.75), e = easeOut(u), bnc = std::abs(std::sin(e * 3.5 * kPi)) * (1 - e) * 0.6;
            const int pic = s.square(), roll = int(std::floor(s.t / s.num("every")));
            s.add(O(S("table"), "plane", {{"color", "#1f6a3a"}, {"floor", true}, {"y", -0.35}, {"scale", 6}}));
            s.add(O(S("die"), "cube", {{"texture", at(pic)}, {"x", -1.6 * (1 - e)}, {"y", -0.35 + z / 2 + bnc}, {"z", -0.4 * (1 - e)}, {"rx", 90.0 * std::round(6 * e) * (1 - u) + 90 * (roll % 4)},
                                       {"rz", -720 * (1 - e)}, {"ry", 20.0 * (roll % 3)}, {"scale", z}}));
            s.camera = looking(0, 0.45, 1.5, 0, -0.25, 0);
        });
    add(list, "wrecking_ball", "3D Wrecking Ball", "Chaos", "A wrecking ball swings in and smacks the picture, which spins away and comes back for more.", {everyParam(4), sizeParam(0.6)},
        [](Scene& s) {
            const double z = s.num("size"), u = frac(s.t / s.num("every")), sw = u < 0.5 ? u / 0.5 : 1 - (u - 0.5) / 0.5;
            const double ang = (-75 + 75 * easeIn(sw)) * kPi / 180, L = 1.35, k = clamp01((u - 0.5) / 0.45);
            const QVector3D pivot(0.25f, 1.45f, 0.05f), ball = pivot + QVector3D(float(L * std::sin(ang)), float(-L * std::cos(ang)), 0);
            s.add(rod(S("chain"), pivot, ball, 0.015, {{"color", "#707070"}}));
            s.add(O(S("ball"), "sphere", {{"color", "#2a2a2e"}, {"segments", 14}, {"x", ball.x()}, {"y", ball.y()}, {"z", ball.z()}, {"scale", 0.32}}));
            hung(s, S("picture"), 0, s.A * z, z, M({{"x", 0.6 * bump(k)}, {"z", -2.5 * bump(k)}, {"ry", 540 * easeOut(k)}, {"rz", -30 * bump(k)}}));
            s.camera = looking(0, 0.25, 2.4, 0, 0.2, 0);
        });
    add(list, "trampoline", "3D Trampoline", "Chaos", "The picture bounces on a trampoline, higher each beat, flipping over at the top.", {num("flips", "Flips", 0, 3, 1, 0), sizeParam(0.4)},
        [](Scene& s) {
            const double z = s.num("size"), u = frac(s.t), n = std::fmod(std::floor(s.t), 4.0), h = 0.25 + 0.25 * n, sink = 0.08 * std::exp(-u * 12);
            s.add(O(S("mat"), "cylinder", {{"color", "#1a1a20"}, {"segments", 16}, {"y", -0.5 - sink}, {"sx", 1.1}, {"sy", 0.02}, {"sz", 0.55}}));
            s.add(O(S("rim"), "cylinder", {{"color", "#2050c0"}, {"segments", 16}, {"y", -0.52}, {"sx", 1.2}, {"sy", 0.03}, {"sz", 0.62}}));
            for (int k = 0; k < 4; ++k)
                s.add(O(N("leg", k), "cube", {{"color", "#808088"}, {"x", (k % 2 ? 0.5 : -0.5)}, {"y", -0.65}, {"z", (k / 2 ? 0.22 : -0.22)}, {"sx", 0.03}, {"sy", 0.3}, {"sz", 0.03}}));
            hung(s, S("jumper"), 0, s.A * z, z, M({{"y", -0.5 + z / 2 + h * 4 * u * (1 - u) - sink}, {"rx", 360 * s.num("flips") * (n == 3 ? easeInOut(u) : 0)}}), true);
            s.camera = looking(0, 0.2, 1.8, 0, -0.1, 0);
        });
    add(list, "clone_army", "3D Clone Army", "Chaos", "Rows and rows of copies of the picture march towards you, bobbing on every beat.", {num("speed", "March", 0, 2, 0.5, 2), num("rows", "Rows", 2, 12, 7, 0)},
        [](Scene& s) {
            const int rows = int(std::lround(s.num("rows")));
            s.add(O(S("ground"), "plane", {{"texture", "checker"}, {"checks", 24}, {"color", "#303030"}, {"color2", "#505050"}, {"floor", true}, {"y", -0.4}, {"z", -3}, {"scale", 12}}));
            for (int r = 0; r < rows; ++r)
                for (int c = 0; c < 6; ++c) {
                    const double q = r - frac(s.t * s.num("speed")), bob = 0.06 * std::abs(std::sin(kPi * s.t)), lean = (c + r) % 2 ? 5 : -5;
                    spunCard(s, N("clone", r * 6 + c), 0, 0.3 * s.A, 0.3, M({{"x", (c - 2.5) * 0.7}, {"y", -0.25 + bob}, {"z", 0.3 - q * 0.75}, {"rz", lean * std::sin(kPi * s.t)}}));
                }
            s.more[S("fog")] = M({{"color", "#000000"}, {"near", 2}, {"far", 7}});
            s.camera = looking(0, 0.55, 2.5, 0, -0.2, -2);
        });
    add(list, "drain", "3D Vortex Drain", "Chaos", "Copies of the picture swirl faster and faster round a plughole and down it.", {num("speed", "Speed", 0, 2, 0.4, 2), num("copies", "Copies", 6, 60, 30, 0)},
        [](Scene& s) {
            const int n = int(std::lround(s.num("copies")));
            s.add(O(S("basin"), "plane", {{"color", "#cfd8e0"}, {"floor", true}, {"y", -0.01}, {"scale", 5}}));
            s.add(O(S("hole"), "disc", {{"color", "#050508"}, {"segments", 16}, {"y", 0.001}, {"scale", 0.16}}));
            for (int i = 0; i < n; ++i) {
                const double q = frac(s.t * s.num("speed") * 0.25 + double(i) / n), r = 1.4 * (1 - q) + 0.05, a = 2.2 / r + 2 * kPi * i / n, z = 0.32 * (1 - q) + 0.03;
                s.add(O(N("copy", i), "plane", {{"texture", "@0"}, {"x", r * std::cos(a)}, {"y", 0.002 + 0.001 * i - 0.2 * q * q * q}, {"z", r * std::sin(a)}, {"ry", -a * 180 / kPi},
                                                {"sx", z * s.A}, {"sz", z}}));
            }
            s.camera = looking(0, 1.6, 1.3, 0, 0, 0);
        });
    add(list, "jackhammer", "3D Jackhammer", "Chaos", "The picture rattles like a jackhammer, hardest on the beat, its shudders leaving ghosts.", {num("amount", "Rattle", 0, 1, 0.5, 2), sizeParam(0.8)},
        [](Scene& s) {
            const double z = s.num("size"), k = std::floor(s.t * 16), a = s.num("amount") * (0.3 + 0.7 * hit(s.t, 3));
            for (int g = 2; g >= 0; --g) {
                const int kk = int(k) - g;
                QJsonObject o = M({{"x", 0.05 * a * (rnd(kk, 1) - 0.5)}, {"y", 0.05 * a * (rnd(kk, 2) - 0.5)}, {"z", 0.3 * a * rnd(kk, 3) - 0.02 * g}, {"rx", 14 * a * (rnd(kk, 4) - 0.5)},
                                   {"ry", 14 * a * (rnd(kk, 5) - 0.5)}, {"rz", 6 * a * (rnd(kk, 6) - 0.5)}});
                if (g)
                    o[S("opacity")] = 0.35 / g;
                spunCard(s, N("shake", g), 0, s.A * z, z, o);
            }
        });
    add(list, "barrel_roll", "3D Barrel Roll", "Chaos", "The picture flies across the sky doing barrel rolls, leaving a sparkling trail.", {everyParam(4), sizeParam(0.45)},
        [](Scene& s) {
            const double z = s.num("size"), u = frac(s.t / s.num("every"));
            s.more[S("sky")] = M({{"top", "#1a4ab0"}, {"horizon", "#9ad0ff"}});
            auto pos = [&](double u) { return QVector3D(float(-2.2 + 4.4 * u), float(0.25 * std::sin(u * kPi * 2)), float(-0.6 - 0.5 * std::sin(u * kPi))); };
            const QVector3D p = pos(u);
            hung(s, S("plane"), 0, s.A * z, z, M({{"x", p.x()}, {"y", p.y()}, {"z", p.z()}, {"ry", -25}, {"rx", 720 * easeInOut(u)}}), true);
            for (int k = 1; k < 30; ++k) {
                const QVector3D q = pos(u - k * 0.012);
                s.add(O(N("spark", k), "cube", {{"color", hue(k * 12.0)}, {"unlit", true}, {"opacity", 1 - k / 30.0}, {"x", q.x() - 0.1}, {"y", q.y() + 0.05 * std::sin(k * 1.7 + s.t * 8)},
                                                {"z", q.z()}, {"scale", 0.03}, {"ry", 40 * k}}));
            }
            for (int k = 0; k < 8; ++k)
                s.add(O(N("cloud", k), "sphere", {{"color", "#ffffff"}, {"segments", 8}, {"x", std::fmod(k * 1.3 - s.t * 0.05, 6.0) - 3}, {"y", -0.5 + 0.9 * rnd(k, 1)}, {"z", -3 - rnd(k, 2)},
                                                  {"sx", 0.9}, {"sy", 0.3}, {"sz", 0.4}}));
        });
    add(list, "slingshot", "3D Slingshot", "Chaos", "The picture is pulled back in a slingshot, let go to fly past you, then glides back into place.", {everyParam(4), sizeParam(0.6)},
        [](Scene& s) {
            const double z = s.num("size"), u = frac(s.t / s.num("every"));
            double d = 0, sq = 0;
            if (u < 0.7) { d = -1.4 * easeOut(u / 0.7); sq = 0.12 * u / 0.7; }
            else if (u < 0.8) d = -1.4 + 4.8 * easeIn((u - 0.7) / 0.1);
            else d = -6 * (1 - easeOut((u - 0.8) / 0.2));
            const double X = s.A * 0.42 + 0.1;
            for (int k = 0; k < 2; ++k) {
                const double x = k ? X : -X;
                s.add(O(N("post", k), "cylinder", {{"color", "#6a4a2a"}, {"segments", 8}, {"x", x}, {"y", -0.15}, {"sx", 0.06}, {"sy", 0.9}, {"sz", 0.06}}));
                if (u < 0.7)
                    s.add(rod(N("band", k), QVector3D(float(x), 0.3f, 0), QVector3D(float(x * 0.3), 0, float(d)), 0.015, {{"color", "#c03020"}}));
            }
            spunCard(s, S("shot"), 0, s.A * z * (1 - sq), z * (1 + sq * 0.5), M({{"z", d}, {"rz", u >= 0.7 && u < 0.8 ? 0 : 6 * std::sin(s.t * 4) * (u < 0.7 ? u : 0)}}));
        });
    add(list, "juggle", "3D Juggle", "Chaos", "Three copies of the picture are juggled in arcs above a pair of hands, spinning as they fly.", {num("speed", "Speed", 0, 2, 0.5, 2)},
        [](Scene& s) {
            for (int i = 0; i < 3; ++i) {
                const double ph = frac(s.t * s.num("speed") / 1.5 + i / 3.0), side = ph < 0.5 ? 1 : -1, q = frac(ph * 2);
                const double x = side * (0.55 - 1.1 * q), y = -0.35 + (side > 0 ? 1.0 : 0.45) * 4 * q * (1 - q);
                spunCard(s, N("ball", i), 0, 0.3 * s.A, 0.3, M({{"x", x}, {"y", y}, {"rz", 360 * s.t * (i % 2 ? 1 : -1)}, {"double_sided", true}}));
            }
            for (int k = 0; k < 2; ++k)
                s.add(O(N("hand", k), "sphere", {{"color", "#e0b090"}, {"segments", 10}, {"x", k ? 0.6 : -0.6}, {"y", -0.48 + 0.03 * std::sin(s.t * kPi)}, {"sx", 0.22}, {"sy", 0.12}, {"sz", 0.18}}));
        });
    add(list, "spin_cycle", "3D Spin Cycle", "Chaos", "The picture spins faster and faster, a blur of ghosts, and stops dead on the beat.", {everyParam(4), num("turns", "Turns", 1, 12, 5, 0), sizeParam(0.8)},
        [](Scene& s) {
            const double z = s.num("size"), u = frac(s.t / s.num("every")), T = std::round(s.num("turns"));
            auto ang = [&](double u) { return 360 * T * u * u * u; };
            for (int g = 4; g >= 0; --g) {
                QJsonObject o = M({{"rz", ang(std::max(0.0, u - 0.015 * g))}, {"z", -0.01 * g}});
                if (g)
                    o[S("opacity")] = 0.4 * u * u / g;
                spunCard(s, N("spin", g), 0, s.A * z, z, o);
            }
        });
    add(list, "teleport", "3D Teleport Glitch", "Chaos", "On each beat the picture glitches out and teleports somewhere new in 3D, sliced and shifted for a moment.",
        {num("glitch", "Glitch", 0, 1, 0.25, 2, " beats"), sizeParam(0.55)},
        [](Scene& s) {
            const double z = s.num("size"), u = frac(s.t);
            const int b = int(std::floor(s.t));
            const double x = (rnd(b, 1) - 0.5) * 0.9, y = (rnd(b, 2) - 0.5) * 0.5, d = -rnd(b, 3) * 1.2, ry = (rnd(b, 4) - 0.5) * 70, rz = (rnd(b, 5) - 0.5) * 30;
            const bool glitch = u < s.num("glitch");
            const int n = glitch ? 6 : 1;
            s.add(empty(S("spot"), M({{"x", x}, {"y", y}, {"z", d}, {"ry", ry}, {"rz", rz}})));
            for (int k = 0; k < n; ++k) {
                const double off = glitch ? (rnd(b * 7 + k, int(u * 40)) - 0.5) * 0.25 : 0;
                s.add(card(N("slice", k), n > 1 ? s.part(0, double(k) / n, 1, 1.0 / n) : 0, s.A * z, z / n,
                           M({{"parent", "spot"}, {"x", off}, {"y", z / 2 - (k + 0.5) * z / n}, {"color", glitch && k % 2 ? "#60ffff" : "#ffffff"}})));
            }
            if (glitch)
                for (int k = 0; k < 16; ++k) {
                    const double a = 2 * kPi * k / 16, r = 0.2 + u * 2;
                    s.add(O(N("zap", k), "cube", {{"color", "#40f0ff"}, {"unlit", true}, {"x", x + r * std::cos(a)}, {"y", y + r * std::sin(a) * 0.6}, {"z", d}, {"scale", 0.03}}));
                }
        });
}


// A pole with the picture on a sign at its top (`h` high, the sign `z` high).
void signpost(Scene& s, const QString& id, double x, double y, double zpos, double h, double z, double sway = 0)
{
    s.add(O(id + S("pole"), "cylinder", {{"color", "#6a4a2a"}, {"segments", 8}, {"x", x}, {"y", y + h / 2}, {"z", zpos - 0.02}, {"sx", 0.04}, {"sy", h}, {"sz", 0.04}}));
    s.add(empty(id, M({{"x", x}, {"y", y + h}, {"z", zpos}, {"ry", sway}})));
    s.add(O(id + S("board"), "cube", {{"parent", id}, {"color", "#5a3a1a"}, {"z", -0.012}, {"sx", z * s.A + 0.06}, {"sy", z + 0.06}, {"sz", 0.02}}));
    s.add(card(id + S("pic"), 0, s.A * z, z, M({{"parent", id}})));
}
void tree(Scene& s, const QString& id, double x, double z, double h, const char* leaves = "#2f6a2a")
{
    s.add(O(id + S("t"), "cylinder", {{"color", "#5a3a20"}, {"segments", 6}, {"x", x}, {"y", h * 0.25}, {"z", z}, {"sx", 0.08 * h}, {"sy", h * 0.5}, {"sz", 0.08 * h}}));
    s.add(O(id + S("l"), "cone", {{"color", leaves}, {"flat", true}, {"segments", 7}, {"x", x}, {"y", h * 0.7}, {"z", z}, {"sx", 0.5 * h}, {"sy", h * 0.7}, {"sz", 0.5 * h}}));
}

void addWorlds(std::vector<EffectDef>& list)
{
    add(list, "stormy_sea", "3D Stormy Sea", "Worlds", "The picture on a sign lashed to a raft, pitching on a mirror-black sea in a lightning storm.", {num("swell", "Swell", 0, 1, 0.5, 2)},
        [](Scene& s) {
            s.more[S("biome")] = S("storm");
            s.more[S("ground_color")] = S("#1a3448");
            s.more[S("ground_color2")] = S("#183044");
            s.more[S("ground_mirror")] = 0.45;
            const double w = s.num("swell"), pitch = 12 * w * std::sin(s.t * 0.9), roll = 9 * w * std::cos(s.t * 0.7), bob = 0.15 * w * std::sin(s.t * 1.1);
            s.add(empty(S("raft"), M({{"y", 0.05 + bob}, {"z", -1.5}, {"rx", pitch}, {"rz", roll}})));
            s.add(O(S("deck"), "cube", {{"parent", "raft"}, {"color", "#6a4a2a"}, {"sx", 1.6}, {"sy", 0.08}, {"sz", 0.9}}));
            s.add(O(S("mast"), "cylinder", {{"parent", "raft"}, {"color", "#5a3a1a"}, {"segments", 6}, {"y", 0.5}, {"sx", 0.05}, {"sy", 1.0}, {"sz", 0.05}}));
            s.add(card(S("sign"), 0, 0.6 * s.A, 0.6, M({{"parent", "raft"}, {"y", 0.65}, {"z", 0.03}})));
            s.camera = looking(0, 0.7 + 0.5 * bob, 1.6, 0, 0.45, -1.5);
        });
    add(list, "blizzard", "3D Blizzard", "Worlds", "The picture on a wooden sign in a snowy waste, snow blowing sideways past it.", {num("wind", "Wind", 0, 6, 2.5, 1)},
        [](Scene& s) {
            s.more[S("biome")] = S("snowy");
            s.more[S("weather")] = M({{"type", "snow"}, {"amount", 1}, {"wind", s.num("wind")}});
            signpost(s, S("sign"), 0, 0, -1.2, 0.7, 0.55, 4 * std::sin(s.t));
            for (int k = 0; k < 6; ++k)
                tree(s, N("pine", k), (k - 2.5) * 1.6 + 0.5 * rnd(k, 1), -3 - 2 * rnd(k, 2), 1.4 + rnd(k, 3), "#d8e4ea");
            s.camera = looking(0.3 * std::sin(s.t * kPi / 16), 0.75, 0.7, 0, 0.95, -1.2);
        });
    add(list, "volcano", "3D Volcano", "Worlds", "The picture on a screen at the foot of an erupting volcano that throws out glowing rocks on every beat.", {num("rocks", "Rocks", 0, 40, 20, 0)},
        [](Scene& s) {
            s.more[S("biome")] = S("volcanic");
            s.add(O(S("mountain"), "cone", {{"color", "#3a2a24"}, {"flat", true}, {"segments", 12}, {"y", 1.0}, {"z", -6}, {"sx", 6}, {"sy", 2.6}, {"sz", 5}}));
            s.add(O(S("lava"), "cylinder", {{"color", "#ff5010"}, {"unlit", true}, {"segments", 12}, {"y", 2.25}, {"z", -6}, {"sx", 0.9}, {"sy", 0.1}, {"sz", 0.8}}));
            const double u = frac(s.t);
            for (int k = 0; k < int(s.num("rocks")); ++k) {
                const double a = 2 * kPi * rnd(k, int(s.t)), v = 1.5 + 2 * rnd(k, int(s.t) + 3);
                s.add(O(N("rock", k), "cube", {{"color", k % 3 ? "#ff7020" : "#ffd040"}, {"unlit", true}, {"x", std::cos(a) * u * 1.5}, {"y", 2.3 + v * u - 2.5 * u * u}, {"z", -6 + std::sin(a) * u},
                                               {"rx", 400 * u}, {"scale", 0.12}}));
            }
            s.add(O(S("frame"), "cube", {{"color", "#202020"}, {"x", -0.75}, {"y", 0.42}, {"z", -1.84}, {"ry", 20}, {"sx", 0.6 * s.A + 0.05}, {"sy", 0.65}, {"sz", 0.04}}));
            s.add(card(S("screen"), 0, 0.6 * s.A, 0.6, M({{"x", -0.75}, {"y", 0.42}, {"z", -1.8}, {"ry", 20}, {"unlit", true}})));
            s.camera = looking(0.2, 0.9, 1.2, 0, 1.2, -4);
        });
    add(list, "mirage", "3D Desert Mirage", "Worlds", "The picture shimmers in the heat above the desert sand, mirrored in the haze below it.", {num("shimmer", "Shimmer", 0, 1, 0.5, 2)},
        [](Scene& s) {
            s.more[S("biome")] = S("desert");
            s.more[S("ground_mirror")] = 0.35;
            const double sh = s.num("shimmer");
            for (int k = 0; k < 12; ++k) { // (in strips, each wavering on its own)
                const double w = sh * 0.05 * std::sin(s.t * 4 + k * 0.9);
                s.add(card(N("strip", k), s.part(0, k / 12.0, 1, 1 / 12.0), 1.1 * s.A, 1.1 / 12 * 1.02, M({{"x", w}, {"y", 0.35 + 1.1 / 2 - (k + 0.5) * 1.1 / 12 + 0.08 * std::sin(s.t * 0.5)}, {"z", -2.5}})));
            }
            for (int k = 0; k < 5; ++k)
                s.add(O(N("cactus", k), "cylinder", {{"color", "#3a7a3a"}, {"segments", 6}, {"x", (k % 2 ? 1 : -1) * (1.3 + 0.5 * k)}, {"y", 0.25}, {"z", -1.4 - rnd(k, 2)}, {"sx", 0.08}, {"sy", 0.5}, {"sz", 0.08}}));
            s.camera = looking(0, 0.35, 0.9, 0, 0.6, -2.5);
        });
    add(list, "deep_sea", "3D Deep Sea", "Worlds", "The picture glows on a screen sunk on the sea floor, light rays shafting down and specks drifting up.", {num("sway", "Sway", 0, 1, 0.5, 2)},
        [](Scene& s) {
            s.more[S("sky")] = M({{"top", "#001428"}, {"horizon", "#003a5a"}});
            s.more[S("fog")] = M({{"color", "#003a5a"}, {"near", 1}, {"far", 7}});
            s.more[S("weather")] = M({{"type", "spores"}, {"amount", 0.6}, {"color", "#a0f0ff"}});
            s.add(O(S("sand"), "plane", {{"color", "#7a7050"}, {"floor", true}, {"y", -0.6}, {"scale", 20}}));
            for (int k = 0; k < 6; ++k)
                s.add(O(N("ray", k), "plane", {{"color", "#a0e0ff"}, {"unlit", true}, {"opacity", 0.12}, {"double_sided", true}, {"x", (k - 2.5) * 0.7}, {"y", 0.8}, {"z", -2 - k % 3},
                                               {"rx", 90}, {"rz", 15 + 5 * std::sin(s.t * 0.3 + k)}, {"sx", 0.25}, {"sz", 3}}));
            s.add(O(S("frame"), "cube", {{"color", "#304040"}, {"y", -0.05}, {"z", -2.03}, {"rz", 6}, {"rx", -8}, {"sx", 0.9 * s.A + 0.06}, {"sy", 0.96}, {"sz", 0.04}}));
            spunCard(s, S("screen"), 0, 0.9 * s.A, 0.9, M({{"y", -0.05}, {"z", -2.0}, {"rz", 6}, {"rx", -8}, {"unlit", true}}));
            for (int k = 0; k < 12; ++k)
                s.add(O(N("weed", k), "cube", {{"color", "#2a6a3a"}, {"x", (k - 5.5) * 0.35}, {"y", -0.4}, {"z", -1.6 - 0.8 * rnd(k, 1)}, {"rz", 12 * std::sin(s.t + k)}, {"sx", 0.04}, {"sy", 0.4 + 0.3 * rnd(k, 2)}, {"sz", 0.04}}));
            const double w = s.num("sway");
            s.camera = looking(0.2 * w * std::sin(s.t * kPi / 8), 0.15 + 0.08 * w * std::sin(s.t * 0.7), 0.6, 0, 0, -2);
        });
    add(list, "space_station", "3D Space Station", "Worlds", "The picture on the hub of a ring-shaped space station turning slowly above a blue planet.", {turnParam(20)},
        [](Scene& s) {
            s.more[S("sky")] = M({{"top", "#000004"}, {"horizon", "#0a0820"}, {"stars", 300}});
            s.more[S("light")] = M({{"x", -0.6}, {"y", -0.4}, {"z", -0.6}, {"ambient", 0.3}});
            s.add(O(S("planet"), "sphere", {{"color", "#3a7ad0"}, {"segments", 16}, {"x", 1.2}, {"y", -2.6}, {"z", -4}, {"ry", 5 * s.t}, {"scale", 4}}));
            s.add(empty(S("ring"), M({{"rx", 70}, {"ry", s.num("turn") * s.t / 4}})));
            for (int k = 0; k < 16; ++k) {
                const double a = 360.0 * k / 16;
                const QString id = N("pod", k);
                s.add(empty(id, M({{"parent", "ring"}, {"ry", a}})));
                s.add(O(id + S("b"), "cube", {{"parent", id}, {"color", "#c8c8d0"}, {"z", 0.9}, {"sx", 0.34}, {"sy", 0.14}, {"sz", 0.16}}));
                s.add(card(id + S("w"), 0, 0.2, 0.2 / s.A, M({{"parent", id}, {"z", 0.985}, {"unlit", true}})));
                if (k % 4 == 0)
                    s.add(O(id + S("s"), "cylinder", {{"parent", id}, {"color", "#909098"}, {"segments", 6}, {"z", 0.45}, {"rx", 90}, {"sx", 0.04}, {"sy", 0.8}, {"sz", 0.04}}));
            }
            s.add(O(S("hub"), "cylinder", {{"color", "#a0a0a8"}, {"segments", 12}, {"sx", 0.5}, {"sy", 0.3}, {"sz", 0.5}, {"rx", 70}}));
            s.add(card(S("screen"), 0, 0.42 * s.A, 0.42, M({{"z", 0.3}, {"unlit", true}})));
            s.camera = looking(0, 0.9, 2.2, 0, -0.1, 0);
        });
    add(list, "jungle_temple", "3D Jungle Temple", "Worlds", "The picture in the doorway at the top of a stepped temple in a rainy jungle, torches flickering.", {num("climb", "Climb", 0, 1, 0.5, 2)},
        [](Scene& s) {
            s.more[S("biome")] = S("jungle");
            for (int k = 0; k < 5; ++k)
                s.add(O(N("step", k), "cube", {{"color", "#6a6a58"}, {"flat", true}, {"y", 0.15 + 0.3 * k}, {"z", -4}, {"sx", 3.2 - 0.55 * k}, {"sy", 0.3}, {"sz", 3.2 - 0.55 * k}}));
            s.add(O(S("shrine"), "cube", {{"color", "#5a5a48"}, {"y", 1.75}, {"z", -4}, {"sx", 0.9}, {"sy", 0.6}, {"sz", 0.9}}));
            s.add(card(S("door"), 0, 0.5 * s.A * 0.75, 0.5, M({{"y", 1.72}, {"z", -3.54}, {"unlit", true}})));
            for (int k = 0; k < 2; ++k) {
                const double x = k ? 0.6 : -0.6, f = 0.8 + 0.4 * std::abs(std::sin(s.t * 9 + k * 3));
                s.add(O(N("flame", k), "cone", {{"color", "#ffa030"}, {"unlit", true}, {"segments", 6}, {"x", x}, {"y", 1.62 + 0.1 * f}, {"z", -3.45}, {"sx", 0.08}, {"sy", 0.2 * f}, {"sz", 0.08}}));
                s.add(O(N("torch", k), "light", {{"color", "#ff9030"}, {"range", 2.5 * f}, {"x", x}, {"y", 1.8}, {"z", -3.3}}));
            }
            for (int k = 0; k < 8; ++k)
                tree(s, N("palm", k), (k % 2 ? 1 : -1) * (2 + 0.6 * k), -2.5 - 0.5 * k, 2.2, "#1f5a1f");
            const double c = s.num("climb") * frac(s.t / 16);
            s.camera = looking(0, 0.8 + 0.9 * c, -0.2 - 1.8 * c, 0, 1.5, -4);
        });
    add(list, "neon_city", "3D Neon City", "Worlds", "You fly low down a street of dark towers with glowing windows towards the picture on a giant screen.", {num("speed", "Speed", 0, 2, 0.6, 2)},
        [](Scene& s) {
            s.more[S("biome")] = S("night");
            s.more[S("fog")] = M({{"color", "#0a0820"}, {"near", 4}, {"far", 22}});
            const double run = frac(s.t * s.num("speed") / 16) * 6;
            for (int k = 0; k < 20; ++k) {
                const double side = k % 2 ? 1 : -1, z = 1 - (k / 2) * 1.4, h = 1.5 + 2.5 * rnd(k, 1);
                s.add(O(N("tower", k), "cube", {{"color", "#14142a"}, {"x", side * 1.3}, {"y", h / 2 - 0.5}, {"z", z}, {"sx", 0.9}, {"sy", h}, {"sz", 1.1}}));
                for (int w = 0; w < 4; ++w)
                    s.add(O(N("win", k * 4 + w), "cube", {{"color", hue(180 + 120 * rnd(k, w + 2), 200)}, {"unlit", true}, {"x", side * 0.84}, {"y", -0.2 + h * (w + 0.5) / 4.5}, {"z", z},
                                                          {"sx", 0.02}, {"sy", 0.06}, {"sz", 0.9}}));
            }
            s.add(card(S("screen"), 0, 1.6 * s.A, 1.6, M({{"y", 0.9}, {"z", -10}, {"unlit", true}})));
            s.add(O(S("street"), "plane", {{"color", "#26264a"}, {"floor", true}, {"y", -0.49}, {"z", -6}, {"sx", 1.8}, {"sz", 18}}));
            s.camera = looking(0.1 * std::sin(s.t * 0.4), 0.1, 2.5 - run, 0, 0.5, -10);
        });
    add(list, "haunted_house", "3D Haunted House", "Worlds", "The picture in the window of a haunted house on a foggy night: ghosts drift round it and lightning flashes on the beat.",
        {num("ghosts", "Ghosts", 0, 12, 6, 0)},
        [](Scene& s) {
            s.more[S("biome")] = S("night");
            s.more[S("fog")] = M({{"color", "#20142a"}, {"near", 1.5}, {"far", 8}});
            const double flash = hit(s.t, 8) * (int(s.t) % 2 == 0 ? 1 : 0.3);
            s.more[S("light")] = M({{"x", -0.3}, {"y", -0.5}, {"z", -1}, {"ambient", 0.45 + 0.55 * flash}});
            s.add(O(S("house"), "cube", {{"color", "#2a2230"}, {"y", 0.5}, {"z", -3}, {"sx", 2}, {"sy", 1.5}, {"sz", 1.4}}));
            s.add(O(S("roof"), "pyramid", {{"color", "#1a141e"}, {"y", 1.65}, {"z", -3}, {"sx", 2.3}, {"sy", 0.8}, {"sz", 1.6}}));
            s.add(card(S("window"), 0, 0.85 * s.A * 0.55, 0.55 * 0.85, M({{"y", 0.65}, {"z", -2.29}, {"unlit", true}, {"color", "#ffe0a0"}})));
            s.add(O(S("ground"), "plane", {{"color", "#1a2018"}, {"floor", true}, {"y", -0.25}, {"scale", 20}}));
            for (int k = 0; k < int(s.num("ghosts")); ++k) {
                const double a = s.t * 0.4 + 2 * kPi * k / s.num("ghosts");
                s.add(O(N("ghost", k), "sphere", {{"color", "#e8f0ff"}, {"unlit", true}, {"opacity", 0.45}, {"segments", 8}, {"x", 1.5 * std::cos(a)}, {"y", 0.6 + 0.3 * std::sin(a * 2 + k)}, {"z", -2.4 + 1.0 * std::sin(a)},
                                                  {"sx", 0.25}, {"sy", 0.4}, {"sz", 0.25}}));
            }
            s.camera = looking(0, 0.55, 0.3, 0, 0.62, -3);
        });
    add(list, "rave_lasers", "3D Rave Lasers", "Worlds", "The picture on the big screen of a rave: lasers sweep over a crowd that jumps on every beat.", {num("lasers", "Lasers", 0, 24, 12, 0)},
        [](Scene& s) {
            s.more[S("fog")] = M({{"color", "#08040c"}, {"near", 2}, {"far", 9}});
            s.add(O(S("stage"), "cube", {{"color", "#18181c"}, {"y", -0.35}, {"z", -3.2}, {"sx", 3.4}, {"sy", 0.3}, {"sz", 1.2}}));
            s.add(card(S("screen"), 0, 1.3 * s.A, 1.3, M({{"y", 0.65}, {"z", -3.6}, {"unlit", true}})));
            for (int k = 0; k < int(s.num("lasers")); ++k) {
                const double a = (k / std::max(1.0, s.num("lasers") - 1) - 0.5) * 2.2 + 0.6 * std::sin(s.t * kPi / 2 + k), up = 0.4 + 0.3 * std::sin(s.t * kPi / 4 + k * 0.5);
                const QVector3D from(float((k % 2 ? 1 : -1) * 1.5), -0.2f, -3.0f), to = from + QVector3D(float(6 * std::sin(a)), float(6 * up - 1), float(6 * std::cos(a)) * 0.9f);
                s.add(rod(N("laser", k), from, to, 0.012, {{"color", hue(k * 30.0 + s.t * 20, 230)}, {"unlit", true}}));
            }
            for (int k = 0; k < 48; ++k) {
                const double jump = 0.12 * std::abs(std::sin(kPi * (s.t + rnd(k, 1) * 0.3)));
                s.add(O(N("fan", k), "cube", {{"color", "#101014"}, {"x", (k % 12 - 5.5) * 0.4 + 0.1 * rnd(k, 2)}, {"y", -0.45 + jump}, {"z", -0.5 - (k / 12) * 0.5}, {"sx", 0.18}, {"sy", 0.5}, {"sz", 0.12}}));
            }
            s.add(O(S("floor"), "plane", {{"color", "#060608"}, {"floor", true}, {"y", -0.7}, {"scale", 20}}));
            s.camera = looking(0, 0.2, 1.2, 0, 0.3, -3);
        });
    add(list, "campfire", "3D Campfire", "Worlds", "The picture on the side of a tent by a crackling campfire at night, sparks rising.", {num("sparks", "Sparks", 0, 40, 20, 0)},
        [](Scene& s) {
            s.more[S("biome")] = S("night");
            s.add(O(S("tent"), "pyramid", {{"texture", "@0"}, {"x", 0.5}, {"y", 0.35}, {"z", -1.8}, {"ry", -20}, {"sx", 1.6}, {"sy", 0.95}, {"sz", 1.2}}));
            for (int k = 0; k < 4; ++k)
                s.add(O(N("log", k), "cylinder", {{"color", "#4a2a14"}, {"segments", 6}, {"x", -0.6}, {"y", -0.1}, {"z", -1.2}, {"ry", 45.0 * k}, {"rz", 80}, {"sx", 0.08}, {"sy", 0.5}, {"sz", 0.08}}));
            for (int k = 0; k < 3; ++k) {
                const double f = 0.8 + 0.3 * std::abs(std::sin(s.t * 7 + k * 2.1));
                s.add(O(N("flame", k), "cone", {{"color", k == 0 ? "#ff4010" : k == 1 ? "#ff9020" : "#ffe060"}, {"unlit", true}, {"segments", 7}, {"x", -0.6}, {"y", 0.05 + 0.12 * f * (1 - k * 0.2)}, {"z", -1.2},
                                                {"sx", 0.35 - 0.09 * k}, {"sy", 0.45 * f - 0.08 * k}, {"sz", 0.35 - 0.09 * k}}));
            }
            s.add(O(S("glow"), "light", {{"color", "#ff9040"}, {"range", 3 + 0.5 * std::sin(s.t * 9)}, {"x", -0.6}, {"y", 0.3}, {"z", -1.2}}));
            for (int k = 0; k < int(s.num("sparks")); ++k) {
                const double q = frac(s.t * 0.3 + rnd(k, 1));
                s.add(O(N("spark", k), "cube", {{"color", "#ffc040"}, {"unlit", true}, {"x", -0.6 + 0.3 * std::sin(q * 8 + k)}, {"y", 0.1 + 1.6 * q}, {"z", -1.2 + 0.2 * std::cos(q * 6 + k)}, {"scale", 0.015 * (1 - q)}}));
            }
            s.more[S("light")] = M({{"x", 0}, {"y", -1}, {"z", -0.3}, {"ambient", 0.12}});
            s.camera = looking(-0.1, 0.35, 0.9, 0, 0.2, -1.5);
        });
    add(list, "northern_lights", "3D Northern Lights", "Worlds", "The picture is the northern lights: a ribbon of it ripples across a starry arctic sky.", {num("ripple", "Ripple", 0, 1, 0.5, 2)},
        [](Scene& s) {
            s.more[S("sky")] = M({{"top", "#020818"}, {"horizon", "#0a2a3a"}, {"stars", 300}});
            s.more[S("light")] = M({{"x", 0}, {"y", -1}, {"z", -0.5}, {"ambient", 0.35}});
            s.add(O(S("snow"), "plane", {{"color", "#8090a8"}, {"floor", true}, {"y", 0}, {"scale", 30}}));
            const int n = 30;
            for (int i = 0; i < n; ++i) {
                const double x = (i - n / 2.0) * 0.28, z = -5 + 1.2 * std::sin(i * 0.3 + s.t * 0.3 * s.num("ripple") * 2), y = 1.6 + 0.3 * std::sin(i * 0.45 + s.t * 0.5);
                QJsonObject c = card(N("band", i), s.part(double(i) / n, 0, 1.0 / n, 1), 0.3, 1.6, M({{"x", x}, {"y", y}, {"z", z}, {"unlit", true}, {"opacity", 0.6}, {"double_sided", true},
                                                                                          {"color", hue(130 + 60 * std::sin(i * 0.2 + s.t * 0.2), 120)}}));
                c[S("ry")] = 20 * std::cos(i * 0.3 + s.t * 0.3);
                s.add(c);
            }
            for (int k = 0; k < 6; ++k)
                tree(s, N("pine", k), (k - 2.5) * 1.5, -2.5 - rnd(k, 1), 1.2, "#0e1e1a");
            s.camera = looking(0, 0.5, 1.5, 0, 1.4, -5);
        });
    add(list, "moon_landing", "3D Moon Landing", "Worlds", "On the grey moon, by a lander, a flag of the picture ripples while the Earth hangs in the black sky.", {num("wave", "Flag wave", 0, 1, 0.5, 2)},
        [](Scene& s) {
            s.more[S("sky")] = M({{"top", "#000000"}, {"horizon", "#05050a"}, {"stars", 250}});
            s.more[S("light")] = M({{"x", 0.8}, {"y", -0.6}, {"z", -0.4}, {"ambient", 0.25}});
            s.add(O(S("ground"), "plane", {{"color", "#8a8a8a"}, {"floor", true}, {"y", -0.5}, {"scale", 30}}));
            for (int k = 0; k < 10; ++k)
                s.add(O(N("crater", k), "disc", {{"color", "#6a6a6a"}, {"segments", 12}, {"x", (rnd(k, 1) - 0.5) * 8}, {"y", -0.495}, {"z", -1 - 6 * rnd(k, 2)}, {"scale", 0.3 + 0.8 * rnd(k, 3)}}));
            s.add(O(S("earth"), "sphere", {{"color", "#3a70d0"}, {"segments", 14}, {"x", 1.0}, {"y", 1.5}, {"z", -6}, {"ry", 4 * s.t}, {"scale", 0.7}}));
            s.add(O(S("pole"), "cylinder", {{"color", "#d0d0d0"}, {"segments", 6}, {"x", -0.45}, {"y", 0.05}, {"z", -1.5}, {"sx", 0.025}, {"sy", 1.1}, {"sz", 0.025}}));
            const int n = 10;
            for (int i = 0; i < n; ++i) { // (the flag in strips that ripple)
                const double w = 0.5 * s.A / n * 1.02, x = -0.45 + (i + 0.5) * 0.5 * s.A / n;
                s.add(card(N("flag", i), s.part(double(i) / n, 0, 1.0 / n, 1), w, 0.5, M({{"x", x}, {"y", 0.35}, {"z", -1.5 + s.num("wave") * 0.04 * (i + 1) / n * std::sin(i * 1.1 - s.t * 3)}, {"double_sided", true}})));
            }
            s.add(O(S("lander"), "cube", {{"color", "#d0b040"}, {"x", 1.1}, {"y", -0.1}, {"z", -2.4}, {"sx", 0.6}, {"sy", 0.4}, {"sz", 0.6}}));
            for (int k = 0; k < 4; ++k)
                s.add(rod(N("leg", k), QVector3D(float(1.1 + (k % 2 ? 0.25 : -0.25)), -0.15f, float(-2.4 + (k / 2 ? 0.25 : -0.25))),
                          QVector3D(float(1.1 + (k % 2 ? 0.5 : -0.5)), -0.5f, float(-2.4 + (k / 2 ? 0.5 : -0.5))), 0.03, {{"color", "#a0a0a0"}}));
            s.camera = looking(0.1 * std::sin(s.t * kPi / 16), 0.1, 0.6, 0, 0.2, -2);
        });
    add(list, "rainy_window", "3D Rainy Window", "Worlds", "The picture is out in the rain, seen from a warm room through a streaming window.", {num("rain", "Rain", 0, 1, 1, 2)},
        [](Scene& s) {
            s.more[S("weather")] = M({{"type", "rain"}, {"amount", s.num("rain")}});
            s.more[S("light")] = M({{"x", 0}, {"y", -0.5}, {"z", -1}, {"ambient", 0.3}});
            s.add(card(S("outside"), 0, 2.4 * s.A, 2.4, M({{"z", -3}, {"unlit", true}, {"color", "#b0b8c8"}})));
            s.add(O(S("glass"), "plane", {{"color", "#a0b8d0"}, {"opacity", 0.18}, {"unlit", true}, {"rx", 90}, {"z", 0}, {"sx", 1.4 * s.A}, {"sz", 1.1}}));
            const char* parts[] = {"top", "bottom", "left", "right", "mid"};
            const double fr[5][4] = {{0, 0.58, 1.5 * s.A, 0.08}, {0, -0.58, 1.5 * s.A, 0.08}, {-0.73 * s.A, 0, 0.08, 1.25}, {0.73 * s.A, 0, 0.08, 1.25}, {0, 0, 0.05, 1.2}};
            for (int k = 0; k < 5; ++k)
                s.add(O(S(parts[k]), "cube", {{"color", "#e8e0d0"}, {"x", fr[k][0]}, {"y", fr[k][1]}, {"z", 0.01}, {"sx", fr[k][2]}, {"sy", fr[k][3]}, {"sz", 0.06}}));
            for (int k = 0; k < 30; ++k) {
                const double q = frac(s.t * (0.1 + 0.1 * rnd(k, 1)) + rnd(k, 2));
                s.add(O(N("drop", k), "sphere", {{"color", "#d0e8ff"}, {"opacity", 0.5}, {"segments", 5}, {"x", (rnd(k, 3) - 0.5) * 1.3 * s.A}, {"y", 0.55 - 1.1 * q}, {"z", 0.015}, {"sx", 0.015}, {"sy", 0.03}, {"sz", 0.01}}));
            }
            s.add(O(S("lamp"), "light", {{"color", "#ffc080"}, {"range", 2}, {"x", 0.5}, {"y", 0.2}, {"z", 0.6}}));
            s.camera = looking(0.05 * std::sin(s.t * kPi / 16), 0, kNear + 0.3, 0, 0, -1);
        });
    add(list, "lighthouse", "3D Lighthouse", "Worlds", "A lighthouse's beam sweeps the night sea; the picture is the sail of a ship going by.", {num("speed", "Beam", 0, 4, 1, 2, " turns a bar")},
        [](Scene& s) {
            s.more[S("biome")] = S("night");
            s.more[S("ground_mirror")] = 0.6;
            s.more[S("ground_color")] = S("#0a1830");
            s.more[S("ground_color2")] = S("#0c1c36");
            const double a = 360 * s.num("speed") * s.t / 4;
            for (int k = 0; k < 6; ++k)
                s.add(O(N("tower", k), "cylinder", {{"color", k % 2 ? "#e8e8e8" : "#c02020"}, {"segments", 10}, {"x", -1.6}, {"y", 0.25 + 0.3 * k}, {"z", -3}, {"sx", 0.5 - 0.04 * k}, {"sy", 0.3}, {"sz", 0.5 - 0.04 * k}}));
            s.add(empty(S("lamp"), M({{"x", -1.6}, {"y", 2.1}, {"z", -3}, {"ry", a}})));
            s.add(O(S("bulb"), "sphere", {{"parent", "lamp"}, {"color", "#fff0b0"}, {"unlit", true}, {"segments", 8}, {"scale", 0.2}}));
            s.add(O(S("beam"), "cone", {{"parent", "lamp"}, {"color", "#fff0b0"}, {"unlit", true}, {"opacity", 0.18}, {"segments", 10}, {"z", 2}, {"rx", -90}, {"sx", 1.2}, {"sy", 4}, {"sz", 1.2}}));
            s.add(O(S("spot"), "light", {{"parent", "lamp"}, {"kind", "spot"}, {"color", "#fff0b0"}, {"range", 8}, {"angle", 20}, {"rx", 90}}));
            const double x = -2.5 + 5 * frac(s.t / 32);
            s.add(O(S("hull"), "cube", {{"color", "#4a2a1a"}, {"x", x}, {"y", 0.08}, {"z", -2.2}, {"sx", 0.9}, {"sy", 0.16}, {"sz", 0.3}}));
            s.add(card(S("sail"), 0, 0.6 * s.A * 0.7, 0.6, M({{"x", x}, {"y", 0.5}, {"z", -2.2}, {"double_sided", true}})));
            s.camera = looking(0.4, 0.5, 1.2, -0.2, 0.7, -3);
        });
    add(list, "cave_painting", "3D Cave Painting", "Worlds", "The picture painted on a cave wall, lit by a flickering torch as the view creeps closer.", {num("creep", "Creep", 0, 1, 0.5, 2)},
        [](Scene& s) {
            s.more[S("fog")] = M({{"color", "#000000"}, {"near", 1}, {"far", 5}});
            s.more[S("light")] = M({{"x", 0}, {"y", -1}, {"z", 0}, {"ambient", 0.3}});
            s.add(card(S("wall"), 0, 1.4 * s.A, 1.4, M({{"z", -2}, {"color", "#ffe4c4"}})));
            for (int k = 0; k < 30; ++k)
                s.add(O(N("rock", k), "sphere", {{"color", "#5a4a3a"}, {"flat", true}, {"segments", 6}, {"x", (k % 2 ? 1 : -1) * (1.3 + 0.4 * rnd(k, 1))}, {"y", (rnd(k, 2) - 0.5) * 2}, {"z", -2 + 2.5 * rnd(k, 3)},
                                                 {"scale", 0.5 + 0.5 * rnd(k, 4)}}));
            s.add(O(S("floor"), "plane", {{"color", "#3a3028"}, {"floor", true}, {"y", -0.75}, {"scale", 8}}));
            const double f = 0.75 + 0.25 * std::abs(std::sin(s.t * 11) * std::cos(s.t * 7));
            s.add(O(S("torch"), "light", {{"color", "#ff9a40"}, {"range", 3.2 * f}, {"x", -0.5}, {"y", 0.1}, {"z", -0.9}}));
            s.add(O(S("flame"), "cone", {{"color", "#ffa040"}, {"unlit", true}, {"segments", 6}, {"x", -0.5}, {"y", 0.05}, {"z", -0.6}, {"sx", 0.06}, {"sy", 0.15 * f}, {"sz", 0.06}}));
            const double c = s.num("creep") * frac(s.t / 16);
            s.camera = looking(0, 0, 1.2 - 1.2 * c, 0, 0, -2);
        });
    add(list, "sunset_beach", "3D Sunset Beach", "Worlds", "The picture is the sun, sinking into a mirror-calm sea between two palm trees and rising again.", {everyParam(16)},
        [](Scene& s) {
            s.more[S("sky")] = M({{"top", "#2a1a5a"}, {"horizon", "#ff8a40"}});
            s.more[S("light")] = M({{"x", 0}, {"y", -0.2}, {"z", 1}, {"ambient", 0.4}, {"color", "#ffc090"}});
            s.add(O(S("sea"), "plane", {{"color", "#2a2a5a"}, {"floor", true}, {"mirror", 0.6}, {"y", -0.2}, {"z", -6}, {"sx", 30}, {"sz", 12}}));
            s.add(O(S("sand"), "plane", {{"color", "#d8b070"}, {"floor", true}, {"y", -0.19}, {"z", 0.5}, {"sx", 30}, {"sz", 2}}));
            const int sun = s.square();
            const double u = 0.5 + 0.5 * std::cos(2 * kPi * s.t / s.num("every"));
            s.add(card(S("sun"), sun, 2.2, 2.2, M({{"y", -0.8 + 2.2 * u}, {"z", -8}, {"unlit", true}})));
            for (int k = 0; k < 2; ++k) {
                const double x = k ? 1.05 : -1.1;
                for (int j = 0; j < 6; ++j)
                    s.add(O(N(k ? "tb" : "ta", j), "cylinder", {{"color", "#4a3020"}, {"segments", 6}, {"x", x + 0.03 * j * (k ? -1 : 1)}, {"y", -0.12 + 0.16 * j}, {"z", -0.8}, {"rz", (k ? 5 : -5)}, {"sx", 0.07}, {"sy", 0.17}, {"sz", 0.07}}));
                for (int j = 0; j < 6; ++j)
                    s.add(O(N(k ? "lb" : "la", j), "cube", {{"color", "#1a3a1a"}, {"x", x + 0.18 * (k ? -1 : 1) + 0.3 * std::cos(j)}, {"y", 0.84 + 0.03 * std::sin(s.t + j)}, {"z", -0.8 + 0.3 * std::sin(j)},
                                                            {"ry", j * 60.0}, {"rz", -25}, {"sx", 0.6}, {"sy", 0.03}, {"sz", 0.16}}));
            }
            s.camera = looking(0, 0.25, 1.3, 0, 0.3, -6);
        });
    add(list, "forest_path", "3D Forest Path", "Worlds", "You walk down a forest path under falling leaves towards the picture hung between the trees.", {num("speed", "Walk", 0, 2, 0.5, 2)},
        [](Scene& s) {
            s.more[S("biome")] = S("forest");
            const double walk = frac(s.t * s.num("speed") / 16) * 4;
            for (int k = 0; k < 16; ++k)
                tree(s, N("tree", k), (k % 2 ? 1 : -1) * (1.0 + 0.3 * rnd(k, 1)), 1 - (k / 2) * 1.1, 2.0 + 0.6 * rnd(k, 2));
            s.add(O(S("path"), "plane", {{"color", "#7a6040"}, {"floor", true}, {"y", 0.01}, {"z", -3}, {"sx", 0.9}, {"sz", 12}}));
            s.add(rod(S("rope"), QVector3D(-1, 1.5f, -5.5f), QVector3D(1, 1.5f, -5.5f), 0.015, {{"color", "#c0a070"}}));
            s.add(card(S("banner"), 0, 0.9 * s.A, 0.9, M({{"y", 1.0}, {"z", -5.5}, {"double_sided", true}})));
            s.camera = looking(0.05 * std::sin(s.t * kPi), 0.75 + 0.02 * std::abs(std::sin(s.t * kPi)), 1.5 - walk, 0, 0.9, -6);
        });
    add(list, "swamp", "3D Swamp", "Worlds", "The picture stands on a raft in a misty swamp, reflected in the black water, fireflies drifting.", {num("flies", "Fireflies", 0, 60, 30, 0)},
        [](Scene& s) {
            s.more[S("biome")] = S("swamp");
            s.add(O(S("raft"), "cube", {{"color", "#4a3a24"}, {"y", 0.02 + 0.02 * std::sin(s.t)}, {"z", -2}, {"sx", 1.4}, {"sy", 0.06}, {"sz", 0.7}}));
            s.add(card(S("picture"), 0, 0.7 * s.A, 0.7, M({{"y", 0.42 + 0.02 * std::sin(s.t)}, {"z", -2}, {"double_sided", true}})));
            for (int k = 0; k < 6; ++k)
                tree(s, N("dead", k), (k % 2 ? 1 : -1) * (1.5 + 0.8 * k * 0.3), -2.5 - k * 0.6, 1.8, "#2a3020");
            for (int k = 0; k < int(s.num("flies")); ++k)
                s.add(O(N("fly", k), "cube", {{"color", "#e0ff60"}, {"unlit", true}, {"opacity", 0.5 + 0.5 * std::sin(s.t * 5 + k)}, {"x", 2.4 * std::sin(s.t * 0.2 + k * 1.3)},
                                              {"y", 0.3 + 0.6 * rnd(k, 1) + 0.1 * std::sin(s.t + k)}, {"z", -1 - 2 * rnd(k, 2)}, {"scale", 0.02}}));
            s.camera = looking(0.2 * std::sin(s.t * kPi / 16), 0.45, 0.4, 0, 0.35, -2);
        });
    add(list, "skydive", "3D Sky Dive", "Worlds", "You fall through the clouds beside the picture, which tumbles and flaps in the wind high above the fields.", {num("tumble", "Tumble", 0, 1, 0.5, 2)},
        [](Scene& s) {
            s.more[S("sky")] = M({{"top", "#2a6ad0"}, {"horizon", "#bfe0ff"}});
            s.add(O(S("fields"), "plane", {{"texture", "checker"}, {"checks", 12}, {"color", "#4a8a3a"}, {"color2", "#8aa04a"}, {"floor", true}, {"y", -30}, {"scale", 80}}));
            for (int k = 0; k < 14; ++k) {
                const double q = frac(s.t * 0.12 + rnd(k, 1));
                s.add(O(N("cloud", k), "sphere", {{"color", "#ffffff"}, {"opacity", 0.85}, {"segments", 8}, {"x", (rnd(k, 2) - 0.5) * 5}, {"y", -6 + 8 * q}, {"z", -1 - 3 * rnd(k, 3)},
                                                  {"sx", 1.2}, {"sy", 0.5}, {"sz", 0.8}}));
            }
            const double tb = s.num("tumble");
            hung(s, S("diver"), 0, 0.6 * s.A, 0.6, M({{"x", 0.08 * std::sin(s.t * 0.9)}, {"rx", -45 + 20 * tb * std::sin(s.t * 1.3)}, {"ry", 25 * tb * std::sin(s.t * 0.7)}, {"rz", 12 * tb * std::sin(s.t * 2.1)}}));
            s.camera = looking(0, 0.8, 0.8, 0, 0, 0, 60);
        });
}

void addShatter(std::vector<EffectDef>& list)
{
    add(list, "explode", "3D Explode", "Shatter", "The picture blows apart into spinning tiles on the beat and pulls itself back together.",
        {everyParam(2), num("force", "Force", 0, 3, 1.2, 2), num("columns", "Columns", 2, 32, 16, 0), num("rows", "Rows", 2, 18, 9, 0)},
        [](Scene& s) {
            const int cols = gridCols(s, 32), rows = gridRows(s, cols, 600);
            const double u = frac(s.t / s.num("every")), e = u < 0.25 ? easeOut(u / 0.25) : 1 - easeInOut((u - 0.25) / 0.75), f = s.num("force") * e;
            pieces(s, cols, rows, "plane", 0, [&](int, int, int k, double x0, double y0) {
                return M({{"x", x0 * (1 + f * (0.8 + rnd(k, 1)))}, {"y", y0 * (1 + f * (0.8 + rnd(k, 2)))}, {"z", f * (0.5 * rnd(k, 3) - 0.9)}, {"ry", f * 260 * (rnd(k, 4) - 0.5)}, {"double_sided", true}});
            });
        });
    add(list, "glass_smash", "3D Glass Smash", "Shatter", "The picture shatters like glass on the beat: the pieces drop and tumble away, and it's whole again for the next hit.",
        {everyParam(4), num("columns", "Columns", 2, 32, 14, 0), num("rows", "Rows", 2, 18, 8, 0)},
        [](Scene& s) {
            const int cols = gridCols(s, 32), rows = gridRows(s, cols, 600);
            const double u = frac(s.t / s.num("every"));
            const double fallFor = std::max(0.0, std::min(u, 0.6) - 0.05) * 2, back = 1 - easeInOut(clamp01((u - 0.6) / 0.4));
            pieces(s, cols, rows, "plane", 0, [&](int, int j, int k, double x0, double y0) {
                const double t = std::max(0.0, fallFor - 0.15 * rnd(k, 1) - 0.05 * j) * back;
                return M({{"x", x0 + 0.3 * t * (rnd(k, 2) - 0.5)}, {"y", y0 - 0.6 * t * t}, {"z", -0.3 * t * rnd(k, 3)}, {"ry", 200 * t * (rnd(k, 4) - 0.5)}, {"double_sided", true}});
            });
        });
    add(list, "tile_vortex", "3D Tile Vortex", "Shatter", "The tiles of the picture swirl round its middle like water down a drain, the middle turning most, then unwind.",
        {everyParam(4), num("twist", "Twist", 0, 720, 300, 0, "°"), num("columns", "Columns", 2, 32, 20, 0), num("rows", "Rows", 2, 18, 11, 0)},
        [](Scene& s) {
            const int cols = gridCols(s, 32), rows = gridRows(s, cols, 600);
            const double m = bump(frac(s.t / s.num("every")));
            pieces(s, cols, rows, "plane", 0, [&](int, int, int, double x0, double y0) {
                const double r = std::hypot(x0, y0), a = s.num("twist") * kPi / 180 * m * std::max(0.0, 1.1 - r), c = std::cos(a), sn = std::sin(a);
                return M({{"x", x0 * c - y0 * sn}, {"y", x0 * sn + y0 * c}, {"z", 0.3 * m * (1.1 - r)}});
            });
        });
    add(list, "magnet", "3D Magnet", "Shatter", "An invisible magnet circles the picture, dragging its tiles after it, hardest on the beat.",
        {num("pull", "Pull", 0, 1, 0.5, 2), num("columns", "Columns", 2, 32, 24, 0), num("rows", "Rows", 2, 18, 14, 0)},
        [](Scene& s) {
            const int cols = gridCols(s, 32), rows = gridRows(s, cols, 600);
            const double px = 0.5 * std::cos(s.t * kPi / 4), py = 0.25 * std::sin(s.t * kPi / 4), k = s.num("pull") * (0.4 + 0.6 * hit(s.t, 3));
            pieces(s, cols, rows, "plane", 0, [&](int, int, int, double x0, double y0) {
                const double dx = px - x0, dy = py - y0, f = std::min(0.9, 1.5 * k / (1 + (dx * dx + dy * dy) * 8));
                return M({{"x", x0 + dx * f}, {"y", y0 + dy * f}, {"z", 0.3 * f}, {"ry", 70 * f * (dx > 0 ? 1 : -1)}, {"double_sided", true}});
            });
        });
    add(list, "domino_wall", "3D Domino Wall", "Shatter", "The picture in tall strips that topple back one after another like dominoes, then stand up again.",
        {everyParam(8), num("strips", "Strips", 4, 48, 20, 0)},
        [](Scene& s) {
            const int n = int(std::lround(s.num("strips")));
            const double u = frac(s.t / s.num("every")), w = s.A / n;
            for (int i = 0; i < n; ++i) {
                const double fall = clamp01((u - 0.05 - 0.4 * i / n) / 0.12), up = clamp01((u - 0.6 - 0.3 * i / n) / 0.12), a = -78 * easeIn(fall) * (1 - easeOut(up));
                const QString id = N("dom", i);
                s.add(empty(id, M({{"x", -s.A / 2 + (i + 0.5) * w}, {"y", -0.5}, {"rx", a}})));
                s.add(O(id + S("b"), "cube", {{"parent", id}, {"texture", at(s.part(double(i) / n, 0, 1.0 / n, 1))}, {"y", 0.5}, {"z", -0.03}, {"sx", w * 0.96}, {"sy", 1}, {"sz", 0.06}}));
            }
            s.camera = looking(0.6, 0.4, kNear + 0.3, 0, -0.1, -0.3);
        });
    add(list, "sand_blow", "3D Sand Blow", "Shatter", "The picture turns to sand and blows away to the right in a swirl, then blows back together.",
        {everyParam(8), num("columns", "Columns", 8, 32, 32, 0), num("rows", "Rows", 4, 18, 18, 0)},
        [](Scene& s) {
            const int cols = gridCols(s, 32), rows = gridRows(s, cols, 600);
            const double u = frac(s.t / s.num("every"));
            pieces(s, cols, rows, "plane", 0, [&](int i, int, int k, double x0, double y0) {
                const double go = clamp01(clamp01(u / 0.45) * 2.2 - double(i) / cols - 0.2 * rnd(k, 1)), back = clamp01(clamp01((u - 0.55) / 0.45) * 2.2 - (1 - double(i) / cols) - 0.2 * rnd(k, 2));
                const double m = easeIn(go) * (1 - easeOut(back));
                return M({{"x", x0 + 2.5 * m}, {"y", y0 + 0.6 * m * std::sin(k * 1.3 + m * 6)}, {"z", 0.8 * m * rnd(k, 3)}, {"ry", 300 * m}, {"double_sided", true}});
            });
        });
    add(list, "piano_keys", "3D Piano Keys", "Shatter", "The picture in strips that press down like piano keys as the beat plays them.",
        {num("keys", "Keys", 6, 48, 24, 0), num("press", "Press", 0, 40, 18, 0, "°")},
        [](Scene& s) {
            const int n = int(std::lround(s.num("keys")));
            const double w = s.A / n, h = 0.5 * std::floor(s.t * 2);
            for (int i = 0; i < n; ++i) {
                const double on = std::max(rnd(i, int(h * 2)) > 0.72 ? hit(s.t * 2, 4) : 0.0, rnd(i, int(h * 2) - 1) > 0.72 ? hit(s.t * 2 + 1, 4) * 0.4 : 0.0);
                const QString id = N("key", i);
                s.add(empty(id, M({{"x", -s.A / 2 + (i + 0.5) * w}, {"y", 0.5}, {"rx", s.num("press") * on}})));
                s.add(O(id + S("k"), "cube", {{"parent", id}, {"texture", at(s.part(double(i) / n, 0, 1.0 / n, 1))}, {"y", -0.5}, {"sx", w * 0.94}, {"sy", 1}, {"sz", 0.04}}));
            }
            s.camera = looking(0, 0.5, kNear + 0.25, 0, 0, -0.2);
        });
    add(list, "spin_rings", "3D Spin Rings", "Shatter", "The picture in square rings, one inside another, that each turn round on the beat, some one way, some the other.",
        {num("rings", "Rings", 2, 8, 5, 0), num("snap", "Turn", 0.05, 1, 0.4, 2)},
        [](Scene& s) {
            const int n = int(std::lround(s.num("rings")));
            for (int r = 0; r < n; ++r) {
                const double o = 0.5 * (n - r) / n, i = 0.5 * (n - r - 1) / n, turn = 90 * std::max(0.0, landed(s.t / (1 + r % 2) - r * 0.07, s.num("snap"))) * (r % 2 ? 1 : -1);
                const QString id = N("ring", r);
                s.add(empty(id, M({{"rz", turn}, {"z", 0.002 * r}})));
                // (top and bottom bands full width, the sides between them; fractions of the frame from its middle)
                const double parts[4][4] = {{-o, -o, 2 * o, o - i}, {-o, i, 2 * o, o - i}, {-o, -i, o - i, 2 * i}, {i, -i, o - i, 2 * i}};
                for (int k = 0; k < 4; ++k) {
                    const double x = parts[k][0], y = parts[k][1], w = parts[k][2], h = parts[k][3];
                    if (w <= 0 || h <= 0)
                        continue;
                    s.add(card(id + S("_") + QString::number(k), s.part(0.5 + x, 0.5 + y, w, h), w * s.A, h,
                               M({{"parent", id}, {"x", (x + w / 2) * s.A}, {"y", -(y + h / 2)}})));
                }
            }
        });
    add(list, "unfold_box", "3D Unfold Box", "Shatter", "The picture cut out like a box's net folds itself up into a box that turns round, then lays itself flat again.",
        {everyParam(8)},
        [](Scene& s) {
            const double u = frac(s.t / s.num("every")), th = 90 * easeInOut(clamp01(bump(u) * 1.6)), w = s.A / 4, h = 1.0 / 3;
            s.add(empty(S("box"), M({{"ry", 60 * std::sin(2 * kPi * u) * (th / 90)}, {"rx", 20 * th / 90}})));
            s.add(card(S("base"), s.part(0.25, 1 / 3.0, 0.25, 1 / 3.0), w, h, M({{"parent", "box"}})));
            auto flap = [&](const char* id, const QString& parent, double hx, double hy, double tx, double ty, KV turn, double px, double py) {
                QJsonObject e = M(turn);
                e[S("parent")] = parent;
                e[S("x")] = hx;
                e[S("y")] = hy;
                s.add(empty(S(id), e));
                s.add(card(S(id) + S("c"), s.part(px, py, 0.25, 1 / 3.0), w, h, M({{"parent", id}, {"x", tx}, {"y", ty}})));
            };
            flap("left", S("box"), -w / 2, 0, -w / 2, 0, {{"ry", -th}}, 0, 1 / 3.0);
            flap("right", S("box"), w / 2, 0, w / 2, 0, {{"ry", th}}, 0.5, 1 / 3.0);
            flap("far", S("right"), w, 0, w / 2, 0, {{"ry", th}}, 0.75, 1 / 3.0);
            flap("top", S("box"), 0, h / 2, 0, h / 2, {{"rx", -th}}, 0.25, 0);
            flap("bottom", S("box"), 0, -h / 2, 0, -h / 2, {{"rx", th}}, 0.25, 2 / 3.0);
            for (int k = 0; k < 6 && th < 8; ++k) // (the corners of the net, gone once it folds)
                s.add(card(N("rest", k), s.part(k % 3 == 0 ? 0 : k % 3 == 1 ? 0.5 : 0.75, k < 3 ? 0 : 2 / 3.0, 0.25, 1 / 3.0), w, h,
                           M({{"x", (k % 3 == 0 ? -1.5 : k % 3 == 1 ? 0.5 : 1.5) * w}, {"y", (k < 3 ? 1 : -1) * h}, {"z", -0.01}})));
            s.camera = looking(0, 0, kNear - 0.55 * th / 90, 0, 0, -0.2);
        });
    add(list, "zigzag_fold", "3D Zigzag Fold", "Shatter", "The picture folds up in a zigzag like a paper fan on the beat and opens out again.",
        {num("folds", "Folds", 2, 24, 10, 0), num("fold", "Fold", 0, 85, 60, 0, "°")},
        [](Scene& s) {
            const int n = int(std::lround(s.num("folds")));
            const double a = s.num("fold") * (0.25 + 0.75 * hit(s.t, 2.5)) * kPi / 180, w = s.A / n, cw = w * std::cos(a), total = cw * n;
            for (int i = 0; i < n; ++i) {
                const double x = -total / 2 + (i + 0.5) * cw; // (the strips meet at their edges, folded alternately)
                s.add(card(N("fold", i), s.part(double(i) / n, 0, 1.0 / n, 1), w, 1, M({{"x", x}, {"ry", (i % 2 ? 1 : -1) * a * 180 / kPi}})));
            }
            s.camera = looking(0, 0.15, kNear + 0.1, 0, 0, 0);
        });
    add(list, "equalizer_wall", "3D Equalizer Wall", "Shatter", "The picture in tiles whose columns jump out like the bars of a graphic equalizer to the beat.",
        {num("columns", "Columns", 4, 32, 16, 0), num("rows", "Rows", 3, 18, 9, 0), num("push", "Push", 0, 0.6, 0.18, 2)},
        [](Scene& s) {
            const int cols = gridCols(s, 32), rows = gridRows(s, cols, 600);
            const double b = std::floor(s.t * 2), u = frac(s.t * 2);
            pieces(s, cols, rows, "plane", 0, [&](int i, int j, int, double x0, double y0) {
                const double lv = (rnd(i, int(b)) * (1 - u) + rnd(i, int(b) + 1) * u) * (0.5 + 0.5 * hit(s.t, 3)), on = double(rows - j) / rows <= lv ? 1 : 0;
                return M({{"x", x0}, {"y", y0}, {"z", s.num("push") * on}, {"color", on ? "#ffffff" : "#808080"}});
            });
            s.camera = looking(0.7, 0.2, kNear + 0.1, 0, 0, 0);
        });
    add(list, "jigsaw_scatter", "3D Jigsaw Scatter", "Shatter", "The picture's pieces lie scattered round the room and fly in one by one to put it together, then scatter again.",
        {everyParam(8), num("columns", "Columns", 2, 16, 8, 0), num("rows", "Rows", 2, 9, 5, 0)},
        [](Scene& s) {
            const int cols = gridCols(s, 16), rows = gridRows(s, cols, 144);
            const double u = frac(s.t / s.num("every"));
            pieces(s, cols, rows, "cube", 0.08, [&](int, int, int k, double x0, double y0) {
                const double order = rnd(k, 9), in = easeInOut(clamp01((u - 0.6 * order) / 0.2)), out = easeIn(clamp01((u - 0.9) / 0.1)), m = 1 - in + out;
                return M({{"x", x0 + m * (rnd(k, 1) - 0.5) * 3}, {"y", y0 + m * (rnd(k, 2) - 0.5) * 2}, {"z", -m * 2 * rnd(k, 3)}, {"rx", m * 300 * (rnd(k, 4) - 0.5)}, {"ry", m * 300 * (rnd(k, 5) - 0.5)}});
            });
        });
    add(list, "tile_swap", "3D Tile Swap", "Shatter", "Neighbouring tiles of the picture leapfrog over each other on every beat and back on the next.",
        {num("columns", "Columns", 2, 24, 12, 0), num("rows", "Rows", 2, 14, 7, 0)},
        [](Scene& s) {
            const int cols = gridCols(s, 24), rows = gridRows(s, cols, 400);
            const double w = s.A / cols, e = easeInOut(clamp01(frac(s.t) / 0.5)), odd = int(std::floor(s.t)) % 2;
            pieces(s, cols, rows, "plane", 0, [&](int i, int j, int, double x0, double y0) {
                if (cols % 2 && i == cols - 1)
                    return M({{"x", x0}, {"y", y0}});
                const double dir = (i % 2 ? -1 : 1), m = odd ? 1 - e : e, lift = bump(e) * 0.25 * ((i + j) % 2 ? 1 : -1);
                return M({{"x", x0 + dir * w * m}, {"y", y0}, {"z", lift}});
            });
        });
    add(list, "orbit_tiles", "3D Orbiting Tiles", "Shatter", "The picture's tiles lift off and go into orbit round its middle, the outer ones slowest, then settle back.",
        {everyParam(8), num("columns", "Columns", 2, 32, 16, 0), num("rows", "Rows", 2, 18, 9, 0)},
        [](Scene& s) {
            const int cols = gridCols(s, 32), rows = gridRows(s, cols, 600);
            const double u = frac(s.t / s.num("every")), m = easeInOut(clamp01(bump(u) * 1.5));
            pieces(s, cols, rows, "plane", 0, [&](int, int, int k, double x0, double y0) {
                const double r = std::hypot(x0, y0), a = 2 * kPi * u * (1.6 - r) * m * 2, c = std::cos(a), sn = std::sin(a);
                return M({{"x", x0 * c - y0 * sn * 0.6}, {"y", (x0 * sn * 0.6 + y0 * c)}, {"z", m * (0.6 * rnd(k, 1) - 0.1)}, {"ry", m * 40 * std::sin(a)}});
            });
        });
    add(list, "waterfall", "3D Waterfall", "Shatter", "The picture pours down in columns like a waterfall, each column falling at its own speed and spilling over the edge.",
        {num("speed", "Speed", 0, 2, 0.3, 2), num("columns", "Columns", 4, 32, 18, 0), num("rows", "Rows", 3, 18, 10, 0)},
        [](Scene& s) {
            const int cols = gridCols(s, 32), rows = gridRows(s, cols, 600);
            pieces(s, cols, rows, "plane", 0, [&](int i, int j, int, double x0, double) {
                const double q = frac((j + 0.5) / rows + s.t * s.num("speed") * (0.6 + 0.8 * rnd(i, 1))), y = 0.5 - q, over = std::max(0.0, -0.3 - y) / 0.2;
                return M({{"x", x0}, {"y", y}, {"z", -0.5 * over * over}, {"opacity", 1 - clamp01(over - 1)}});
            });
        });
    add(list, "tumble_blocks", "3D Tumble Blocks", "Shatter", "The picture on blocks that roll over a quarter turn in a wave across it on every beat.",
        {num("columns", "Columns", 2, 24, 12, 0), num("rows", "Rows", 2, 14, 7, 0), num("wave", "Wave", 0, 1, 0.5, 2)},
        [](Scene& s) {
            const int cols = gridCols(s, 24), rows = gridRows(s, cols, 400);
            pieces(s, cols, rows, "cube", 1, [&](int i, int j, int, double x0, double y0) {
                const double turn = std::max(0.0, landed(s.t - s.num("wave") * (i + j) / double(cols + rows), 0.4));
                return M({{"x", x0}, {"y", y0}, {"rx", 90 * turn}});
            });
            s.camera = looking(0.3, 0.3, kNear + 0.3, 0, 0, 0);
        });
    add(list, "exploded_view", "3D Exploded View", "Shatter", "The picture's tiles spread out in depth like an exploded diagram as the view swings round them.",
        {num("spread", "Spread", 0, 1.5, 0.5, 2), num("columns", "Columns", 2, 24, 10, 0), num("rows", "Rows", 2, 14, 6, 0)},
        [](Scene& s) {
            const int cols = gridCols(s, 24), rows = gridRows(s, cols, 400);
            const double d = s.num("spread") * (0.5 + 0.5 * hit(s.t, 2));
            pieces(s, cols, rows, "cube", 0.15, [&](int, int, int k, double x0, double y0) { return M({{"x", x0 * (1 + 0.15 * d)}, {"y", y0 * (1 + 0.15 * d)}, {"z", d * (rnd(k, 1) - 0.5)}}); });
            const double a = 0.6 * std::sin(s.t * kPi / 8);
            s.camera = looking(2.4 * std::sin(a), 0.3 * std::cos(a * 2), 2.4 * std::cos(a), 0, 0, 0);
        });
    add(list, "staircase", "3D Staircase", "Shatter", "The picture's strips step back into a staircase you look down, then fall flat again.",
        {everyParam(8), num("strips", "Steps", 3, 24, 10, 0)},
        [](Scene& s) {
            const int n = int(std::lround(s.num("strips")));
            const double m = easeInOut(clamp01(bump(frac(s.t / s.num("every"))) * 1.5)), h = 1.0 / n;
            for (int j = 0; j < n; ++j) {
                const double y = 0.5 - (j + 0.5) * h;
                s.add(card(N("step", j), s.part(0, double(j) / n, 1, 1.0 / n), s.A, h * 1.02, M({{"y", y + m * (n - 1 - j) * h * 0.2}, {"z", -m * j * 0.18}, {"rx", 90 - 50 * m}})));
            }
            s.camera = looking(0, 0.5 * m, kNear - 0.3 * m, 0, 0, -0.8 * m);
        });
    add(list, "spin_tiles", "3D Spin Tiles", "Shatter", "Every tile of the picture flips round on its own in a rolling wave, the picture on both sides.",
        {everyParam(2), num("columns", "Columns", 2, 24, 12, 0), num("rows", "Rows", 2, 14, 7, 0)},
        [](Scene& s) {
            const int cols = gridCols(s, 24), rows = gridRows(s, cols, 300);
            const double w = s.A / cols, h = 1.0 / rows;
            for (int j = 0; j < rows; ++j)
                for (int i = 0; i < cols; ++i) {
                    const int k = j * cols + i, pic = s.part(double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows);
                    const double ph = std::hypot(i - cols / 2.0, j - rows / 2.0) / 8, turn = std::max(0.0, landed(s.t / s.num("every") - ph, 0.5));
                    hung(s, N("tile", k), pic, w, h, M({{"x", -s.A / 2 + (i + 0.5) * w}, {"y", 0.5 - (j + 0.5) * h}, {"ry", 180 * turn}}));
                }
        });
    add(list, "black_hole", "3D Black Hole", "Shatter", "A black hole opens in the middle of the picture and sucks its tiles in, spiralling, then spits them back out.",
        {everyParam(8), num("columns", "Columns", 4, 32, 20, 0), num("rows", "Rows", 3, 18, 11, 0)},
        [](Scene& s) {
            const int cols = gridCols(s, 32), rows = gridRows(s, cols, 560);
            const double u = frac(s.t / s.num("every")), m = bump(u);
            pieces(s, cols, rows, "plane", 0, [&](int, int, int k, double x0, double y0) {
                const double r = std::hypot(x0, y0), q = clamp01(m * 1.25 - r * 0.7 + 0.1 * rnd(k, 1)), a = q * 4 * (1.2 - r), c = std::cos(a), sn = std::sin(a), f = 1 - q;
                return M({{"x", (x0 * c - y0 * sn) * f}, {"y", (x0 * sn + y0 * c) * f}, {"z", -0.6 * q}, {"opacity", 1 - q * q}});
            });
            s.add(O(S("hole"), "sphere", {{"color", "#000000"}, {"unlit", true}, {"segments", 12}, {"z", 0.02}, {"scale", 0.22 * m}}));
            for (int k = 0; k < 30; ++k) {
                const double a = 2 * kPi * k / 30 + s.t * 3;
                s.add(O(N("disk", k), "cube", {{"color", k % 2 ? "#ffa040" : "#ffe080"}, {"unlit", true}, {"x", 0.2 * m * std::cos(a)}, {"y", 0.07 * m * std::sin(a)}, {"z", 0.03 + 0.05 * m * std::sin(a)}, {"scale", 0.02 * m}}));
            }
        });
}

void addArcade(std::vector<EffectDef>& list)
{
    add(list, "alien_wave", "3D Alien Wave", "Arcade", "Rows of blocky aliens step across the picture on the beat while a little ship below zaps them.", {fx::color("aliens", "Alien colour", 0x60ff60)},
        [](Scene& s) {
            s.add(card(S("screen"), 0, s.A, 1, M({{"z", -0.4}, {"color", "#909090"}})));
            const double step = std::floor(s.t), side = int(step / 8) % 2 ? -1 : 1, x0 = side * (std::fmod(step, 8.0) - 4) * 0.05, drop = std::floor(step / 8) * 0.04;
            const int dead = int(std::fmod(step, 40.0));
            for (int r = 0; r < 4; ++r)
                for (int c = 0; c < 8; ++c) {
                    const int k = r * 8 + c;
                    if (int(rnd(k, 3) * 40) < dead)
                        continue;
                    const double x = x0 + (c - 3.5) * 0.17, y = 0.38 - r * 0.12 - std::fmod(drop, 0.2), legs = int(step) % 2 ? 1 : -1;
                    s.add(O(N("alien", k), "cube", {{"color", hue(100 + r * 50)}, {"unlit", true}, {"x", x}, {"y", y}, {"sx", 0.09}, {"sy", 0.05}, {"sz", 0.04}}));
                    s.add(O(N("legs", k), "cube", {{"color", hue(100 + r * 50)}, {"unlit", true}, {"x", x + 0.015 * legs}, {"y", y - 0.035}, {"sx", 0.1}, {"sy", 0.02}, {"sz", 0.04}}));
                }
            const double sx = 0.6 * std::sin(s.t * 0.7);
            s.add(O(S("ship"), "pyramid", {{"color", "#40c0ff"}, {"x", sx}, {"y", -0.42}, {"sx", 0.12}, {"sy", 0.08}, {"sz", 0.06}}));
            if (frac(s.t) < 0.25)
                s.add(rod(S("zap"), QVector3D(float(sx), -0.36f, 0), QVector3D(float(sx), 0.5f, 0), 0.012, {{"color", "#ffffff"}, {"unlit", true}}));
        });
    add(list, "brick_breaker", "3D Brick Breaker", "Arcade", "The picture is a wall of bricks: a ball bounces about knocking them out one by one, and the wall comes back.",
        {everyParam(16), num("columns", "Columns", 4, 16, 10, 0), num("rows", "Rows", 2, 10, 6, 0)},
        [](Scene& s) {
            const int cols = gridCols(s, 16), rows = gridRows(s, cols, 160);
            const double u = frac(s.t / s.num("every"));
            pieces(s, cols, rows, "cube", 0.3, [&](int, int, int k, double x0, double y0) {
                if (rnd(k, 5) * 0.9 < u) // (knocked out, in a random order, over the loop)
                    return QJsonObject();
                return M({{"x", x0}, {"y", 0.08 + y0}});
            }, 0.85);
            const double bx = -s.A * 0.45 + s.A * 0.9 * tri(s.t * 0.23), by = -0.4 + 0.9 * tri(s.t * 0.31);
            s.add(O(S("ball"), "sphere", {{"color", "#ffffff"}, {"segments", 8}, {"x", bx}, {"y", by}, {"z", 0.05}, {"scale", 0.05}}));
            s.add(O(S("paddle"), "cube", {{"color", "#e04040"}, {"x", bx * 0.9}, {"y", -0.45}, {"z", 0.05}, {"sx", 0.25}, {"sy", 0.04}, {"sz", 0.05}}));
        });
    add(list, "endless_runner", "3D Endless Runner", "Arcade", "A blocky runner races down a corridor paved with the picture, jumping the obstacles on the beat.", {num("speed", "Speed", 0, 4, 1.5, 2)},
        [](Scene& s) {
            const double run = s.t * s.num("speed");
            for (int k = 0; k < 12; ++k) {
                const double z = 1 - (k + 1 - frac(run)) * 1.0;
                s.add(O(N("tile", k), "plane", {{"texture", "@0"}, {"floor", true}, {"y", -0.5}, {"z", z}, {"sx", 1.2}, {"sz", 1.0}}));
                s.add(O(N("wallL", k), "cube", {{"color", hue(200 + 10 * k, 120, 160)}, {"x", -0.7}, {"y", -0.1}, {"z", z}, {"sx", 0.1}, {"sy", 0.8}, {"sz", 0.98}}));
                s.add(O(N("wallR", k), "cube", {{"color", hue(200 + 10 * k, 120, 160)}, {"x", 0.7}, {"y", -0.1}, {"z", z}, {"sx", 0.1}, {"sy", 0.8}, {"sz", 0.98}}));
                if ((k + int(std::floor(run))) % 4 == 0)
                    s.add(O(N("block", k), "cube", {{"color", "#e04040"}, {"y", -0.4}, {"z", z}, {"sx", 0.9}, {"sy", 0.2}, {"sz", 0.2}}));
            }
            const double u = frac(run / 4 + 0.15), jump = u < 0.3 ? 0.45 * std::sin(kPi * u / 0.3) : 0, stride = std::sin(s.t * 12);
            s.add(empty(S("runner"), M({{"y", -0.5 + jump}, {"z", -0.3}})));
            s.add(O(S("body"), "cube", {{"parent", "runner"}, {"color", "#40a0ff"}, {"y", 0.2}, {"sx", 0.14}, {"sy", 0.2}, {"sz", 0.1}}));
            s.add(O(S("head"), "cube", {{"parent", "runner"}, {"color", "#f0c090"}, {"y", 0.37}, {"scale", 0.11}}));
            for (int k = 0; k < 2; ++k)
                s.add(O(N("leg", k), "cube", {{"parent", "runner"}, {"color", "#303040"}, {"x", k ? 0.04 : -0.04}, {"y", 0.05}, {"z", 0.05 * stride * (k ? 1 : -1)}, {"sx", 0.05}, {"sy", 0.12}, {"sz", 0.05}}));
            s.camera = looking(0, 0.15, 0.9, 0, -0.2, -2);
        });
    add(list, "shooting_gallery", "3D Shooting Gallery", "Arcade", "Targets of the picture slide past in rows and get knocked flat on the beat, then pop back up.", {num("speed", "Speed", 0, 2, 0.5, 2)},
        [](Scene& s) {
            s.add(O(S("back"), "cube", {{"color", "#5a2020"}, {"z", -0.5}, {"sx", 3}, {"sy", 2}, {"sz", 0.02}}));
            for (int r = 0; r < 3; ++r) {
                s.add(O(N("rail", r), "cube", {{"color", "#c0a040"}, {"y", 0.3 - r * 0.38 - 0.14}, {"z", -0.3}, {"sx", 3}, {"sy", 0.03}, {"sz", 0.06}}));
                for (int k = 0; k < 6; ++k) {
                    const int id = r * 6 + k;
                    const double x = std::fmod(k * 0.5 + s.t * s.num("speed") * (r % 2 ? 0.3 : -0.3) + 30, 3.0) - 1.5, hitNow = std::floor(s.t) == std::floor(rnd(id, 1) * 8 + std::floor(s.t / 8) * 8) ? 1 : 0;
                    const double down = hitNow * 85 * easeOut(clamp01(frac(s.t) / 0.2));
                    const QString e = N("target", id);
                    s.add(empty(e, M({{"x", x}, {"y", 0.3 - r * 0.38 - 0.12}, {"z", -0.28}, {"rx", -down}})));
                    s.add(card(e + S("c"), s.square(), 0.22, 0.22, M({{"parent", e}, {"y", 0.12}})));
                }
            }
        });
    add(list, "versus_fight", "3D Versus Fight", "Arcade", "Two blocky fighters trade punches on the beat in front of the picture, their health bars draining.", {fx::color("left", "Left colour", 0xe04040), fx::color("right", "Right colour", 0x4060e0)},
        [](Scene& s) {
            s.add(card(S("arena"), 0, 2 * s.A, 2, M({{"y", 0.4}, {"z", -2}, {"color", "#a0a0a0"}})));
            s.add(O(S("floor"), "plane", {{"color", "#3a3a40"}, {"floor", true}, {"y", -0.5}, {"scale", 8}}));
            for (int f = 0; f < 2; ++f) {
                const double side = f ? 1 : -1, punch = (int(std::floor(s.t)) % 2 == f) ? bump(clamp01(frac(s.t) / 0.4)) : 0, hurt = (int(std::floor(s.t)) % 2 != f) ? bump(clamp01((frac(s.t) - 0.15) / 0.4)) : 0;
                const QString id = N("fighter", f), c = s.color(f ? "right" : "left");
                s.add(empty(id, M({{"x", side * (0.38 - 0.06 * hurt)}, {"y", -0.5 + 0.03 * std::abs(std::sin(s.t * kPi * 2))}, {"z", -0.4}, {"ry", side * -90}, {"rz", side * 8 * hurt}})));
                s.add(O(id + S("b"), "cube", {{"parent", id}, {"color", c}, {"y", 0.35}, {"sx", 0.12}, {"sy", 0.3}, {"sz", 0.2}}));
                s.add(O(id + S("h"), "cube", {{"parent", id}, {"color", "#f0c090"}, {"y", 0.6}, {"scale", 0.14}}));
                s.add(O(id + S("a"), "cube", {{"parent", id}, {"color", c}, {"y", 0.42}, {"z", 0.12 + 0.2 * punch}, {"sx", 0.06}, {"sy", 0.06}, {"sz", 0.22}}));
                for (int k = 0; k < 2; ++k)
                    s.add(O(id + S("l") + QString::number(k), "cube", {{"parent", id}, {"color", "#303040"}, {"z", k ? 0.05 : -0.05}, {"y", 0.1}, {"sx", 0.07}, {"sy", 0.2}, {"sz", 0.07}}));
                const double life = 1 - 0.5 * frac(s.t / 32) - 0.05 * f;
                s.add(O(N("bar", f), "cube", {{"color", "#40e040"}, {"unlit", true}, {"x", side * (0.15 + 0.35 * life)}, {"y", 0.45}, {"z", 0.1}, {"sx", 0.7 * life}, {"sy", 0.04}, {"sz", 0.01}}));
                s.add(O(N("barbg", f), "cube", {{"color", "#802020"}, {"unlit", true}, {"x", side * 0.5}, {"y", 0.45}, {"z", 0.095}, {"sx", 0.72}, {"sy", 0.05}, {"sz", 0.01}}));
            }
            s.camera = looking(0, 0.05, 1.5, 0, 0, -0.4);
        });
    add(list, "falling_blocks", "3D Falling Blocks", "Arcade", "Blocks of four cubes wrapped in the picture fall into a well and stack up, a new one every bar.", {everyParam(2)},
        [](Scene& s) {
            static const int shapes[7][4][2] = {{{0, 0}, {1, 0}, {2, 0}, {3, 0}}, {{0, 0}, {1, 0}, {0, 1}, {1, 1}}, {{0, 0}, {1, 0}, {2, 0}, {1, 1}}, {{0, 0}, {1, 0}, {1, 1}, {2, 1}},
                                                 {{1, 0}, {2, 0}, {0, 1}, {1, 1}}, {{0, 0}, {0, 1}, {1, 0}, {2, 0}}, {{0, 0}, {1, 0}, {2, 0}, {2, 1}}};
            const double c = 0.1;
            const int pic = s.square();
            s.add(O(S("well"), "cube", {{"color", "#1a1a2a"}, {"y", 0}, {"z", -0.06}, {"sx", 10 * c + 0.04}, {"sy", 1.0}, {"sz", 0.02}}));
            const int n = int(std::floor(s.t / s.num("every"))) % 12;
            int heights[10] = {0};
            for (int p = 0; p <= n; ++p) {
                const int sh = int(rnd(p, 1) * 7) % 7, col = int(rnd(p, 2) * 7);
                int base = 0;
                for (int b = 0; b < 4; ++b)
                    base = std::max(base, heights[col + shapes[sh][b][0]] - shapes[sh][b][1]);
                const double fall = p == n ? (1 - easeIn(clamp01(frac(s.t / s.num("every")) / 0.8))) * (9 - base) : 0;
                for (int b = 0; b < 4; ++b) {
                    const int x = col + shapes[sh][b][0], y = base + shapes[sh][b][1];
                    if (p < n || fall <= 0)
                        heights[x] = std::max(heights[x], y + 1);
                    s.add(O(N("cube", p * 4 + b), "cube", {{"texture", at(pic)}, {"color", hue(sh * 50.0, 80)}, {"x", (x - 4.5) * c}, {"y", -0.5 + (y + 0.5 + fall) * c}, {"scale", c * 0.96}}));
                }
            }
            s.camera = looking(0.25, 0.1, kNear * 0.95, 0, 0, 0);
        });
    add(list, "claw_machine", "3D Claw Machine", "Arcade", "In a glass arcade cabinet a claw drops onto a pile of picture cubes, grabs one and lifts it out.", {everyParam(4)},
        [](Scene& s) {
            const double u = frac(s.t / s.num("every")), down = u < 0.4 ? easeInOut(u / 0.4) : u < 0.5 ? 1 : 1 - easeInOut((u - 0.5) / 0.4), x = 0.15 * std::sin(2 * kPi * std::floor(s.t / s.num("every")) * 0.37);
            const double cy = 0.45 - 0.62 * down, grip = u > 0.4 && u < 0.95 ? 1 : 0;
            const int pic = s.square();
            for (int k = 0; k < 14; ++k)
                s.add(O(N("prize", k), "cube", {{"texture", at(pic)}, {"x", (k % 5 - 2) * 0.15 + 0.03 * rnd(k, 1)}, {"y", -0.4 + (k / 5) * 0.12}, {"z", -0.3 + 0.2 * rnd(k, 2)}, {"rx", 30 * rnd(k, 3)}, {"ry", 50 * rnd(k, 4)}, {"scale", 0.12}}));
            if (grip)
                s.add(O(S("won"), "cube", {{"texture", at(pic)}, {"x", x}, {"y", cy - 0.12}, {"z", -0.3}, {"ry", 30 * s.t}, {"scale", 0.12}}));
            s.add(rod(S("cable"), QVector3D(float(x), 0.6f, -0.3f), QVector3D(float(x), float(cy), -0.3f), 0.01, {{"color", "#c0c0c0"}}));
            for (int k = 0; k < 3; ++k) {
                const double a = 2 * kPi * k / 3, open = grip ? 0.05 : 0.11;
                s.add(rod(N("finger", k), QVector3D(float(x), float(cy), -0.3f), QVector3D(float(x + open * std::cos(a)), float(cy - 0.14), float(-0.3 + open * std::sin(a))), 0.02, {{"color", "#e0e0e0"}, {"chrome", true}}));
            }
            s.add(O(S("glass"), "cube", {{"color", "#a0c8ff"}, {"opacity", 0.15}, {"unlit", true}, {"z", -0.3}, {"sx", 1.0}, {"sy", 1.1}, {"sz", 0.7}}));
            s.add(O(S("cabinet"), "cube", {{"color", "#c02060"}, {"y", -0.62}, {"z", -0.3}, {"sx", 1.1}, {"sy", 0.15}, {"sz", 0.75}}));
            s.camera = looking(0, 0.05, 1.5, 0, -0.05, -0.3);
        });
    add(list, "whack_mole", "3D Whack-a-Mole", "Arcade", "Moles with the picture for a face pop up out of holes on the beat and a mallet comes down on them.", {},
        [](Scene& s) {
            s.add(O(S("table"), "cube", {{"color", "#3a8a3a"}, {"y", -0.4}, {"sx", 1.6}, {"sy", 0.1}, {"sz", 1.0}}));
            const int pic = s.square(), b = int(std::floor(s.t)), who = int(rnd(b, 1) * 9) % 9;
            const double u = frac(s.t);
            for (int k = 0; k < 9; ++k) {
                const double x = (k % 3 - 1) * 0.45, z = (k / 3 - 1) * 0.3;
                s.add(O(N("hole", k), "disc", {{"color", "#101010"}, {"segments", 12}, {"x", x}, {"y", -0.349}, {"z", z}, {"scale", 0.2}}));
                const double up = k == who ? bump(clamp01(u / 0.8)) : 0;
                if (up > 0) {
                    s.add(O(N("mole", k), "cylinder", {{"color", "#7a5030"}, {"segments", 10}, {"x", x}, {"y", -0.35 + 0.1 * up}, {"z", z}, {"sx", 0.15}, {"sy", 0.2 * up}, {"sz", 0.15}}));
                    s.add(card(N("face", k), pic, 0.14, 0.14, M({{"x", x}, {"y", -0.33 + 0.18 * up}, {"z", z + 0.08}})));
                }
            }
            const double sw = clamp01((u - 0.35) / 0.15), mx = (who % 3 - 1) * 0.45, mz = (who / 3 - 1) * 0.3;
            s.add(empty(S("mallet"), M({{"x", mx + 0.35}, {"y", -0.1}, {"z", mz}, {"rz", 70 - 80 * easeIn(sw) * (u < 0.6 ? 1 : 1 - (u - 0.6) / 0.4)}})));
            s.add(O(S("handle"), "cylinder", {{"parent", "mallet"}, {"color", "#a07040"}, {"segments", 6}, {"x", -0.15}, {"rz", 90}, {"sx", 0.04}, {"sy", 0.35}, {"sz", 0.04}}));
            s.add(O(S("head"), "cylinder", {{"parent", "mallet"}, {"color", "#d03030"}, {"segments", 10}, {"x", -0.33}, {"sx", 0.12}, {"sy", 0.18}, {"sz", 0.12}}));
            s.camera = looking(0, 0.6, 1.3, 0, -0.35, 0);
        });
    add(list, "dogfight", "3D Dogfight", "Arcade", "Two little planes chase each other in loops round the picture, tracer fire flying.", {num("speed", "Speed", 0, 4, 1, 2)},
        [](Scene& s) {
            s.add(card(S("picture"), 0, 0.8 * s.A, 0.8, M({{"z", -0.6}})));
            for (int p = 0; p < 2; ++p) {
                const double a = s.t * s.num("speed") * 0.8 - p * 0.5;
                auto pos = [](double a) { return QVector3D(float(0.95 * std::sin(a)), float(0.45 * std::sin(2 * a)), float(-0.6 + 0.6 * std::cos(a))); };
                const QVector3D q = pos(a), d = pos(a + 0.05) - q;
                QJsonObject r = turnedAlong(d.x(), d.y(), d.z());
                r[S("x")] = q.x();
                r[S("y")] = q.y();
                r[S("z")] = q.z();
                r[S("rz")] = 30 * std::sin(a * 2);
                const QString id = N("plane", p), c = p ? "#d04040" : "#40a040";
                s.add(empty(id, r));
                s.add(O(id + S("f"), "cube", {{"parent", id}, {"color", c}, {"sx", 0.05}, {"sy", 0.05}, {"sz", 0.22}}));
                s.add(O(id + S("w"), "cube", {{"parent", id}, {"color", c}, {"z", 0.02}, {"sx", 0.32}, {"sy", 0.01}, {"sz", 0.06}}));
                s.add(O(id + S("t"), "cube", {{"parent", id}, {"color", c}, {"z", -0.1}, {"y", 0.03}, {"sx", 0.12}, {"sy", 0.04}, {"sz", 0.03}}));
                if (p == 1)
                    for (int k = 0; k < 6; ++k) {
                        const QVector3D b = q + d.normalized() * float(0.15 + 0.12 * (k + frac(s.t * 4)));
                        s.add(O(N("tracer", k), "cube", {{"color", "#ffe060"}, {"unlit", true}, {"x", b.x()}, {"y", b.y()}, {"z", b.z()}, {"scale", 0.015}}));
                    }
            }
        });
    add(list, "boss_battle", "3D Boss Battle", "Arcade", "The picture is the face of a giant boss block that bobs and fires at you, its health bar dropping with every beat.", {},
        [](Scene& s) {
            const int pic = s.square();
            const double hitNow = hit(s.t, 5), life = 1 - frac(s.t / 32);
            s.add(O(S("boss"), "cube", {{"texture", at(pic)}, {"color", hitNow > 0.6 ? "#ff8080" : "#ffffff"}, {"y", 0.05 + 0.05 * std::sin(s.t * 1.3)}, {"z", -0.8}, {"ry", 20 * std::sin(s.t * 0.4)},
                                        {"rx", -10 + 8 * hitNow}, {"scale", 0.7}}));
            for (int k = 0; k < 8; ++k) {
                const double q = frac(s.t * 0.5 + k / 8.0), a = 2 * kPi * k / 8;
                s.add(O(N("shot", k), "sphere", {{"color", "#ff4040"}, {"unlit", true}, {"segments", 6}, {"x", 0.6 * q * std::cos(a)}, {"y", 0.05 + 0.4 * q * std::sin(a)}, {"z", -0.8 + 2.0 * q}, {"scale", 0.05}}));
            }
            s.add(O(S("bar"), "cube", {{"color", "#e02020"}, {"unlit", true}, {"x", -0.6 * (1 - life)}, {"y", 0.47}, {"z", 0.1}, {"sx", 1.2 * life}, {"sy", 0.04}, {"sz", 0.01}}));
            s.add(O(S("barbg"), "cube", {{"color", "#301010"}, {"unlit", true}, {"y", 0.47}, {"z", 0.095}, {"sx", 1.22}, {"sy", 0.05}, {"sz", 0.01}}));
            s.camera = looking(0.04 * hitNow * std::sin(s.t * 50), 0, kNear, 0, 0, -0.8);
        });
    add(list, "tower_climb", "3D Tower Climb", "Arcade", "The view spirals up round a tall tower hung with the picture, past platforms jutting out of it.", {num("speed", "Climb", 0, 2, 0.5, 2)},
        [](Scene& s) {
            s.more[S("sky")] = M({{"top", "#1a3a8a"}, {"horizon", "#80b0e0"}});
            const double c = s.t * s.num("speed") * 0.25;
            s.add(O(S("tower"), "cylinder", {{"color", "#8a7a6a"}, {"segments", 12}, {"y", 0}, {"sx", 1}, {"sy", 30}, {"sz", 1}}));
            for (int k = 0; k < 24; ++k) {
                const double a = k * 50.0, y = -2 + k * 0.4;
                const QString id = N("ledge", k);
                s.add(empty(id, M({{"y", y}, {"ry", a}})));
                s.add(O(id + S("p"), "cube", {{"parent", id}, {"color", "#6a5a4a"}, {"z", 0.6}, {"sx", 0.4}, {"sy", 0.06}, {"sz", 0.3}}));
                if (k % 2 == 0)
                    s.add(card(id + S("c"), 0, 0.4 * s.A * 0.7, 0.4 * 0.7, M({{"parent", id}, {"y", 0.25}, {"z", 0.505}, {"ry", 0}})));
            }
            const double a = c * 2.5, y = -1.5 + std::fmod(c, 3.0) * 1.8;
            s.camera = looking(2.0 * std::sin(a), y + 0.3, 2.0 * std::cos(a), 0, y, 0, 50);
        });
    add(list, "snake_game", "3D Snake", "Arcade", "A snake of cubes slithers across the picture laid out like a game board and gulps an apple on the beat.", {num("length", "Length", 3, 40, 14, 0)},
        [](Scene& s) {
            s.add(O(S("board"), "plane", {{"texture", "@0"}, {"floor", true}, {"sx", s.A * 1.2}, {"sz", 1.2}}));
            auto at2 = [&](double t) { return QVector3D(float(0.8 * std::sin(t * 0.7) * s.A / 2), 0.04f, float(0.45 * std::sin(t * 1.1))); };
            for (int k = 0; k < int(s.num("length")); ++k) {
                const QVector3D p = at2(s.t - k * 0.07);
                s.add(O(N("seg", k), "cube", {{"color", k ? hue(110, 180, 200 - 3 * k) : "#2a9a2a"}, {"x", p.x()}, {"y", p.y()}, {"z", p.z()}, {"scale", k ? 0.07 : 0.09}}));
            }
            const QVector3D apple = at2(std::floor(s.t) + 1);
            s.add(O(S("apple"), "sphere", {{"color", "#e02020"}, {"segments", 8}, {"x", apple.x()}, {"y", 0.05}, {"z", apple.z()}, {"scale", 0.08 * (1 - 0.5 * clamp01(frac(s.t) * 2 - 1))}}));
            s.camera = looking(0, 1.0, 0.9, 0, 0, 0);
        });
    add(list, "paddle_ball", "3D Paddle Ball", "Arcade", "The picture is the table of a 3D bat-and-ball game: the ball flies end to end on the beat between two bats.", {},
        [](Scene& s) {
            s.add(O(S("table"), "plane", {{"texture", "@0"}, {"floor", true}, {"sx", 1.0}, {"sz", 1.6}}));
            s.add(O(S("net"), "cube", {{"color", "#f0f0f0"}, {"opacity", 0.7}, {"y", 0.05}, {"sx", 1.0}, {"sy", 0.1}, {"sz", 0.01}}));
            const double u = frac(s.t), dir = int(std::floor(s.t)) % 2 ? -1 : 1, z = dir * (-0.7 + 1.4 * u), x = 0.35 * std::sin(std::floor(s.t) * 2.1) * (1 - u) + 0.35 * std::sin((std::floor(s.t) + 1) * 2.1) * u;
            s.add(O(S("ball"), "sphere", {{"color", "#ffffff"}, {"segments", 8}, {"x", x}, {"y", 0.04 + 0.3 * u * (1 - u)}, {"z", z}, {"scale", 0.05}}));
            for (int k = 0; k < 2; ++k) {
                const double bz = k ? 0.78 : -0.78, bx = 0.35 * std::sin((std::floor(s.t) + (k == (dir > 0 ? 1 : 0) ? 1 : 0)) * 2.1);
                s.add(O(N("bat", k), "cube", {{"color", k ? "#e04040" : "#4060e0"}, {"x", bx}, {"y", 0.06}, {"z", bz}, {"sx", 0.22}, {"sy", 0.1}, {"sz", 0.03}}));
            }
            s.camera = looking(0.9, 0.7, 0.9, 0, 0, 0);
        });
    add(list, "plinko", "3D Plinko", "Arcade", "Balls drop through a board of pegs over the picture, bouncing left and right down into the slots.", {num("balls", "Balls", 1, 12, 6, 0)},
        [](Scene& s) {
            s.add(card(S("board"), 0, 1.0 * s.A, 1.0, M({{"z", -0.05}, {"color", "#b0b0b0"}})));
            for (int r = 0; r < 8; ++r)
                for (int c = 0; c < 9 - r % 2; ++c)
                    s.add(O(N("peg", r * 10 + c), "cylinder", {{"color", "#e0e0e0"}, {"segments", 6}, {"x", (c - 4 + (r % 2) * 0.5) * 0.16}, {"y", 0.35 - r * 0.1}, {"rx", 90}, {"sx", 0.025}, {"sy", 0.06}, {"sz", 0.025}}));
            for (int b = 0; b < int(s.num("balls")); ++b) {
                const double q = frac(s.t * 0.25 + b / s.num("balls")), rowf = q * 9;
                const int row = int(rowf), drop = int(std::floor(s.t * 0.25 + b / s.num("balls")));
                double x = 0;
                for (int r = 0; r < std::min(row, 8); ++r)
                    x += (rnd(b * 31 + drop, r) > 0.5 ? 0.08 : -0.08);
                const double f = frac(rowf), nx = x + (row < 8 ? (rnd(b * 31 + drop, row) > 0.5 ? 0.08 : -0.08) * f : 0);
                s.add(O(N("ball", b), "sphere", {{"color", hue(b * 50.0)}, {"segments", 8}, {"x", nx}, {"y", 0.45 - rowf * 0.1 + 0.03 * std::sin(kPi * f)}, {"z", 0.03}, {"scale", 0.05}}));
            }
        });
    add(list, "half_pipe", "3D Half Pipe", "Arcade", "A blocky skater rides back and forth in a half pipe lined with the picture, flipping at the top of each side.", {everyParam(2)},
        [](Scene& s) {
            const int n = 16;
            for (int k = 0; k < n; ++k) {
                const double a = kPi * (k + 0.5) / n - kPi / 2, x = 0.7 * std::sin(a), y = 0.7 - 0.7 * std::cos(a);
                s.add(O(N("ramp", k), "plane", {{"texture", at(s.part(double(k) / n, 0, 1.0 / n, 1))}, {"double_sided", true}, {"x", x}, {"y", y - 0.5}, {"rz", a * 180 / kPi}, {"sx", 0.7 * kPi / n * 1.05}, {"sz", 1.2}}));
            }
            const double u = frac(s.t / s.num("every")), a = (kPi / 2 * 0.95) * std::cos(2 * kPi * u), air = std::max(0.0, std::abs(std::cos(2 * kPi * u)) - 0.9) * 3;
            const double x = 0.62 * std::sin(a) * (1 + air * 0.2), y = 0.62 - 0.62 * std::cos(a) + air * 0.5;
            s.add(empty(S("skater"), M({{"x", x}, {"y", y - 0.5 + 0.02}, {"rz", a * 180 / kPi + air * 360 * 3}})));
            s.add(O(S("deck"), "cube", {{"parent", "skater"}, {"color", "#e0c040"}, {"y", 0.01}, {"sx", 0.16}, {"sy", 0.015}, {"sz", 0.06}}));
            s.add(O(S("rider"), "cube", {{"parent", "skater"}, {"color", "#40a0ff"}, {"y", 0.1}, {"sx", 0.05}, {"sy", 0.16}, {"sz", 0.05}}));
            s.add(O(S("head"), "cube", {{"parent", "skater"}, {"color", "#f0c090"}, {"y", 0.21}, {"scale", 0.05}}));
            s.camera = looking(0, 0.15, 1.6, 0, -0.1, 0);
        });
    add(list, "mini_golf", "3D Mini Golf", "Arcade", "A golf ball rolls a curving path across the picture laid out as a green and drops into the hole on the beat.", {everyParam(4)},
        [](Scene& s) {
            s.add(O(S("green"), "plane", {{"texture", "@0"}, {"floor", true}, {"sx", s.A * 1.1}, {"sz", 1.1}}));
            const double hx = 0.45 * s.A / 2, hz = -0.3;
            s.add(O(S("hole"), "disc", {{"color", "#050505"}, {"segments", 12}, {"x", hx}, {"y", 0.002}, {"z", hz}, {"scale", 0.08}}));
            s.add(O(S("pin"), "cylinder", {{"color", "#e0e0e0"}, {"segments", 6}, {"x", hx}, {"y", 0.25}, {"z", hz}, {"sx", 0.012}, {"sy", 0.5}, {"sz", 0.012}}));
            s.add(O(S("flag"), "cube", {{"color", "#e02020"}, {"x", hx + 0.06}, {"y", 0.45}, {"z", hz}, {"sx", 0.12}, {"sy", 0.08}, {"sz", 0.005}}));
            const double u = frac(s.t / s.num("every")), e = easeOut(clamp01(u / 0.85)), sx0 = -0.6 * s.A / 2, sz0 = 0.35;
            const double x = sx0 + (hx - sx0) * e + 0.25 * std::sin(kPi * e), z = sz0 + (hz - sz0) * e, y = 0.025 - (u > 0.85 ? 0.05 * (u - 0.85) / 0.15 : 0);
            s.add(O(S("ball"), "sphere", {{"color", "#ffffff"}, {"segments", 8}, {"x", x}, {"y", y}, {"z", z}, {"scale", 0.045}}));
            s.camera = looking(-0.2, 0.75, 1.0, 0, 0, -0.05);
        });
    add(list, "level_up", "3D Level Up", "Arcade", "The picture spins up as a gauge fills beside it, and bursts out in stars at the top of every bar.", {everyParam(4)},
        [](Scene& s) {
            const double u = frac(s.t / s.num("every")), b = hit(s.t / s.num("every"), 6);
            hung(s, S("card"), 0, 0.6 * s.A, 0.6, M({{"y", 0.05 * std::sin(s.t * 2)}, {"ry", 360 * easeInOut(u) + 15 * std::sin(s.t)}}));
            for (int k = 0; k < 10; ++k)
                s.add(O(N("pip", k), "cube", {{"color", k < int(u * 10) + 1 ? hue(40 + 10 * k, 220) : "#303030"}, {"unlit", true}, {"x", 0.75}, {"y", -0.4 + k * 0.09}, {"sx", 0.08}, {"sy", 0.07}, {"sz", 0.02}}));
            for (int k = 0; k < 24 && b > 0.05; ++k) {
                const double a = 2 * kPi * k / 24, r = (1 - b) * 1.2;
                s.add(O(N("star", k), "pyramid", {{"color", "#ffe040"}, {"unlit", true}, {"x", r * std::cos(a)}, {"y", r * std::sin(a) * 0.7}, {"z", 0.2}, {"rz", 200 * (1 - b)}, {"scale", 0.06 * b}}));
            }
        });
    add(list, "treasure_chest", "3D Treasure Chest", "Arcade", "A treasure chest bursts open on the beat and the picture rises out of it spinning, with gold coins flying.", {everyParam(4)},
        [](Scene& s) {
            const double u = frac(s.t / s.num("every")), open = easeOut(clamp01(u / 0.2)) * (u < 0.85 ? 1 : 1 - (u - 0.85) / 0.15), rise = easeOut(clamp01((u - 0.1) / 0.4)) * (u < 0.85 ? 1 : 0);
            s.add(O(S("chest"), "cube", {{"color", "#7a4a1a"}, {"y", -0.35}, {"z", -0.3}, {"sx", 0.7}, {"sy", 0.3}, {"sz", 0.4}}));
            s.add(empty(S("hinge"), M({{"y", -0.2}, {"z", -0.5}, {"rx", -110 * open}})));
            s.add(O(S("lid"), "cube", {{"parent", "hinge"}, {"color", "#8a5a2a"}, {"y", 0.05}, {"z", 0.2}, {"sx", 0.72}, {"sy", 0.1}, {"sz", 0.42}}));
            s.add(O(S("band"), "cube", {{"color", "#e0b040"}, {"y", -0.3}, {"z", -0.09}, {"sx", 0.72}, {"sy", 0.05}, {"sz", 0.01}}));
            if (rise > 0)
                hung(s, S("prize"), 0, 0.55 * s.A * rise, 0.55 * rise, M({{"y", -0.25 + 0.5 * rise}, {"z", -0.3}, {"ry", 360 * u * 2}}));
            for (int k = 0; k < 16 && u < 0.85; ++k) {
                const double a = 2 * kPi * rnd(k, 1), q = clamp01((u - 0.05) * 1.5);
                s.add(O(N("coin", k), "cylinder", {{"color", "#ffd040"}, {"segments", 8}, {"x", 0.6 * q * std::cos(a)}, {"y", -0.2 + 1.2 * q - 1.5 * q * q}, {"z", -0.3 + 0.4 * q * std::sin(a)}, {"rx", 500 * q}, {"sx", 0.06}, {"sy", 0.01}, {"sz", 0.06}}));
            }
            s.camera = looking(0, 0.2, 1.4, 0, -0.05, -0.3);
        });
    add(list, "bullet_hell", "3D Bullet Hell", "Arcade", "The picture is the boss at the top, spraying spirals of glowing bullets at a little ship that weaves through them.", {num("speed", "Speed", 0, 2, 0.6, 2)},
        [](Scene& s) {
            s.add(card(S("boss"), 0, 0.45 * s.A, 0.45, M({{"y", 0.25}, {"z", -0.05}})));
            for (int k = 0; k < 96; ++k) {
                const int ring = k / 16;
                const double q = frac(s.t * s.num("speed") * 0.5 + ring / 6.0), a = 2 * kPi * (k % 16) / 16 + ring * 0.4 + s.t * 0.5;
                s.add(O(N("bullet", k), "sphere", {{"color", hue(ring * 60.0 + s.t * 30, 160)}, {"unlit", true}, {"segments", 5}, {"x", 1.4 * q * std::cos(a)}, {"y", 0.25 + 1.0 * q * std::sin(a)}, {"z", 0.02}, {"scale", 0.03}}));
            }
            s.add(O(S("ship"), "pyramid", {{"color", "#40e0ff"}, {"x", 0.5 * std::sin(s.t * 1.7)}, {"y", -0.38 + 0.04 * std::sin(s.t * 3.1)}, {"z", 0.03}, {"sx", 0.07}, {"sy", 0.09}, {"sz", 0.04}}));
        });
    add(list, "penalty_kick", "3D Penalty Kick", "Arcade", "A ball is booted at a goal whose net is the picture; the keeper dives the wrong way and it hits the back of the net on the beat.", {everyParam(4)},
        [](Scene& s) {
            s.add(O(S("pitch"), "plane", {{"color", "#2a8a3a"}, {"floor", true}, {"y", -0.5}, {"scale", 10}}));
            s.add(card(S("net"), 0, 1.4 * s.A * 0.6, 0.84, M({{"y", -0.08}, {"z", -2.4}})));
            const float W = float(1.4 * s.A * 0.6 / 2), H = 0.34f;
            s.add(rod(S("postL"), QVector3D(-W, -0.5f, -2.2f), QVector3D(-W, H, -2.2f), 0.05, {{"color", "#ffffff"}}));
            s.add(rod(S("postR"), QVector3D(W, -0.5f, -2.2f), QVector3D(W, H, -2.2f), 0.05, {{"color", "#ffffff"}}));
            s.add(rod(S("bar"), QVector3D(-W, H, -2.2f), QVector3D(W, H, -2.2f), 0.05, {{"color", "#ffffff"}}));
            const int b = int(std::floor(s.t / s.num("every")));
            const double u = frac(s.t / s.num("every")), side = rnd(b, 1) > 0.5 ? 1 : -1, e = easeOut(clamp01((u - 0.3) / 0.4));
            const double bx = side * 0.6 * W * e, by = -0.45 + 0.6 * e - 0.2 * e * e, bz = -0.3 - 2.05 * e;
            s.add(O(S("ball"), "sphere", {{"color", "#f0f0f0"}, {"segments", 10}, {"x", bx}, {"y", by}, {"z", bz}, {"rx", -600 * e}, {"scale", 0.1}}));
            const double dive = easeOut(clamp01((u - 0.35) / 0.3));
            s.add(empty(S("keeper"), M({{"x", -side * 0.5 * W * dive}, {"y", -0.5 + 0.2 * bump(dive)}, {"z", -2.0}, {"rz", side * 70 * dive}})));
            s.add(O(S("kbody"), "cube", {{"parent", "keeper"}, {"color", "#e0e040"}, {"y", 0.25}, {"sx", 0.16}, {"sy", 0.3}, {"sz", 0.1}}));
            s.add(O(S("khead"), "cube", {{"parent", "keeper"}, {"color", "#f0c090"}, {"y", 0.47}, {"scale", 0.12}}));
            s.camera = looking(0, 0.0, 0.15, 0, -0.1, -2);
        });
}

} // namespace

bool fx3d::shot(const QString& id, const Params& p, const RenderContext& ctx, QSize frame, retro3d::Shot& out)
{
    videoEffects(); // (registered)
    const auto it = builds().find(id);
    return it != builds().end() && !frame.isEmpty() && shotOf(it->second, p, ctx, frame, nullptr, out);
}

void addRetro3dEffects(std::vector<EffectDef>& list)
{
    addShapes(list);
    addMoves(list);
    addScenes(list);
    addBreakups(list);
    addGames(list);
    addMoreShapes(list);
    addMoreMoves(list);
    addMoreScenes(list);
    addMoreBreakups(list);
    addMoreGames(list);
    addTrippy(list);
    addChaos(list);
    addWorlds(list);
    addShatter(list);
    addArcade(list);
}
