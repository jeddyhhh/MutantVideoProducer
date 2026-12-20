// The 3D transitions: the two pictures on cards, walls, tiles and strips in a small PS1, N64 or HD style scene drawn by
// the Retro3D renderer (low resolution, small textures, 15-bit colour), blown up in blocks. What stays still behind the
// 3D (the picture being uncovered) is drawn sharp; the first and last moments ease from and to the real pictures.
#include "core/EffectHelpers.h"
#include "core/Retro3D.h"

#include <QColor>
#include <QJsonArray>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>

namespace {
using fx::choice;
using fx::num;

constexpr double kPi = 3.14159265358979323846;
constexpr double kFov = 40;
// The camera's distance at which a picture one unit high (the frame's height) fills the view.
const double kNear = 0.5 / std::tan(kFov / 2 * kPi / 180);

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }
double easeIn(double t) { t = clamp01(t); return t * t * t; }
double easeInOut(double t) { t = clamp01(t); return t < 0.5 ? 4 * t * t * t : 1 - std::pow(-2 * t + 2, 3) / 2; }
double rnd(int a, int b) { return double(fx::hash32(uint32_t(a + 7919), uint32_t(b + 104729), 0x33447452u) & 0xffffffu) / double(0x1000000); }

using retro3d::card;
using retro3d::empty;

// One of the two pictures (frame 0: the first, 1: the next), as the builders see it: which, and its size; no pixels.
struct Src {
    int frame = 0;
    QSize size;
};
retro3d::Pic part(const Src* img, double x, double y, double w, double h) // (fractions of the picture)
{
    if (!img)
        return {-1, {}};
    return {img->frame, QRectF(x * img->size.width(), y * img->size.height(), w * img->size.width(), h * img->size.height()).toAlignedRect()};
}

// What one transition shows at one moment.
struct Shot {
    QJsonArray objects;
    QJsonObject camera;                 // (none: straight on, the frame filling the view at z = 0)
    std::vector<retro3d::Pic> pictures; // ("@n")
    std::vector<fx3d::Under> under;     // (sharp, in place, under the 3D)
    QJsonObject more;                   // (other layer settings: fog, ground, a light of its own)
};
using Build = std::function<void(Shot&, const Src* from, const Src* to, double p, const Params&, double aspect)>;
std::map<QString, Build>& builds() // (by transition id)
{
    static std::map<QString, Build> all;
    return all;
}

void shotOf(const Build& build, const Params& prm, double p, QSize size, const Src* from, const Src* to, fx3d::TransitionShot& out)
{
    p = clamp01(p);
    Shot s;
    s.camera = QJsonObject{{QStringLiteral("y"), 0}, {QStringLiteral("z"), kNear}, {QStringLiteral("fov"), kFov}};
    build(s, from, to, p, prm, double(size.width()) / size.height());
    QJsonObject layer = s.more;
    const int console = prm.choice(QStringLiteral("console"));
    layer[QStringLiteral("style")] = QLatin1String(retro3d::consoleStyle(console));
    layer[QStringLiteral("objects")] = s.objects;
    layer[QStringLiteral("camera")] = s.camera;
    if (!layer.contains(QStringLiteral("light")))
        layer[QStringLiteral("light")] = QJsonObject{{QStringLiteral("x"), 0}, {QStringLiteral("y"), 0}, {QStringLiteral("z"), -1}, {QStringLiteral("ambient"), 0.45}};
    out.shot.layer = layer;
    out.shot.lines = console == 2 ? 0 : int(std::lround(prm.num(QStringLiteral("lines")))); // (HD: the frame's own size)
    out.shot.pictures = std::move(s.pictures);
    out.under = std::move(s.under);
    out.endMix = std::min({1.0, p / 0.05, (1 - p) / 0.05}); // (from the real first picture and to the real second one at the very ends)
}

void add(std::vector<TransitionDef>& list, const char* id, const char* name, const char* description, std::vector<ParamDef> params,
         Build build)
{
    ParamDef console = choice("console", "Console", {QStringLiteral("PS1"), QStringLiteral("N64"), QStringLiteral("HD")});
    console.tooltip = QStringLiteral("PS1 or N64: the look of the first 3D consoles. HD: the project's own resolution, smooth textures, full colour");
    params.push_back(console);
    ParamDef lines = num("lines", "Lines", 96, retro3d::kMaxLines, 240, 0);
    lines.tooltip = QStringLiteral("The 3D's resolution: lines over the picture's height (not for HD)");
    params.push_back(lines);
    TransitionDef d;
    d.id = QStringLiteral("3d_") + QLatin1String(id);
    d.name = QString::fromUtf8(name);
    d.description = QString::fromUtf8(description);
    d.params = std::move(params);
    builds()[d.id] = build;
    d.apply = [build = std::move(build)](QImage& out, const QImage* from, const QImage* to, double p, const Params& prm, const RenderContext&) {
        QSize size = out.size();
        if (size.isEmpty())
            size = from ? from->size() : to ? to->size() : QSize();
        if (size.isEmpty())
            return;
        const Src a{0, from ? from->size() : size}, b{1, to ? to->size() : size};
        fx3d::TransitionShot t;
        shotOf(build, prm, p, size, from ? &a : nullptr, to ? &b : nullptr, t);
        out = QImage(size, QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::transparent);
        {
            QPainter u(&out);
            for (const fx3d::Under& x : t.under)
                if (const QImage* img = x.frame == 0 ? from : to)
                    u.drawImage(QRectF(x.part.x() * size.width(), x.part.y() * size.height(), x.part.width() * size.width(), x.part.height() * size.height()),
                                *img,
                                QRectF(x.part.x() * img->width(), x.part.y() * img->height(), x.part.width() * img->width(), x.part.height() * img->height()));
        }
        retro3d::drawOver(out, t.shot.layer, t.shot.lines, retro3d::cut(t.shot.pictures, from, to));
        if (t.endMix < 1) {
            QImage mixed(size, QImage::Format_ARGB32_Premultiplied);
            mixed.fill(Qt::transparent);
            QPainter m(&mixed);
            if (const QImage* end = p < 0.5 ? from : to)
                m.drawImage(QRect(QPoint(), size), *end);
            m.setOpacity(t.endMix);
            m.drawImage(0, 0, out);
            m.end();
            out = std::move(mixed);
        }
    };
    list.push_back(std::move(d));
}

void sharp(std::vector<fx3d::Under>& under, const Src* img, double x = 0, double w = 1, double y = 0, double h = 1) // (a part of it, in place)
{
    if (img)
        under.push_back({img->frame, QRectF(x, y, w, h)});
}


// ---- The game-style 3D transitions ("3D Games" in the list) --------------------------------------------------------
using KV = std::initializer_list<std::pair<const char*, QJsonValue>>;
QJsonObject M(KV kv) // (settings for an object, written short)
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
QString N(const char* s, int i) { return QLatin1String(s) + QString::number(i); }
QString S(const char* s) { return QString::fromLatin1(s); }
QString at(int picture) { return S("@") + QString::number(picture); }
double easeOut(double t) { t = clamp01(t); return 1 - std::pow(1 - t, 3); }
retro3d::Pic whole(const Src* img) { return img ? retro3d::Pic{img->frame, QRect(QPoint(), img->size)} : retro3d::Pic{-1, {}}; }
QJsonObject straight(double x, double y, double z) // (a camera at x, y, z looking straight ahead)
{
    return M({{"x", x}, {"y", y}, {"z", z}, {"look_x", x}, {"look_y", y}, {"look_z", z - 1}, {"fov", kFov}});
}
// Blocks of one picture, cols x rows, each a cube with its part; `place` says where block (i, j) is (j from the top).
void blocks(Shot& s, const Src* img, int cols, int rows, const std::function<QJsonObject(int i, int j, int k, double x0, double y0)>& place,
            double A, double depth = 0.8)
{
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < cols; ++i) {
            const int k = j * cols + i;
            const double x0 = -A / 2 + (i + 0.5) * A / cols, y0 = 0.5 - (j + 0.5) / rows;
            QJsonObject o = place(i, j, k, x0, y0);
            if (o.isEmpty())
                continue;
            s.pictures.push_back(part(img, double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows));
            o[S("id")] = N("block", k);
            o[S("shape")] = S("cube");
            o[S("texture")] = at(int(s.pictures.size()) - 1);
            o[S("sx")] = A / cols;
            o[S("sy")] = 1.0 / rows;
            o[S("sz")] = A / cols * depth;
            s.objects.append(o);
        }
}

