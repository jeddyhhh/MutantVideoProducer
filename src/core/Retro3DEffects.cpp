// The 3D video effects (Video FX > 3D): the frame as the texture of shapes, cards and little scenes drawn by the Retro3D
// renderer in the manner of the first 3D consoles (PS1 or N64: low resolution, small textures, 15-bit colour). Moves are
// timed in beats (the project's tempo map, else 120 BPM). Drawn on the CPU (the GPU renderer runs them there).
#include "core/EffectHelpers.h"
#include "core/Effects.h"
#include "core/Retro3D.h"
#include "core/TempoMap.h"

#include <QJsonArray>
#include <algorithm>
#include <cmath>
#include <functional>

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
    std::vector<QImage> pictures; // ("@0": the frame)
    QJsonArray objects;
    QJsonObject camera, more;
    double num(const char* id) const { return p.num(QLatin1String(id)); }
    int pick(const char* id) const { return p.choice(QLatin1String(id)); }
    QString color(const char* id) const { return p.color(QLatin1String(id)).name(); }
    void add(const QJsonObject& o) { objects.append(o); }
    int part(double x, double y, double w, double h) // (a part of the frame, fractions; its number)
    {
        const QImage& f = pictures[0];
        pictures.push_back(f.copy(QRectF(x * f.width(), y * f.height(), w * f.width(), h * f.height()).toAlignedRect()));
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

double beatsOf(const RenderContext& ctx)
{
    if (ctx.tempo && ctx.tempo->active())
        return ctx.tempo->beatAt(ctx.timelineTime) - ctx.tempo->beatAt(ctx.timelineTime - ctx.time);
    return double(ctx.time) / kUsPerSecond * 2; // (120 BPM)
}

void add(std::vector<EffectDef>& list, const char* id, const char* name, const char* folder, const char* description,
         std::vector<ParamDef> params, Build build)
{
    params.push_back(choice("behind", "Behind it", {QStringLiteral("Black"), QStringLiteral("What's below")}));
    params.push_back(choice("console", "Console", {QStringLiteral("PS1"), QStringLiteral("N64")}));
    ParamDef lines = num("lines", "Lines", 96, retro3d::kMaxLines, 240, 0);
    lines.tooltip = QStringLiteral("The 3D's resolution: lines over the frame's height");
    params.push_back(lines);
    EffectDef e;
    e.id = QStringLiteral("fx3d_") + QLatin1String(id);
    e.name = QString::fromUtf8(name);
    e.category = QStringLiteral("3D/") + QLatin1String(folder);
    e.description = QString::fromUtf8(description);
    e.params = std::move(params);
    e.apply = [build = std::move(build)](QImage& img, const Params& p, const RenderContext& ctx, std::unique_ptr<EffectState>&) {
        if (img.isNull())
            return;
        Scene s{p};
        s.A = double(img.width()) / img.height();
        s.t = std::max(0.0, beatsOf(ctx));
        s.pictures = {img};
        s.camera = M({{"y", 0}, {"z", kNear}, {"fov", kFov}});
        build(s);
        QJsonObject layer = s.more;
        layer[S("style")] = s.pick("console") ? S("n64") : S("ps1");
        layer[S("objects")] = s.objects;
        layer[S("camera")] = s.camera;
        if (!layer.contains(S("light")))
            layer[S("light")] = M({{"x", 0.25}, {"y", -0.35}, {"z", -1}, {"ambient", 0.45}});
        QImage out(img.size(), QImage::Format_ARGB32_Premultiplied);
        out.fill(s.pick("behind") ? Qt::transparent : Qt::black);
        retro3d::drawOver(out, layer, int(std::lround(s.num("lines"))), s.pictures);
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
            const QImage small = s.pictures[0].scaled(cols, rows, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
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

} // namespace

void addRetro3dEffects(std::vector<EffectDef>& list)
{
    addShapes(list);
    addMoves(list);
    addScenes(list);
    addBreakups(list);
    addGames(list);
}
