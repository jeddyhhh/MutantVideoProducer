// The 3D transitions: the two pictures on cards, walls, tiles and strips in a small PS1 or N64 style scene drawn by
// the Retro3D renderer (low resolution, small textures, 15-bit colour), blown up in blocks. What stays still behind the
// 3D (the picture being uncovered) is drawn sharp; the first and last moments ease from and to the real pictures.
#include "core/EffectHelpers.h"
#include "core/Retro3D.h"

#include <QJsonArray>
#include <QPainter>
#include <algorithm>
#include <cmath>
#include <functional>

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

QImage part(const QImage* img, double x, double y, double w, double h) // (fractions of the picture)
{
    if (!img)
        return {};
    return img->copy(QRectF(x * img->width(), y * img->height(), w * img->width(), h * img->height()).toAlignedRect());
}

// What one transition shows at one moment.
struct Shot {
    QJsonArray objects;
    QJsonObject camera;           // (none: straight on, the frame filling the view at z = 0)
    std::vector<QImage> pictures; // ("@n")
    QImage under;                 // (frame sized, sharp, under the 3D)
    QJsonObject more;             // (other layer settings: fog, ground, a light of its own)
};
using Build = std::function<void(Shot&, const QImage* from, const QImage* to, double p, const Params&, double aspect)>;

void add(std::vector<TransitionDef>& list, const char* id, const char* name, const char* description, std::vector<ParamDef> params,
         Build build)
{
    params.push_back(choice("console", "Console", {QStringLiteral("PS1"), QStringLiteral("N64")}));
    ParamDef lines = num("lines", "Lines", 96, retro3d::kMaxLines, 240, 0);
    lines.tooltip = QStringLiteral("The 3D's resolution: lines over the picture's height");
    params.push_back(lines);
    TransitionDef d;
    d.id = QStringLiteral("3d_") + QLatin1String(id);
    d.name = QString::fromUtf8(name);
    d.description = QString::fromUtf8(description);
    d.params = std::move(params);
    d.apply = [build = std::move(build)](QImage& out, const QImage* from, const QImage* to, double p, const Params& prm, const RenderContext&) {
        QSize size = out.size();
        if (size.isEmpty())
            size = from ? from->size() : to ? to->size() : QSize();
        if (size.isEmpty())
            return;
        p = clamp01(p);
        Shot s;
        s.under = QImage(size, QImage::Format_ARGB32_Premultiplied);
        s.under.fill(Qt::transparent);
        s.camera = QJsonObject{{QStringLiteral("y"), 0}, {QStringLiteral("z"), kNear}, {QStringLiteral("fov"), kFov}};
        build(s, from, to, p, prm, double(size.width()) / size.height());
        QJsonObject layer = s.more;
        layer[QStringLiteral("style")] = prm.choice(QStringLiteral("console")) ? QStringLiteral("n64") : QStringLiteral("ps1");
        layer[QStringLiteral("objects")] = s.objects;
        layer[QStringLiteral("camera")] = s.camera;
        if (!layer.contains(QStringLiteral("light")))
            layer[QStringLiteral("light")] = QJsonObject{{QStringLiteral("x"), 0}, {QStringLiteral("y"), 0}, {QStringLiteral("z"), -1}, {QStringLiteral("ambient"), 0.45}};
        out = std::move(s.under);
        retro3d::drawOver(out, layer, int(std::lround(prm.num(QStringLiteral("lines")))), s.pictures);
        // From the real first picture and to the real second one at the very ends.
        if (const double e = std::min({1.0, p / 0.05, (1 - p) / 0.05}); e < 1) {
            QImage mixed(size, QImage::Format_ARGB32_Premultiplied);
            mixed.fill(Qt::transparent);
            QPainter m(&mixed);
            if (const QImage* end = p < 0.5 ? from : to)
                m.drawImage(QRect(QPoint(), size), *end);
            m.setOpacity(e);
            m.drawImage(0, 0, out);
            m.end();
            out = std::move(mixed);
        }
    };
    list.push_back(std::move(d));
}