void addGameTransitions(std::vector<TransitionDef>& list)
{
    const size_t first = list.size();
    const QStringList sides = {QStringLiteral("Left"), QStringLiteral("Right")};

    add(list, "warp", "3D Warp Tunnel", "The picture breaks open and you rush down a spinning tunnel lined with it to the next picture at the far end.",
        {num("length", "Length", 2, 12, 6, 1), num("spin", "Spin", -720, 720, 180, 0, "°")},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double L = prm.num(QStringLiteral("length")), e = easeInOut(p), open = easeIn(clamp01(p / 0.35)), seg = L / 6;
            s.pictures = {whole(from), whole(to)};
            s.objects.append(empty(S("tube"), M({{"rz", prm.num(QStringLiteral("spin")) * e}})));
            for (int k = 0; k < 6; ++k) {
                const double z = -(k + 0.5) * seg;
                s.objects.append(card(N("left", k), 0, seg, 1, M({{"parent", "tube"}, {"x", -A / 2}, {"z", z}, {"ry", 90}, {"unlit", true}})));
                s.objects.append(card(N("right", k), 0, seg, 1, M({{"parent", "tube"}, {"x", A / 2}, {"z", z}, {"ry", -90}, {"unlit", true}})));
                s.objects.append(O(N("floor", k), "plane", {{"parent", "tube"}, {"texture", "@0"}, {"unlit", true}, {"y", -0.5}, {"z", z}, {"sx", A}, {"sz", seg}}));
                s.objects.append(O(N("roof", k), "plane", {{"parent", "tube"}, {"texture", "@0"}, {"unlit", true}, {"y", 0.5}, {"z", z}, {"rx", 180}, {"sx", A}, {"sz", seg}}));
            }
            for (int q = 0; q < 4; ++q) { // (the first picture in four, flying apart)
                const double qx = q % 2 ? 1 : -1, qy = q < 2 ? 1 : -1;
                s.pictures.push_back(part(from, q % 2 ? 0.5 : 0, q < 2 ? 0 : 0.5, 0.5, 0.5));
                if (open < 1)
                    s.objects.append(card(N("quarter", q), 2 + q, A / 2, 0.5, M({{"x", qx * (A / 4 + open * A * 0.7)}, {"y", qy * (0.25 + open * 0.7)},
                                                                                {"z", 0.001}, {"rz", qx * qy * open * 30}, {"unlit", true}, {"double_sided", true}})));
            }
            s.objects.append(card(S("end"), 1, A, 1, M({{"z", -L}, {"unlit", true}})));
            const double z = kNear - L * e;
            s.camera = straight(0, 0, z);
            s.more[S("fog")] = M({{"color", "#000000"}, {"near", 1.5}, {"far", L + 2}});
        });

    add(list, "blast_doors", "3D Blast Doors", "The picture is on two heavy metal doors that jolt, then slide apart to show the next one.",
        {num("thick", "Thickness", 0.02, 0.5, 0.15, 2), fx::color("metal", "Metal colour", 0x4a4d55)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const double T = prm.num(QStringLiteral("thick")), jolt = p < 0.15 ? 0.01 * std::sin(p * 200) : 0, open = easeInOut(clamp01((p - 0.15) / 0.85));
            s.pictures = {part(from, 0, 0, 0.5, 1), part(from, 0.5, 0, 0.5, 1)};
            for (int side = -1; side <= 1; side += 2) {
                const double x = side * (A / 4 + open * A * 0.55) + jolt;
                const int i = side > 0;
                s.objects.append(O(N("slab", i), "cube", {{"color", prm.color(QStringLiteral("metal")).name()}, {"x", x}, {"z", -T / 2}, {"sx", A / 2}, {"sy", 1}, {"sz", T}}));
                s.objects.append(card(N("face", i), i, A / 2, 1, M({{"x", x}, {"z", 0.002}})));
                s.objects.append(O(N("stripe", i), "cube", {{"texture", "checker"}, {"checks", 8}, {"color", "#f2c200"}, {"color2", "#111111"},
                                                            {"x", x - side * (A / 4 - 0.02)}, {"z", -T / 2 + 0.002}, {"sx", 0.04}, {"sy", 1}, {"sz", T + 0.004}}));
            }
        });

    add(list, "voxel_crumble", "3D Voxel Crumble", "The picture turns to blocks that crumble and fall away from the bottom up, showing the next one.",
        {num("columns", "Columns", 3, 10, 8, 0), num("rows", "Rows", 2, 7, 5, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 60 / cols);
            blocks(s, from, cols, rows, [&](int, int j, int k, double x0, double y0) {
                const double wait = double(rows - 1 - j) / rows * 0.4 + rnd(k, 1) * 0.15, u = clamp01((p - wait) / std::max(0.05, 1 - wait));
                const double d = A / cols * 0.8;
                return M({{"x", x0 + (rnd(k, 2) - 0.5) * 0.4 * u}, {"y", y0 - 3.2 * u * u}, {"z", -d / 2 + rnd(k, 3) * 0.3 * u},
                          {"rx", 200 * u * (rnd(k, 4) - 0.5)}, {"rz", 200 * u * (rnd(k, 5) - 0.5)}});
            }, A);
        });

    add(list, "voxel_build", "3D Voxel Build", "The next picture's blocks fly in from below and spin into place over the first.",
        {num("columns", "Columns", 3, 10, 8, 0), num("rows", "Rows", 2, 7, 5, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, from);
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 60 / cols);
            blocks(s, to, cols, rows, [&](int i, int, int k, double x0, double y0) {
                const double wait = double(i) / cols * 0.45 + rnd(k, 1) * 0.1, u = clamp01((p - wait) / 0.45);
                if (u <= 0)
                    return QJsonObject();
                const double e = easeOut(u), d = A / cols * 0.8;
                return M({{"x", x0 + (rnd(k, 2) - 0.5) * 1.5 * (1 - e)}, {"y", y0 - 1.6 * (1 - e)}, {"z", -d / 2 - 3 * (1 - e)},
                          {"rx", 360 * (1 - e) * (rnd(k, 3) - 0.5)}, {"ry", 360 * (1 - e) * (rnd(k, 4) - 0.5)}});
            }, A);
        });

    add(list, "next_stage", "3D Next Stage", "The picture falls back flat onto a checked floor and the camera sweeps over it to the next one standing ahead.",
        {num("distance", "Distance", 1.5, 10, 4, 1), fx::color("floor", "Floor colour", 0x3a4660)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double D = prm.num(QStringLiteral("distance")), e = easeInOut(p), fall = easeIn(clamp01(p / 0.6));
            s.pictures = {whole(from), whole(to)};
            s.objects = {O(S("floor"), "plane", {{"texture", "checker"}, {"checks", 12}, {"color", "#ffffff"}, {"color2", prm.color(QStringLiteral("floor")).name()},
                                                 {"floor", true}, {"y", -0.501}, {"z", -D / 2}, {"scale", D + 4}, {"segments", 8}}),
                         card(S("first"), 0, A, 1, M({{"pivot_z", 0.5}, {"y", -0.5}, {"rx", 90 - 90 * fall}, {"double_sided", true}})),
                         card(S("next"), 1, A, 1, M({{"z", -D}}))};
            const double z = kNear - D * e, y = 0.55 * std::sin(kPi * e);
            s.camera = M({{"x", 0}, {"y", y}, {"z", z}, {"look_x", 0}, {"look_y", y - 0.9 * std::sin(kPi * e)}, {"look_z", z - 1}, {"fov", kFov}});
        });

    add(list, "lift_doors", "3D Lift Doors", "Lift doors slide shut over the picture, the lift shudders, and they open on the next one.",
        {fx::color("doors", "Door colour", 0x9aa0a8)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double close = easeInOut(clamp01(p / 0.35)), open = easeInOut(clamp01((p - 0.65) / 0.35)), shut = close * (1 - open);
            sharp(s.under, p < 0.5 ? from : to);
            const double shake = (p > 0.35 && p < 0.65) ? 0.006 * std::sin(p * 300) : 0;
            const QString metal = prm.color(QStringLiteral("doors")).name();
            for (int side = -1; side <= 1; side += 2) {
                const double x = side * (A / 4 + (1 - shut) * A / 2);
                const int i = side > 0;
                s.objects.append(O(N("door", i), "cube", {{"color", metal}, {"x", x}, {"y", shake}, {"z", 0.03}, {"sx", A / 2}, {"sy", 1}, {"sz", 0.04}}));
                s.objects.append(O(N("seam", i), "cube", {{"color", "#2a2c30"}, {"x", x - side * A / 4}, {"y", shake}, {"z", 0.052}, {"sx", 0.012}, {"sy", 1}, {"sz", 0.004}}));
                s.objects.append(O(N("panel", i), "cube", {{"color", prm.color(QStringLiteral("doors")).darker(115).name()}, {"x", x}, {"y", shake}, {"z", 0.052},
                                                           {"sx", A / 2 * 0.6}, {"sy", 0.7}, {"sz", 0.004}}));
            }
        });

    add(list, "card_deal", "3D Card Deal", "The next picture is dealt in like a playing card, spinning onto the first and landing flat.",
        {choice("from", "From", {QStringLiteral("Bottom right"), QStringLiteral("Bottom left"), QStringLiteral("Top right"), QStringLiteral("Top left")}),
         num("spin", "Spin", 0, 1080, 360, 0, "°")},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, from);
            s.pictures = {whole(to)};
            const int f = prm.choice(QStringLiteral("from"));
            const double sx = f % 2 ? -1 : 1, sy = f < 2 ? -1 : 1, e = easeOut(clamp01(p / 0.85));
            const double c = clamp01((p - 0.85) / 0.15), hop = 0.03 * std::sin(kPi * c);
            const double x = sx * A * 1.3 * (1 - e), y = sy * 1.4 * (1 - e) + hop, z = 0.6 * (1 - e) + hop;
            s.objects = {O(S("shadow"), "plane", {{"color", "#000000"}, {"opacity", 0.35 * e * (1 - c)}, {"unlit", true}, {"rx", 90}, {"x", x + 0.04},
                                                  {"y", y - 0.04}, {"z", z * 0.5 - 0.001}, {"rz", prm.num(QStringLiteral("spin")) * (1 - e) * sx}, {"sx", A}, {"sz", 1}}),
                         card(S("card"), 0, A, 1, M({{"x", x}, {"y", y}, {"z", z}, {"rz", prm.num(QStringLiteral("spin")) * (1 - e) * sx},
                                                     {"ry", 25 * (1 - e) * sx}, {"double_sided", true}}))};
        });

    add(list, "reels", "3D Reels", "The picture is cut into reels that spin down and stop one after another on the next picture.",
        {num("reels", "Reels", 2, 6, 3, 0), num("spins", "Spins", 1, 6, 2, 0), num("stagger", "Stop one after another", 0, 0.6, 0.25, 2)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const int n = int(std::lround(prm.num(QStringLiteral("reels"))));
            const double r = 0.5 / std::tan(kPi / 6), stagger = prm.num(QStringLiteral("stagger")), target = 180 + 360 * std::round(prm.num(QStringLiteral("spins")));
            static const char* blanks[4] = {"#d23a3a", "#e8c22a", "#3a8ad2", "#3ab25a"};
            for (int i = 0; i < n; ++i) {
                s.pictures.push_back(part(from, double(i) / n, 0, 1.0 / n, 1));
                s.pictures.push_back(part(to, double(i) / n, 0, 1.0 / n, 1));
                const double stop = 1 - stagger * double(n - 1 - i) / std::max(1, n - 1), u = clamp01(p / stop);
                const QString reel = N("reel", i);
                s.objects.append(empty(reel, M({{"x", -A / 2 + (i + 0.5) * A / n}, {"z", -r}, {"rx", target * easeOut(u)}})));
                for (int k = 0; k < 6; ++k) {
                    const double a = k * kPi / 3;
                    QJsonObject face = card(N("face", i * 6 + k), k == 0 ? 2 * i : 2 * i + 1, A / n, 1,
                                            M({{"parent", reel}, {"y", r * std::sin(a)}, {"z", r * std::cos(a)}, {"rx", 90 - k * 60}, {"segments", 2}}));
                    if (k != 0 && k != 3) {
                        face.remove(S("texture"));
                        face[S("color")] = blanks[(i + k) % 4];
                    }
                    s.objects.append(face);
                }
            }
        });

    add(list, "drop_in", "3D Drop In", "The next picture drops from above onto the first, lands with a bounce, shakes the view and throws up dust.",
        {num("bounce", "Bounce", 0, 0.3, 0.06, 2), num("shake", "Shake", 0, 0.1, 0.03, 3)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, from);
            s.pictures = {whole(to)};
            const double land = 0.7, f = clamp01(p / land), c = clamp01((p - land) / (1 - land));
            const double y = p < land ? 1.15 * (1 - f * f) : prm.num(QStringLiteral("bounce")) * std::abs(std::sin(kPi * c * 2)) * (1 - c);
            s.objects = {O(S("slab"), "cube", {{"color", "#303030"}, {"y", y}, {"z", -0.05}, {"sx", A}, {"sy", 1}, {"sz", 0.1}}),
                         card(S("picture"), 0, A, 1, M({{"y", y}, {"z", 0.001}}))};
            if (p > land)
                for (int k = 0; k < 10; ++k)
                    s.objects.append(O(N("dust", k), "cube", {{"color", "#bbbbbb"}, {"opacity", 1 - c}, {"x", -A / 2 + A * (k + 0.5) / 10 + (rnd(k, 1) - 0.5) * 0.2},
                                                              {"y", -0.5 + c * 0.3 * rnd(k, 2)}, {"z", 0.05 + c * 0.4 * rnd(k, 3)}, {"scale", 0.04}, {"ry", c * 200}}));
            const double sh = p > land ? prm.num(QStringLiteral("shake")) * (1 - c) * std::sin(c * 50) : 0;
            s.camera = straight(sh, sh * 0.7, kNear);
        });

    add(list, "tile_flip", "3D Tile Flip", "The picture is a board of tiles that flip over in a wave, each with the next picture on its back.",
        {num("columns", "Columns", 2, 7, 5, 0), num("rows", "Rows", 2, 5, 3, 0), num("wave", "Wave", 0, 0.8, 0.5, 2)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 15 / cols);
            const double wave = prm.num(QStringLiteral("wave"));
            for (int j = 0; j < rows; ++j)
                for (int i = 0; i < cols; ++i) {
                    const int k = j * cols + i;
                    s.pictures.push_back(part(from, double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows));
                    s.pictures.push_back(part(to, double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows));
                    const double order = (double(i) / std::max(1, cols - 1) + double(j) / std::max(1, rows - 1)) / 2;
                    const double u = clamp01((p - wave * order) / std::max(0.05, 1 - wave));
                    const QString tile = N("tile", k), back = N("turned", k);
                    s.objects.append(empty(tile, M({{"x", -A / 2 + (i + 0.5) * A / cols}, {"y", 0.5 - (j + 0.5) / rows}, {"z", 0.25 * std::sin(kPi * u)},
                                                    {"ry", 180 * easeInOut(u)}})));
                    s.objects.append(card(N("front", k), 2 * k, A / cols, 1.0 / rows, M({{"parent", tile}, {"segments", 1}})));
                    s.objects.append(empty(back, M({{"parent", tile}, {"ry", 180}})));
                    s.objects.append(card(N("back", k), 2 * k + 1, A / cols, 1.0 / rows, M({{"parent", back}, {"segments", 1}})));
                }
        });

    add(list, "barrel_roll", "3D Barrel Roll", "The picture barrel-rolls away to one side as the next one swoops in rolling from the other.",
        {choice("direction", "Towards", sides), num("rolls", "Rolls", 0, 3, 1, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            s.pictures = {whole(from), whole(to)};
            const double side = prm.choice(QStringLiteral("direction")) ? 1 : -1, rolls = 360 * std::round(prm.num(QStringLiteral("rolls"))), out = easeIn(p);
            const double u = clamp01((p - 0.25) / 0.75), in = easeOut(u);
            s.objects = {card(S("first"), 0, A, 1, M({{"x", side * A * 1.3 * out}, {"z", -2 * out}, {"rz", -side * (rolls + 30) * out}, {"ry", -side * 20 * out},
                                                      {"double_sided", true}}))};
            if (u > 0)
                s.objects.append(card(S("next"), 1, A, 1, M({{"x", -side * A * 1.3 * (1 - in)}, {"z", -2 * (1 - in)}, {"rz", side * (rolls + 30) * (1 - in)},
                                                             {"ry", side * 20 * (1 - in)}, {"double_sided", true}})));
        });

    add(list, "tip_over", "3D Tip Over", "The picture is the front of a box that tips over backwards; the next picture was on its underside.",
        {fx::color("box", "Box colour", 0x6b6f78)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double e = easeInOut(p);
            const QString box = prm.color(QStringLiteral("box")).name();
            s.pictures = {whole(from), whole(to)};
            s.objects = {O(S("floor"), "plane", {{"texture", "checker"}, {"checks", 10}, {"color", "#ffffff"}, {"color2", "#555560"}, {"floor", true},
                                                 {"y", -0.501}, {"z", -1}, {"scale", 8}, {"segments", 8}}),
                         empty(S("edge"), M({{"y", -0.5}, {"z", -1}, {"rx", -90 * e}})),
                         card(S("front"), 0, A, 1, M({{"parent", "edge"}, {"y", 0.5}, {"z", 1}})),
                         card(S("under"), 1, A, 1, M({{"parent", "edge"}, {"z", 0.5}, {"rx", 180}})),
                         O(S("top"), "plane", {{"parent", "edge"}, {"color", box}, {"y", 1}, {"z", 0.5}, {"sx", A}, {"sz", 1}}),
                         O(S("back"), "plane", {{"parent", "edge"}, {"color", box}, {"y", 0.5}, {"rx", -90}, {"sx", A}, {"sz", 1}}),
                         O(S("left"), "plane", {{"parent", "edge"}, {"color", box}, {"x", -A / 2}, {"y", 0.5}, {"z", 0.5}, {"rz", 90}, {"sx", 1}, {"sz", 1}}),
                         O(S("right"), "plane", {{"parent", "edge"}, {"color", box}, {"x", A / 2}, {"y", 0.5}, {"z", 0.5}, {"rz", -90}, {"sx", 1}, {"sz", 1}})};
            s.camera = straight(0, 0, kNear - e);
        });

    add(list, "hyperspace", "3D Hyperspace", "Stars streak past as the picture shoots off into the distance and the next one rushes in.",
        {num("stars", "Stars", 10, 50, 40, 0), num("depth", "Distance", 5, 40, 18, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            s.pictures = {whole(from), whole(to)};
            const double D = prm.num(QStringLiteral("depth")), streak = std::sin(kPi * p);
            if (p < 0.5)
                s.objects.append(card(S("first"), 0, A, 1, M({{"z", -D * easeIn(p * 2)}, {"unlit", true}})));
            else
                s.objects.append(card(S("next"), 1, A, 1, M({{"z", -D * (1 - easeOut((p - 0.5) * 2))}, {"unlit", true}})));
            const int n = int(std::lround(prm.num(QStringLiteral("stars"))));
            for (int i = 0; i < n; ++i) {
                const double a = 2 * kPi * rnd(i, 1), r = 0.4 + 1.6 * rnd(i, 2), len = 0.05 + 3 * streak;
                s.objects.append(O(N("star", i), "cube", {{"color", "#e8f0ff"}, {"unlit", true}, {"x", r * A * 0.6 * std::cos(a)}, {"y", r * 0.6 * std::sin(a)},
                                                          {"z", kNear - 0.5 - len / 2 - 20 * (1 - std::fmod(rnd(i, 3) + p * 3, 1.0))},
                                                          {"sx", 0.008}, {"sy", 0.008}, {"sz", len}}));
            }
            s.more[S("fog")] = M({{"color", "#000000"}, {"near", 3}, {"far", D + 2}});
        });

    add(list, "domino", "3D Domino", "The picture is cut into upright strips that topple backwards one after another like dominoes.",
        {num("strips", "Strips", 3, 20, 8, 0), num("wave", "Wave", 0, 0.9, 0.6, 2), choice("direction", "From", sides)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int n = int(std::lround(prm.num(QStringLiteral("strips"))));
            const double wave = prm.num(QStringLiteral("wave"));
            const bool fromRight = prm.choice(QStringLiteral("direction")) == 1;
            for (int i = 0; i < n; ++i) {
                s.pictures.push_back(part(from, double(i) / n, 0, 1.0 / n, 1));
                const double order = double(fromRight ? n - 1 - i : i) / std::max(1, n - 1), u = clamp01((p - wave * order) / std::max(0.05, 1 - wave));
                s.objects.append(card(N("strip", i), i, A / n, 1, M({{"x", -A / 2 + (i + 0.5) * A / n}, {"y", -0.5}, {"pivot_z", 0.5},
                                                                    {"rx", 90 - 90 * easeIn(u)}, {"double_sided", true}, {"segments", 2}})));
            }
        });

    add(list, "teleport", "3D Teleport", "The picture beams up in thin slices through a column of light; the next one beams down in its place.",
        {num("slices", "Slices", 6, 30, 16, 0), fx::color("beam", "Beam colour", 0x60e8ff)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const int n = int(std::lround(prm.num(QStringLiteral("slices"))));
            const bool out = p < 0.5;
            const double q = out ? p * 2 : (p - 0.5) * 2;
            for (int j = 0; j < n; ++j) {
                s.pictures.push_back(part(out ? from : to, 0, double(j) / n, 1, 1.0 / n));
                const double wait = double(n - 1 - j) / n * 0.3, u = clamp01((q - wait) / 0.7), v = out ? u : 1 - u; // (v: how far gone)
                const double y0 = 0.5 - (j + 0.5) / n;
                if (v >= 0.999)
                    continue;
                s.objects.append(card(N("slice", j), j, A * (1 - 0.9 * v), 1.0 / n * (1 + 3 * v), M({{"y", y0 + 1.3 * v * v}, {"unlit", true}, {"segments", 1}})));
            }
            s.objects.append(O(S("beam"), "cylinder", {{"color", prm.color(QStringLiteral("beam")).name()}, {"unlit", true}, {"opacity", 0.35 * std::sin(kPi * p)},
                                                       {"z", -0.3}, {"sx", A * 0.35}, {"sy", 3}, {"sz", 0.3}, {"segments", 12}}));
        });

    add(list, "menu_slide", "3D Menu Slide", "Like moving along a console menu: the picture slides back into a row of tiles and the next one comes forward.",
        {choice("direction", "Next is to the", {QStringLiteral("Right"), QStringLiteral("Left")}), fx::color("frame", "Highlight colour", 0xffd21e)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double side = prm.choice(QStringLiteral("direction")) ? -1 : 1, e = easeInOut(p);
            static const char* blanks[3] = {"#2a3a6a", "#3a2a6a", "#2a5a6a"};
            s.pictures = {whole(from), whole(to)};
            s.objects = {O(S("back"), "plane", {{"color", "#141a30"}, {"unlit", true}, {"floor", true}, {"rx", 90}, {"z", -3}, {"sx", 30}, {"sz", 12}}),
                         O(S("frame"), "plane", {{"color", prm.color(QStringLiteral("frame")).name()}, {"unlit", true}, {"rx", 90},
                                                 {"z", -0.9 * std::min(e, 1 - e) - 0.01}, {"sx", A * 1.06}, {"sz", 1.06}})};
            for (int k = -2; k <= 3; ++k) {
                const double d = k - e, x = side * d * A * 0.8, z = -0.9 * std::min(1.0, std::abs(d));
                QJsonObject t = card(N("tile", k + 2), k == 1 ? 1 : 0, A, 1, M({{"x", x}, {"z", z}, {"ry", -side * std::clamp(d, -1.0, 1.0) * 18}, {"unlit", true}}));
                if (k != 0 && k != 1) {
                    t.remove(S("texture"));
                    t[S("color")] = blanks[(k + 3) % 3];
                }
                s.objects.append(t);
            }
        });

    add(list, "portal", "3D Portal", "The picture spins down into a glowing portal ringed by blocks; the next one spins out of it.",
        {num("turns", "Turns", 0, 3, 1, 0), fx::color("glow", "Portal colour", 0x7a2cff)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            s.pictures = {whole(from), whole(to)};
            const double turn = 360 * std::round(prm.num(QStringLiteral("turns"))), R = 0.45 * std::sin(kPi * p);
            if (p < 0.5) {
                const double k = 1 - easeIn(p * 2);
                if (k > 0.01)
                    s.objects.append(card(S("first"), 0, A * k, k, M({{"rz", turn * (1 - k)}, {"z", 0.01}})));
            } else {
                const double k = easeOut((p - 0.5) * 2);
                if (k > 0.01)
                    s.objects.append(card(S("next"), 1, A * k, k, M({{"rz", -turn * (1 - k)}, {"z", 0.01}})));
            }
            s.objects.append(O(S("disc"), "cylinder", {{"color", prm.color(QStringLiteral("glow")).name()}, {"unlit", true}, {"opacity", 0.85}, {"rx", 90},
                                                       {"z", -0.02}, {"sx", 2 * R}, {"sy", 0.01}, {"sz", 2 * R}, {"segments", 16}}));
            for (int i = 0; i < 14; ++i) {
                const double a = (p * 720 + i * 360.0 / 14) * kPi / 180;
                s.objects.append(O(N("block", i), "cube", {{"color", QColor::fromHsv((i * 25 + int(p * 360)) % 360, 180, 255).name()}, {"unlit", true},
                                                           {"x", R * 1.15 * std::cos(a)}, {"y", R * 1.15 * std::sin(a)}, {"rz", p * 720 + i * 25}, {"scale", 0.05 * std::sin(kPi * p)}}));
            }
        });

    add(list, "side_scroll", "3D Side Scroll", "The camera scrolls sideways through a little platform level, from the picture to the next one.",
        {num("gap", "Gap", 0.2, 2, 0.7, 2), fx::color("sky", "Sky colour", 0x6aa6ff)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double D = A * (1 + prm.num(QStringLiteral("gap"))), x = D * easeInOut(p), g0 = A / 2, g1 = D - A / 2;
            s.pictures = {whole(from), whole(to)};
            s.objects = {O(S("sky"), "plane", {{"color", prm.color(QStringLiteral("sky")).name()}, {"unlit", true}, {"floor", true}, {"rx", 90}, {"x", D / 2},
                                               {"z", -0.6}, {"sx", D * 2}, {"sz", 3}}),
                         card(S("first"), 0, A, 1, M({{"unlit", true}})), card(S("next"), 1, A, 1, M({{"x", D}, {"unlit", true}}))};
            const int n = std::max(1, int((g1 - g0) / 0.2));
            const double bw = (g1 - g0) / n;
            for (int k = 0; k < n && k < 20; ++k)
                for (int r = 0; r < 2; ++r)
                    s.objects.append(O(N("ground", k * 2 + r), "cube", {{"texture", "checker"}, {"checks", 2}, {"color", "#b5651d"}, {"color2", "#c0c0c0"},
                                                                        {"x", g0 + (k + 0.5) * bw}, {"y", -0.5 + bw * (r + 0.5)}, {"z", -0.1}, {"scale", bw}}));
            const double mid = (g0 + g1) / 2;
            s.objects.append(O(S("pipe"), "cylinder", {{"color", "#2fa83a"}, {"x", mid + (g1 - g0) * 0.2}, {"y", -0.5 + 2 * bw + 0.15}, {"z", -0.1},
                                                       {"sx", 0.16}, {"sy", 0.3}, {"sz", 0.16}, {"segments", 10}}));
            s.objects.append(O(S("rim"), "cylinder", {{"color", "#3cc84a"}, {"x", mid + (g1 - g0) * 0.2}, {"y", -0.5 + 2 * bw + 0.32}, {"z", -0.1},
                                                      {"sx", 0.2}, {"sy", 0.05}, {"sz", 0.2}, {"segments", 10}}));
            for (int k = 0; k < 3; ++k) {
                s.objects.append(O(N("brick", k), "cube", {{"color", "#e0a030"}, {"x", mid - 0.25 + k * 0.12}, {"y", 0.12}, {"z", -0.1}, {"scale", 0.12}}));
                s.objects.append(O(N("coin", k), "cylinder", {{"color", "#f2c230"}, {"x", mid - 0.25 + k * 0.12}, {"y", 0.3}, {"z", -0.1}, {"rx", 90},
                                                              {"ry", p * 720 + k * 40}, {"sx", 0.07}, {"sy", 0.015}, {"sz", 0.07}, {"segments", 8}}));
            }
            s.camera = straight(x, 0, kNear);
        });

    add(list, "dice", "3D Dice Roll", "The picture is the face of a die that's tossed: it tumbles away and lands with the next picture face up.",
        {fx::color("die", "Die colour", 0xf2f2f2)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double e = easeInOut(p);
            const QString white = prm.color(QStringLiteral("die")).name();
            s.pictures = {whole(from), whole(to)};
            s.objects = {empty(S("die"), M({{"y", 0.4 * std::sin(kPi * e)}, {"z", -0.5 - 2.2 * std::sin(kPi * e)}, {"ry", 360 * e}, {"rx", -90 * e}})),
                         card(S("front"), 0, A, 1, M({{"parent", "die"}, {"z", 0.5}})),
                         card(S("bottom"), 1, A, 1, M({{"parent", "die"}, {"y", -0.5}, {"rx", 180}})),
                         O(S("top"), "plane", {{"parent", "die"}, {"color", white}, {"y", 0.5}, {"sx", A}, {"sz", 1}}),
                         O(S("back"), "plane", {{"parent", "die"}, {"color", white}, {"z", -0.5}, {"rx", -90}, {"sx", A}, {"sz", 1}}),
                         O(S("left"), "plane", {{"parent", "die"}, {"color", white}, {"x", -A / 2}, {"rz", 90}, {"sx", 1}, {"sz", 1}}),
                         O(S("right"), "plane", {{"parent", "die"}, {"color", white}, {"x", A / 2}, {"rz", -90}, {"sx", 1}, {"sz", 1}})};
            // the pips: three on top, four on the back, five and six on the sides
            auto pip = [&](int k, double x, double y, double z, double rx, double rz) {
                s.objects.append(O(N("pip", k), "cylinder", {{"parent", "die"}, {"color", "#1a1a1a"}, {"x", x}, {"y", y}, {"z", z}, {"rx", rx}, {"rz", rz},
                                                             {"sx", 0.16}, {"sy", 0.01}, {"sz", 0.16}, {"segments", 8}}));
            };
            int k = 0;
            for (int i = -1; i <= 1; ++i)
                pip(k++, i * A * 0.3, 0.505, i * 0.3, 0, 0);
            for (int i = 0; i < 4; ++i)
                pip(k++, (i % 2 ? 1 : -1) * A * 0.25, (i < 2 ? 1 : -1) * 0.25, -0.505, 90, 0);
            for (int i = 0; i < 5; ++i)
                pip(k++, -A / 2 - 0.005, i == 4 ? 0 : (i < 2 ? 1 : -1) * 0.28, i == 4 ? 0 : (i % 2 ? 1 : -1) * 0.28, 0, 90);
            for (int i = 0; i < 6; ++i)
                pip(k++, A / 2 + 0.005, (i % 3 - 1) * 0.3, (i < 3 ? 1 : -1) * 0.22, 0, 90);
        });

    add(list, "stomp", "3D Stomp", "A great stone block slams down and squashes the picture flat, then lifts to show the next one.",
        {fx::color("block", "Stone colour", 0x707070), num("shake", "Shake", 0, 0.1, 0.03, 3)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double hit = 0.35, lift = 0.55;
            const double yb = p < hit ? 1.7 - 2.2 * easeIn(p / hit) : (p < lift ? -0.5 : -0.5 + 2.4 * easeIn((p - lift) / (1 - lift)));
            if (p < hit) {
                s.pictures = {whole(from)};
                const double h = clamp01(yb + 0.5);
                if (h > 0.01)
                    s.objects.append(card(S("picture"), 0, A * (1 + 0.3 * (1 - h)), h, M({{"y", -0.5}, {"pivot_z", 0.5}})));
            } else
                sharp(s.under, to);
            const QColor stone = prm.color(QStringLiteral("block"));
            s.objects.append(O(S("block"), "cube", {{"texture", "checker"}, {"checks", 3}, {"color", stone.name()}, {"color2", "#b8b8b8"},
                                                    {"y", yb + 0.7}, {"z", -0.29}, {"sx", A * 1.1}, {"sy", 1.4}, {"sz", 0.6}}));
            const double c = p >= hit ? clamp01((p - hit) / 0.3) : -1;
            if (c >= 0 && c < 1)
                for (int k = 0; k < 12; ++k) {
                    const double side = k % 2 ? 1 : -1;
                    s.objects.append(O(N("dust", k), "cube", {{"color", "#c8c0b0"}, {"opacity", 1 - c}, {"x", side * (A * 0.4 + c * A * 0.5 * rnd(k, 1))},
                                                              {"y", -0.48 + c * 0.3 * rnd(k, 2)}, {"z", 0.1 + c * 0.4 * rnd(k, 3)}, {"scale", 0.05}, {"ry", c * 300}}));
                }
            const double sh = c >= 0 ? prm.num(QStringLiteral("shake")) * (1 - c) * std::sin(c * 60) : 0;
            s.camera = straight(sh, sh * 0.6, kNear);
        });

    for (size_t i = first; i < list.size(); ++i)
        list[i].category = QStringLiteral("3D Games");
}

// ---- More 3D transitions: the classics of other editors and vision mixers ("3D Classic"), and odd ones ("3D Weird") ----

// A card hung from its own empty (`place`: where the empty is and how it's turned), `front` on its face and `back` on its
// other side (-1: blank paper). `overTop`: the card turns over about a level axis (its back is stored upside down so it
// comes up the right way), else about an upright one.
void faces(Shot& s, const QString& id, int front, int back, double w, double h, const QJsonObject& place, bool overTop = false)
{
    s.objects.append(empty(id, place));
    s.objects.append(card(id + S("_f"), front, w, h, M({{"parent", id}})));
    QJsonObject b = card(id + S("_b"), std::max(back, 0), w, h, M({{"parent", id}}));
    if (overTop)
        b[S("rx")] = 270;
    else
        b[S("ry")] = 180;
    if (back < 0) {
        b.remove(S("texture"));
        b[S("color")] = S("#efe9dc");
    }
    s.objects.append(b);
}
double bump(double p) { return std::sin(kPi * clamp01(p)); } // (0 at both ends, 1 in the middle)
double backOut(double t) { t = clamp01(t); const double c = 1.70158; return 1 + (c + 1) * std::pow(t - 1, 3) + c * std::pow(t - 1, 2); } // (overshoots, settles)
double stagger(double p, double order, double spread) { return clamp01((p - spread * order) / std::max(0.05, 1 - spread)); } // (order 0..1)

void addClassicTransitions(std::vector<TransitionDef>& list)
{
    const size_t first = list.size();
    const QStringList ways = {QStringLiteral("Left"), QStringLiteral("Right"), QStringLiteral("Up"), QStringLiteral("Down")};

    add(list, "cube_spin", "3D Cube Spin", "The pictures on two sides of a box that turns a quarter to show the next one.",
        {choice("direction", "Turns", ways)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const int d = prm.choice(QStringLiteral("direction"));
            const double e = easeInOut(p), D = d < 2 ? A : 1.0, k = d % 2 ? 1 : -1;
            s.pictures = {whole(from), whole(to)};
            s.objects.append(empty(S("box"), d < 2 ? M({{"z", -D / 2}, {"ry", 90 * k * e}}) : M({{"z", -D / 2}, {"rx", 90 * k * e}})));
            s.objects.append(card(S("front"), 0, A, 1, M({{"parent", "box"}, {"z", D / 2}})));
            if (d < 2) // (left: the next comes from the right side)
                s.objects.append(card(S("next"), 1, A, 1, M({{"parent", "box"}, {"x", -k * A / 2}, {"z", 0}, {"ry", -90 * k}})));
            else // (up: from underneath; down: from the top)
                s.objects.append(card(S("next"), 1, A, 1, M({{"parent", "box"}, {"y", k * 0.5}, {"rx", d == 3 ? 0 : 180}})));
            s.camera = straight(0, 0, kNear + 0.45 * bump(p));
        });

    add(list, "cube_strips", "3D Cube Strips", "The picture in strips, each a little box that turns over one after another to show the next one.",
        {num("strips", "Strips", 2, 16, 6, 0), choice("direction", "Turns", {QStringLiteral("Down"), QStringLiteral("Up")}), num("wave", "Wave", 0, 0.8, 0.5, 2)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const int n = int(std::lround(prm.num(QStringLiteral("strips"))));
            const double w = A / n, k = prm.choice(QStringLiteral("direction")) ? -1 : 1, wave = prm.num(QStringLiteral("wave"));
            for (int i = 0; i < n; ++i) {
                const double q = easeInOut(stagger(p, double(i) / std::max(1, n - 1), wave));
                const QString id = N("strip", i);
                s.pictures.push_back(part(from, double(i) / n, 0, 1.0 / n, 1));
                s.pictures.push_back(part(to, double(i) / n, 0, 1.0 / n, 1));
                s.objects.append(empty(id, M({{"x", -A / 2 + (i + 0.5) * w}, {"z", -0.5}, {"rx", 90 * k * q}})));
                s.objects.append(card(id + S("_f"), 2 * i, w, 1, M({{"parent", id}, {"z", 0.5}})));
                s.objects.append(card(id + S("_n"), 2 * i + 1, w, 1, M({{"parent", id}, {"y", k * 0.5}, {"rx", k > 0 ? 0 : 180}})));
            }
        });

    add(list, "blinds", "3D Blinds", "The picture on slats of a blind that turn over together, the next picture on their backs.",
        {num("slats", "Slats", 3, 24, 10, 0), choice("way", "Slats", {QStringLiteral("Level"), QStringLiteral("Upright")}), num("wave", "Wave", 0, 0.8, 0.3, 2)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const int n = int(std::lround(prm.num(QStringLiteral("slats"))));
            const bool level = prm.choice(QStringLiteral("way")) == 0;
            const double wave = prm.num(QStringLiteral("wave"));
            for (int i = 0; i < n; ++i) {
                const double q = easeInOut(stagger(p, double(i) / std::max(1, n - 1), wave)), f = double(i) / n;
                s.pictures.push_back(level ? part(from, 0, f, 1, 1.0 / n) : part(from, f, 0, 1.0 / n, 1));
                s.pictures.push_back(level ? part(to, 0, f, 1, 1.0 / n) : part(to, f, 0, 1.0 / n, 1));
                if (level)
                    faces(s, N("slat", i), 2 * i, 2 * i + 1, A, 1.0 / n, M({{"y", 0.5 - (i + 0.5) / n}, {"rx", 180 * q}}), true);
                else
                    faces(s, N("slat", i), 2 * i, 2 * i + 1, A / n, 1, M({{"x", -A / 2 + (i + 0.5) * A / n}, {"ry", 180 * q}}));
            }
        });

    add(list, "rubik", "3D Puzzle Cube", "The picture on the face of a puzzle cube whose rows twist round in turn, bringing the next picture round from the sides.",
        {num("rows", "Rows", 2, 6, 3, 0)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const int n = int(std::lround(prm.num(QStringLiteral("rows"))));
            const double h = 1.0 / n;
            for (int j = 0; j < n; ++j) {
                const double q = backOut(stagger(p, double(j) / std::max(1, n - 1), 0.55)), k = j % 2 ? 1 : -1;
                const QString id = N("row", j);
                s.pictures.push_back(part(from, 0, j * h, 1, h));
                s.pictures.push_back(part(to, 0, j * h, 1, h));
                s.objects.append(empty(id, M({{"y", 0.5 - (j + 0.5) * h}, {"z", -A / 2}, {"ry", 90 * k * q}})));
                s.objects.append(O(id + S("_core"), "cube", {{"parent", id}, {"color", "#111114"}, {"sx", A * 0.99}, {"sy", h * 0.97}, {"sz", A * 0.99}}));
                s.objects.append(card(id + S("_f"), 2 * j, A, h, M({{"parent", id}, {"z", A / 2 + 0.002}})));
                s.objects.append(card(id + S("_n"), 2 * j + 1, A, h, M({{"parent", id}, {"x", -k * (A / 2 + 0.002)}, {"ry", -90 * k}})));
            }
            const double b = bump(p);
            s.camera = M({{"x", 0.6 * b}, {"y", 0.45 * b}, {"z", kNear + 1.1 * b}, {"look_x", 0}, {"look_y", 0}, {"look_z", -0.3 * b}, {"fov", kFov}});
        });

    add(list, "flip_clock", "3D Flip Clock", "Like the flaps of an old flip clock: the top half of the picture flips down, the next one printed on its back.",
        {num("columns", "Columns", 1, 12, 4, 0), num("wave", "Wave", 0, 0.8, 0.4, 2)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const int n = int(std::lround(prm.num(QStringLiteral("columns"))));
            const double w = A / n, wave = prm.num(QStringLiteral("wave"));
            for (int i = 0; i < n; ++i) {
                const double f = double(i) / n, u = stagger(p, double(i) / std::max(1, n - 1), wave);
                const double phi = u < 0.85 ? 180 * easeIn(u / 0.85) : 180 - 14 * std::sin(kPi * (u - 0.85) / 0.15); // (lands with a bounce)
                sharp(s.under, to, f, 1.0 / n, 0, 0.5);
                sharp(s.under, from, f, 1.0 / n, 0.5, 0.5);
                s.pictures.push_back(part(from, f, 0, 1.0 / n, 0.5));
                s.pictures.push_back(part(to, f, 0.5, 1.0 / n, 0.5));
                const QString id = N("flap", i);
                s.objects.append(empty(id, M({{"x", -A / 2 + (i + 0.5) * w}, {"z", 0.003}, {"rx", phi}})));
                s.objects.append(card(id + S("_f"), 2 * i, w * 0.995, 0.5, M({{"parent", id}, {"y", 0.25}})));
                s.objects.append(card(id + S("_b"), 2 * i + 1, w * 0.995, 0.5, M({{"parent", id}, {"y", 0.25}, {"rx", 270}})));
            }
            s.objects.append(O(S("gap"), "cube", {{"color", "#050505"}, {"unlit", true}, {"z", 0.001}, {"sx", A}, {"sy", 0.008}, {"sz", 0.002}}));
        });

    add(list, "page_roll", "3D Page Roll", "The picture rolls up like a sheet of paper and the roll goes off the edge, showing the next one.",
        {choice("direction", "Rolls", {QStringLiteral("Up from the bottom"), QStringLiteral("Down from the top")}), num("radius", "Roll size", 0.04, 0.2, 0.08, 2)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int n = 40;
            const double r = prm.num(QStringLiteral("radius")), sg = prm.choice(QStringLiteral("direction")) ? -1 : 1, h = 1.0 / n;
            const double Y = -0.5 + (1 + 4 * r) * easeInOut(p); // (the roll's line, from the edge it starts at)
            for (int j = 0; j < n; ++j) { // (j: from the edge the roll starts at)
                const double y0 = -0.5 + (j + 0.5) * h, d = Y - y0;
                double y = y0, z = 0, turn = 0;
                if (d > 0) { // (round the roll, a little further out each turn)
                    const double th = d / r, rr = r + 0.006 * th / (2 * kPi);
                    y = Y - rr * std::sin(th);
                    z = rr * (1 - std::cos(th));
                    turn = th * 180 / kPi;
                }
                s.pictures.push_back(part(from, 0, double(sg > 0 ? n - 1 - j : j) / n, 1, h));
                s.objects.append(card(N("strip", j), j, A, h * 1.06, M({{"y", sg * y}, {"z", z}, {"rx", 90 + sg * turn}, {"segments", 1}, {"double_sided", true}, {"unlit", true}})));
            }
        });

    add(list, "double_peel", "3D Double Page Peel", "The picture splits down the middle and both halves roll away to the sides like scrolls, showing the next one.",
        {num("radius", "Roll size", 0.04, 0.2, 0.07, 2)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int n = 24; // (strips a side)
            const double r = prm.num(QStringLiteral("radius")), w = A / 2 / n, X = (A / 2 + 4 * r) * easeInOut(p);
            for (int side = -1; side <= 1; side += 2)
                for (int i = 0; i < n; ++i) {
                    const double x0 = (i + 0.5) * w, d = X - x0; // (from the middle out)
                    double x = x0, z = 0, turn = 0;
                    if (d > 0) {
                        const double th = d / r, rr = r + 0.005 * th / (2 * kPi);
                        x = X - rr * std::sin(th);
                        z = rr * (1 - std::cos(th));
                        turn = th * 180 / kPi;
                    }
                    const double f = side > 0 ? 0.5 + double(i) / (2 * n) : 0.5 - double(i + 1) / (2 * n);
                    s.pictures.push_back(part(from, f, 0, 1.0 / (2 * n), 1));
                    s.objects.append(card(N(side > 0 ? "right" : "left", i), int(s.pictures.size()) - 1, w * 1.06, 1,
                                          M({{"x", side * x}, {"z", z}, {"ry", -side * turn}, {"segments", 1}, {"double_sided", true}, {"unlit", true}})));
                }
        });

    add(list, "swing_in", "3D Swing In", "The next picture swings in on a hinge like a sign falling into place, rocks, and settles.",
        {choice("hinge", "Hinge", {QStringLiteral("Top"), QStringLiteral("Left"), QStringLiteral("Right")}), num("swing", "Swing", 0, 1, 0.6, 2)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, from);
            s.pictures = {whole(to)};
            const double phi = 90 * std::pow(1 - p, 1 + 2 * (1 - prm.num(QStringLiteral("swing")))) * std::cos(2.5 * kPi * p);
            QJsonObject c = card(S("sign"), 0, A, 1, M({{"double_sided", true}}));
            switch (prm.choice(QStringLiteral("hinge"))) {
            case 0: c[S("pivot_z")] = -0.5; c[S("y")] = 0.5; c[S("rx")] = 90 - phi; break;
            case 1: c[S("pivot_x")] = -0.5; c[S("x")] = -A / 2; c[S("ry")] = -phi; break;
            default: c[S("pivot_x")] = 0.5; c[S("x")] = A / 2; c[S("ry")] = phi; break;
            }
            s.objects = {c};
        });

    add(list, "accordion", "3D Fold Up", "The picture folds up like an accordion into one edge, showing the next one.",
        {num("folds", "Folds", 2, 16, 8, 0), choice("side", "Folds to", {QStringLiteral("Left"), QStringLiteral("Right")})},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int n = int(std::lround(prm.num(QStringLiteral("folds"))));
            const double side = prm.choice(QStringLiteral("side")) ? -1 : 1, w = A / n, e = easeInOut(p);
            const double th = 89.5 * kPi / 180 * std::min(1.0, e / 0.8), squash = 1 - 0.9 * clamp01((e - 0.8) / 0.2), cw = w * std::cos(th);
            for (int i = 0; i < n; ++i) {
                const int k = side > 0 ? i : n - 1 - i; // (k: from the edge it folds to)
                const double x = -A / 2 + (k + 0.5) * cw, z = w * std::sin(th) / 2;
                s.pictures.push_back(part(from, double(i) / n, 0, 1.0 / n, 1));
                s.objects.append(card(N("fold", i), i, w, squash, M({{"x", side * x}, {"z", z}, {"ry", side * (k % 2 ? 1 : -1) * th * 180 / kPi}, {"double_sided", true}})));
            }
        });

    add(list, "swap", "3D Swap", "The two pictures swap places: the first slides back and away to one side as the next comes round from behind.",
        {num("depth", "Depth", 0.3, 3, 1.2, 2), num("turn", "Turn", 0, 60, 25, 0, "°")},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double a = kPi * easeInOut(p), D = prm.num(QStringLiteral("depth")), t = prm.num(QStringLiteral("turn"));
            s.pictures = {whole(from), whole(to)};
            s.objects.append(card(S("first"), 0, A, 1, M({{"x", -0.6 * A * std::sin(a)}, {"z", -D * (1 - std::cos(a))}, {"ry", t * std::sin(a)}})));
            s.objects.append(card(S("next"), 1, A, 1, M({{"x", 0.6 * A * std::sin(a)}, {"z", -D * (1 + std::cos(a))}, {"ry", -t * std::sin(a)}})));
        });

    add(list, "orbit_in", "3D Orbit", "The first picture loops up and over to the back as the next one swings round from below to the front.",
        {num("size", "Loop size", 0.4, 3, 1.2, 2)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double R = prm.num(QStringLiteral("size")), a = kPi * easeInOut(p);
            s.pictures = {whole(from), whole(to)};
            for (int k = 0; k < 2; ++k) {
                const double b = a + k * kPi;
                faces(s, N("card", k), k, k, A, 1, M({{"y", R * std::sin(b)}, {"z", -R + R * std::cos(b)}, {"rx", -25 * std::sin(b)}}), true);
            }
            // (the view backs off as they loop, so both stay in the frame half way)
            const double back = (R + 0.55) / std::tan(kFov / 2 * kPi / 180) - R - kNear;
            s.camera = M({{"z", kNear + back * bump(p)}, {"look_z", -1}, {"fov", kFov}});
        });

    add(list, "gallery_walk", "3D Gallery Walk", "The pictures hang framed on a gallery wall: the view steps back from the first and walks along to the next.",
        {fx::color("wall", "Wall colour", 0xe6dfd0), fx::color("frame", "Frame colour", 0xa07020)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double gap = A * 1.6, e = easeInOut(p), x = gap * e;
            s.pictures = {whole(from), whole(to)};
            s.objects.append(O(S("wall"), "plane", {{"color", prm.color(QStringLiteral("wall")).name()}, {"floor", true}, {"rx", 90}, {"x", gap / 2}, {"z", -0.04}, {"sx", gap * 4}, {"sz", 6}}));
            s.objects.append(O(S("floor"), "plane", {{"texture", "checker"}, {"checks", 16}, {"color", "#7a5a3c"}, {"color2", "#cfcfcf"}, {"floor", true}, {"x", gap / 2}, {"y", -1.2}, {"z", 1}, {"scale", gap * 4}}));
            for (int k = 0; k < 2; ++k) {
                s.objects.append(O(N("frame", k), "cube", {{"color", prm.color(QStringLiteral("frame")).name()}, {"floor", true}, {"x", k * gap}, {"z", -0.03}, {"sx", A * 1.1}, {"sy", 1.1}, {"sz", 0.04}}));
                s.objects.append(card(N("painting", k), k, A, 1, M({{"x", k * gap}})));
            }
            s.camera = M({{"x", x}, {"y", -0.1 * bump(p)}, {"z", kNear + 1.6 * bump(p)}, {"look_x", x}, {"look_y", 0}, {"look_z", -1}, {"fov", kFov}});
        });

    add(list, "picture_wall", "3D Picture Wall", "The view pulls back to show the picture is one of a wall of pictures, glides across and goes into the next one.",
        {num("distance", "Pull back", 2, 12, 6, 1)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double gx = A * 1.08, gy = 1.08, e = easeInOut(p), tx = 2 * gx, ty = gy;
            s.pictures = {whole(from), whole(to)};
            for (int j = -2; j <= 3; ++j)
                for (int i = -3; i <= 4; ++i) {
                    const int k = (j + 2) * 8 + i + 3;
                    const bool target = i == 2 && j == 1, home = i == 0 && j == 0;
                    s.objects.append(card(N("tile", k), target ? 1 : home ? 0 : rnd(k, 1) < 0.5 ? 1 : 0, A, 1, M({{"x", i * gx}, {"y", j * gy}, {"unlit", true}})));
                }
            const double x = tx * e, y = ty * e;
            s.camera = M({{"x", x}, {"y", y}, {"z", kNear + prm.num(QStringLiteral("distance")) * std::pow(bump(p), 0.8)}, {"look_x", x}, {"look_y", y}, {"look_z", -1}, {"fov", kFov}});
        });

    add(list, "tv_wall", "3D TV Wall", "The view pulls back to a wall of TVs all showing the picture; they turn round to the next one and the view goes into the middle one.",
        {fx::color("body", "TV colour", 0x26262c)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double gx = A * 1.22, gy = 1.24;
            s.pictures = {whole(from), whole(to)};
            for (int j = -1; j <= 1; ++j)
                for (int i = -2; i <= 2; ++i) {
                    const int k = (j + 1) * 5 + i + 2;
                    const double order = std::hypot(i / 2.0, j) / std::hypot(1.0, 1.0);
                    const double q = easeInOut(clamp01((p - 0.25 - 0.3 * order) / 0.2));
                    const QString id = N("tv", k);
                    s.objects.append(empty(id, M({{"x", i * gx}, {"y", j * gy}, {"z", -0.2}, {"ry", 180 * q}})));
                    s.objects.append(O(id + S("_body"), "cube", {{"parent", id}, {"color", prm.color(QStringLiteral("body")).name()}, {"floor", true}, {"sx", A * 1.12}, {"sy", 1.14}, {"sz", 0.38}}));
                    s.objects.append(card(id + S("_f"), 0, A, 1, M({{"parent", id}, {"z", 0.2}, {"unlit", true}})));
                    s.objects.append(card(id + S("_b"), 1, A, 1, M({{"parent", id}, {"z", -0.2}, {"ry", 180}, {"unlit", true}})));
                }
            s.camera = straight(0, 0, kNear + 0.2 + 5.5 * bump(p));
        });

    add(list, "ripple", "3D Ripple Flip", "A ripple runs out from the middle through the picture's tiles; each lifts and flips over to the next picture as it passes.",
        {num("columns", "Columns", 3, 16, 10, 0), num("rows", "Rows", 2, 10, 6, 0), num("height", "Lift", 0, 1, 0.3, 2)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 200 / cols);
            const double lift = prm.num(QStringLiteral("height"));
            for (int j = 0; j < rows; ++j)
                for (int i = 0; i < cols; ++i) {
                    const int k = j * cols + i;
                    const double x0 = -A / 2 + (i + 0.5) * A / cols, y0 = 0.5 - (j + 0.5) / rows;
                    const double q = clamp01((p - 0.55 * std::hypot(x0 / A * 2, y0 * 2) / std::sqrt(2.0)) / 0.45);
                    s.pictures.push_back(part(from, double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows));
                    s.pictures.push_back(part(to, double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows));
                    faces(s, N("tile", k), 2 * k, 2 * k + 1, A / cols, 1.0 / rows, M({{"x", x0}, {"y", y0}, {"z", lift * bump(q)}, {"rx", 180 * easeInOut(q)}}), true);
                }
        });

    add(list, "newspaper", "3D Newspaper Spin", "The next picture spins in from far away like a headline in an old film, landing over the first.",
        {num("spins", "Spins", 0, 8, 3, 1), num("distance", "From", 2, 30, 12, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, from);
            s.pictures = {whole(to)};
            const double e = easeOut(p);
            s.objects.append(empty(S("paper"), M({{"z", -prm.num(QStringLiteral("distance")) * (1 - e)}, {"rz", 360 * prm.num(QStringLiteral("spins")) * (1 - e)}})));
            s.objects.append(card(S("page"), 0, A, 1, M({{"parent", "paper"}, {"unlit", true}})));
        });

    for (size_t i = first; i < list.size(); ++i)
        list[i].category = QStringLiteral("3D Classic");
}

void addWeirdTransitions(std::vector<TransitionDef>& list)
{
    const size_t first = list.size();

    add(list, "shred", "3D Shredder", "The picture is cut into strips that come apart and flutter down, showing the next one.",
        {num("strips", "Strips", 4, 40, 16, 0), num("spin", "Flutter", 0, 720, 300, 0, "°")},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int n = int(std::lround(prm.num(QStringLiteral("strips"))));
            const double w = A / n, cut = clamp01(p / 0.25), spin = prm.num(QStringLiteral("spin"));
            for (int i = 0; i < n; ++i) {
                const double u = clamp01((p - 0.2 - 0.35 * rnd(i, 1)) / 0.45), side = i % 2 ? 1 : -1;
                s.pictures.push_back(part(from, double(i) / n, 0, 1.0 / n, 1));
                const QString id = N("strip", i);
                s.objects.append(empty(id, M({{"x", (-A / 2 + (i + 0.5) * w) * (1 + 0.08 * cut) + side * 0.1 * u}, {"y", -2.4 * u * u + 0.05 * side * cut},
                                              {"z", 0.5 * u * rnd(i, 2)}, {"ry", spin * u * (rnd(i, 3) - 0.3)}, {"rz", 25 * side * u}})));
                s.objects.append(card(id + S("_c"), i, w * 0.96, 1, M({{"parent", id}, {"double_sided", true}, {"segments", 1}})));
            }
        });

    add(list, "vortex", "3D Vortex", "The picture breaks into tiles that are sucked out of the frame in a swirl towards you, showing the next one.",
        {num("columns", "Columns", 3, 14, 10, 0), num("rows", "Rows", 2, 9, 6, 0), num("swirl", "Swirl", -1080, 1080, 360, 0, "°")},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 120 / cols);
            const double swirl = prm.num(QStringLiteral("swirl")) * kPi / 180;
            for (int j = 0; j < rows; ++j)
                for (int i = 0; i < cols; ++i) {
                    const int k = j * cols + i;
                    const double x0 = -A / 2 + (i + 0.5) * A / cols, y0 = 0.5 - (j + 0.5) / rows, r0 = std::hypot(x0, y0), a0 = std::atan2(y0, x0);
                    const double u = easeIn(clamp01((p - 0.5 * (1 - r0 / std::hypot(A / 2, 0.5)) - 0.1 * rnd(k, 1)) / 0.5));
                    const double a = a0 + swirl * u, r = r0 * (1 + 1.8 * u);
                    s.pictures.push_back(part(from, double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows));
                    const QString id = N("tile", k);
                    s.objects.append(empty(id, M({{"x", r * std::cos(a)}, {"y", r * std::sin(a)}, {"z", 1.6 * u}, {"rz", swirl * u * 180 / kPi}, {"rx", 200 * u * (rnd(k, 2) - 0.5)}})));
                    s.objects.append(card(id + S("_c"), k, A / cols, 1.0 / rows, M({{"parent", id}, {"double_sided", true}, {"segments", 1}})));
                }
        });

    add(list, "origami", "3D Origami", "The picture folds in half, then in half again like a sheet of paper, and the little folded square flies away.",
        {}, [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            const double f1 = easeInOut(clamp01(p / 0.3)), f2 = easeInOut(clamp01((p - 0.3) / 0.3)), f3 = easeIn(clamp01((p - 0.6) / 0.4));
            s.pictures = {part(from, 0, 0, 0.5, 0.5), part(from, 0.5, 0, 0.5, 0.5), part(from, 0, 0.5, 0.5, 0.5), part(from, 0.5, 0.5, 0.5, 0.5)};
            s.objects.append(empty(S("sheet"), M({{"x", -1.6 * A * f3}, {"y", 1.4 * f3}, {"z", -2.5 * f3}, {"rz", 220 * f3}, {"ry", 50 * f3}})));
            s.objects.append(card(S("bl"), 2, A / 2, 0.5, M({{"parent", "sheet"}, {"x", -A / 4}, {"y", -0.25}})));
            s.objects.append(empty(S("foldL"), M({{"parent", "sheet"}, {"z", 0.003}, {"rx", 179 * f1}})));
            faces(s, S("tl"), 0, 0, A / 2, 0.5, M({{"parent", "foldL"}, {"x", -A / 4}, {"y", 0.25}}));
            s.objects.append(empty(S("foldX"), M({{"parent", "sheet"}, {"z", 0.006}, {"ry", -179 * f2}})));
            faces(s, S("br"), 3, 3, A / 2, 0.5, M({{"parent", "foldX"}, {"x", A / 4}, {"y", -0.25}}));
            s.objects.append(empty(S("foldR"), M({{"parent", "foldX"}, {"z", 0.003}, {"rx", 179 * f1}})));
            faces(s, S("tr"), 1, 1, A / 2, 0.5, M({{"parent", "foldR"}, {"x", A / 4}, {"y", 0.25}}));
        });

    add(list, "paper_plane", "3D Paper Plane", "The picture folds up into a paper plane and glides away into the distance, showing the next one.",
        {num("loop", "Loop", 0, 1, 0.5, 2)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const double fold = easeInOut(clamp01(p / 0.4)), fly = easeIn(clamp01((p - 0.35) / 0.65)), loop = prm.num(QStringLiteral("loop"));
            s.pictures = {part(from, 0, 0, 0.5, 1), part(from, 0.5, 0, 0.5, 1)};
            s.objects.append(empty(S("plane"), M({{"x", 1.2 * A * fly}, {"y", 0.8 * fly + loop * 0.6 * std::sin(kPi * fly)}, {"z", -7 * fly * fly},
                                                  {"rx", -60 * fold + loop * 120 * fly}, {"ry", -35 * fly}, {"rz", -20 * fold}})));
            for (int k = 0; k < 2; ++k) {
                const double sd = k ? 1 : -1;
                s.objects.append(empty(N("wing", k), M({{"parent", "plane"}, {"ry", sd * -72 * fold}})));
                s.objects.append(card(N("half", k), k, A / 2 * (1 - 0.45 * fold), 1 - 0.3 * fold,
                                      M({{"parent", N("wing", k)}, {"x", sd * A / 4 * (1 - 0.45 * fold)}, {"double_sided", true}})));
            }
        });

    add(list, "crush", "3D Paper Ball", "The picture is screwed up into a ball, which bounces away out of the frame, showing the next one.",
        {num("bounces", "Bounces", 0, 4, 2, 0)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int cols = 7, rows = 5;
            const double c = easeInOut(clamp01(p / 0.5)), t = clamp01((p - 0.45) / 0.55), nb = prm.num(QStringLiteral("bounces"));
            const double hop = std::abs(std::sin(kPi * (nb + 1) * t)) * 0.5 * (1 - t);
            s.objects.append(empty(S("ball"), M({{"x", 1.4 * A * t}, {"y", -0.32 * std::min(1.0, t * 4) + hop - 0.6 * t * t}, {"z", 0.2 * t}, {"rz", -540 * t}})));
            for (int j = 0; j < rows; ++j)
                for (int i = 0; i < cols; ++i) {
                    const int k = j * cols + i;
                    const double x0 = -A / 2 + (i + 0.5) * A / cols, y0 = 0.5 - (j + 0.5) / rows;
                    QVector3D d(float(x0), float(y0), float(rnd(k, 1) - 0.5));
                    d = d.normalized() * 0.16f;
                    s.pictures.push_back(part(from, double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows));
                    const QString id = N("bit", k);
                    s.objects.append(empty(id, M({{"parent", "ball"}, {"x", x0 + (d.x() - x0) * c}, {"y", y0 + (d.y() - y0) * c}, {"z", d.z() * c},
                                                  {"rx", 170 * c * (rnd(k, 2) - 0.5)}, {"ry", 170 * c * (rnd(k, 3) - 0.5)}, {"rz", 120 * c * (rnd(k, 4) - 0.5)}})));
                    s.objects.append(card(id + S("_c"), k, A / cols * (1 - 0.45 * c), 1.0 / rows * (1 - 0.45 * c), M({{"parent", id}, {"double_sided", true}, {"segments", 1}})));
                }
        });

    add(list, "ferris_wheel", "3D Ferris Wheel", "The pictures ride in the cars of a big wheel: it turns and brings the next one round in front.",
        {fx::color("sky", "Sky colour", 0x78aee0), fx::color("wheel", "Wheel colour", 0xe8e8f0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double R = A * 1.3, rot = 60 * easeInOut(p), cy = R;
            s.pictures = {whole(from), whole(to)};
            const QString wheel = prm.color(QStringLiteral("wheel")).name();
            s.objects.append(O(S("sky"), "plane", {{"color", prm.color(QStringLiteral("sky")).name()}, {"unlit", true}, {"floor", true}, {"rx", 90}, {"y", cy}, {"z", -4}, {"scale", 40}}));
            s.objects.append(O(S("hub"), "cylinder", {{"color", wheel}, {"y", cy}, {"z", -0.15}, {"rx", 90}, {"sx", 0.25}, {"sy", 0.1}, {"sz", 0.25}, {"segments", 10}}));
            for (int k = -1; k <= 4; ++k) {
                const double a = (-90 + k * 60 + rot) * kPi / 180, x = R * std::cos(a), y = cy + R * std::sin(a);
                s.objects.append(O(N("spoke", k + 1), "cube", {{"color", wheel}, {"x", x / 2}, {"y", cy + R * std::sin(a) / 2}, {"z", -0.12}, {"rz", a * 180 / kPi - 90}, {"sx", 0.04}, {"sy", R}, {"sz", 0.04}}));
                s.objects.append(O(N("arm", k + 1), "cube", {{"color", wheel}, {"x", x}, {"y", y + 0.55}, {"z", -0.05}, {"sx", 0.03}, {"sy", 0.12}, {"sz", 0.03}}));
                s.objects.append(card(N("car", k + 1), k == -1 ? 1 : k == 0 ? 0 : (k % 2 ? 1 : 0), A, 1, M({{"x", x}, {"y", y}, {"unlit", true}})));
            }
            const double b = bump(p);
            s.camera = M({{"x", 0}, {"y", 0.6 * b}, {"z", kNear + 3.2 * b}, {"look_x", 0}, {"look_y", 0.8 * b}, {"look_z", -1}, {"fov", kFov}});
        });

    add(list, "conveyor", "3D Conveyor Belt", "The pictures stand on a conveyor belt: the view lifts as the belt carries the first away and brings the next one in.",
        {fx::color("belt", "Belt colour", 0x2c2c30)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double gap = A * 1.25, e = easeInOut(p), b = bump(p), slide = gap * e, check = 0.25;
            s.pictures = {whole(from), whole(to)};
            s.objects.append(card(S("first"), 0, A, 1, M({{"x", -slide}})));
            s.objects.append(card(S("next"), 1, A, 1, M({{"x", gap - slide}})));
            s.objects.append(O(S("belt"), "plane", {{"texture", "checker"}, {"checks", 48}, {"color", prm.color(QStringLiteral("belt")).name()}, {"color2", "#46464c"}, {"floor", true},
                                                    {"x", -std::fmod(slide, check * 2)}, {"y", -0.505}, {"sx", 48 * check}, {"sz", 0.9}, {"segments", 16}}));
            for (int side = -1; side <= 1; side += 2)
                s.objects.append(O(N("rail", side + 1), "cube", {{"color", "#e0b020"}, {"y", -0.53}, {"z", side * 0.47}, {"sx", 12}, {"sy", 0.08}, {"sz", 0.04}}));
            s.objects.append(O(S("floor"), "plane", {{"color", "#5a5650"}, {"floor", true}, {"y", -0.9}, {"scale", 30}}));
            s.objects.append(O(S("wall"), "plane", {{"color", "#6a6e78"}, {"floor", true}, {"rx", 90}, {"y", 1}, {"z", -1.5}, {"sx", 30}, {"sz", 6}}));
            s.camera = M({{"x", 0}, {"y", 0.9 * b}, {"z", kNear + 1.4 * b}, {"look_x", 0}, {"look_y", -0.1 * b}, {"look_z", -1}, {"fov", kFov}});
        });

    add(list, "curtains", "3D Theatre Curtains", "Heavy curtains close across the first picture, then open on the next one.",
        {fx::color("velvet", "Curtain colour", 0x8a1020), num("folds", "Folds", 4, 16, 9, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, p < 0.5 ? from : to);
            const int n = int(std::lround(prm.num(QStringLiteral("folds"))));
            const double c = p < 0.5 ? easeInOut(clamp01(p / 0.42)) : easeInOut(clamp01((1 - p) / 0.42));
            const QString velvet = prm.color(QStringLiteral("velvet")).name();
            for (int side = -1; side <= 1; side += 2) {
                const double span = 0.02 + (A / 2 - 0.02) * c, w = span / n;
                for (int i = 0; i < n; ++i)
                    s.objects.append(O(N(side < 0 ? "left" : "right", i), "cube", {{"color", velvet}, {"x", side * (A / 2 + 0.02 - (i + 0.5) * w)}, {"z", 0.02 + 0.015 * (i % 2)},
                                                                                   {"ry", (i % 2 ? 28 : -28) * (1.4 - c * 0.6)}, {"sx", w * 1.25}, {"sy", 1.06}, {"sz", 0.012}}));
            }
            s.objects.append(O(S("pelmet"), "cube", {{"color", velvet}, {"y", 0.56 - 0.1 * std::min(1.0, c * 4)}, {"z", 0.05}, {"sx", A * 1.05}, {"sy", 0.1}, {"sz", 0.04}}));
            s.more[S("light")] = M({{"x", 0.6}, {"y", -0.2}, {"z", -1}, {"ambient", 0.4}});
        });

    add(list, "wind", "3D Blown Away", "A gust blows the picture away in little pieces that flutter off sideways, showing the next one.",
        {num("columns", "Columns", 4, 16, 12, 0), num("rows", "Rows", 2, 10, 7, 0), choice("direction", "Blows to", {QStringLiteral("Right"), QStringLiteral("Left")})},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 150 / cols);
            const double dir = prm.choice(QStringLiteral("direction")) ? -1 : 1;
            for (int j = 0; j < rows; ++j)
                for (int i = 0; i < cols; ++i) {
                    const int k = j * cols + i;
                    const double x0 = -A / 2 + (i + 0.5) * A / cols, y0 = 0.5 - (j + 0.5) / rows;
                    const double u = clamp01((p - 0.55 * (0.5 - dir * x0 / A) - 0.15 * rnd(k, 1)) / 0.4);
                    s.pictures.push_back(part(from, double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows));
                    const QString id = N("bit", k);
                    s.objects.append(empty(id, M({{"x", x0 + dir * (3.2 * u * u + 0.1 * std::sin(9 * u + k))}, {"y", y0 + 0.35 * u * std::sin(5 * u + rnd(k, 2) * 6)},
                                                  {"z", 0.8 * u * rnd(k, 3)}, {"rx", 900 * u * (rnd(k, 4) - 0.5)}, {"ry", 600 * u * rnd(k, 5)}})));
                    s.objects.append(card(id + S("_c"), k, A / cols, 1.0 / rows, M({{"parent", id}, {"double_sided", true}, {"segments", 1}})));
                }
        });

    add(list, "sheep", "3D Falling Sheep", "A flock of sheep tumbles down from the sky across the picture, leaving the next picture where they've fallen.",
        {num("flock", "Sheep", 6, 24, 14, 0), choice("direction", "Across", {QStringLiteral("Left to right"), QStringLiteral("Right to left")})},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const int n = int(std::lround(prm.num(QStringLiteral("flock"))));
            const bool rtl = prm.choice(QStringLiteral("direction"));
            const double edge = clamp01((p - 0.1) / 0.8); // (how far across the next picture is)
            if (rtl) {
                sharp(s.under, from, 0, 1 - edge);
                sharp(s.under, to, 1 - edge, edge);
            } else {
                sharp(s.under, to, 0, edge);
                sharp(s.under, from, edge, 1 - edge);
            }
            for (int k = 0; k < 2 * n; ++k) {
                const double f = (k % n + 0.5) / n + (k < n ? 0 : 0.5 / n) - 0.25 / n, fx = rtl ? 1 - f : f;
                const double when = 0.1 + 0.8 * f + (k < n ? -0.06 : 0.04), u = (p - when) / 0.2 + 0.5; // (0.5: level with the middle)
                if (u <= -0.1 || u >= 1.1)
                    continue;
                const QString id = N("sheep", k);
                s.objects.append(empty(id, M({{"x", -A / 2 + fx * A + 0.04 * (rnd(k, 1) - 0.5)}, {"y", 0.85 - 1.7 * u}, {"z", 0.15 + 0.15 * rnd(k, 2)},
                                              {"rz", 540 * u * (rnd(k, 3) - 0.5)}, {"rx", 90 * u * (rnd(k, 4) - 0.5)}, {"scale", 0.9 + 0.3 * rnd(k, 5)}})));
                s.objects.append(O(id + S("_wool"), "sphere", {{"parent", id}, {"color", "#f4f2ea"}, {"sx", 0.17}, {"sy", 0.12}, {"sz", 0.12}, {"segments", 8}}));
                s.objects.append(O(id + S("_head"), "sphere", {{"parent", id}, {"color", "#1c1c1c"}, {"x", 0.1}, {"y", 0.03}, {"sx", 0.065}, {"sy", 0.055}, {"sz", 0.055}, {"segments", 6}}));
                for (int l = 0; l < 4; ++l)
                    s.objects.append(O(id + N("_leg", l), "cylinder", {{"parent", id}, {"color", "#1c1c1c"}, {"x", l < 2 ? 0.05 : -0.05}, {"y", -0.075}, {"z", l % 2 ? 0.035 : -0.035},
                                                                      {"sx", 0.018}, {"sy", 0.06}, {"sz", 0.018}, {"segments", 4}}));
            }
            s.more[S("light")] = M({{"x", 0.3}, {"y", -0.6}, {"z", -1}, {"ambient", 0.55}});
        });

    add(list, "pop_up", "3D Pop-up Book", "The first picture falls back flat like a page and the next one pops up off it like a pop-up book.",
        {fx::color("tabs", "Tab colour", 0xd84a3a)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double fall = easeIn(clamp01(p / 0.45)), up = clamp01((p - 0.45) / 0.55), b = bump(p);
            const double rise = up <= 0 ? 0 : 1 - std::exp(-5 * up) * std::cos(7 * up); // (springs up, wobbles)
            s.pictures = {whole(from), whole(to)};
            s.objects.append(O(S("page"), "plane", {{"color", "#efe9dc"}, {"floor", true}, {"y", -0.502}, {"z", -0.5}, {"sx", A * 2.2}, {"sz", 1.4}}));
            s.objects.append(O(S("desk"), "plane", {{"color", "#6a4a32"}, {"floor", true}, {"y", -0.51}, {"scale", 12}}));
            s.objects.append(O(S("wall"), "plane", {{"color", "#cfc6b4"}, {"floor", true}, {"rx", 90}, {"y", 1}, {"z", -2.5}, {"sx", 12}, {"sz", 6}}));
            s.objects.append(card(S("first"), 0, A, 1, M({{"pivot_z", 0.5}, {"y", -0.5}, {"rx", 90 - 90 * fall}, {"double_sided", true}})));
            if (p > 0.45) {
                s.objects.append(card(S("next"), 1, A, 1, M({{"pivot_z", 0.5}, {"y", -0.499}, {"z", -0.002}, {"rx", 90 * rise}, {"double_sided", true}})));
                for (int side = -1; side <= 1; side += 2) // (the paper tabs it stands on)
                    s.objects.append(O(N("tab", side + 1), "plane", {{"color", prm.color(QStringLiteral("tabs")).name()}, {"double_sided", true}, {"x", side * A * 0.38},
                                                                     {"y", -0.5 + 0.17 * rise}, {"z", -0.25 * rise}, {"rx", 90 - 50 * (1 - rise)}, {"ry", side * 35},
                                                                     {"sx", 0.18}, {"sz", std::max(0.01, 0.35 * rise)}}));
            }
            s.camera = M({{"x", 0}, {"y", 0.9 * b}, {"z", kNear + 0.9 * b}, {"look_x", 0}, {"look_y", -0.3 * b}, {"look_z", -1}, {"fov", kFov}});
        });

    add(list, "blast_off", "3D Blast Off", "The picture shakes, lights its rockets and blasts off out of the top of the frame in a cloud of smoke, showing the next one.",
        {num("shake", "Shake", 0, 0.1, 0.02, 3)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            s.pictures = {whole(from)};
            const double ign = clamp01(p / 0.3), go = clamp01((p - 0.3) / 0.7), y = 3.4 * go * go;
            const double sh = prm.num(QStringLiteral("shake")) * ign * (1 - go) * std::sin(p * 230);
            s.objects.append(empty(S("rocket"), M({{"x", sh}, {"y", y}, {"rz", sh * 40}})));
            s.objects.append(card(S("picture"), 0, A, 1, M({{"parent", "rocket"}})));
            for (int k = 0; k < 5; ++k) {
                const double fl = ign * (0.75 + 0.25 * std::sin(p * 97 + k * 2.1));
                s.objects.append(O(N("flame", k), "cone", {{"parent", "rocket"}, {"color", k % 2 ? "#ffd23a" : "#ff6a1a"}, {"unlit", true}, {"x", (k - 2) * A * 0.2}, {"y", -0.5 - 0.15 * fl},
                                                           {"z", 0.02}, {"rz", 180}, {"sx", 0.12 * fl}, {"sy", 0.3 * fl}, {"sz", 0.12 * fl}, {"segments", 6}}));
            }
            for (int k = 0; k < 14; ++k) {
                const double born = 0.25 + 0.05 * k, age = clamp01((p - born) / 0.5);
                if (p < born)
                    continue;
                const double bx = (rnd(k, 1) - 0.5) * A, by = 3.4 * std::pow(clamp01((born - 0.3) / 0.7), 2) - 0.6;
                s.objects.append(O(N("smoke", k), "sphere", {{"color", "#d0d0d4"}, {"opacity", 1 - age}, {"x", bx + (rnd(k, 2) - 0.5) * age}, {"y", by - 0.1 * age},
                                                             {"z", 0.1}, {"scale", 0.15 + 0.5 * age}, {"segments", 8}}));
            }
        });

    add(list, "hinge", "3D Hinge Drop", "The picture loses a hinge: it swings down from one top corner, hangs, then drops away, showing the next one.",
        {choice("corner", "Hangs from", {QStringLiteral("Top left"), QStringLiteral("Top right")})},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            s.pictures = {whole(from)};
            const double sd = prm.choice(QStringLiteral("corner")) ? -1 : 1, u = clamp01(p / 0.62), drop = clamp01((p - 0.62) / 0.38);
            const double a = -sd * (62 * (1 - std::exp(-4 * u) * std::cos(9 * u)) + 40 * drop);
            s.objects.append(empty(S("corner"), M({{"x", -sd * A / 2}, {"y", 0.5 - 3 * drop * drop}, {"z", 0.6 * drop}, {"rz", a}, {"rx", 50 * drop}})));
            s.objects.append(card(S("picture"), 0, A, 1, M({{"parent", "corner"}, {"x", sd * A / 2}, {"y", -0.5}, {"double_sided", true}})));
            s.objects.append(O(S("screw"), "cylinder", {{"parent", "corner"}, {"color", "#b0b0b8"}, {"x", sd * 0.04}, {"y", -0.04}, {"z", 0.01}, {"rx", 90}, {"sx", 0.03}, {"sy", 0.01}, {"sz", 0.03}, {"segments", 6}}));
        });

    add(list, "squash", "3D Squash", "The next picture drops on the first like a heavy slab and squashes it flat, then bounces into place.",
        {num("shake", "Shake", 0, 0.1, 0.03, 3)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            s.pictures = {whole(from), whole(to)};
            const double land = 0.6, u = clamp01(p / land), yb = 1.05 - 1.53 * u * u; // (the slab's lower edge: from just above the frame)
            const double left = std::clamp(yb + 0.5, 0.02, 1.0);                     // (the first's height, squashed)
            const double after = clamp01((p - land) / (1 - land)), squish = p > land ? std::exp(-5 * after) * std::sin(12 * after) * 0.08 : 0;
            if (p < land + 0.1)
                s.objects.append(card(S("first"), 0, A * (1 + 0.25 * (1 - left)), left, M({{"y", -0.5 + left / 2}, {"z", -0.01}})));
            s.objects.append(card(S("next"), 1, A * (1 + squish), 1 - squish, M({{"y", p < land ? yb + 0.5 : -0.5 + (1 - squish) / 2}})));
            if (p > land) {
                const double c = clamp01((p - land) / 0.3);
                for (int k = 0; k < 10; ++k) {
                    const double side = k % 2 ? 1 : -1;
                    s.objects.append(O(N("dust", k), "cube", {{"color", "#c8c0b0"}, {"opacity", 1 - c}, {"x", side * (A * 0.45 + c * 0.4 * rnd(k, 1))}, {"y", -0.47 + c * 0.25 * rnd(k, 2)},
                                                              {"z", 0.1 + 0.3 * c * rnd(k, 3)}, {"scale", 0.05}, {"ry", c * 300}}));
                }
            }
            const double sh = p > land ? prm.num(QStringLiteral("shake")) * (1 - after) * std::sin(after * 70) : 0;
            s.camera = straight(sh, sh * 0.6, kNear);
        });

    for (size_t i = first; i < list.size(); ++i)
        list[i].category = QStringLiteral("3D Weird");
}