void sharp(QImage& under, const QImage* img, double x = 0, double w = 1, double y = 0, double h = 1) // (a part of it, in place)
{
    if (!img)
        return;
    QPainter p(&under);
    const QRectF in(x * img->width(), y * img->height(), w * img->width(), h * img->height());
    p.drawImage(QRectF(x * under.width(), y * under.height(), w * under.width(), h * under.height()), *img, in);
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
QImage whole(const QImage* img) { return img ? *img : QImage(); }
QJsonObject straight(double x, double y, double z) // (a camera at x, y, z looking straight ahead)
{
    return M({{"x", x}, {"y", y}, {"z", z}, {"look_x", x}, {"look_y", y}, {"look_z", z - 1}, {"fov", kFov}});
}
// Blocks of one picture, cols x rows, each a cube with its part; `place` says where block (i, j) is (j from the top).
void blocks(Shot& s, const QImage* img, int cols, int rows, const std::function<QJsonObject(int i, int j, int k, double x0, double y0)>& place,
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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

} // namespace

void addRetro3dTransitions(std::vector<TransitionDef>& list)
{
    const QStringList sides = {QStringLiteral("Right"), QStringLiteral("Left")};

    add(list, "room", "3D Room Turn", "Inside a room with a picture on each wall: the view turns to the next wall.",
        {choice("direction", "Turn", sides)}, [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
            const double side = prm.choice(QStringLiteral("direction")) ? -1 : 1, a = kPi / 2 * easeInOut(p) * side;
            s.pictures = {from ? *from : QImage(), to ? *to : QImage()};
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            s.pictures = {from ? *from : QImage()};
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
        {num("bounce", "Bounce", 0, 30, 10, 0, "°")}, [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            s.pictures = {from ? *from : QImage()};
            const double phi = p < 0.75 ? 90 * easeIn(p / 0.75) : 90 - prm.num(QStringLiteral("bounce")) * std::sin(kPi * (p - 0.75) / 0.25);
            s.objects = {card(QStringLiteral("fall"), 0, A, 1, {{QStringLiteral("pivot_z"), 0.5}, {QStringLiteral("y"), -0.5}, {QStringLiteral("rx"), 90 - phi}})};
        });

    add(list, "page", "3D Page Turn", "Half the picture turns over like a book's page, the next picture printed on its back.",
        {choice("direction", "Turn", {QStringLiteral("Right to left"), QStringLiteral("Left to right")})},
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
            sharp(s.under, to);
            s.pictures = {from ? *from : QImage()};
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
            const double side = prm.choice(QStringLiteral("direction")) ? -1 : 1, R = A * prm.num(QStringLiteral("depth")) * 0.5;
            const double a = kPi * easeInOut(p) * side;
            s.pictures = {from ? *from : QImage(), to ? *to : QImage()};
            auto at = [&](const char* id, int picture, double angle) {
                return card(QLatin1String(id), picture, A, 1,
                            {{QStringLiteral("x"), R * std::sin(angle)}, {QStringLiteral("z"), -R + R * std::cos(angle)}, {QStringLiteral("ry"), std::sin(angle) * 25}});
            };
            s.objects = {at("first", 0, a), at("next", 1, a + kPi)};
        });

    add(list, "fly_through", "3D Fly Through", "The picture opens down the middle and you fly through it to the next one, waiting further on.",
        {choice("split", "Opens", {QStringLiteral("Side to side"), QStringLiteral("Top and bottom")}), num("distance", "Distance", 1, 10, 3, 1)},
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
            const bool level = prm.choice(QStringLiteral("split")) == 1;
            const double L = prm.num(QStringLiteral("distance")), e = easeInOut(p), open = easeIn(std::min(1.0, p * 1.4)) * 0.8;
            s.pictures = {level ? part(from, 0, 0, 1, 0.5) : part(from, 0, 0, 0.5, 1), level ? part(from, 0, 0.5, 1, 0.5) : part(from, 0.5, 0, 0.5, 1),
                          to ? *to : QImage()};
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
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
            const char* axis = prm.choice(QStringLiteral("axis")) ? "rx" : "ry";
            s.pictures = {from ? *from : QImage(), to ? *to : QImage()};
            const QString coin = QStringLiteral("coin"), back = QStringLiteral("backside");
            s.objects = {empty(coin, {{QStringLiteral("z"), -2.5 * std::sin(kPi * p)},
                                      {QLatin1String(axis), (180 + 360 * std::round(prm.num(QStringLiteral("turns")))) * easeInOut(p)}}),
                         card(QStringLiteral("front"), 0, A, 1, {{QStringLiteral("parent"), coin}}),
                         empty(back, {{QStringLiteral("parent"), coin}, {QLatin1String(axis), 180}}), // (so it's the right way up when it comes round)
                         card(QStringLiteral("back"), 1, A, 1, {{QStringLiteral("parent"), back}})};
        });

    add(list, "prism", "3D Billboard", "Like a turning-prism billboard: upright strips turn one after another to show the next picture.",
        {num("strips", "Strips", 3, 12, 8, 0), num("wave", "Wave", 0, 0.8, 0.5, 2), choice("direction", "Turn", {QStringLiteral("Left to right"), QStringLiteral("Right to left")})},
        [](Shot& s, const QImage* from, const QImage* to, double p, const Params& prm, double A) {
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
}