// ---- Wilder 3D transitions: things smashing the picture ("3D Chaos") and mind-benders ("3D Trippy") ----

// A card on its own empty: `place` moves and turns the empty (rz spins it in the screen), the card keeps the look keys.
void held(Shot& s, const QString& id, int picture, double w, double h, QJsonObject place)
{
    QJsonObject look{{S("parent"), id}};
    for (const char* k : {"opacity", "color", "unlit", "double_sided"})
        if (place.contains(QLatin1String(k)))
            look[QLatin1String(k)] = place.take(QLatin1String(k));
    s.objects.append(empty(id, place));
    s.objects.append(card(id + S("_c"), picture, w, h, look));
}
double frac(double v) { return v - std::floor(v); }
int addPic(Shot& s, const retro3d::Pic& p)
{
    s.pictures.push_back(p);
    return int(s.pictures.size()) - 1;
}
// Tiles of one picture, each a card on an empty; `place` says where tile (i, j) goes (an empty object: left out).
void tiles(Shot& s, const Src* img, int cols, int rows, double A, const char* name, const std::function<QJsonObject(int i, int j, int k, double x0, double y0)>& place)
{
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < cols; ++i) {
            const int k = j * cols + i;
            QJsonObject o = place(i, j, k, -A / 2 + (i + 0.5) * A / cols, 0.5 - (j + 0.5) / rows);
            if (o.isEmpty())
                continue;
            held(s, N(name, k), addPic(s, part(img, double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows)), A / cols, 1.0 / rows, o);
        }
}
// A box stretched between two points (a stick, a beam, a bolt).
QJsonObject stick(const QString& id, double ax, double ay, double az, double bx, double by, double bz, double thick, KV kv = {})
{
    QJsonObject o = O(id, "cube", kv);
    const double dx = bx - ax, dy = by - ay, dz = bz - az;
    o[S("x")] = (ax + bx) / 2;
    o[S("y")] = (ay + by) / 2;
    o[S("z")] = (az + bz) / 2;
    o[S("ry")] = std::atan2(dx, dz) * 180 / kPi;
    o[S("rx")] = std::atan2(-dy, std::hypot(dx, dz)) * 180 / kPi;
    o[S("sx")] = thick;
    o[S("sy")] = thick;
    o[S("sz")] = std::max(0.001, std::sqrt(dx * dx + dy * dy + dz * dz));
    return o;
}
QJsonObject look(double x, double y, double z, double lx, double ly, double lz, double fov = kFov)
{
    return M({{"x", x}, {"y", y}, {"z", z}, {"look_x", lx}, {"look_y", ly}, {"look_z", lz}, {"fov", fov}});
}
void spaceSky(Shot& s) { s.more[S("sky")] = M({{"top", "#0c0620"}, {"horizon", "#3a1650"}, {"stars", 160}}); }
QString hueOf(double h, int s = 200, int v = 255) { return QColor::fromHsv(int(std::fmod(std::fmod(h, 360) + 360, 360)), s, v).name(); }

void addChaosTransitions2(std::vector<TransitionDef>& list);
void addChaosTransitions(std::vector<TransitionDef>& list)
{
    const size_t first = list.size();

    add(list, "meteor", "3D Meteor Strike", "A flaming meteor streaks down out of the sky and smashes the picture to pieces, showing the next one.",
        {num("columns", "Columns", 4, 16, 10, 0), num("rows", "Rows", 3, 9, 6, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const double hitAt = 0.35, fly = clamp01(p / hitAt), blast = clamp01((p - hitAt) / (1 - hitAt));
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 144 / cols);
            tiles(s, from, cols, rows, A, "shard", [&](int, int, int k, double x0, double y0) {
                const double r = std::hypot(x0, y0) + 0.05, e = easeOut(blast);
                return M({{"x", x0 + x0 / r * 1.6 * e}, {"y", y0 + y0 / r * 1.2 * e - 1.5 * blast * blast}, {"z", 1.2 * e * rnd(k, 1)}, {"rx", 400 * e * (rnd(k, 2) - 0.5)}, {"ry", 400 * e * (rnd(k, 3) - 0.5)}, {"double_sided", true}});
            });
            if (p < hitAt) {
                const double x = 1.1 - 1.1 * fly, y = 0.8 - 0.8 * fly, z = -0.4 + 0.5 * fly;
                s.objects.append(O(S("rock"), "sphere", {{"color", "#5a3a2a"}, {"flat", true}, {"segments", 6}, {"x", x}, {"y", y}, {"z", z}, {"rz", 400 * fly}, {"scale", 0.18}}));
                for (int k = 0; k < 8; ++k)
                    s.objects.append(O(N("flame", k), "sphere", {{"color", k % 2 ? "#ffb030" : "#ff5010"}, {"unlit", true}, {"segments", 5}, {"opacity", 0.8 - 0.08 * k}, {"x", x + 0.09 * k}, {"y", y + 0.07 * k},
                                                                 {"z", z - 0.03 * k}, {"scale", 0.17 - 0.015 * k}}));
            } else if (blast < 0.4)
                s.objects.append(O(S("boom"), "sphere", {{"color", "#fff0a0"}, {"unlit", true}, {"segments", 10}, {"opacity", 1 - blast / 0.4}, {"z", 0.1}, {"scale", 0.3 + 2.5 * blast}}));
        });

    add(list, "bulldozer", "3D Bulldozer", "A little yellow bulldozer drives across and shoves the picture off the side in a heap, showing the next one.",
        {}, [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            const double bx = -A / 2 - 0.5 + (A + 1.2) * easeInOut(p); // (the blade's front edge)
            sharp(s.under, to, 0, clamp01((bx + A / 2) / A));
            const int cols = 12, rows = 7;
            tiles(s, from, cols, rows, A, "rubble", [&](int i, int j, int k, double x0, double y0) {
                const double over = bx - (x0 - A / cols / 2), pile = std::max(0.0, over);
                if (pile > 0.8)
                    return QJsonObject();
                const double heap = pile * 0.7;
                return M({{"x", std::max(x0, bx + 0.02 + 0.05 * rnd(k, 1) * pile * 10)}, {"y", y0 - heap * (1 - double(j) / rows) * 0.3 + 0.1 * heap * rnd(k, 2)},
                          {"z", 0.25 * heap * rnd(k, 3)}, {"rz", 90 * heap * (rnd(k, 4) - 0.5)}, {"rx", 60 * heap * rnd(k, 5)}, {"double_sided", true}});
                (void)i;
            });
            s.objects.append(empty(S("dozer"), M({{"x", bx - 0.32}, {"y", -0.32}, {"z", 0.15}})));
            s.objects.append(O(S("cab"), "cube", {{"parent", "dozer"}, {"color", "#f0b020"}, {"x", -0.12}, {"y", 0.12}, {"sx", 0.3}, {"sy", 0.22}, {"sz", 0.3}}));
            s.objects.append(O(S("roof"), "cube", {{"parent", "dozer"}, {"color", "#f0b020"}, {"x", -0.16}, {"y", 0.3}, {"sx", 0.2}, {"sy", 0.14}, {"sz", 0.26}}));
            s.objects.append(O(S("window"), "cube", {{"parent", "dozer"}, {"color", "#80c0e0"}, {"x", -0.06}, {"y", 0.3}, {"sx", 0.02}, {"sy", 0.1}, {"sz", 0.22}}));
            s.objects.append(O(S("tracks"), "cube", {{"parent", "dozer"}, {"color", "#202020"}, {"x", -0.1}, {"y", -0.05}, {"sx", 0.42}, {"sy", 0.1}, {"sz", 0.34}}));
            s.objects.append(O(S("blade"), "cube", {{"parent", "dozer"}, {"color", "#c08010"}, {"x", 0.17}, {"y", 0.04}, {"sx", 0.04}, {"sy", 0.24}, {"sz", 0.4}}));
        });

    add(list, "wrecking", "3D Wrecking Ball", "A wrecking ball swings in on its chain and knocks the picture flying in bits, showing the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            const double hitAt = 0.4, a = (-75 + 75 * easeIn(clamp01(p / hitAt))) * kPi / 180 + (p > hitAt ? 0.6 * easeOut((p - hitAt) / (1 - hitAt)) : 0), L = 1.6;
            const double bx = L * std::sin(a), by = 1.7 - L * std::cos(a), blast = clamp01((p - hitAt) / (1 - hitAt));
            tiles(s, from, 10, 6, A, "brick", [&](int, int, int k, double x0, double y0) {
                const double near = std::exp(-std::hypot(x0, y0 - 0.1) * 1.5), e = easeOut(blast) * (0.4 + near);
                return M({{"x", x0 + 1.8 * e + 0.2 * e * (rnd(k, 1) - 0.5)}, {"y", y0 + 0.4 * e * (rnd(k, 2) - 0.3) - 1.2 * blast * blast}, {"z", -1.5 * e * rnd(k, 3)},
                          {"rx", 300 * e * (rnd(k, 4) - 0.5)}, {"ry", 300 * e * rnd(k, 5)}, {"double_sided", true}});
            });
            s.objects.append(stick(S("chain"), 0, 1.7, 0.25, bx, by, 0.25, 0.02, {{"color", "#404040"}}));
            s.objects.append(O(S("ball"), "sphere", {{"color", "#202024"}, {"chrome", true}, {"segments", 12}, {"x", bx}, {"y", by}, {"z", 0.25}, {"scale", 0.36}}));
        });

    add(list, "twister", "3D Twister", "A tornado tears the picture up tile by tile and whirls the pieces up into the sky, showing the next one.",
        {num("columns", "Columns", 4, 16, 12, 0), num("rows", "Rows", 3, 9, 7, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 144 / cols);
            tiles(s, from, cols, rows, A, "leaf", [&](int i, int j, int k, double x0, double y0) {
                const double u = easeIn(clamp01((p - 0.5 * (double(rows - 1 - j) / rows) * 0.6 - 0.3 * rnd(k, 1) * 0.6 - 0.05) / 0.55));
                const double a = std::atan2(0.0, x0) + 8 * u + i * 0.3, r = std::abs(x0) * (1 - u) + (0.15 + 0.5 * u) * u;
                return M({{"x", x0 * (1 - u) + r * std::cos(a) * u}, {"y", y0 + 2.2 * u * u}, {"z", r * std::sin(a) * u}, {"rz", 500 * u * (rnd(k, 2) - 0.5)}, {"ry", 600 * u}, {"double_sided", true}});
            });
            for (int k = 0; k < 40; ++k) {
                const double h = frac(k / 40.0 + p * 2), a = k * 1.7 + p * 30, r = 0.08 + 0.5 * h;
                s.objects.append(O(N("dust", k), "cube", {{"color", "#9a8a70"}, {"opacity", 0.6 * bump(p * 1.3)}, {"x", r * std::cos(a)}, {"y", -0.6 + 1.6 * h}, {"z", r * std::sin(a)}, {"scale", 0.03}}));
            }
        });

    add(list, "kaboom", "3D Kaboom", "The picture blows up in a white flash: its pieces fly at you in every direction and the next one is behind.",
        {num("columns", "Columns", 4, 16, 12, 0), num("rows", "Rows", 3, 9, 7, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 144 / cols);
            const double e = easeOut(clamp01((p - 0.15) / 0.85)), shake = 0.03 * bump(p * 2) * std::sin(p * 90);
            if (p > 0.1)
                tiles(s, from, cols, rows, A, "bit", [&](int, int, int k, double x0, double y0) {
                    const double r = std::hypot(x0, y0) + 0.08;
                    return M({{"x", x0 + x0 / r * 1.8 * e}, {"y", y0 + y0 / r * 1.3 * e}, {"z", (0.2 + 0.6 * rnd(k, 1)) * e}, {"rx", 700 * e * (rnd(k, 2) - 0.5)}, {"ry", 700 * e * (rnd(k, 3) - 0.5)}, {"double_sided", true}});
                });
            else
                held(s, S("whole"), addPic(s, whole(from)), A, 1, M({{"x", 0.02 * std::sin(p * 200)}, {"rz", 2 * std::sin(p * 150)}}));
            const double f = clamp01((p - 0.1) / 0.3);
            if (f > 0 && f < 1)
                s.objects.append(O(S("flash"), "sphere", {{"color", "#ffffff"}, {"unlit", true}, {"segments", 12}, {"opacity", 1 - f}, {"z", 0.2}, {"scale", 0.4 + 3 * f}}));
            for (int k = 0; k < 16 && f > 0; ++k) {
                const double a = 2 * kPi * k / 16, r = 0.2 + 1.2 * e;
                s.objects.append(O(N("smoke", k), "sphere", {{"color", "#605858"}, {"opacity", 0.7 * (1 - e)}, {"segments", 6}, {"x", r * std::cos(a)}, {"y", r * std::sin(a) * 0.6}, {"z", 0.1}, {"scale", 0.2 + 0.2 * e}}));
            }
            s.camera = look(shake, shake * 0.7, kNear, shake, shake * 0.7, 0);
        });

    add(list, "implode", "3D Implode", "The picture's tiles are sucked into a point in the middle and vanish, then the next one bursts back out of it.",
        {num("columns", "Columns", 4, 16, 12, 0), num("rows", "Rows", 3, 9, 7, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            spaceSky(s);
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 144 / cols);
            const bool in = p < 0.5;
            const double u = in ? easeIn(p / 0.5) : 1 - easeOut((p - 0.5) / 0.5);
            tiles(s, in ? from : to, cols, rows, A, "bit", [&](int, int, int k, double x0, double y0) {
                const double q = clamp01(u * 1.3 - 0.3 * rnd(k, 1)), a = q * 5 * (in ? 1 : -1), c = std::cos(a), sn = std::sin(a), f = 1 - q;
                return M({{"x", (x0 * c - y0 * sn) * f}, {"y", (x0 * sn + y0 * c) * f}, {"z", -0.4 * q}, {"rz", a * 57.3}, {"opacity", 1 - q * q * q}});
            });
            const double g = bump(p);
            s.objects.append(O(S("core"), "sphere", {{"color", "#ffffff"}, {"unlit", true}, {"segments", 10}, {"opacity", g}, {"z", 0.05}, {"scale", 0.12 * g}}));
        });

    add(list, "avalanche", "3D Avalanche", "The picture gives way at the bottom and slides down in a tumbling avalanche of tiles, showing the next one.",
        {num("columns", "Columns", 4, 16, 12, 0), num("rows", "Rows", 3, 9, 7, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 144 / cols);
            tiles(s, from, cols, rows, A, "rock", [&](int, int j, int k, double x0, double y0) {
                const double u = clamp01((p - 0.5 * double(rows - 1 - j) / rows - 0.15 * rnd(k, 1)) / 0.45), d = u * u * 2.2;
                return M({{"x", x0 + 0.15 * d * (rnd(k, 2) - 0.5)}, {"y", y0 - d}, {"z", 0.6 * d * rnd(k, 3)}, {"rx", 360 * d * (0.5 + rnd(k, 4))}, {"rz", 60 * d * (rnd(k, 5) - 0.5)}, {"double_sided", true}});
            });
            for (int k = 0; k < 30; ++k) {
                const double q = clamp01(p * 1.5 - rnd(k, 1) * 0.5);
                s.objects.append(O(N("snow", k), "sphere", {{"color", "#f0f0f8"}, {"opacity", 0.7 * bump(q)}, {"segments", 5}, {"x", (rnd(k, 2) - 0.5) * A}, {"y", 0.5 - 1.4 * q}, {"z", 0.2 + 0.3 * rnd(k, 3)}, {"scale", 0.1 + 0.1 * rnd(k, 4)}}));
            }
        });

    add(list, "quake", "3D Earthquake", "The ground shakes, the picture cracks into slabs and they drop away into a chasm, showing the next one.",
        {num("shake", "Shake", 0, 0.1, 0.04, 3)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int n = 7;
            double edge = -A / 2;
            for (int i = 0; i < n; ++i) { // (uneven slabs)
                const double w = A / n * (0.7 + 0.6 * rnd(i, 1)) * (i == n - 1 ? 0 : 1) + (i == n - 1 ? A / 2 - edge : 0), x = edge + w / 2;
                const double u = clamp01((p - 0.25 - 0.4 * rnd(i, 2)) / 0.4), d = u * u;
                const QString id = N("slab", i);
                held(s, id, addPic(s, part(from, (edge + A / 2) / A, 0, w / A, 1)), w * 1.002, 1,
                     M({{"x", x + 0.05 * d * (rnd(i, 3) - 0.5)}, {"y", -2.5 * d}, {"z", -1.2 * d}, {"rx", -40 * d}, {"rz", 30 * d * (rnd(i, 4) - 0.5)}}));
                edge += w;
            }
            const double sh = prm.num(QStringLiteral("shake")) * bump(p) * std::sin(p * 120), sv = prm.num(QStringLiteral("shake")) * bump(p) * std::cos(p * 97);
            s.camera = look(sh, sv, kNear, sh, sv, 0);
        });

    add(list, "smash_through", "3D Smash Through", "The next picture rushes up from far behind and smashes straight through the first, sending its pieces at you.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            const double hitAt = 0.45, come = clamp01(p / hitAt), after = clamp01((p - hitAt) / (1 - hitAt));
            const double z = p < hitAt ? -6 * (1 - easeIn(come)) : 0.0;
            held(s, S("next"), addPic(s, whole(to)), A, 1, M({{"z", z - 0.01}, {"rz", 10 * (1 - come)}}));
            tiles(s, from, 10, 6, A, "glass", [&](int, int, int k, double x0, double y0) {
                if (p < hitAt) { // (it bulges and cracks as the next one hits it from behind)
                    const double push = easeIn(clamp01((p - hitAt + 0.15) / 0.15)) * std::max(0.0, 1 - std::hypot(x0, y0));
                    return M({{"x", x0}, {"y", y0}, {"z", 0.12 * push}, {"rx", 25 * push * (rnd(k, 4) - 0.5)}, {"ry", 25 * push * (rnd(k, 5) - 0.5)}});
                }
                const double e = easeOut(after), r = std::hypot(x0, y0) + 0.1;
                if (e > 0.98)
                    return QJsonObject();
                return M({{"x", x0 + x0 / r * 1.2 * e}, {"y", y0 + y0 / r * e - 0.6 * after * after}, {"z", (0.3 + 1.2 * rnd(k, 1)) * e}, {"rx", 500 * e * (rnd(k, 2) - 0.5)}, {"ry", 500 * e * (rnd(k, 3) - 0.5)}, {"double_sided", true}});
            });
        });

    add(list, "cannon", "3D Cannonball", "A cannon rolls in and fires: the ball punches a hole in the picture that blows wide open on the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            const double fire = 0.3, hit = 0.45, hole = easeOut(clamp01((p - hit) / 0.5)) * 1.3;
            const double cx = -A / 2 + 0.2, cy = -0.42;
            tiles(s, from, 14, 8, A, "bit", [&](int, int, int k, double x0, double y0) {
                const double r = std::hypot(x0 - 0.1, y0), out = clamp01((hole - r) * 4);
                if (out >= 1)
                    return QJsonObject();
                return M({{"x", x0 + (x0 - 0.1) / (r + 0.05) * 0.3 * out}, {"y", y0 + y0 / (r + 0.05) * 0.3 * out}, {"z", -0.6 * out}, {"ry", 200 * out * (rnd(k, 1) - 0.5)}, {"opacity", 1 - out}, {"double_sided", true}});
            });
            const double recoil = p > fire ? 0.08 * std::exp(-10 * (p - fire)) : 0, roll = clamp01(p / 0.15);
            s.objects.append(empty(S("cannon"), M({{"x", cx - 0.4 * (1 - roll) - recoil}, {"y", cy}, {"z", 0.3}, {"rz", 25}})));
            s.objects.append(O(S("barrel"), "cylinder", {{"parent", "cannon"}, {"color", "#303034"}, {"chrome", true}, {"segments", 10}, {"x", 0.1}, {"rz", -90}, {"sx", 0.11}, {"sy", 0.32}, {"sz", 0.11}}));
            s.objects.append(O(S("wheel"), "cylinder", {{"parent", "cannon"}, {"color", "#6a4020"}, {"segments", 10}, {"y", -0.06}, {"z", 0.06}, {"rx", 90}, {"sx", 0.14}, {"sy", 0.03}, {"sz", 0.14}}));
            if (p > fire && p < hit) {
                const double u = (p - fire) / (hit - fire);
                s.objects.append(O(S("ball"), "sphere", {{"color", "#101010"}, {"segments", 8}, {"x", cx + 0.15 + (0.1 - cx - 0.15) * u}, {"y", cy + 0.08 + (0 - cy - 0.08) * u}, {"z", 0.3 - 0.3 * u}, {"scale", 0.09}}));
                s.objects.append(O(S("muzzle"), "sphere", {{"color", "#ffd060"}, {"unlit", true}, {"segments", 6}, {"opacity", 1 - u}, {"x", cx + 0.32}, {"y", cy + 0.08}, {"z", 0.3}, {"scale", 0.15 * (1 - u)}}));
            }
        });

    add(list, "trapdoor", "3D Trapdoor", "The picture splits down the middle and both halves swing away like trapdoors, wobbling, showing the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            const double fall = clamp01(p / 0.7), after = clamp01((p - 0.7) / 0.3); // (they drop, then bounce on their hinges)
            const double a = 100 * easeIn(fall) - (p > 0.7 ? 18 * std::exp(-4 * after) * std::abs(std::sin(after * 3 * kPi)) : 0);
            for (int k = 0; k < 2; ++k) {
                const double side = k ? 1 : -1;
                const QString id = N("door", k);
                s.objects.append(empty(id, M({{"x", side * A / 2}, {"ry", -side * a}})));
                s.objects.append(card(id + S("_c"), addPic(s, part(from, k ? 0.5 : 0, 0, 0.5, 1)), A / 2, 1, M({{"parent", id}, {"x", -side * A / 4}, {"double_sided", true}})));
            }
        });

    add(list, "stampede", "3D Stampede", "A herd of blocky animals thunders across the frame, and the next picture is left behind them.", {num("herd", "Herd", 4, 40, 24, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double front = -A / 2 - 0.3 + (A + 1.3) * p, back = front - 0.55;
            const double cut = clamp01((back + A / 2) / A);
            sharp(s.under, to, 0, cut);
            sharp(s.under, from, cut, 1 - cut);
            for (int k = 0; k < int(prm.num(QStringLiteral("herd"))); ++k) {
                const double x = back + 0.55 * rnd(k, 1), y = -0.45 + 0.9 * rnd(k, 2), gallop = std::abs(std::sin(p * 60 + k));
                const QString id = N("beast", k), c = hueOf(25 + 20 * rnd(k, 3), 120, 120 + int(80 * rnd(k, 4)));
                s.objects.append(empty(id, M({{"x", x}, {"y", y + 0.03 * gallop}, {"z", 0.1 + 0.2 * (0.5 - y)}})));
                s.objects.append(O(id + S("b"), "cube", {{"parent", id}, {"color", c}, {"sx", 0.22}, {"sy", 0.11}, {"sz", 0.1}}));
                s.objects.append(O(id + S("h"), "cube", {{"parent", id}, {"color", c}, {"x", 0.13}, {"y", 0.06}, {"sx", 0.08}, {"sy", 0.08}, {"sz", 0.07}}));
                for (int l = 0; l < 4; ++l)
                    s.objects.append(O(id + S("l") + QString::number(l), "cube", {{"parent", id}, {"color", "#302018"}, {"x", (l / 2 ? 0.08 : -0.08)}, {"y", -0.08}, {"z", (l % 2 ? 0.03 : -0.03)},
                                                                                  {"rz", 25 * std::sin(p * 60 + k + l * 1.6)}, {"sx", 0.03}, {"sy", 0.08}, {"sz", 0.03}}));
            }
            for (int k = 0; k < 20; ++k)
                s.objects.append(O(N("dust", k), "sphere", {{"color", "#a09078"}, {"opacity", 0.5}, {"segments", 5}, {"x", back - 0.1 - 0.4 * rnd(k, 5)}, {"y", -0.5 + rnd(k, 6)}, {"z", 0.2}, {"scale", 0.12 + 0.1 * rnd(k, 7)}}));
        });

    add(list, "tsunami", "3D Tsunami", "A great wave rolls across the frame and carries the picture away in pieces, leaving the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            const double wx = -A / 2 - 0.6 + (A + 1.6) * easeInOut(p);
            const double cut = clamp01((wx + A / 2) / A);
            sharp(s.under, to, 0, cut);
            tiles(s, from, 12, 7, A, "bit", [&](int, int, int k, double x0, double y0) {
                const double hitBy = wx - x0;
                if (hitBy < -0.1)
                    return M({{"x", x0}, {"y", y0}});
                const double u = clamp01(hitBy * 1.5);
                if (u >= 1)
                    return QJsonObject();
                return M({{"x", x0 + 0.6 * u}, {"y", y0 + 0.4 * u * std::sin(k)}, {"z", 0.3 * u}, {"rx", 300 * u * rnd(k, 1)}, {"rz", 200 * u * (rnd(k, 2) - 0.5)}, {"opacity", 1 - u}, {"double_sided", true}});
            });
            for (int k = 0; k < 14; ++k) { // (the wave: a curl of blue and foam)
                const double a = kPi * k / 13, r = 0.55;
                s.objects.append(O(N("water", k), "cube", {{"color", k > 10 ? "#e8f4ff" : hueOf(205, 200, 200 + 4 * k)}, {"opacity", 0.8}, {"x", wx - 0.25 + r * std::sin(a) * 0.6}, {"y", -0.5 + r * (1 - std::cos(a))},
                                                           {"z", 0.05}, {"rz", -a * 57.3}, {"sx", 0.28}, {"sy", 0.14}, {"sz", 0.2}}));
            }
        });

    add(list, "lightning", "3D Lightning Strike", "A bolt of lightning cracks down the middle of the picture in a flash and splits it into two halves that fall away.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            const double strike = 0.25, u = easeIn(clamp01((p - strike) / (1 - strike)));
            for (int k = 0; k < 2; ++k) {
                const double side = k ? 1 : -1;
                held(s, N("half", k), addPic(s, part(from, k ? 0.5 : 0, 0, 0.5, 1)), A / 2, 1,
                     M({{"x", side * (A / 4 + 0.6 * u)}, {"y", -0.8 * u * u}, {"z", -0.6 * u}, {"rz", -side * 35 * u}, {"ry", side * 40 * u}}));
            }
            if (p > strike - 0.08 && p < strike + 0.25) {
                const double f = 1 - std::abs(p - strike) / 0.25;
                double x = 0.15, y = 0.8;
                for (int k = 0; k < 9; ++k) {
                    const double nx = (k % 2 ? -0.06 : 0.06) + 0.04 * (rnd(k, 1) - 0.5), ny = y - 0.17;
                    s.objects.append(stick(N("bolt", k), x, y, 0.1, nx, ny, 0.1, 0.025, {{"color", "#f0f4ff"}, {"unlit", true}, {"opacity", f}}));
                    x = nx;
                    y = ny;
                }
                s.objects.append(O(S("flash"), "plane", {{"color", "#e0e8ff"}, {"unlit", true}, {"opacity", 0.6 * f * f}, {"rx", 90}, {"z", 0.3}, {"sx", 3}, {"sz", 3}}));
            }
        });

    add(list, "lift_off", "3D Lift Off", "The picture rumbles, its rockets fire, and it blasts off up out of the frame on a column of smoke, leaving the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            const double go = easeIn(clamp01((p - 0.3) / 0.7)), rumble = p < 0.35 ? 0.012 * std::sin(p * 300) * clamp01(p / 0.1) : 0;
            const double y = 2.2 * go;
            held(s, S("rocket"), addPic(s, whole(from)), A, 1, M({{"x", rumble}, {"y", y}, {"rz", 3 * go * std::sin(p * 30)}}));
            for (int k = 0; k < 3; ++k) {
                const double x = (k - 1) * A * 0.35 + rumble, f = 0.8 + 0.3 * std::abs(std::sin(p * 80 + k));
                s.objects.append(O(N("flame", k), "cone", {{"color", "#ffa020"}, {"unlit", true}, {"segments", 7}, {"x", x}, {"y", y - 0.5 - 0.15 * f * clamp01(p / 0.2)}, {"z", 0.05}, {"rx", 180},
                                                           {"sx", 0.12}, {"sy", 0.3 * f * clamp01(p / 0.2)}, {"sz", 0.12}}));
            }
            for (int k = 0; k < 30; ++k) {
                const double q = clamp01((p - 0.1) * 1.4 - 0.4 * rnd(k, 1)), x = (rnd(k, 2) - 0.5) * A * (0.6 + 0.8 * q);
                s.objects.append(O(N("smoke", k), "sphere", {{"color", "#d8d4d0"}, {"opacity", 0.8 * bump(q)}, {"segments", 6}, {"x", x}, {"y", -0.55 + 0.25 * q * rnd(k, 3)}, {"z", 0.2 + 0.2 * rnd(k, 4)}, {"scale", 0.1 + 0.25 * q}}));
            }
        });

    add(list, "press", "3D Hydraulic Press", "A steel press comes down and squashes the picture flat, then rises to show the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            const double down = p < 0.55 ? std::pow(p / 0.55, 1.4) : 1 - easeInOut((p - 0.65) / 0.35) * (p > 0.65 ? 1 : 0);
            const double plateY = 0.72 - 1.22 * down; // (its lower face: from just inside the top of the frame to the bottom)
            const double h = std::clamp(plateY + 0.5, 0.0, 1.0);
            if (h > 0.01 && p < 0.6)
                held(s, S("squashed"), addPic(s, whole(from)), A * (1 + 0.4 * (1 - h)), h, M({{"y", -0.5 + h / 2}, {"z", 0.01}}));
            s.objects.append(O(S("plate"), "cube", {{"color", "#8a8c94"}, {"chrome", true}, {"y", plateY + 0.1}, {"z", 0.05}, {"sx", A * 1.5}, {"sy", 0.2}, {"sz", 0.4}}));
            s.objects.append(O(S("ram"), "cylinder", {{"color", "#c0c4cc"}, {"chrome", true}, {"segments", 10}, {"y", plateY + 0.2 + 0.75}, {"z", 0.05}, {"sx", 0.2}, {"sy", 1.5}, {"sz", 0.2}}));
            if (p > 0.5 && p < 0.75)
                for (int k = 0; k < 12; ++k) {
                    const double c = (p - 0.5) / 0.25, side = k % 2 ? 1 : -1;
                    s.objects.append(O(N("chip", k), "cube", {{"color", hueOf(30 * k)}, {"opacity", 1 - c}, {"x", side * (A * 0.5 + 0.5 * c * rnd(k, 1))}, {"y", -0.48 + 0.2 * c * rnd(k, 2)}, {"z", 0.1}, {"rz", 300 * c}, {"scale", 0.04}}));
                }
        });

    add(list, "pinata", "3D Piñata", "The picture becomes a piñata box on a rope: a stick whacks it and it bursts in a shower of sweets, showing the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            const double shrink = easeInOut(clamp01(p / 0.25)), z = 0.95 - 0.5 * shrink, burst = clamp01((p - 0.58) / 0.42);
            const int pic = addPic(s, whole(from));
            if (p < 0.6) {
                const double hits = clamp01((p - 0.25) / 0.35), swing = 20 * std::sin(hits * 3 * 2 * kPi) * hits;
                s.objects.append(empty(S("hang"), M({{"y", 0.5}, {"rz", swing}})));
                const double sz = z + 0.05 * (1 - shrink);
                s.objects.append(O(S("box"), "cube", {{"parent", "hang"}, {"texture", at(pic)}, {"y", -0.5 * sz}, {"sx", A * sz}, {"sy", sz}, {"sz", 0.4 * shrink + 0.01}}));
                s.objects.append(stick(S("rope"), 0, 1.2, 0, 0, 0.5, 0, 0.015, {{"color", "#c0a060"}}));
                if (hits > 0) {
                    const double whack = std::abs(std::sin(hits * 3 * kPi));
                    s.objects.append(empty(S("stick"), M({{"x", 0.9}, {"y", -0.4}, {"z", 0.2}, {"rz", 60 * whack}})));
                    s.objects.append(O(S("stickc"), "cylinder", {{"parent", "stick"}, {"color", "#8a5a2a"}, {"segments", 6}, {"y", 0.3}, {"sx", 0.04}, {"sy", 0.7}, {"sz", 0.04}}));
                }
            }
            for (int k = 0; k < 14 && burst > 0; ++k) { // (bits of the box)
                const double a = 2 * kPi * k / 14, v = 0.5 + 0.4 * rnd(k, 9);
                s.objects.append(O(N("chunk", k), "cube", {{"texture", at(pic)}, {"x", v * burst * std::cos(a)}, {"y", 0.27 + v * burst * std::sin(a) - 1.4 * burst * burst}, {"z", 0.1},
                                                           {"rx", 500 * burst * rnd(k, 10)}, {"ry", 400 * burst}, {"sx", 0.12}, {"sy", 0.1}, {"sz", 0.08}}));
            }
            for (int k = 0; k < 60 && burst > 0; ++k) {
                const double a = 2 * kPi * rnd(k, 1), v = 0.6 + 0.8 * rnd(k, 2);
                s.objects.append(O(N("sweet", k), k % 3 ? "sphere" : "cube", {{"color", hueOf(rnd(k, 3) * 360, 220)}, {"segments", 5}, {"x", v * burst * std::cos(a)}, {"y", 0.2 + v * burst * std::sin(a) - 1.6 * burst * burst},
                                                                             {"z", 0.3 * burst * rnd(k, 4)}, {"rx", 400 * burst}, {"scale", 0.05}}));
            }
        });

    add(list, "bowling", "3D Strike", "A bowling ball rolls into the picture, standing like ten pins in strips, and knocks it flying, showing the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            const int n = 10;
            const double hitAt = 0.4, ballZ = 1.2 - 1.3 * clamp01(p / hitAt) - (p > hitAt ? 1.5 * (p - hitAt) : 0);
            for (int i = 0; i < n; ++i) {
                const double x0 = -A / 2 + (i + 0.5) * A / n, u = clamp01((p - hitAt - 0.15 * std::abs(i - 4.5) / 4.5) / 0.35), side = i < 5 ? -1 : 1;
                const QString id = N("pin", i);
                s.objects.append(empty(id, M({{"x", x0 + side * 0.7 * u}, {"y", -0.5 + 0.5 * u}, {"z", -1.4 * u}, {"rz", -side * 120 * u}, {"rx", -200 * u * rnd(i, 1)}})));
                s.objects.append(card(id + S("_c"), addPic(s, part(from, double(i) / n, 0, 1.0 / n, 1)), A / n * 0.97, 1, M({{"parent", id}, {"y", 0.5}, {"double_sided", true}})));
            }
            if (ballZ > -1.5)
                s.objects.append(O(S("ball"), "sphere", {{"color", "#2a1a5a"}, {"chrome", true}, {"segments", 12}, {"y", -0.37}, {"z", ballZ}, {"rx", -ballZ * 300}, {"scale", 0.26}}));
            s.camera = look(0, 0.1, kNear + 0.3, 0, -0.05, 0);
        });

    add(list, "card_topple", "3D Card Topple", "The picture is a wall of playing cards: a row at a time from the top they topple forwards and flutter down.",
        {num("columns", "Columns", 3, 12, 8, 0), num("rows", "Rows", 2, 8, 4, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = int(std::lround(prm.num(QStringLiteral("rows"))));
            const double h = 1.0 / rows;
            for (int j = 0; j < rows; ++j)
                for (int i = 0; i < cols; ++i) {
                    const int k = j * cols + i;
                    const double u = clamp01((p - 0.55 * j / rows - 0.1 * rnd(k, 1)) / 0.4), d = u * u;
                    const QString id = N("card", k);
                    s.objects.append(empty(id, M({{"x", -A / 2 + (i + 0.5) * A / cols + 0.2 * d * (rnd(k, 2) - 0.5)}, {"y", 0.5 - (j + 1) * h - 1.6 * d}, {"z", 0.8 * d}, {"rx", 120 * easeOut(u)}, {"rz", 40 * d * (rnd(k, 3) - 0.5)}})));
                    s.objects.append(card(id + S("_c"), addPic(s, part(from, double(i) / cols, double(j) / rows, 1.0 / cols, h)), A / cols * 0.97, h * 0.97, M({{"parent", id}, {"y", h / 2}, {"double_sided", true}})));
                }
        });

    add(list, "bullet_time", "3D Bullet Time", "The picture shatters, the shards freeze in mid-air while the view swings round them, then they fly on to show the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            spaceSky(s);
            const double e = easeOut(clamp01(p / 0.2)) * 0.5 + 0.5 * easeIn(clamp01((p - 0.8) / 0.2)), live = p > 0.02 ? 1 : 0;
            held(s, S("next"), addPic(s, whole(to)), A, 1, M({{"z", -0.01}}));
            tiles(s, from, 10, 6, A, "shard", [&](int, int, int k, double x0, double y0) {
                const double f = e * live * 2;
                if (f > 1.9)
                    return QJsonObject();
                return M({{"x", x0 * (1 + 0.5 * f)}, {"y", y0 * (1 + 0.5 * f)}, {"z", (0.2 + 0.6 * rnd(k, 1)) * f}, {"rx", 120 * f * (rnd(k, 2) - 0.5)}, {"ry", 120 * f * (rnd(k, 3) - 0.5)}, {"double_sided", true}});
            });
            const double a = 75 * kPi / 180 * bump(clamp01((p - 0.1) / 0.8)); // (the view swings round the middle and back)
            s.camera = look(kNear * std::sin(a), 0.1 * std::sin(a), kNear * std::cos(a), 0, 0, 0);
        });

    addChaosTransitions2(list);
    for (size_t i = first; i < list.size(); ++i)
        list[i].category = QStringLiteral("3D Chaos");
}

void addChaosTransitions2(std::vector<TransitionDef>& list)
{
    add(list, "blender", "3D Blender", "The picture's tiles are whizzed round in a blender, and when it stops they've settled into the next picture.",
        {num("columns", "Columns", 4, 14, 10, 0), num("rows", "Rows", 3, 8, 6, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            spaceSky(s);
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 112 / cols);
            const double m = easeInOut(clamp01(bump(p) * 1.4)), spin = 6 * kPi * easeInOut(p);
            tiles(s, p < 0.5 ? from : to, cols, rows, A, "bit", [&](int, int, int k, double x0, double y0) {
                const double a = 2 * kPi * rnd(k, 1) + spin * (0.6 + 0.6 * rnd(k, 2)), r = 0.15 + 0.4 * rnd(k, 3), y = -0.35 + 0.7 * rnd(k, 4) + 0.15 * std::sin(spin + k);
                return M({{"x", x0 * (1 - m) + r * std::cos(a) * m}, {"y", y0 * (1 - m) + y * m}, {"z", r * std::sin(a) * m}, {"rx", 300 * m * rnd(k, 5)}, {"ry", a * 57.3 * m}, {"double_sided", true}});
            });
            if (m > 0.02) {
                s.objects.append(O(S("jar"), "cylinder", {{"color", "#c0e0ff"}, {"opacity", 0.18 * m}, {"segments", 14}, {"sx", 1.3}, {"sy", 1.1}, {"sz", 1.3}, {"double_sided", true}}));
                s.objects.append(O(S("base"), "cube", {{"color", "#303038"}, {"y", -0.62}, {"sx", 1.4}, {"sy", 0.16 * m}, {"sz", 1.0}}));
            }
            s.camera = look(0, 0.1 * m, kNear + 0.5 * m, 0, 0, 0);
        });

    add(list, "coin_shower", "3D Coin Shower", "Gold coins pour down in a jackpot and pile up over the picture, then melt away on the next one.", {num("coins", "Coins", 20, 240, 160, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, p < 0.5 ? from : to);
            const int n = int(prm.num(QStringLiteral("coins")));
            for (int k = 0; k < n; ++k) {
                const double land = 0.45 * rnd(k, 1), u = clamp01((p - land) / 0.1), gone = clamp01((p - 0.6 - 0.3 * rnd(k, 2)) / 0.1);
                if (u <= 0 || gone >= 1)
                    continue;
                const double x = (rnd(k, 3) - 0.5) * A * 1.05, yLand = -0.5 + 1.05 * rnd(k, 4);
                s.objects.append(O(N("coin", k), "cylinder", {{"color", k % 3 ? "#ffd040" : "#f0b020"}, {"unlit", true}, {"segments", 8}, {"x", x}, {"y", yLand + 0.8 * (1 - u)}, {"z", 0.05 + 0.2 * rnd(k, 5)},
                                                              {"rx", 90 - 60 * rnd(k, 6) + 300 * (1 - u)}, {"ry", 50 * rnd(k, 7)}, {"sx", 0.13 * (1 - gone)}, {"sy", 0.02}, {"sz", 0.13 * (1 - gone)}}));
            }
        });

    add(list, "ko_punch", "3D Knockout Punch", "A giant red boxing glove punches the picture right out of the frame, spinning, showing the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            const double hitAt = 0.3, in = easeIn(clamp01(p / hitAt)), fly = easeOut(clamp01((p - hitAt) / (1 - hitAt)));
            held(s, S("victim"), addPic(s, whole(from)), A, 1, M({{"x", 1.2 * fly}, {"y", 0.4 * fly}, {"z", -3.5 * fly}, {"rz", -540 * fly}, {"ry", 60 * fly}}));
            const double g = p < hitAt ? 1 - in : easeInOut(clamp01((p - hitAt) / 0.4)); // (0: at the picture, 1: back at the lower right)
            const double gx = 0.9 * g, gy = -0.7 * g, gz = 0.05 + 0.8 * g;
            s.objects.append(O(S("glove"), "sphere", {{"color", "#d01818"}, {"segments", 12}, {"x", gx}, {"y", gy}, {"z", gz}, {"sx", 0.28}, {"sy", 0.24}, {"sz", 0.26}}));
            s.objects.append(O(S("thumb"), "sphere", {{"color", "#c01414"}, {"segments", 8}, {"x", gx - 0.13}, {"y", gy + 0.06}, {"z", gz + 0.03}, {"scale", 0.1}}));
            s.objects.append(stick(S("cuff"), gx + 0.1, gy - 0.08, gz + 0.15, gx + 0.3, gy - 0.25, gz + 0.45, 0.2, {{"color", "#f0f0f0"}}));
            const double sh = p > hitAt ? 0.04 * std::exp(-8 * (p - hitAt)) * std::sin(p * 150) : 0;
            s.camera = look(sh, sh, kNear, sh, sh, 0);
            if (p > hitAt && p < hitAt + 0.15)
                for (int k = 0; k < 8; ++k) {
                    const double a = 2 * kPi * k / 8, r = 0.3 + 2 * (p - hitAt);
                    s.objects.append(O(N("star", k), "pyramid", {{"color", "#ffe040"}, {"unlit", true}, {"x", r * std::cos(a)}, {"y", r * std::sin(a)}, {"z", 0.3}, {"rz", 300 * p}, {"scale", 0.08}}));
                }
        });

    add(list, "train", "3D Train Pass", "A train thunders across right in front of you, and when the last carriage has gone the next picture is there.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            const double L = 4.2, head = -A / 2 - 0.3 + (A + L + 0.6) * p, tail = head - L; // (at z 0.3 the frame is narrower: a bit over)
            sharp(s.under, to, 0, clamp01((tail + A / 2) / A));
            sharp(s.under, from, clamp01((head + A / 2) / A), 1 - clamp01((head + A / 2) / A));
            const double rock = 0.008 * std::sin(p * 200);
            for (int c = 0; c < 3; ++c) {
                const double cx = head - 0.7 - c * 1.4;
                const QString id = N("car", c);
                s.objects.append(empty(id, M({{"x", cx}, {"y", -0.05 + rock * (c % 2 ? 1 : -1)}, {"z", 0.1}})));
                s.objects.append(O(id + S("b"), "cube", {{"parent", id}, {"color", c == 0 ? "#c02020" : "#2a5aa0"}, {"sx", 1.34}, {"sy", 0.8}, {"sz", 0.5}}));
                s.objects.append(O(id + S("r"), "cube", {{"parent", id}, {"color", "#303034"}, {"y", 0.43}, {"sx", 1.3}, {"sy", 0.06}, {"sz", 0.46}}));
                for (int w = 0; w < 4; ++w)
                    s.objects.append(O(id + S("w") + QString::number(w), "cube", {{"parent", id}, {"color", "#ffe8a0"}, {"unlit", true}, {"x", -0.48 + w * 0.32}, {"y", 0.12}, {"z", 0.251}, {"sx", 0.22}, {"sy", 0.2}, {"sz", 0.01}}));
                for (int w = 0; w < 4; ++w)
                    s.objects.append(O(id + S("t") + QString::number(w), "cylinder", {{"parent", id}, {"color", "#151515"}, {"segments", 8}, {"x", -0.45 + w * 0.3}, {"y", -0.42}, {"z", 0.25}, {"rx", 90}, {"rz", p * 3000}, {"sx", 0.16}, {"sy", 0.05}, {"sz", 0.16}}));
            }
            s.objects.append(O(S("nose"), "cube", {{"color", "#a01818"}, {"x", head + 0.05}, {"y", -0.15 + rock}, {"z", 0.1}, {"ry", 0}, {"rz", 25}, {"sx", 0.35}, {"sy", 0.5}, {"sz", 0.48}}));
            s.objects.append(O(S("lamp"), "sphere", {{"color", "#ffffd0"}, {"unlit", true}, {"segments", 6}, {"x", head + 0.12}, {"y", 0.05 + rock}, {"z", 0.36}, {"scale", 0.08}}));
        });

    add(list, "chomp", "3D Chomp", "A huge blocky mouth full of teeth snaps shut on the picture, chews, and opens on the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, p < 0.5 ? from : to);
            const double shut = p < 0.4 ? easeIn(p / 0.4) : p < 0.6 ? 1 - 0.15 * std::abs(std::sin((p - 0.4) / 0.2 * 2 * kPi)) : 1 - easeOut((p - 0.6) / 0.4);
            const double gap = 1.2 * (1 - shut);
            for (int k = 0; k < 2; ++k) {
                const double side = k ? -1 : 1, y = side * (gap / 2 + 0.5);
                const QString id = N("jaw", k);
                s.objects.append(empty(id, M({{"y", y}, {"z", 0.15}})));
                s.objects.append(O(id + S("g"), "cube", {{"parent", id}, {"color", "#c03050"}, {"sx", A * 1.3}, {"sy", 1.0}, {"sz", 0.3}}));
                for (int t = 0; t < 9; ++t)
                    s.objects.append(O(id + S("t") + QString::number(t), "pyramid", {{"parent", id}, {"color", "#f8f4e8"}, {"x", -A * 0.55 + t * A * 1.1 / 8}, {"y", -side * 0.56}, {"rz", k ? 0 : 180},
                                                                                     {"sx", 0.16}, {"sy", 0.14}, {"sz", 0.14}}));
            }
        });

    add(list, "spin_out", "3D Spin Out", "The picture spins out like a car on ice, sliding off the side of the frame, leaving the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            const double u = easeIn(p);
            held(s, S("car"), addPic(s, whole(from)), A, 1, M({{"x", 2.4 * u}, {"y", -0.3 * u}, {"z", -0.8 * u}, {"rz", -720 * easeInOut(p)}, {"rx", 25 * bump(p)}}));
            for (int k = 0; k < 16 && p > 0.1; ++k) {
                const double q = k / 16.0 * p, x = 2.4 * easeIn(q);
                s.objects.append(O(N("skid", k), "cube", {{"color", "#202020"}, {"opacity", 0.5}, {"x", x}, {"y", -0.5 - 0.3 * easeIn(q)}, {"z", 0.05}, {"rz", -720 * q}, {"sx", 0.1}, {"sy", 0.02}, {"sz", 0.01}}));
            }
        });

    add(list, "black_hole", "3D Black Hole", "A black hole opens in the middle, swallows the picture in a spiral and the whole frame, then shrinks away off the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            const double grow = easeIn(clamp01(p / 0.5)), shrink = easeOut(clamp01((p - 0.5) / 0.5)), size = p < 0.5 ? 0.05 + 2.4 * grow : 2.45 * (1 - shrink);
            if (p < 0.5)
                tiles(s, from, 12, 7, A, "bit", [&](int, int, int k, double x0, double y0) {
                    const double r = std::hypot(x0, y0), q = clamp01(grow * 1.6 - r * 0.6 + 0.1 * rnd(k, 1)), a = q * 6, c = std::cos(a), sn = std::sin(a), f = 1 - q;
                    return M({{"x", (x0 * c - y0 * sn) * f}, {"y", (x0 * sn + y0 * c) * f}, {"z", -0.2 * q}, {"rz", a * 57.3}});
                });
            if (size > 0.01) {
                s.objects.append(O(S("hole"), "sphere", {{"color", "#000000"}, {"unlit", true}, {"segments", 16}, {"z", 0.05}, {"scale", size}}));
                for (int k = 0; k < 36; ++k) {
                    const double a = 2 * kPi * k / 36 + p * 12, r = size * 0.55;
                    s.objects.append(O(N("ring", k), "cube", {{"color", k % 2 ? "#ff9030" : "#ffe0a0"}, {"unlit", true}, {"x", r * std::cos(a)}, {"y", r * std::sin(a) * 0.35}, {"z", 0.05 + r * std::sin(a) * 0.3 + 0.02},
                                                              {"scale", 0.04 * std::min(1.0, size)}}));
                }
            }
        });

    add(list, "dynamite", "3D Dynamite", "A bundle of dynamite fizzes on its fuse in front of the picture, and blows it to blocks, showing the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            const double boom = 0.45, fuse = clamp01(p / boom), blast = clamp01((p - boom) / (1 - boom)), e = easeOut(blast);
            blocks(s, from, 12, 7, [&](int, int, int k, double x0, double y0) {
                const double r = std::hypot(x0, y0 + 0.3) + 0.1;
                return M({{"x", x0 + x0 / r * 1.4 * e}, {"y", y0 + (y0 + 0.3) / r * 1.2 * e - 1.2 * blast * blast}, {"z", (0.3 + 1.2 * rnd(k, 1)) * e}, {"rx", 600 * e * (rnd(k, 2) - 0.5)}, {"ry", 600 * e * (rnd(k, 3) - 0.5)}});
            }, A, 0.5);
            if (p < boom) {
                for (int k = 0; k < 3; ++k)
                    s.objects.append(O(N("stick", k), "cylinder", {{"color", "#c02018"}, {"segments", 8}, {"x", (k - 1) * 0.09}, {"y", -0.32}, {"z", 0.3}, {"sx", 0.08}, {"sy", 0.3}, {"sz", 0.08}}));
                s.objects.append(O(S("tape"), "cube", {{"color", "#202020"}, {"y", -0.32}, {"z", 0.3}, {"sx", 0.3}, {"sy", 0.04}, {"sz", 0.1}}));
                const double fx = 0.25 * (1 - fuse), fy = -0.12 + 0.1 * (1 - fuse);
                s.objects.append(stick(S("fuse"), 0, -0.17, 0.3, fx, fy, 0.3, 0.012, {{"color", "#f0e0c0"}}));
                s.objects.append(O(S("spark"), "sphere", {{"color", "#ffe060"}, {"unlit", true}, {"segments", 6}, {"x", fx}, {"y", fy}, {"z", 0.3}, {"scale", 0.04 + 0.02 * std::abs(std::sin(p * 200))}}));
            } else if (blast < 0.5) {
                s.objects.append(O(S("fireball"), "sphere", {{"color", "#ffb030"}, {"unlit", true}, {"segments", 12}, {"opacity", 1 - blast * 2}, {"y", -0.3}, {"z", 0.35}, {"scale", 0.3 + 3 * blast}}));
            }
        });

    add(list, "sand_storm", "3D Sand Storm", "A sand storm blows in: the picture crumbles to sand from the right and is swept away, showing the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            tiles(s, from, 24, 13, A, "grain", [&](int i, int, int k, double x0, double y0) {
                const double u = clamp01(p * 2 - (1 - double(i) / 24) * 0.9 - 0.2 * rnd(k, 1));
                if (u >= 1)
                    return QJsonObject();
                return M({{"x", x0 - 2.2 * u * u}, {"y", y0 + 0.4 * u * std::sin(k * 1.7 + u * 5)}, {"z", 0.4 * u * rnd(k, 2)}, {"rz", 300 * u}, {"opacity", 1 - u}, {"double_sided", true}});
            });
            for (int k = 0; k < 120; ++k) {
                const double q = frac(rnd(k, 3) + p * (2 + rnd(k, 4)));
                s.objects.append(O(N("sand", k), "cube", {{"color", "#d8b878"}, {"opacity", 0.8 * bump(p)}, {"x", A * (0.6 - 1.2 * q)}, {"y", (rnd(k, 5) - 0.5) * 1.1}, {"z", 0.1 + 0.3 * rnd(k, 6)}, {"sx", 0.05}, {"sy", 0.008}, {"sz", 0.008}}));
            }
        });

    add(list, "bounce_away", "3D Bounce Away", "The picture curls into a rubber ball and bounces off out of the frame, squashing on every bounce, leaving the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            const int pic = addPic(s, whole(from));
            const double ball = easeInOut(clamp01(p / 0.25));
            if (p < 0.25) {
                held(s, S("sheet"), pic, A * (1 - 0.75 * ball), 1 - 0.6 * ball, M({{"y", -0.2 * ball}, {"rz", 90 * ball}}));
                if (ball > 0.5)
                    s.objects.append(O(S("ball"), "sphere", {{"texture", at(pic)}, {"segments", 12}, {"opacity", (ball - 0.5) * 2}, {"y", -0.2 * ball}, {"scale", 0.35}}));
            } else {
                const double u = (p - 0.25) / 0.75, hops = u * 3.2, h = std::abs(std::sin(kPi * hops)) * 0.6 * (1 - u * 0.4), squash = std::exp(-std::abs(std::sin(kPi * hops)) * 25);
                s.objects.append(O(S("ball"), "sphere", {{"texture", at(pic)}, {"segments", 12}, {"x", 2.2 * u}, {"y", -0.32 + h - 0.05 * squash}, {"z", -0.5 * u}, {"rz", -700 * u},
                                                         {"sx", 0.35 * (1 + 0.3 * squash)}, {"sy", 0.35 * (1 - 0.35 * squash)}, {"sz", 0.35}}));
            }
        });
}

// Strip i of n across the picture, as fractions.
retro3d::Pic stripOf(const Src* img, int i, int n) { return part(img, double(i) / n, 0, 1.0 / n, 1); }
retro3d::Pic bandOf(const Src* img, int j, int n) { return part(img, 0, double(j) / n, 1, 1.0 / n); }

void addTrippyTransitions(std::vector<TransitionDef>& list)
{
    const size_t first = list.size();

    add(list, "kaleido", "3D Kaleidoscope", "The picture splits into a spinning kaleidoscope of copies that turns into copies of the next one and closes back into it.",
        {num("copies", "Copies", 3, 16, 8, 0), num("spin", "Spin", -720, 720, 360, 0, "°")},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            spaceSky(s);
            const int n = int(std::lround(prm.num(QStringLiteral("copies"))));
            const double m = easeInOut(clamp01(bump(p) * 1.3)), spin = prm.num(QStringLiteral("spin")) * easeInOut(p);
            const int pic = addPic(s, whole(p < 0.5 ? from : to));
            for (int k = 0; k < n; ++k) {
                const double a = 2 * kPi * k / n + spin * kPi / 180, r = 0.55 * m;
                held(s, N("copy", k), pic, A * (1 - 0.6 * m), 1 - 0.6 * m,
                     M({{"x", r * std::cos(a)}, {"y", r * std::sin(a)}, {"z", 0.001 * k}, {"rz", (a * 180 / kPi + 90) * m}, {"ry", (k % 2 ? 180 : 0) * m}, {"double_sided", true}}));
            }
        });

    add(list, "mobius_twist", "3D Möbius Twist", "The picture is cut into strips that twist over in a ribbon-like wave, bowing towards you, with the next picture on their backs.",
        {num("strips", "Strips", 6, 40, 24, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const int n = int(std::lround(prm.num(QStringLiteral("strips"))));
            for (int i = 0; i < n; ++i) {
                const double q = easeInOut(clamp01(p * 1.8 - 0.8 * i / n)), x = -A / 2 + (i + 0.5) * A / n;
                faces(s, N("strip", i), addPic(s, stripOf(from, i, n)), addPic(s, stripOf(to, i, n)), A / n * 1.01, 1,
                      M({{"x", x}, {"z", 0.25 * bump(q)}, {"y", 0.05 * bump(q) * std::sin(i * 0.5)}, {"rx", 180 * q}}), true);
            }
        });

    add(list, "time_tunnel", "3D Time Tunnel", "You fly through the picture into a swirling tunnel of its pieces and out the far end into the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            const double L = 8, cz = kNear - L * easeInOut(p);
            s.more[S("fog")] = M({{"color", "#100820"}, {"near", 1}, {"far", 7}});
            if (cz > 0.02)
                held(s, S("first"), addPic(s, whole(from)), A, 1, M({}));
            held(s, S("next"), addPic(s, whole(to)), A, 1, M({{"z", -L}}));
            const int f0 = addPic(s, whole(from)), t0 = addPic(s, whole(to));
            for (int r = 0; r < 14; ++r)
                for (int k = 0; k < 8; ++k) {
                    const double z = -0.6 - r * 0.5, a = 2 * kPi * k / 8 + r * 0.35 + p * 6, rad = 0.85;
                    QJsonObject w = card(N("wall", r * 8 + k), r < 7 ? f0 : t0, 0.66, 0.5, M({{"x", rad * std::cos(a)}, {"y", rad * std::sin(a)}, {"z", z}, {"unlit", true}, {"color", hueOf(r * 25 + k * 10, 90)}}));
                    w[S("rx")] = 0; // (a plane facing the middle of the tunnel)
                    w[S("rz")] = a * 57.3 + 90;
                    s.objects.append(w);
                }
            s.camera = look(0, 0, cz, 0, 0, cz - 1);
        });

    add(list, "melt_down", "3D Melt Down", "The picture melts and drips down in long runs, every strip at its own speed, uncovering the next one.", {num("strips", "Strips", 8, 60, 36, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int n = int(std::lround(prm.num(QStringLiteral("strips"))));
            for (int i = 0; i < n; ++i) {
                const double u = easeIn(clamp01(p * (1.2 + 0.8 * rnd(i, 1)) - 0.2 * rnd(i, 2))), stretch = 1 + 0.8 * u;
                held(s, N("drip", i), addPic(s, stripOf(from, i, n)), A / n * 1.02, stretch, M({{"x", -A / 2 + (i + 0.5) * A / n}, {"y", 0.5 - stretch / 2 - 1.6 * u}}));
            }
        });

    add(list, "droste", "3D Droste Zoom", "The next picture appears small inside the first, turning, and the view dives into it in a spiral until it fills the frame.", {num("turn", "Turn", -180, 180, 90, 0, "°")},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double k0 = 0.3, e = easeInOut(p), Z = std::pow(1 / k0, e), turn = prm.num(QStringLiteral("turn"));
            const int f = addPic(s, whole(from)), t = addPic(s, whole(to));
            for (int level = 0; level < 4; ++level) { // (first, next inside it, first inside that...)
                const double sz = std::pow(k0, level) * Z;
                if (sz > 6 || sz < 0.01)
                    continue;
                held(s, N("level", level), level % 2 ? t : f, A * sz, sz, M({{"z", 0.002 * level}, {"rz", turn * (level - e)}}));
            }
        });

    add(list, "mirror_tunnel", "3D Infinity Mirror", "The picture repeats into the distance in glowing frames, and the view flies down the tunnel to the next one at the end.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            const int n = 8;
            const double gap = 0.7, cz = kNear - gap * n * easeInOut(p);
            const int f = addPic(s, whole(from)), t = addPic(s, whole(to));
            for (int k = 0; k <= n; ++k) {
                const double z = -gap * k;
                if (z > cz - 0.05)
                    continue;
                if (k == 0 || k == n)
                    held(s, N("copy", k), k ? t : f, A, 1, M({{"z", z}}));
                else {
                    const QString id = N("frame", k);
                    s.objects.append(empty(id, M({{"z", z}, {"rz", 5.0 * std::sin(k + p * 4)}})));
                    const double b = 0.16; // (the border, of the picture's height)
                    const double bx = b / A;
                    s.objects.append(card(id + S("t"), addPic(s, part(from, 0, 0, 1, b)), A, b, M({{"parent", id}, {"y", 0.5 - b / 2}, {"color", hueOf(k * 45, 50)}})));
                    s.objects.append(card(id + S("b"), addPic(s, part(from, 0, 1 - b, 1, b)), A, b, M({{"parent", id}, {"y", -0.5 + b / 2}, {"color", hueOf(k * 45, 50)}})));
                    s.objects.append(card(id + S("l"), addPic(s, part(from, 0, b, bx, 1 - 2 * b)), b, 1 - 2 * b, M({{"parent", id}, {"x", -A / 2 + b / 2}, {"color", hueOf(k * 45, 50)}})));
                    s.objects.append(card(id + S("r"), addPic(s, part(from, 1 - bx, b, bx, 1 - 2 * b)), b, 1 - 2 * b, M({{"parent", id}, {"x", A / 2 - b / 2}, {"color", hueOf(k * 45, 50)}})));
                }
                for (int e = 0; e < 4 && k < n; ++e) {
                    const bool horiz = e < 2;
                    s.objects.append(O(N("led", k * 4 + e), "cube", {{"color", hueOf(k * 45 + p * 200, 230)}, {"unlit", true}, {"x", horiz ? 0 : (e == 2 ? -1 : 1) * (A / 2 + 0.03)}, {"y", horiz ? (e == 0 ? 1 : -1) * 0.53 : 0},
                                                                     {"z", z + 0.01}, {"sx", horiz ? A + 0.1 : 0.04}, {"sy", horiz ? 0.04 : 1.1}, {"sz", 0.02}}));
                }
            }
            s.camera = look(0, 0, cz, 0, 0, cz - 1);
        });

    add(list, "box_inside", "3D Box Inside", "The picture opens like the lid of a box, and the view dives in to the next picture lying at the bottom.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            const double D = 1.2, lid = easeInOut(clamp01(p / 0.45)), dive = easeInOut(clamp01((p - 0.3) / 0.7));
            held(s, S("bottom"), addPic(s, whole(to)), A, 1, M({{"z", -D}}));
            const char* walls[4] = {"#8a6a40", "#7a5a34", "#9a7a4a", "#6a4a2a"};
            for (int k = 0; k < 4; ++k) {
                const bool side = k < 2;
                const double sg = k % 2 ? 1 : -1;
                s.objects.append(O(N("wall", k), "plane", {{"color", walls[k]}, {"double_sided", true}, {"x", side ? sg * A / 2 : 0}, {"y", side ? 0 : sg * 0.5}, {"z", -D / 2}, {"rz", side ? 90 : 0},
                                                           {"sx", side ? 1 : A}, {"sz", D}}));
            }
            s.objects.append(empty(S("hinge"), M({{"y", 0.5}, {"z", 0.002}, {"rx", -110 * lid}})));
            s.objects.append(card(S("lid"), addPic(s, whole(from)), A, 1, M({{"parent", "hinge"}, {"y", -0.5}, {"double_sided", true}})));
            s.camera = look(0, 0.3 * bump(dive), kNear - D * dive, 0, 0, -D - 1);
        });

    add(list, "cube_in_cube", "3D Cube in a Cube", "The picture is a glass box that spins and shrinks away while a box of the next picture grows out of its middle.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            const double outS = 1 - easeIn(clamp01(p / 0.75)), inS = easeOut(clamp01((p - 0.2) / 0.8)), d = 0.6;
            const int f = addPic(s, whole(from)), t = addPic(s, whole(to));
            if (outS > 0.01)
                s.objects.append(O(S("outer"), "cube", {{"texture", at(f)}, {"opacity", 0.35 + 0.65 * outS}, {"double_sided", true}, {"z", -d / 2 * outS}, {"rx", 200 * (1 - outS)}, {"ry", 300 * (1 - outS)},
                                                        {"sx", A * outS}, {"sy", outS}, {"sz", d * outS}}));
            if (inS > 0.01)
                s.objects.append(O(S("inner"), "cube", {{"texture", at(t)}, {"z", -d / 2 * inS - 0.003}, {"rx", -180 * (1 - inS)}, {"ry", -360 * (1 - inS)}, {"sx", A * inS}, {"sy", inS}, {"sz", d * inS}}));
        });

    add(list, "swirl", "3D Swirl", "The picture swirls round its middle like paint being stirred, and unswirls into the next one.",
        {num("twist", "Twist", 90, 1440, 540, 0, "°"), num("columns", "Columns", 6, 20, 16, 0), num("rows", "Rows", 4, 12, 9, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            spaceSky(s);
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 180 / cols);
            const double m = std::sin(kPi * p), tw = prm.num(QStringLiteral("twist")) * kPi / 180;
            tiles(s, p < 0.5 ? from : to, cols, rows, A, "dab", [&](int, int, int, double x0, double y0) {
                const double r = std::hypot(x0, y0), a = tw * m * std::max(0.0, 1.05 - r), c = std::cos(a), sn = std::sin(a);
                return M({{"x", x0 * c - y0 * sn}, {"y", x0 * sn + y0 * c}, {"z", 0.15 * m * (1 - r)}, {"rz", a * 57.3}});
            });
        });

    add(list, "globe_morph", "3D Globe Morph", "The picture shrinks into a spinning globe that turns into a globe of the next picture, which opens back out to fill the frame.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            spaceSky(s);
            const bool first = p < 0.5;
            const double u = first ? easeInOut(p / 0.5) : 1 - easeInOut((p - 0.5) / 0.5), R = 0.42;
            const int pic = addPic(s, whole(first ? from : to));
            const double cardSize = 1 - u;
            if (cardSize > 0.02)
                held(s, S("flat"), pic, A * cardSize, cardSize, M({{"opacity", clamp01(1.4 - u * 1.6)}, {"z", 0.3 * u}}));
            if (u > 0.3)
                s.objects.append(O(S("globe"), "sphere", {{"texture", at(pic)}, {"segments", 16}, {"opacity", clamp01((u - 0.3) * 2.5)}, {"ry", 90 + 720 * p}, {"rx", 15}, {"scale", R}, {"sz", -R}, {"double_sided", true}}));
        });

    add(list, "cylinder_roll", "3D Cylinder Roll", "The picture curls up into a turning cylinder, which unrolls again as the next picture.", {num("strips", "Strips", 12, 48, 32, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            spaceSky(s);
            const int n = int(std::lround(prm.num(QStringLiteral("strips"))));
            const bool first = p < 0.5;
            const double c = first ? easeInOut(clamp01(p / 0.4)) : easeInOut(clamp01((1 - p) / 0.4)), w = A / n;
            const double spin = first ? 200 * easeIn(clamp01((p - 0.25) / 0.25)) : -200 * easeOut(clamp01((0.75 - p) / 0.25)); // (fast round the middle, hiding the change)
            const double R = c > 1e-3 ? A / (2 * kPi * c) : 1e6, sp = spin * kPi / 180;
            for (int i = 0; i < n; ++i) {
                const double si = -A / 2 + (i + 0.5) * w;
                double x = si, z = 0, ry = 0;
                if (c > 1e-3) {
                    const double th = si / R, bx = R * std::sin(th), bz = R * std::cos(th); // (round the axis at z = -R)
                    x = bx * std::cos(sp) + bz * std::sin(sp);
                    z = -R + bz * std::cos(sp) - bx * std::sin(sp);
                    ry = (th + sp) * 180 / kPi;
                }
                held(s, N("strip", i), addPic(s, stripOf(first ? from : to, i, n)), w * 1.03, 1, M({{"x", x}, {"z", z}, {"ry", ry}, {"double_sided", true}}));
            }
            s.camera = look(0, 0, kNear + 0.4 * bump(p), 0, 0, -0.2);
        });

    add(list, "ribbons", "3D Ribbons", "The picture peels away in long ribbons that curl and stream off to the right one after another, showing the next one.",
        {num("bands", "Ribbons", 4, 30, 12, 0)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int n = int(std::lround(prm.num(QStringLiteral("bands"))));
            for (int j = 0; j < n; ++j) {
                const double u = easeIn(clamp01((p - 0.5 * rnd(j, 1)) / 0.5));
                held(s, N("band", j), addPic(s, bandOf(from, j, n)), A, 1.0 / n * 1.02,
                     M({{"x", 2.6 * u}, {"y", 0.5 - (j + 0.5) / n + 0.3 * std::sin(u * 6 + j) * u}, {"z", 0.5 * u}, {"rx", 360 * u * (j % 2 ? 1 : -1)}, {"rz", 25 * u}, {"double_sided", true}}));
            }
        });

    add(list, "hologram", "3D Hologram", "The picture breaks into flickering cyan scan lines that drift apart, and the next picture beams in the same way.", {num("bands", "Lines", 8, 60, 30, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            spaceSky(s);
            const int n = int(std::lround(prm.num(QStringLiteral("bands"))));
            for (int side = 0; side < 2; ++side) {
                const double u = side ? 1 - clamp01((p - 0.35) / 0.65) : clamp01(p / 0.65); // (0: solid, 1: gone)
                if (u >= 1)
                    continue;
                for (int j = 0; j < n; ++j) {
                    const double jit = u * (rnd(j, int(p * 30) + side * 99) - 0.5) * 0.15;
                    held(s, N(side ? "in" : "out", j), addPic(s, bandOf(side ? to : from, j, n)), A, 1.0 / n * (1 - 0.5 * u),
                         M({{"x", jit}, {"y", 0.5 - (j + 0.5) / n}, {"z", (side ? -1 : 1) * 0.4 * u * rnd(j, 3)}, {"opacity", 1 - u},
                            {"color", QColor::fromRgbF(float(1 - 0.6 * u), 1.0f, 1.0f).name()}, {"unlit", u > 0.05}}));
                }
            }
        });

    add(list, "dream_float", "3D Dream Float", "The picture comes apart into tiles that float gently up and away like bubbles, swaying, showing the next one.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, to);
            tiles(s, from, 10, 6, A, "bubble", [&](int, int, int k, double x0, double y0) {
                const double u = easeInOut(clamp01((p - 0.5 * rnd(k, 1)) / 0.5));
                return M({{"x", x0 + 0.15 * std::sin(u * 7 + k) * u}, {"y", y0 + 1.4 * u}, {"z", 0.8 * u * rnd(k, 2)}, {"rz", 40 * std::sin(u * 5 + k) * u}, {"ry", 60 * u * (rnd(k, 3) - 0.5)}, {"opacity", 1 - u * u}});
            });
            for (int k = 0; k < 20; ++k) {
                const double q = clamp01(p * 1.4 - 0.4 * rnd(k, 4));
                s.objects.append(O(N("orb", k), "sphere", {{"color", hueOf(180 + 120 * rnd(k, 5), 60)}, {"opacity", 0.35 * bump(q)}, {"segments", 8}, {"x", (rnd(k, 6) - 0.5) * A}, {"y", -0.6 + 1.4 * q}, {"z", 0.1 + 0.3 * rnd(k, 7)}, {"scale", 0.06 + 0.06 * rnd(k, 8)}}));
            }
        });

    add(list, "fan_out", "3D Fan Out", "The picture fans out like a hand of cards and the fan closes up again as the next picture.", {num("blades", "Cards", 3, 15, 9, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            spaceSky(s);
            const int n = int(std::lround(prm.num(QStringLiteral("blades"))));
            const double open = easeInOut(clamp01(bump(p) * 1.3)), lift = 0.25 * open;
            for (int i = 0; i < n; ++i) {
                const double a = (i - (n - 1) / 2.0) * 80.0 / n * open;
                const QString id = N("blade", i);
                s.objects.append(empty(id, M({{"y", -0.5 - lift}, {"z", 0.003 * i}, {"rz", -a}})));
                s.objects.append(card(id + S("_c"), addPic(s, stripOf(p < 0.5 ? from : to, i, n)), A / n * (1 + 0.6 * open), 1, M({{"parent", id}, {"x", (-A / 2 + (i + 0.5) * A / n) * (1 - open)}, {"y", 0.5}})));
            }
            s.camera = look(0, 0, kNear + 0.15 * open, 0, -0.1 * open, 0);
        });

    add(list, "water_drop", "3D Water Drop", "A drop falls into the middle of the picture: ripples spread out across it and the next picture spreads with them.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            const double hit = 0.2, t = std::max(0.0, p - hit), R = t / (1 - hit) * 1.3;
            const int cols = 16, rows = 9;
            for (int j = 0; j < rows; ++j)
                for (int i = 0; i < cols; ++i) {
                    const int k = j * cols + i;
                    const double x0 = -A / 2 + (i + 0.5) * A / cols, y0 = 0.5 - (j + 0.5) / rows, r = std::hypot(x0, y0);
                    const double wave = p > hit ? 0.06 * std::sin(r * 25 - t * 40) * std::exp(-2 * std::abs(r - R * 0.8)) * (1 - p) : 0;
                    held(s, N("drop", k), addPic(s, part(r < R ? to : from, double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows)), A / cols * 1.01, 1.0 / rows * 1.01, M({{"x", x0}, {"y", y0}, {"z", wave}}));
                }
            if (p < hit)
                s.objects.append(O(S("bead"), "sphere", {{"color", "#a0d8ff"}, {"chrome", true}, {"segments", 10}, {"y", 0.8 * (1 - p / hit)}, {"z", 0.1}, {"sx", 0.06}, {"sy", 0.09}, {"sz", 0.06}}));
        });

    add(list, "towel_twist", "3D Towel Twist", "The picture twists like a towel being wrung, its bands turning over one after another to the next picture on their backs.",
        {num("bands", "Bands", 6, 40, 20, 0)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const int n = int(std::lround(prm.num(QStringLiteral("bands"))));
            for (int j = 0; j < n; ++j) {
                const double q = easeInOut(clamp01(p * 1.7 - 0.7 * j / n));
                faces(s, N("band", j), addPic(s, bandOf(from, j, n)), addPic(s, bandOf(to, j, n)), A, 1.0 / n * 1.02, M({{"y", 0.5 - (j + 0.5) / n}, {"z", -0.2 * bump(q)}, {"ry", 180 * q}}));
            }
        });

    add(list, "rubber_band", "3D Rubber Band", "The picture is stretched out like a rubber band and snaps away, and the next one snaps in after it, wobbling.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            spaceSky(s);
            const double snapAt = 0.55, wob = clamp01((p - snapAt) / (1 - snapAt)), sq = p > snapAt ? 0.2 * std::exp(-5 * wob) * std::sin(wob * 20) : 0;
            held(s, S("next"), addPic(s, whole(to)), A * (1 + sq), 1 - sq, M({{"z", -0.01}})); // (twanging after the first snaps off it)
            if (p < snapAt + 0.15) {
                const double u = p / snapAt, pull = easeIn(clamp01(u / 0.75)), snap = easeIn(clamp01((u - 0.75) / 0.45));
                const double w = A * (1 + 1.4 * pull) * (1 - 0.9 * snap), x = A * 0.7 * pull + 2.5 * snap;
                held(s, S("first"), addPic(s, whole(from)), w, 1 - 0.3 * pull, M({{"x", x}, {"ry", -20 * pull}}));
            }
        });

    add(list, "spiral_stairs", "3D Spiral Staircase", "The picture's bands swing out into a spiral staircase that winds away down into the dark, showing the next one.",
        {num("bands", "Steps", 6, 30, 16, 0)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int n = int(std::lround(prm.num(QStringLiteral("bands"))));
            const double m = easeInOut(clamp01(p / 0.6)), away = easeIn(clamp01((p - 0.5) / 0.5));
            for (int j = 0; j < n; ++j) {
                const double y0 = 0.5 - (j + 0.5) / n, a = (j * 30 + 200 * p) * m;
                const QString id = N("step", j);
                s.objects.append(empty(id, M({{"y", y0 * (1 - m) + (0.5 - j * 0.12) * m - 2.5 * away}, {"z", -0.6 * m - 2 * away}, {"ry", a}})));
                s.objects.append(card(id + S("_c"), addPic(s, bandOf(from, j, n)), A * (1 - 0.5 * m), 1.0 / n * 1.02, M({{"parent", id}, {"x", 0.45 * m}, {"rx", 90 - 70 * m}, {"double_sided", true}})));
            }
        });

    add(list, "domino_spiral", "3D Domino Spiral", "The picture's tiles fall over backwards like dominoes in a spiral from the middle out, showing the next one.",
        {num("columns", "Columns", 4, 16, 12, 0), num("rows", "Rows", 3, 9, 7, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 144 / cols);
            const double h = 1.0 / rows, maxR = std::hypot(A / 2, 0.5);
            for (int j = 0; j < rows; ++j)
                for (int i = 0; i < cols; ++i) {
                    const int k = j * cols + i;
                    const double x0 = -A / 2 + (i + 0.5) * A / cols, y0 = 0.5 - (j + 0.5) * h, ang = std::atan2(y0, x0) / (2 * kPi) + 0.5;
                    const double order = clamp01(0.7 * std::hypot(x0, y0) / maxR + 0.3 * ang), u = easeIn(clamp01((p - 0.7 * order) / 0.3));
                    const QString id = N("dom", k);
                    s.objects.append(empty(id, M({{"x", x0}, {"y", y0 - h / 2}, {"rx", -95 * u}})));
                    s.objects.append(O(id + S("_c"), "cube", {{"parent", id}, {"texture", at(addPic(s, part(from, double(i) / cols, double(j) * h, 1.0 / cols, h)))}, {"y", h / 2}, {"z", -0.02},
                                                               {"sx", A / cols * 0.94}, {"sy", h * 0.96}, {"sz", 0.04}, {"opacity", 1 - clamp01((u - 0.9) * 10)}}));
                }
            s.camera = look(0, -0.3 * bump(p), kNear, 0, 0, 0);
        });

    add(list, "parallax_layers", "3D Parallax Layers", "The picture splits into bands that slide apart in depth like layers of scenery as the view glides through to the next one.",
        {num("bands", "Layers", 3, 10, 5, 0)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            spaceSky(s);
            const int n = int(std::lround(prm.num(QStringLiteral("bands"))));
            const double D = 4, m = easeInOut(clamp01(p / 0.5)), go = easeInOut(p);
            held(s, S("next"), addPic(s, whole(to)), A, 1, M({{"z", -D}}));
            for (int j = 0; j < n; ++j) {
                const double z = -m * (j + 1) * D / (n + 1) * 0.9; // (the band keeps its size: further ones look smaller)
                const double x = (j % 2 ? 1 : -1) * 0.5 * m * (1 + j * 0.3);
                held(s, N("band", j), addPic(s, bandOf(from, j, n)), A, 1.0 / n * 1.02, M({{"x", x}, {"y", 0.5 - (j + 0.5) / n}, {"z", z}}));
            }
            const double cz = kNear - D * go;
            s.camera = look(0.4 * bump(p), 0.15 * bump(p), cz, 0, 0, cz - 1);
        });

    add(list, "head_over_heels", "3D Head Over Heels", "The view rolls right over as the picture falls away above you and the next one comes up from below and settles.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            spaceSky(s);
            const double roll = 360 * easeInOut(p), out = easeIn(clamp01(p / 0.6)), in = easeOut(clamp01((p - 0.4) / 0.6));
            if (out < 1)
                held(s, S("first"), addPic(s, whole(from)), A, 1, M({{"y", 2.0 * out}, {"z", -1.2 * out}, {"rx", -60 * out}}));
            if (in > 0)
                held(s, S("next"), addPic(s, whole(to)), A, 1, M({{"y", -2.0 * (1 - in)}, {"z", -1.2 * (1 - in)}, {"rx", 60 * (1 - in)}}));
            QJsonObject cam = look(0, 0, kNear, 0, 0, 0);
            cam[S("roll")] = roll;
            s.camera = cam;
        });

    add(list, "lens_bulge", "3D Lens Bulge", "The middle of the picture bulges out at you as if through a fish-eye, and sinks back as the next picture.",
        {num("bulge", "Bulge", 0.1, 1, 0.5, 2)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double m = std::sin(kPi * p) * prm.num(QStringLiteral("bulge"));
            tiles(s, p < 0.5 ? from : to, 16, 9, A, "lens", [&](int, int, int, double x0, double y0) {
                const double r2 = (x0 * x0 + y0 * y0) / (A * A / 4 + 0.25), z = m * std::max(0.0, 1 - r2) * 0.9, sc = 1 + 0.4 * m * std::max(0.0, 1 - r2);
                return M({{"x", x0 * sc}, {"y", y0 * sc}, {"z", z}, {"rx", -y0 * 60 * m}, {"ry", x0 * 60 * m}});
            });
        });

    add(list, "jello", "3D Jello", "The next picture drops in on the first like a slab of jelly and wobbles and jiggles until it settles.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            sharp(s.under, from);
            const double land = 0.35, fall = clamp01(p / land), after = clamp01((p - land) / (1 - land));
            const int n = 14;
            for (int i = 0; i < n; ++i) {
                const double x0 = -A / 2 + (i + 0.5) * A / n, ph = std::abs(x0) * 4;
                const double wob = p > land ? 0.22 * std::exp(-4 * after) * std::sin(after * 22 - ph) : 0, h = 1 + wob;
                held(s, N("jelly", i), addPic(s, stripOf(to, i, n)), A / n * 1.02, h, M({{"x", x0 * (1 - 0.3 * wob)}, {"y", p < land ? 1.2 * (1 - fall * fall) : -0.5 + h / 2}, {"z", 0.01}}));
            }
        });

    add(list, "spaghetti", "3D Spaghetti", "The picture is cut into thin noodles that wiggle and are slurped up out of the frame one by one, showing the next one.",
        {num("strips", "Noodles", 10, 80, 48, 0)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int n = int(std::lround(prm.num(QStringLiteral("strips"))));
            for (int i = 0; i < n; ++i) {
                const double u = easeIn(clamp01((p - 0.6 * rnd(i, 1)) / 0.4));
                held(s, N("noodle", i), addPic(s, stripOf(from, i, n)), A / n * 1.02, 1,
                     M({{"x", -A / 2 + (i + 0.5) * A / n + 0.05 * std::sin(p * 30 + i) * bump(u)}, {"y", 2.0 * u}, {"z", 0.2 * u}, {"rz", 12 * std::sin(p * 25 + i * 0.7) * bump(u)}}));
            }
        });

    add(list, "prism_roll", "3D Prism Roll", "The picture is one side of a long three-sided prism that rolls over forwards, bouncing, to the next picture on the next side.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            const double ap = 1 / (2 * std::sqrt(3.0)), turn = 120 * easeInOut(clamp01(p / 0.8)) + (p > 0.8 ? 10 * std::sin(kPi * (p - 0.8) / 0.2) * (1 - (p - 0.8) / 0.2) : 0);
            s.objects.append(empty(S("prism"), M({{"z", -ap}, {"rx", turn}})));
            const int pics[3] = {addPic(s, whole(from)), addPic(s, whole(to)), -1};
            for (int f = 0; f < 3; ++f) {
                const QString id = N("side", f);
                s.objects.append(empty(id, M({{"parent", "prism"}, {"rx", -120.0 * f}})));
                QJsonObject c = card(id + S("_c"), std::max(0, pics[f]), A, 1, M({{"parent", id}, {"z", ap}}));
                if (pics[f] < 0) {
                    c.remove(S("texture"));
                    c[S("color")] = S("#30283c");
                }
                s.objects.append(c);
            }
        });

    add(list, "flag_wave", "3D Flag Wave", "The picture starts to ripple like a flag in a rising wind, and blows away off the top of the frame, showing the next one.",
        {num("strips", "Strips", 8, 40, 24, 0)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int n = int(std::lround(prm.num(QStringLiteral("strips"))));
            const double wind = easeIn(clamp01(p / 0.5)), go = easeIn(clamp01((p - 0.45) / 0.55));
            for (int i = 0; i < n; ++i) {
                const double f = double(i) / n, z = 0.12 * wind * std::sin(f * 9 - p * 30) * f, ry = 35 * wind * std::cos(f * 9 - p * 30) * f;
                held(s, N("flag", i), addPic(s, stripOf(from, i, n)), A / n * 1.05, 1,
                     M({{"x", -A / 2 + (i + 0.5) * A / n + 0.8 * go * f}, {"y", 1.8 * go * (0.4 + f)}, {"z", z + 0.4 * go * f}, {"ry", ry}, {"rz", 25 * go}, {"double_sided", true}}));
            }
        });

    add(list, "starburst", "3D Starburst", "A burst of spinning stars explodes out of the middle, blasting the picture apart, and the next one is left in the glow.", {num("stars", "Stars", 10, 80, 40, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const double e = easeOut(clamp01((p - 0.1) / 0.9));
            if (p < 0.98)
                tiles(s, from, 12, 7, A, "bit", [&](int, int, int k, double x0, double y0) {
                    const double r = std::hypot(x0, y0) + 0.05;
                    return M({{"x", x0 + x0 / r * 1.5 * e}, {"y", y0 + y0 / r * 1.2 * e}, {"z", -0.5 * e * rnd(k, 1)}, {"rz", 360 * e * (rnd(k, 2) - 0.5)}, {"opacity", 1 - e}});
                });
            for (int k = 0; k < int(prm.num(QStringLiteral("stars"))); ++k) {
                const double a = 2 * kPi * rnd(k, 3), r = (0.2 + 1.4 * rnd(k, 4)) * e;
                for (int b = 0; b < 2; ++b)
                    s.objects.append(O(N(b ? "starb" : "stara", k), "pyramid", {{"color", hueOf(40 + 30 * rnd(k, 5), 160)}, {"unlit", true}, {"opacity", bump(e)}, {"x", r * std::cos(a)}, {"y", r * std::sin(a)},
                                                                                {"z", 0.15}, {"rz", 600 * e + b * 180}, {"scale", 0.07}}));
            }
        });

    add(list, "pixel_rain", "3D Pixel Rain", "The next picture rains down out of the sky in little blocks, column by column, and builds itself over the first.",
        {num("columns", "Columns", 6, 24, 16, 0), num("rows", "Rows", 4, 14, 9, 0)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, from);
            const int cols = int(std::lround(prm.num(QStringLiteral("columns")))), rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 180 / cols);
            blocks(s, to, cols, rows, [&](int, int j, int k, double x0, double y0) {
                const double start = 0.6 * (double(rows - 1 - j) / rows * 0.7 + 0.3 * rnd(k, 1)), u = clamp01((p - start) / 0.3);
                if (u <= 0)
                    return QJsonObject();
                return M({{"x", x0}, {"y", y0 + 1.3 * (1 - u * u)}, {"z", 0.0}});
            }, A, 0.4);
        });

    add(list, "planet_hop", "3D Planet Hop", "The picture rolls up into a planet that drifts off into space, and the view flies to another planet, the next picture, which opens out to fill the frame.", {},
        [](Shot& s, const Src* from, const Src* to, double p, const Params&, double A) {
            s.more[S("sky")] = M({{"top", "#000004"}, {"horizon", "#08061a"}, {"stars", 300}});
            const int f = addPic(s, whole(from)), t = addPic(s, whole(to));
            const double a = easeInOut(clamp01(p / 0.3)), b = easeInOut(clamp01((p - 0.7) / 0.3)), fly = easeInOut(clamp01((p - 0.2) / 0.6));
            if (a < 1)
                held(s, S("firstflat"), f, A * (1 - a), 1 - a, M({{"opacity", 1 - a}}));
            if (b > 0)
                held(s, S("nextflat"), t, A * b, b, M({{"opacity", b}, {"z", 0.01}}));
            const double R = 0.35;
            if (a > 0.2 && b < 0.95)
                s.objects.append(O(S("planetA"), "sphere", {{"texture", at(f)}, {"segments", 16}, {"x", -2.2 * fly}, {"z", -1.5 * fly}, {"ry", 90 + 300 * p}, {"scale", R * clamp01(a * 1.3)}}));
            if (fly > 0.05 && b < 1)
                s.objects.append(O(S("planetB"), "sphere", {{"texture", at(t)}, {"segments", 16}, {"x", 2.2 * (1 - fly)}, {"z", -1.5 * (1 - fly)}, {"ry", 90 + 300 * p}, {"scale", R * (1 - b * 0.9)}}));
        });

    for (size_t i = first; i < list.size(); ++i)
        list[i].category = QStringLiteral("3D Trippy");
}

} // namespace

void addRetro3dTransitions(std::vector<TransitionDef>& list)
{
    const QStringList sides = {QStringLiteral("Right"), QStringLiteral("Left")};

    add(list, "room", "3D Room Turn", "Inside a room with a picture on each wall: the view turns to the next wall.",
        {choice("direction", "Turn", sides)}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double side = prm.choice(QStringLiteral("direction")) ? -1 : 1, a = kPi / 2 * easeInOut(p) * side;
            s.pictures = {whole(from), whole(to)};
            const QJsonObject unlit{{QStringLiteral("unlit"), true}};
            QJsonObject front = card(QStringLiteral("front"), 0, A, 1, unlit), next = card(QStringLiteral("next"), 1, A, 1, unlit);
            front[QStringLiteral("z")] = -A / 2;
            next[QStringLiteral("x")] = side * A / 2;
            next[QStringLiteral("ry")] = -90 * side;
            auto slab = [&](const char* id, double y, double rx, const char* colour) {
                return QJsonObject{{QStringLiteral("id"), QLatin1String(id)}, {QStringLiteral("shape"), QStringLiteral("plane")},
                                   {QStringLiteral("y"), y}, {QStringLiteral("rx"), rx}, {QStringLiteral("scale"), A},
                                   {QStringLiteral("color"), QLatin1String(colour)}, {QStringLiteral("unlit"), true}};
            };
            s.objects = {front, next, slab("floor", -0.5, 0, "#3a3a42"), slab("ceiling", 0.5, 180, "#24242a")};
            s.camera = {{QStringLiteral("y"), 0}, {QStringLiteral("z"), 0}, {QStringLiteral("look_x"), std::sin(a)}, {QStringLiteral("look_z"), -std::cos(a)},
                        {QStringLiteral("fov"), 2 * std::atan(1 / A) * 180 / kPi}};
        });

    add(list, "door", "3D Door", "The picture swings open away from you like a door on its hinge, showing the next one behind it.",
        {choice("hinge", "Hinge", {QStringLiteral("Left"), QStringLiteral("Right"), QStringLiteral("Top"), QStringLiteral("Bottom")}),
         num("open", "Opens to", 30, 170, 100, 0, "°")},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            s.pictures = {whole(from)};
            const double phi = prm.num(QStringLiteral("open")) * easeInOut(p);
            QJsonObject c = card(QStringLiteral("door"), 0, A, 1, {{QStringLiteral("double_sided"), true}});
            switch (prm.choice(QStringLiteral("hinge"))) { // (the hinge's edge where it is; the far edge goes away from us)
            case 0: c[QStringLiteral("pivot_x")] = -0.5; c[QStringLiteral("x")] = -A / 2; c[QStringLiteral("ry")] = phi; break;
            case 1: c[QStringLiteral("pivot_x")] = 0.5; c[QStringLiteral("x")] = A / 2; c[QStringLiteral("ry")] = -phi; break;
            case 2: c[QStringLiteral("pivot_z")] = -0.5; c[QStringLiteral("y")] = 0.5; c[QStringLiteral("rx")] = 90 + phi; break;
            default: c[QStringLiteral("pivot_z")] = 0.5; c[QStringLiteral("y")] = -0.5; c[QStringLiteral("rx")] = 90 - phi; break;
            }
            s.objects = {c};
        });

    add(list, "fall", "3D Fall Back", "The picture topples over backwards onto the floor, bounces, and lies there: the next one was behind it.",
        {num("bounce", "Bounce", 0, 30, 10, 0, "°")}, [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            s.pictures = {whole(from)};
            const double phi = p < 0.75 ? 90 * easeIn(p / 0.75) : 90 - prm.num(QStringLiteral("bounce")) * std::sin(kPi * (p - 0.75) / 0.25);
            s.objects = {card(QStringLiteral("fall"), 0, A, 1, {{QStringLiteral("pivot_z"), 0.5}, {QStringLiteral("y"), -0.5}, {QStringLiteral("rx"), 90 - phi}})};
        });

    add(list, "page", "3D Page Turn", "Half the picture turns over like a book's page, the next picture printed on its back.",
        {choice("direction", "Turn", {QStringLiteral("Right to left"), QStringLiteral("Left to right")})},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double side = prm.choice(QStringLiteral("direction")) ? -1 : 1; // (1: the right half turns over to the left)
            const double turning = side > 0 ? 0.5 : 0, staying = 0.5 - turning;
            sharp(s.under, from, staying, 0.5); // (the half of the first picture that stays, and the next one's other half)
            sharp(s.under, to, turning, 0.5);
            s.pictures = {part(from, turning, 0, 0.5, 1), part(to, staying, 0, 0.5, 1)};
            const QString hinge = QStringLiteral("hinge");
            s.objects = {empty(hinge, {{QStringLiteral("ry"), -180 * side * easeInOut(p)}}),
                         card(QStringLiteral("front"), 0, A / 2, 1, {{QStringLiteral("parent"), hinge}, {QStringLiteral("x"), side * A / 4}}),
                         card(QStringLiteral("back"), 1, A / 2, 1, {{QStringLiteral("parent"), hinge}, {QStringLiteral("x"), side * A / 4}, {QStringLiteral("ry"), 180}})};
        });

    add(list, "shatter", "3D Shatter", "The picture breaks into tiles that tumble towards you and fall away, showing the next one behind.",
        {num("columns", "Columns", 2, 8, 6, 0), num("rows", "Rows", 2, 6, 4, 0), num("spin", "Spin", 0, 720, 240, 0, "°")},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            const int cols = int(std::lround(prm.num(QStringLiteral("columns"))));
            const int rows = std::min(int(std::lround(prm.num(QStringLiteral("rows")))), 30 / cols); // (two objects a tile: 60 at most)
            const double spin = prm.num(QStringLiteral("spin"));
            for (int j = 0; j < rows; ++j)
                for (int i = 0; i < cols; ++i) {
                    const int k = j * cols + i;
                    s.pictures.push_back(part(from, double(i) / cols, double(j) / rows, 1.0 / cols, 1.0 / rows));
                    const double x0 = -A / 2 + (i + 0.5) * A / cols, y0 = 0.5 - (j + 0.5) / rows;
                    const double wait = std::hypot(x0 / A, y0) * 0.5 + rnd(k, 1) * 0.1; // (from the middle out)
                    const double t = clamp01((p - wait) / (1 - wait));
                    const QString id = QStringLiteral("tile%1").arg(k);
                    s.objects.append(empty(id, {{QStringLiteral("x"), x0 * (1 + t * 0.7)},
                                                {QStringLiteral("y"), y0 + t * 0.5 * rnd(k, 2) - 2.4 * t * t},
                                                {QStringLiteral("z"), t * (0.4 + rnd(k, 3))},
                                                {QStringLiteral("rx"), spin * t * (rnd(k, 4) - 0.5) * 2},
                                                {QStringLiteral("ry"), spin * t * (rnd(k, 5) - 0.5) * 2},
                                                {QStringLiteral("rz"), spin * t * (rnd(k, 6) - 0.5)}}));
                    s.objects.append(card(QStringLiteral("piece%1").arg(k), k, A / cols, 1.0 / rows,
                                          {{QStringLiteral("parent"), id}, {QStringLiteral("segments"), 1}, {QStringLiteral("double_sided"), true}}));
                }
        });

    add(list, "fly_away", "3D Fly Away", "The picture flies off into the distance, spinning, uncovering the next one.",
        {choice("direction", "Towards", {QStringLiteral("Up"), QStringLiteral("Down"), QStringLiteral("Left"), QStringLiteral("Right"),
                                         QStringLiteral("Straight back")}),
         num("turns", "Spins", 0, 6, 1.5, 2), num("tumble", "Tumble", 0, 90, 35, 0, "°")},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            s.pictures = {whole(from)};
            const double e = easeIn(p);
            static const double K[5][2] = {{0, 1}, {0, -1}, {-1, 0}, {1, 0}, {0, 0}};
            const int d = prm.choice(QStringLiteral("direction"));
            s.objects = {empty(QStringLiteral("fly"), {{QStringLiteral("x"), K[d][0] * 2.5 * A * e}, {QStringLiteral("y"), K[d][1] * 2.5 * e},
                                                       {QStringLiteral("z"), -14 * e}, {QStringLiteral("rz"), 360 * prm.num(QStringLiteral("turns")) * e},
                                                       {QStringLiteral("rx"), -prm.num(QStringLiteral("tumble")) * e}}),
                         card(QStringLiteral("picture"), 0, A, 1, {{QStringLiteral("parent"), QStringLiteral("fly")}, {QStringLiteral("double_sided"), true}})};
        });

    add(list, "carousel", "3D Carousel", "The pictures swap places round a turning carousel: one goes round to the back as the other comes forward.",
        {choice("direction", "Turn", sides), num("depth", "Depth", 0.3, 3, 1.2, 2)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const double side = prm.choice(QStringLiteral("direction")) ? -1 : 1, R = A * prm.num(QStringLiteral("depth")) * 0.5;
            const double a = kPi * easeInOut(p) * side;
            s.pictures = {whole(from), whole(to)};
            auto at = [&](const char* id, int picture, double angle) {
                return card(QLatin1String(id), picture, A, 1,
                            {{QStringLiteral("x"), R * std::sin(angle)}, {QStringLiteral("z"), -R + R * std::cos(angle)}, {QStringLiteral("ry"), std::sin(angle) * 25}});
            };
            s.objects = {at("first", 0, a), at("next", 1, a + kPi)};
        });

    add(list, "fly_through", "3D Fly Through", "The picture opens down the middle and you fly through it to the next one, waiting further on.",
        {choice("split", "Opens", {QStringLiteral("Side to side"), QStringLiteral("Top and bottom")}), num("distance", "Distance", 1, 10, 3, 1)},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const bool level = prm.choice(QStringLiteral("split")) == 1;
            const double L = prm.num(QStringLiteral("distance")), e = easeInOut(p), open = easeIn(std::min(1.0, p * 1.4)) * 0.8;
            s.pictures = {level ? part(from, 0, 0, 1, 0.5) : part(from, 0, 0, 0.5, 1), level ? part(from, 0, 0.5, 1, 0.5) : part(from, 0.5, 0, 0.5, 1),
                          whole(to)};
            if (level)
                s.objects = {card(QStringLiteral("top"), 0, A, 0.5, {{QStringLiteral("y"), 0.25 + open}, {QStringLiteral("rx"), 90 - 50 * open}}),
                             card(QStringLiteral("bottom"), 1, A, 0.5, {{QStringLiteral("y"), -0.25 - open}, {QStringLiteral("rx"), 90 + 50 * open}})};
            else
                s.objects = {card(QStringLiteral("left"), 0, A / 2, 1, {{QStringLiteral("x"), -A / 4 - open * A}, {QStringLiteral("ry"), 50 * open}}),
                             card(QStringLiteral("right"), 1, A / 2, 1, {{QStringLiteral("x"), A / 4 + open * A}, {QStringLiteral("ry"), -50 * open}})};
            s.objects.append(card(QStringLiteral("next"), 2, A, 1, {{QStringLiteral("z"), -L}}));
            const double z = kNear - L * e;
            s.camera = {{QStringLiteral("y"), 0}, {QStringLiteral("z"), z}, {QStringLiteral("look_z"), z - 1}, {QStringLiteral("fov"), kFov}};
        });

    add(list, "coin", "3D Coin Spin", "The picture spins like a tossed coin, going away and coming back as the next picture on its other side.",
        {num("turns", "Extra turns", 0, 5, 1, 0), choice("axis", "Spins round", {QStringLiteral("Upright axis"), QStringLiteral("Level axis")})},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const char* axis = prm.choice(QStringLiteral("axis")) ? "rx" : "ry";
            s.pictures = {whole(from), whole(to)};
            const QString coin = QStringLiteral("coin"), back = QStringLiteral("backside");
            s.objects = {empty(coin, {{QStringLiteral("z"), -2.5 * std::sin(kPi * p)},
                                      {QLatin1String(axis), (180 + 360 * std::round(prm.num(QStringLiteral("turns")))) * easeInOut(p)}}),
                         card(QStringLiteral("front"), 0, A, 1, {{QStringLiteral("parent"), coin}}),
                         empty(back, {{QStringLiteral("parent"), coin}, {QLatin1String(axis), 180}}), // (so it's the right way up when it comes round)
                         card(QStringLiteral("back"), 1, A, 1, {{QStringLiteral("parent"), back}})};
        });

    add(list, "prism", "3D Billboard", "Like a turning-prism billboard: upright strips turn one after another to show the next picture.",
        {num("strips", "Strips", 3, 12, 8, 0), num("wave", "Wave", 0, 0.8, 0.5, 2), choice("direction", "Turn", {QStringLiteral("Left to right"), QStringLiteral("Right to left")})},
        [](Shot& s, const Src* from, const Src* to, double p, const Params& prm, double A) {
            const int n = int(std::lround(prm.num(QStringLiteral("strips"))));
            const double w = A / n, ap = w / (2 * std::sqrt(3.0)), wave = prm.num(QStringLiteral("wave"));
            const bool back = prm.choice(QStringLiteral("direction")) == 1;
            for (int i = 0; i < n; ++i) {
                s.pictures.push_back(part(from, double(i) / n, 0, 1.0 / n, 1));
                s.pictures.push_back(part(to, double(i) / n, 0, 1.0 / n, 1));
                const double order = double(back ? n - 1 - i : i) / std::max(1, n - 1);
                const double q = clamp01((p - wave * order) / std::max(0.05, 1 - wave));
                const QString id = QStringLiteral("strip%1").arg(i);
                s.objects.append(empty(id, {{QStringLiteral("x"), -A / 2 + (i + 0.5) * w}, {QStringLiteral("z"), -ap}, {QStringLiteral("ry"), -120 * easeInOut(q)}}));
                for (int f = 0; f < 3; ++f) { // (three faces round it: this picture, the next, a blank)
                    const double a = f * 2 * kPi / 3;
                    QJsonObject face = card(QStringLiteral("face%1_%2").arg(i).arg(f), 2 * i + f, w, 1,
                                            {{QStringLiteral("parent"), id}, {QStringLiteral("x"), ap * std::sin(a)}, {QStringLiteral("z"), ap * std::cos(a)},
                                             {QStringLiteral("ry"), f * 120}, {QStringLiteral("segments"), 2}});
                    if (f == 2) {
                        face.remove(QStringLiteral("texture"));
                        face[QStringLiteral("color")] = QStringLiteral("#2c2c30");
                    }
                    s.objects.append(face);
                }
            }
        });
    addGameTransitions(list); // (Warp Tunnel, Blast Doors... the "3D Games" folder)
    addClassicTransitions(list); // (Cube Spin, Blinds, Flip Clock... "3D Classic")
    addWeirdTransitions(list);   // (Falling Sheep, Blast Off, Paper Ball... "3D Weird")
    addChaosTransitions(list);   // (Meteor Strike, Wrecking Ball, Train Pass... "3D Chaos")
    addTrippyTransitions(list);  // (Kaleidoscope, Droste Zoom, Time Tunnel... "3D Trippy")
}

bool fx3d::transitionShot(const QString& id, const Params& prm, double p, QSize size, bool from, bool to, TransitionShot& out)
{
    transitions(); // (registered)
    const auto it = builds().find(id);
    if (it == builds().end() || size.isEmpty())
        return false;
    const Src a{0, size}, b{1, size};
    shotOf(it->second, prm, p, size, from ? &a : nullptr, to ? &b : nullptr, out);
    return true;
}
